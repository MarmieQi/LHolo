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
enum class Action { Open, Export, Crop, CancelCrop, SelectBlock, ToggleColor, EnableAllColors, ResetPalette, SetSize, SetDither };

struct CropSource {
    MapArtImage image;
    std::shared_ptr<std::string const> png;
    std::string name;
    std::string url;
};

struct SelectedImage {
    MapPixels pixels;
    MapArtResult art;
    std::string name;
    std::shared_ptr<std::string const> previewPng;
    std::string previewUrl;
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
std::optional<CropSource> cropSource;
std::optional<SelectedImage> selected;
FlatMapPalette palette;
PaletteConfig paletteConfig;
std::size_t sourceRevision{}, previewRevision{};
MapArtCrop requestedCrop;
int mapsX{1}, mapsZ{1};
int requestedMapsX{1}, requestedMapsZ{1};
MapArtDither dither{MapArtDither::None};
MapArtDither requestedDither{MapArtDither::None};
std::uint32_t requestedBlockRgb{};
std::string requestedBlockId;
bool discardImage{}, refreshPalette{}, preserveSelectionOnReset{};
std::string_view status;
std::string published;

std::filesystem::path paletteConfigPath() {
    return LHolo::getInstance().getSelf().getConfigDir() / "palette.json";
}

void applyPaletteConfig() {
    for (auto& color : palette) {
        auto const it = paletteConfig.blocks.find(color.baseRgb);
        if (it != paletteConfig.blocks.end()
            && std::ranges::find(color.blocks, it->second) != color.blocks.end())
            color.block = it->second;
        color.disabled = paletteConfig.disabled.contains(color.baseRgb);
    }
}

FlatMapPalette activePalette() {
    FlatMapPalette active;
    active.reserve(palette.size());
    for (auto const& color : palette)
        if (!color.disabled) active.push_back(color);
    return active;
}

std::size_t enabledColorCount() {
    return static_cast<std::size_t>(std::ranges::count_if(palette, [](FlatMapColor const& c) { return !c.disabled; }));
}

std::string makePreviewUrl(std::size_t revision) {
    return "ui://./hbui/lholo-map-art-preview-" + std::to_string(revision) + ".png";
}

void rebuildSelectedPreview() {
    if (!selected) return;
    auto const colors = activePalette();
    if (colors.empty()) return;
    selected->art = makeFlatMapArt(selected->pixels, colors, dither);
    auto png = encodeMapArtPreview(selected->art.preview);
    selected->previewPng = png.empty() ? nullptr : std::make_shared<std::string const>(std::move(png));
    selected->previewUrl = selected->previewPng ? makePreviewUrl(++previewRevision) : std::string{};
}

void saveAndRefreshPalette() {
    try {
        savePaletteConfig(paletteConfigPath(), paletteConfig);
    } catch (std::exception const& error) {
        LHolo::getInstance().getSelf().getLogger().warn("[mapart] Failed to save palette.json: {}", error.what());
    }
    rebuildSelectedPreview();
    published.clear();
}

bool busy() { return dialogAction.has_value() || imageWork.valid(); }

SelectedImage selectImage(
    MapArtImage const& image,
    std::string name,
    MapArtCrop crop,
    int targetMapsX,
    int targetMapsZ,
    FlatMapPalette const& colors,
    MapArtDither mode,
    std::size_t revision
) {
    auto pixels = cropMapArtImage(image, crop, targetMapsX * kMapSide, targetMapsZ * kMapSide);
    auto art = makeFlatMapArt(pixels, colors, mode);
    auto png = encodeMapArtPreview(art.preview);
    auto previewPng = png.empty() ? nullptr : std::make_shared<std::string const>(std::move(png));
    auto previewUrl = previewPng ? makePreviewUrl(revision) : std::string{};
    return {std::move(pixels), std::move(art), std::move(name), std::move(previewPng), std::move(previewUrl)};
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
    if (request == "refresh") { refreshPalette = palette.empty(); published.clear(); return true; }
    if (pending || busy()) return false;
    if (request == "open" && !cropSource) pending = Action::Open;
    else if (request == "export" && !cropSource && selected) pending = Action::Export;
    else if (request == "cancelCrop" && cropSource) pending = Action::CancelCrop;
    else if (request == "enableAll" && !cropSource) pending = Action::EnableAllColors;
    else if (request == "resetPalette" && !cropSource) pending = Action::ResetPalette;
    else if (request.starts_with("crop:") && cropSource) {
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
        auto const& image = cropSource->image;
        if (nextMapsX < 1 || nextMapsX > kMaxMapGridSide || nextMapsZ < 1 || nextMapsZ > kMaxMapGridSide
            || crop.width <= 0 || crop.height <= 0 || crop.x < 0 || crop.y < 0
            || crop.x > image.width - crop.width || crop.y > image.height - crop.height)
            return false;
        requestedCrop = crop;
        requestedMapsX = nextMapsX;
        requestedMapsZ = nextMapsZ;
        pending = Action::Crop;
    } else if (request.starts_with("size:") && !cropSource) {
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
        requestedMapsX = nextMapsX;
        requestedMapsZ = nextMapsZ;
        pending = Action::SetSize;
    } else if (request.starts_with("dither:") && !cropSource) {
        request.remove_prefix(7);
        int value{};
        auto const parsed = std::from_chars(request.data(), request.data() + request.size(), value);
        if (parsed.ec != std::errc{} || parsed.ptr != request.data() + request.size()
            || value < 0 || value > static_cast<int>(MapArtDither::Atkinson))
            return false;
        requestedDither = static_cast<MapArtDither>(value);
        pending = Action::SetDither;
    } else if (request.starts_with("block:") && !cropSource) {
        request.remove_prefix(6);
        auto const sep = request.find(':');
        if (sep == std::string_view::npos || sep == 0 || sep + 1 >= request.size()) return false;
        std::uint32_t rgb{};
        auto const parsed = std::from_chars(request.data(), request.data() + sep, rgb);
        if (parsed.ec != std::errc{} || parsed.ptr != request.data() + sep) return false;
        auto const blockId = request.substr(sep + 1);
        auto const it = std::ranges::find(palette, rgb, &FlatMapColor::rgb);
        if (it == palette.end() || std::ranges::find(it->blocks, blockId) == it->blocks.end()) return false;
        requestedBlockRgb = rgb;
        requestedBlockId = std::string{blockId};
        pending = Action::SelectBlock;
    } else if (request.starts_with("toggle:") && !cropSource) {
        request.remove_prefix(7);
        std::uint32_t rgb{};
        auto const parsed = std::from_chars(request.data(), request.data() + request.size(), rgb);
        if (parsed.ec != std::errc{} || parsed.ptr != request.data() + request.size()) return false;
        auto const it = std::ranges::find(palette, rgb, &FlatMapColor::rgb);
        if (it == palette.end() || (!it->disabled && enabledColorCount() <= 1)) return false;
        requestedBlockRgb = rgb;
        pending = Action::ToggleColor;
    } else return false;
    return true;
}

bool cancelMapArtCropOnEscape() {
    std::lock_guard lock(mutex);
    if (!cropSource) return false;
    if (!pending && !busy()) pending = Action::CancelCrop;
    return true;
}

void processMapArtActions() {
    std::lock_guard lock(mutex);
    if (std::exchange(refreshPalette, false)) {
        palette = buildFlatMapPalette();
        try {
            paletteConfig = loadPaletteConfig(paletteConfigPath());
        } catch (std::exception const& error) {
            LHolo::getInstance().getSelf().getLogger().warn("[mapart] Failed to load palette.json: {}", error.what());
            paletteConfig = {};
        }
        applyPaletteConfig();
        status = palette.empty() ? "mapArt.noColors" : "";
    }

    if (imageWork.valid() && imageWork.wait_for(std::chrono::seconds{0}) == std::future_status::ready) {
        auto result = imageWork.get();
        if (!std::exchange(discardImage, false)) {
            if (result) {
                if (result->selected) selected = std::move(result->selected);
                cropSource = std::move(result->crop);
                status = {};
            } else {
                status = "mapArt.imageFailed";
            }
        }
    }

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
                    auto const saved = structure::capture::exportIndexedMcstructure(art.size, art.palette, art.indices, *selection->path);
                    status = saved ? "mapArt.saved" : "mapArt.writeFailed";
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
    case Action::Crop: {
        auto colors = activePalette();
        if (colors.empty()) break;
        mapsX = requestedMapsX;
        mapsZ = requestedMapsZ;
        status = "mapArt.processing";
        imageWork = std::async(std::launch::async,
            [image = cropSource->image, name = cropSource->name, crop = requestedCrop,
                targetMapsX = mapsX, targetMapsZ = mapsZ, colors = std::move(colors), mode = dither,
                revision = ++previewRevision]()
                -> std::optional<ImageWorkResult> {
                return ImageWorkResult{{}, selectImage(image, name, crop, targetMapsX, targetMapsZ, colors, mode, revision)};
            });
        break;
    }
    case Action::SetSize:
        if (mapsX != requestedMapsX || mapsZ != requestedMapsZ) {
            mapsX = requestedMapsX;
            mapsZ = requestedMapsZ;
            selected.reset();
            published.clear();
        }
        break;
    case Action::SetDither:
        if (dither != requestedDither) {
            dither = requestedDither;
            rebuildSelectedPreview();
            published.clear();
        }
        break;
    case Action::CancelCrop:
        cropSource.reset();
        break;
    case Action::Export:
        if (outputPicker.start(L"mapart.mcstructure"))
            dialogAction = *action;
        else status = "mapArt.dialogFailed";
        break;
    case Action::SelectBlock: {
        auto const it = std::ranges::find(palette, requestedBlockRgb, &FlatMapColor::rgb);
        if (it == palette.end()) break;
        it->block = std::move(requestedBlockId);
        if (!it->blocks.empty() && it->block == it->blocks.front())
            paletteConfig.blocks.erase(it->baseRgb);
        else
            paletteConfig.blocks[it->baseRgb] = it->block;
        saveAndRefreshPalette();
        break;
    }
    case Action::ToggleColor: {
        auto const it = std::ranges::find(palette, requestedBlockRgb, &FlatMapColor::rgb);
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
            if (!color.blocks.empty()) color.block = color.blocks.front();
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
    auto state = json{
        {"busy", busy()}, {"paletteSize", palette.size()},
        {"mapsX", mapsX}, {"mapsZ", mapsZ}, {"dither", static_cast<int>(dither)},
        {"status", status},
        {"imageName", selected ? selected->name : ""},
        {"previewUrl", selected ? selected->previewUrl : ""},
        {"source", cropSource ? json{
            {"url", cropSource->url}, {"width", cropSource->image.width}, {"height", cropSource->image.height},
            {"imageName", cropSource->name}
        } : json(nullptr)}
    };
    auto summary = state.dump();
    if (!force && published == summary) return {};
    published = std::move(summary);
    auto const locale = block::blockDisplayLocale(i18n::languageCode(i18n::language()));
    auto colors = json::array();
    for (auto const& color : palette) {
        auto blocks = json::array();
        std::string selectedName;
        for (auto const& id : color.blocks) {
            auto name = block::localizedBlockName(id, locale);
            if (id == color.block) selectedName = name;
            blocks.push_back({{"id", id}, {"name", std::move(name)}});
        }
        colors.push_back({
            {"rgb", color.rgb},
            {"block", color.block},
            {"name", std::move(selectedName)},
            {"blocks", std::move(blocks)},
            {"disabled", color.disabled},
        });
    }
    state["palette"] = std::move(colors);
    state.erase("paletteSize");
    return state.dump();
}

std::shared_ptr<std::string const> mapArtResource(std::string_view url) {
    std::lock_guard lock(mutex);
    if (cropSource && cropSource->url == url) return cropSource->png;
    if (selected && selected->previewUrl == url) return selected->previewPng;
    return nullptr;
}

std::optional<std::pair<structure::mapart::MapArtResult, std::string>> currentMapArtForPreview() {
    std::lock_guard lock(mutex);
    if (!selected || cropSource || busy()) return std::nullopt;
    preserveSelectionOnReset = true;
    return std::pair{selected->art, selected->name};
}

void resetMapArtBindings() {
    std::lock_guard lock(mutex);
    imagePicker.cancel();
    outputPicker.cancel();
    pending.reset();
    refreshPalette = false;
    dialogAction.reset();
    discardImage = imageWork.valid();
    cropSource.reset();
    if (!std::exchange(preserveSelectionOnReset, false)) selected.reset();
    status = {};
    published.clear();
}

void shutdownMapArtBindings() {
    resetMapArtBindings();
    imagePicker.shutdown();
    outputPicker.shutdown();
    if (imageWork.valid()) imageWork.wait();
    imageWork = {};
    palette.clear();
    paletteConfig.blocks.clear();
    paletteConfig.disabled.clear();
}

}
