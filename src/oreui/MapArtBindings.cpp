#include "oreui/MapArtBindings.h"

#include "block/BlockDisplayName.h"
#include "i18n/Translator.h"
#include "ll/api/mod/NativeMod.h"
#include "nlohmann/json.hpp"
#include "plugin/LHolo.h"
#include "structure/StructurePaths.h"
#include "structure/capture/McstructureExporter.h"
#include "structure/mapart/MapArtImage.h"
#include "structure/mapart/MapArtPaletteStore.h"
#include "structure/mapart/2d/FlatMapArt.h"
#include "structure/mapart/3d/StairMapArt.h"
#include "ui/StructureFilePicker.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <future>
#include <mutex>
#include <utility>

namespace lholo::oreui {
namespace {

using namespace structure::mapart;
using nlohmann::json;
enum class Action {
    Open, Export, Crop, Recrop, CancelCrop, SelectBlock, ToggleColor, EnableAllColors, ResetPalette,
    SetSize, SetDither, SetResample, SetMode, SetHeight
};

struct CropSource {
    MapArtImage image;
    std::shared_ptr<std::string const> png;
    std::string name;
    std::string url;
};

struct SelectedImage {
    CropSource source;
    MapArtCrop crop;
    bool stair;
    MapPixels pixels;
    std::shared_ptr<MapArtResult const> art;
    std::shared_ptr<std::string const> previewPng;
    std::string previewUrl;
};

struct CropDraft {
    CropSource source;
    std::array<int, 2> maps;
    std::optional<MapArtCrop> initialCrop;
    bool stair;
};

struct ImageWorkResult {
    std::optional<CropSource> crop;
    std::optional<SelectedImage> selected;
};

std::mutex mutex;
std::optional<Action> pending, dialogAction;
ui::StructureFilePicker imagePicker{ui::selectMapArtImage, ui::StructureFileTypes::MapArtImage};
ui::StructureFilePicker outputPicker{ui::selectMcstructureOutput, ui::StructureFileTypes::Mcstructure};
std::future<std::optional<ImageWorkResult>> imageWork;
std::future<bool> exportWork;
std::optional<CropDraft> cropDraft;
std::optional<SelectedImage> selected;
FlatMapPalette flatColors;
MapArtColorGroups stairColors;
StairMapPalette stairPalette;
PaletteConfig flatConfig, stairConfig;
std::size_t sourceRevision{}, previewRevision{};
MapArtCrop requestedCrop;
std::array<int, 2> flatMaps{1, 1}, stairMaps{1, 1}, requestedMaps{1, 1};
bool stairMode{}, requestedStairMode{};
int maxHeight{kStairDefaultHeight}, requestedMaxHeight{kStairDefaultHeight};
MapArtDither flatDither{MapArtDither::Dbs}, stairDither{MapArtDither::Dbs};
MapArtDither requestedDither{MapArtDither::Dbs};
MapArtResample resample{MapArtResample::Perceptual}, requestedResample{MapArtResample::Perceptual};
std::uint32_t requestedBlockRgb{};
std::string requestedBlockId;
bool discardImage{}, refreshPalette{};
std::string_view status;
std::string published;

auto& currentMaps() { return stairMode ? stairMaps : flatMaps; }
auto& currentDither() { return stairMode ? stairDither : flatDither; }
auto& currentColors() { return stairMode ? stairColors : flatColors; }
auto& currentPaletteConfig() { return stairMode ? stairConfig : flatConfig; }

std::filesystem::path paletteConfigPath(bool stair) {
    return LHolo::getInstance().getSelf().getConfigDir() / (stair ? "palette-3d.json" : "palette.json");
}

void rebuildStairPalette() {
    std::vector<MapArtMaterial> active;
    active.reserve(stairColors.size());
    for (auto const& color : stairColors)
        if (!color.disabled) active.push_back(color.selectedMaterial());
    stairPalette = buildStairMapPalette(active);
}

PaletteConfig loadColorGroupConfig(MapArtColorGroups& colors, bool stair) {
    auto const path = paletteConfigPath(stair);
    PaletteConfig paletteConfig;
    try {
        paletteConfig = loadPaletteConfig(path);
    } catch (std::exception const& error) {
        LHolo::getInstance().getSelf().getLogger().warn("[mapart] Failed to load {}: {}", path.filename().string(), error.what());
    }
    for (auto& color : colors) {
        auto const it = paletteConfig.blocks.find(color.baseRgb);
        if (it != paletteConfig.blocks.end()
            && std::ranges::find(color.blocks, it->second, &MapArtMaterial::block) != color.blocks.end())
            color.block = it->second;
        color.disabled = paletteConfig.disabled.contains(color.baseRgb);
    }
    return paletteConfig;
}

FlatMapPalette activeFlatPalette() {
    FlatMapPalette active;
    active.reserve(flatColors.size());
    for (auto const& color : flatColors)
        if (!color.disabled) active.push_back(color);
    return active;
}

std::size_t enabledColorCount() {
    return static_cast<std::size_t>(std::ranges::count(currentColors(), false, &MapArtColorGroup::disabled));
}

std::string makePreviewUrl(std::size_t revision) {
    return "ui://./hbui/lholo-map-art-preview-" + std::to_string(revision) + ".png";
}

bool busy() { return dialogAction.has_value() || imageWork.valid() || exportWork.valid(); }

template <class ReadPixels>
void generateImage(ReadPixels readPixels, CropSource source, MapArtCrop crop, bool stair) {
    status = "mapArt.processing";
    imageWork = std::async(std::launch::async,
        [readPixels = std::move(readPixels), source = std::move(source), crop, stair, height = maxHeight,
            flatPalette = stair ? FlatMapPalette{} : activeFlatPalette(),
            stairPalette = stair ? stairPalette : StairMapPalette{}, dither = stair ? stairDither : flatDither,
            revision = ++previewRevision]() mutable -> std::optional<ImageWorkResult> {
            auto pixels = readPixels();
            auto art = stair ? makeStairMapArt(pixels, stairPalette, height, dither)
                : makeFlatMapArt(pixels, flatPalette, dither);
            auto png = encodeMapArtPreview(art.preview);
            if (png.empty() || art.palette.empty()) return {};
            if (stair) art.preview = {};
            return ImageWorkResult{{}, SelectedImage{
                std::move(source), crop, stair, std::move(pixels), std::make_shared<MapArtResult const>(std::move(art)),
                std::make_shared<std::string const>(std::move(png)), makePreviewUrl(revision)}};
        });
}

void regenerateImage(bool stair) {
    generateImage(
        [pixels = selected->pixels]() mutable { return std::move(pixels); },
        selected->source, selected->crop, stair
    );
}

void generateCrop(CropSource const& source, MapArtCrop crop, std::array<int, 2> maps, bool stair) {
    auto const [mapsX, mapsZ] = maps;
    generateImage(
        [image = source.image, crop,
            width = mapsX * kMapSide, height = mapsZ * kMapSide, mode = resample]() {
            return cropMapArtImage(image, crop, width, height, mode);
        },
        source, crop, stair
    );
}

void saveAndRefreshPalette() {
    if (stairMode) rebuildStairPalette();
    auto const path = paletteConfigPath(stairMode);
    try {
        savePaletteConfig(path, currentPaletteConfig());
    } catch (std::exception const& error) {
        LHolo::getInstance().getSelf().getLogger().warn("[mapart] Failed to save {}: {}", path.filename().string(), error.what());
    }
    if (selected && enabledColorCount() > 0) regenerateImage(stairMode);
    published.clear();
}

std::optional<ImageWorkResult> openImage(std::filesystem::path const& path, std::size_t revision) {
    auto image = readMapArtImage(path);
    if (!image) return {};
    auto name = structure::detail::pathToUtf8(path.filename());
    auto png = encodeMapArtSource(*image);
    if (png.empty()) return {};
    return ImageWorkResult{CropSource{std::move(*image), std::make_shared<std::string const>(std::move(png)),
        std::move(name), "ui://./hbui/lholo-map-art-source-" + std::to_string(revision) + ".png"}, {}};
}

}

bool queueMapArtIntent(std::string_view request) {
    std::lock_guard lock(mutex);
    auto const& palette = currentColors();
    if (request == "refresh") { refreshPalette = palette.empty(); published.clear(); return true; }
    if (pending || busy()) return false;
    if (request == "open" && !cropDraft) pending = Action::Open;
    else if (request == "export" && !cropDraft && selected) pending = Action::Export;
    else if (request == "cancelCrop" && cropDraft) pending = Action::CancelCrop;
    else if (request == "recrop" && !cropDraft && selected) pending = Action::Recrop;
    else if (request == "enableAll" && !cropDraft) pending = Action::EnableAllColors;
    else if (request == "resetPalette" && !cropDraft) pending = Action::ResetPalette;
    else if ((request == "mode:0" || request == "mode:1") && !cropDraft) {
        requestedStairMode = request == "mode:1";
        pending = Action::SetMode;
    } else if (request.starts_with("height:") && !cropDraft && stairMode) {
        request.remove_prefix(7);
        int value{};
        auto const parsed = std::from_chars(request.data(), request.data() + request.size(), value);
        if (parsed.ec != std::errc{} || parsed.ptr != request.data() + request.size()
            || value < kStairMinHeight || value > kStairMaxHeight) return false;
        requestedMaxHeight = value;
        pending = Action::SetHeight;
    } else if (request.starts_with("crop:") && cropDraft) {
        request.remove_prefix(5);
        MapArtCrop crop;
        int nextMapsX{}, nextMapsZ{};
        int* const fields[]{&crop.x, &crop.y, &crop.width, &crop.height, &nextMapsX, &nextMapsZ};
        for (auto* value : fields) {
            auto const end = request.find(':');
            auto const field = request.substr(0, end);
            if (field.empty() || (end == std::string_view::npos) != (value == &nextMapsZ)) return false;
            auto const parsed = std::from_chars(field.data(), field.data() + field.size(), *value);
            if (parsed.ec != std::errc{} || parsed.ptr != field.data() + field.size()) return false;
            request.remove_prefix(field.size() + (end != std::string_view::npos));
        }
        auto const& image = cropDraft->source.image;
        if (nextMapsX < 1 || nextMapsX > kMaxMapGridSide || nextMapsZ < 1 || nextMapsZ > kMaxMapGridSide
            || crop.width <= 0 || crop.height <= 0 || crop.x < 0 || crop.y < 0
            || crop.x > image.width - crop.width || crop.y > image.height - crop.height)
            return false;
        requestedCrop = crop;
        requestedMaps = {nextMapsX, nextMapsZ};
        pending = Action::Crop;
    } else if (request.starts_with("size:") && !cropDraft) {
        request.remove_prefix(5);
        int nextMapsX{}, nextMapsZ{};
        int* const fields[]{&nextMapsX, &nextMapsZ};
        for (auto* value : fields) {
            auto const end = request.find(':');
            auto const field = request.substr(0, end);
            if (field.empty() || (end == std::string_view::npos) != (value == &nextMapsZ)) return false;
            auto const parsed = std::from_chars(field.data(), field.data() + field.size(), *value);
            if (parsed.ec != std::errc{} || parsed.ptr != field.data() + field.size()) return false;
            request.remove_prefix(field.size() + (end != std::string_view::npos));
        }
        if (nextMapsX < 1 || nextMapsX > kMaxMapGridSide || nextMapsZ < 1 || nextMapsZ > kMaxMapGridSide) return false;
        requestedMaps = {nextMapsX, nextMapsZ};
        pending = Action::SetSize;
    } else if (request.starts_with("dither:") && !cropDraft) {
        request.remove_prefix(7);
        int value{};
        auto const parsed = std::from_chars(request.data(), request.data() + request.size(), value);
        if (parsed.ec != std::errc{} || parsed.ptr != request.data() + request.size()
            || value < 0 || value > static_cast<int>(MapArtDither::Dbs))
            return false;
        requestedDither = static_cast<MapArtDither>(value);
        pending = Action::SetDither;
    } else if (request.starts_with("resample:") && !cropDraft) {
        request.remove_prefix(9);
        int value{};
        auto const parsed = std::from_chars(request.data(), request.data() + request.size(), value);
        if (parsed.ec != std::errc{} || parsed.ptr != request.data() + request.size()
            || value < 0 || value > static_cast<int>(MapArtResample::Nearest))
            return false;
        requestedResample = static_cast<MapArtResample>(value);
        pending = Action::SetResample;
    } else if (request.starts_with("block:") && !cropDraft) {
        request.remove_prefix(6);
        auto const sep = request.find(':');
        if (sep == std::string_view::npos || sep == 0 || sep + 1 >= request.size()) return false;
        std::uint32_t rgb{};
        auto const parsed = std::from_chars(request.data(), request.data() + sep, rgb);
        if (parsed.ec != std::errc{} || parsed.ptr != request.data() + sep) return false;
        auto const blockId = request.substr(sep + 1);
        auto const it = std::ranges::find(palette, rgb, &MapArtColorGroup::rgb);
        if (it == palette.end() || std::ranges::find(it->blocks, blockId, &MapArtMaterial::block) == it->blocks.end()) return false;
        requestedBlockRgb = rgb;
        requestedBlockId = std::string{blockId};
        pending = Action::SelectBlock;
    } else if (request.starts_with("toggle:") && !cropDraft) {
        request.remove_prefix(7);
        std::uint32_t rgb{};
        auto const parsed = std::from_chars(request.data(), request.data() + request.size(), rgb);
        if (parsed.ec != std::errc{} || parsed.ptr != request.data() + request.size()) return false;
        auto const it = std::ranges::find(palette, rgb, &MapArtColorGroup::rgb);
        if (it == palette.end() || (!it->disabled && enabledColorCount() <= 1)) return false;
        requestedBlockRgb = rgb;
        pending = Action::ToggleColor;
    } else return false;
    return true;
}

bool cancelMapArtCropOnEscape() {
    std::lock_guard lock(mutex);
    if (!cropDraft) return false;
    if (!pending && !busy()) pending = Action::CancelCrop;
    return true;
}

void processMapArtActions() {
    std::lock_guard lock(mutex);
    auto& palette = currentColors();
    auto& paletteConfig = currentPaletteConfig();
    if (std::exchange(refreshPalette, false)) {
        auto const materials = collectMapArtMaterials();
        flatColors = buildFlatMapPalette(materials);
        stairColors = groupStairMapColors(materials);
        flatConfig = loadColorGroupConfig(flatColors, false);
        stairConfig = loadColorGroupConfig(stairColors, true);
        rebuildStairPalette();
        status = palette.empty() ? "mapArt.noColors" : "";
    }

    if (imageWork.valid() && imageWork.wait_for(std::chrono::seconds{0}) == std::future_status::ready) {
        auto result = imageWork.get();
        if (!std::exchange(discardImage, false)) {
            if (result) {
                if (result->selected) {
                    selected = std::move(result->selected);
                    stairMode = selected->stair;
                    currentMaps() = {selected->pixels.width / kMapSide, selected->pixels.height / kMapSide};
                    cropDraft.reset();
                } else if (result->crop) {
                    cropDraft = CropDraft{std::move(*result->crop), currentMaps(), std::nullopt, stairMode};
                }
                status = {};
            } else {
                status = "mapArt.imageFailed";
            }
        }
    }

    if (exportWork.valid() && exportWork.wait_for(std::chrono::seconds{0}) == std::future_status::ready)
        status = exportWork.get() ? "mapArt.saved" : "mapArt.writeFailed";

    if (dialogAction) {
        auto const action = *dialogAction;
        auto& picker = action == Action::Open ? imagePicker : outputPicker;
        if (auto selection = picker.takeResult()) {
            dialogAction.reset();
            if (selection->errorCode) status = "mapArt.dialogFailed";
            if (selection->path) {
                if (action == Action::Open) {
                    status = "mapArt.processing";
                    imageWork = std::async(std::launch::async, [path = *selection->path, revision = ++sourceRevision]() {
                        return openImage(path, revision);
                    });
                } else {
                    auto const& art = selected->art;
                    exportWork = structure::capture::startIndexedMcstructureExport(art->size, art->palette,
                        [art](auto first, auto indices) { art->fillIndices(first, indices); }, *selection->path);
                    status = exportWork.valid() ? "captureStatus.exporting" : "mapArt.writeFailed";
                }
            }
        }
    }

    auto action = std::exchange(pending, std::nullopt);
    if (!action) return;
    status = {};
    switch (*action) {
    case Action::Open:
        if (enabledColorCount() == 0) break;
        if (imagePicker.start({})) dialogAction = *action;
        else status = "mapArt.dialogFailed";
        break;
    case Action::Crop:
        if (enabledColorCount() != 0) generateCrop(cropDraft->source, requestedCrop, requestedMaps, cropDraft->stair);
        break;
    case Action::Recrop:
        cropDraft = CropDraft{selected->source, currentMaps(), selected->crop, stairMode};
        break;
    case Action::SetMode: {
        if (stairMode == requestedStairMode) break;
        if (!selected) {
            stairMode = requestedStairMode;
            break;
        }
        if (enabledColorCount() == 0) {
            status = "mapArt.noColors";
            break;
        }
        auto const targetMaps = requestedStairMode ? stairMaps : flatMaps;
        auto const [mapsX, mapsZ] = targetMaps;
        auto const [oldX, oldZ] = currentMaps();
        if (targetMaps == currentMaps()) {
            regenerateImage(requestedStairMode);
        } else if (mapsX * oldZ == mapsZ * oldX) {
            generateCrop(selected->source, selected->crop, targetMaps, requestedStairMode);
        } else {
            cropDraft = CropDraft{selected->source, targetMaps, selected->crop, requestedStairMode};
        }
        break;
    }
    case Action::SetHeight:
        if (maxHeight != requestedMaxHeight) {
            maxHeight = requestedMaxHeight;
            if (selected) regenerateImage(stairMode);
        }
        break;
    case Action::SetSize:
        if (currentMaps() != requestedMaps) {
            if (selected) {
                cropDraft = CropDraft{selected->source, requestedMaps, selected->crop, stairMode};
            } else {
                currentMaps() = requestedMaps;
            }
        }
        break;
    case Action::SetDither:
        if (currentDither() != requestedDither) {
            currentDither() = requestedDither;
            if (selected) regenerateImage(stairMode);
        }
        break;
    case Action::SetResample:
        if (resample != requestedResample) {
            resample = requestedResample;
            if (selected) generateCrop(selected->source, selected->crop, currentMaps(), stairMode);
        }
        break;
    case Action::CancelCrop:
        cropDraft.reset();
        break;
    case Action::Export:
        if (outputPicker.start(L"mapart.mcstructure"))
            dialogAction = *action;
        else status = "mapArt.dialogFailed";
        break;
    case Action::SelectBlock: {
        auto const it = std::ranges::find(palette, requestedBlockRgb, &MapArtColorGroup::rgb);
        if (it == palette.end()) break;
        it->block = std::move(requestedBlockId);
        if (it->block == it->blocks.front().block)
            paletteConfig.blocks.erase(it->baseRgb);
        else
            paletteConfig.blocks[it->baseRgb] = it->block;
        saveAndRefreshPalette();
        break;
    }
    case Action::ToggleColor: {
        auto const it = std::ranges::find(palette, requestedBlockRgb, &MapArtColorGroup::rgb);
        if (it == palette.end() || (!it->disabled && enabledColorCount() <= 1)) break;
        it->disabled = !it->disabled;
        if (it->disabled)
            paletteConfig.disabled.insert(it->baseRgb);
        else
            paletteConfig.disabled.erase(it->baseRgb);
        saveAndRefreshPalette();
        break;
    }
    case Action::EnableAllColors: {
        for (auto& color : palette) color.disabled = false;
        paletteConfig.disabled.clear();
        saveAndRefreshPalette();
        break;
    }
    case Action::ResetPalette: {
        for (auto& color : palette) {
            color.disabled = false;
            color.block = color.blocks.front().block;
        }
        paletteConfig.blocks.clear();
        paletteConfig.disabled.clear();
        saveAndRefreshPalette();
        break;
    }
    }
}

std::optional<std::string> takeMapArtUpdate(bool force) {
    std::lock_guard lock(mutex);
    auto const [mapsX, mapsZ] = currentMaps();
    auto const& palette = currentColors();
    auto state = json{
        {"busy", busy()}, {"paletteSize", palette.size()},
        {"mapsX", mapsX}, {"mapsZ", mapsZ}, {"mapGridLimit", kMaxMapGridSide},
        {"dither", static_cast<int>(currentDither())}, {"resample", static_cast<int>(resample)},
        {"mode", stairMode ? 1 : 0}, {"maxHeight", maxHeight}, {"heightRange", {kStairMinHeight, kStairMaxHeight}},
        {"status", status},
        {"imageName", selected ? selected->source.name : ""},
        {"previewUrl", selected ? selected->previewUrl : ""},
        {"source", nullptr}
    };
    if (cropDraft) {
        auto const& source = cropDraft->source;
        state["source"] = {
            {"url", source.url}, {"width", source.image.width}, {"height", source.image.height},
            {"mapsX", cropDraft->maps[0]}, {"mapsZ", cropDraft->maps[1]},
        };
        if (auto const& crop = cropDraft->initialCrop) {
            state["source"]["initialCrop"] = {
                {"x", crop->x}, {"y", crop->y}, {"width", crop->width}, {"height", crop->height},
            };
        }
    }
    auto summary = state.dump();
    if (!force && published == summary) return {};
    published = std::move(summary);
    auto const locale = block::blockDisplayLocale(i18n::languageCode(i18n::language()));
    auto colors = json::array();
    for (auto const& color : palette) {
        auto blocks = json::array();
        std::string selectedName;
        for (auto const& material : color.blocks) {
            auto const& id = material.block;
            auto name = block::localizedBlockName(id, locale);
            if (id == color.block) selectedName = name;
            blocks.push_back({{"id", id}, {"name", std::move(name)}});
        }
        auto entry = json{
            {"rgb", color.rgb},
            {"block", color.block},
            {"name", std::move(selectedName)},
            {"blocks", std::move(blocks)},
            {"disabled", color.disabled},
        };
        if (stairMode) entry["shades"] = stairMapShades(color.selectedMaterial());
        colors.push_back(std::move(entry));
    }
    state["palette"] = std::move(colors);
    state.erase("paletteSize");
    return state.dump();
}

std::shared_ptr<std::string const> mapArtResource(std::string_view url) {
    std::lock_guard lock(mutex);
    if (cropDraft && cropDraft->source.url == url) return cropDraft->source.png;
    if (selected && selected->previewUrl == url) return selected->previewPng;
    return nullptr;
}

void resetMapArtBindings() {
    std::lock_guard lock(mutex);
    imagePicker.cancel();
    outputPicker.cancel();
    pending.reset();
    refreshPalette = false;
    dialogAction.reset();
    discardImage = imageWork.valid();
    cropDraft.reset();
    status = exportWork.valid() ? "captureStatus.exporting" : "";
    published.clear();
}

void shutdownMapArtBindings() {
    resetMapArtBindings();
    imagePicker.shutdown();
    outputPicker.shutdown();
    if (imageWork.valid()) imageWork.wait();
    imageWork = {};
    exportWork = {};
    status = {};
    selected.reset();
    flatColors.clear();
    stairColors.clear();
    stairPalette = {};
    flatConfig = {};
    stairConfig = {};
}

}
