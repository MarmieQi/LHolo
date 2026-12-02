#include "oreui/MapArtBindings.h"

#include "nlohmann/json.hpp"
#include "structure/StructurePaths.h"
#include "structure/capture/McstructureExporter.h"
#include "structure/mapart/MapArtImage.h"
#include "structure/mapart/2d/FlatMapArt.h"
#include "ui/StructureFilePicker.h"

#include <charconv>
#include <chrono>
#include <future>
#include <mutex>
#include <utility>

namespace lholo::oreui {
namespace {

using namespace structure::mapart;
using nlohmann::json;
enum class Action { Open, Export, Crop, CancelCrop };

struct CropSource {
    MapArtImage image;
    std::shared_ptr<std::string const> png;
    std::string name;
    std::string url;
};

struct SelectedImage {
    MapArtResult art;
    std::string name;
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
std::size_t sourceRevision{};
MapArtCrop requestedCrop;
bool discardImage{}, refreshPalette{};
std::string_view status;
std::string published;

bool busy() { return dialogAction.has_value() || imageWork.valid(); }

SelectedImage selectImage(MapArtImage const& image, std::string name, MapArtCrop crop, FlatMapPalette const& colors) {
    return {makeFlatMapArt(cropMapArtImage(image, crop), colors), std::move(name)};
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
    else if (request.starts_with("crop:") && cropSource) {
        request.remove_prefix(5);
        MapArtCrop crop;
        for (auto* value : {&crop.x, &crop.y, &crop.size}) {
            auto const end = request.find(':');
            auto const field = request.substr(0, end);
            if (field.empty() || (end == std::string_view::npos) != (value == &crop.size)) return false;
            auto const parsed = std::from_chars(field.data(), field.data() + field.size(), *value);
            if (parsed.ec != std::errc{} || parsed.ptr != field.data() + field.size()) return false;
            request.remove_prefix(field.size() + (end != std::string_view::npos));
        }
        auto const& image = cropSource->image;
        if (crop.size <= 0 || crop.x < 0 || crop.y < 0
            || crop.x > image.width - crop.size || crop.y > image.height - crop.size)
            return false;
        requestedCrop = crop;
        pending = Action::Crop;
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
        if (palette.empty()) break;
        if (imagePicker.start({})) dialogAction = *action;
        else status = "mapArt.dialogFailed";
        break;
    case Action::Crop:
        status = "mapArt.processing";
        imageWork = std::async(std::launch::async,
            [image = cropSource->image, name = cropSource->name, crop = requestedCrop, colors = palette]()
                -> std::optional<ImageWorkResult> {
                return ImageWorkResult{{}, selectImage(image, name, crop, colors)};
            });
        break;
    case Action::CancelCrop:
        cropSource.reset();
        break;
    case Action::Export:
        if (outputPicker.start(L"mapart.mcstructure"))
            dialogAction = *action;
        else status = "mapArt.dialogFailed";
        break;
    }
}

std::optional<std::string> takeMapArtUpdate(bool force) {
    std::lock_guard lock(mutex);
    auto state = json{
        {"busy", busy()}, {"paletteSize", palette.size()},
        {"status", status},
        {"imageName", selected ? selected->name : ""},
        {"source", cropSource ? json{
            {"url", cropSource->url}, {"width", cropSource->image.width}, {"height", cropSource->image.height},
            {"imageName", cropSource->name}
        } : json(nullptr)}
    };
    auto summary = state.dump();
    if (!force && published == summary) return {};
    published = std::move(summary);
    auto colors = json::array();
    for (auto const& color : palette)
        colors.push_back({{"rgb", color.rgb}, {"block", color.block}});
    state["palette"] = std::move(colors);
    state.erase("paletteSize");
    return state.dump();
}

std::shared_ptr<std::string const> mapArtCropResource(std::string_view url) {
    std::lock_guard lock(mutex);
    return cropSource && cropSource->url == url ? cropSource->png : nullptr;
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
    selected.reset();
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
}

}
