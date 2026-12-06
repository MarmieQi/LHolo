#include "oreui/WorldSelectionBindings.h"
#include "oreui/CaptureProtocol.h"
#include "structure/capture/CaptureActions.h"
#include "i18n/Translator.h"
#include "ui/StructureFilePicker.h"
#include "nlohmann/json.hpp"
#include <mutex>
#include <utility>

namespace lholo::oreui {
namespace {
struct PublishedSelection {
    structure::capture::Snapshot snapshot;
    structure::capture::CaptureProgress capture;
    bool singleplayerAvailable{};
    i18n::Language language{};
    std::uint64_t ack{};
    bool busy{};
    std::string error;
    bool operator==(PublishedSelection const&) const = default;
};
std::mutex mutex;
std::optional<structure::capture::Request> intent;
ui::StructureFilePicker outputPicker{ui::selectMcstructureOutput, ui::StructureFileTypes::Mcstructure};
std::optional<structure::capture::Request> inFlight;
std::optional<PublishedSelection> published;
std::string error;
std::uint64_t ack{};
bool selecting{};

nlohmann::json pointJson(std::optional<structure::capture::Point> const& point) {
    if (!point) return nullptr;
    return {{"x", point->x}, {"y", point->y}, {"z", point->z}};
}
}
bool queueWorldSelectionIntent(std::string_view payload) {
    std::lock_guard lock(mutex);
    auto request = parseWorldSelectionIntent(payload);
    if (!request) return false;
    if (request->action == structure::capture::Action::Cancel) {
        structure::capture::cancelCapture();
        return true;
    }
    if (intent || inFlight || outputPicker.busy() || structure::capture::captureProgress().active
        || request->id <= ack) return false;
    intent = std::move(request);
    return true;
}

std::optional<std::string> takeWorldSelectionUpdate(bool force) {
    using namespace structure::capture;
    std::lock_guard lock(mutex);
    auto snapshot = getSnapshot();
    if (auto request = std::exchange(intent, std::nullopt)) {
        error.clear();
        if (!snapshot.worldAvailable || request->revision != snapshot.revision) {
            ack = request->id;
            error = i18n::tr(i18n::TextKey::OreUiCaptureChanged);
        } else if ((request->action == Action::Start || request->action == Action::Save)
            && request->draft.mode == CaptureMode::Singleplayer && !localCaptureAvailable()) {
            ack = request->id;
            error = i18n::tr(i18n::TextKey::CaptureStatusSingleplayerUnsupported);
        } else if (request->action == Action::Save) {
            try {
                if (outputPicker.start({})) { inFlight = std::move(request); selecting = true; }
                else ack = request->id;
            } catch (std::exception const&) {
                ack = request->id;
                error = i18n::tr(i18n::TextKey::OreUiSaveFailed);
            }
        } else if (submitAction(*request)) inFlight = std::move(request);
        else ack = request->id;
    }
    if (auto result = outputPicker.takeResult(); result && inFlight && selecting) {
        selecting = false;
        if (result->path && snapshot.worldAvailable && snapshot.revision == inFlight->revision) {
            inFlight->output = std::move(*result->path);
            if (!submitAction(*inFlight)) { ack = inFlight->id; inFlight.reset(); }
        } else {
            if (result->errorCode) error = i18n::tr(i18n::TextKey::OreUiSaveFailed);
            else if (result->path) error = i18n::tr(i18n::TextKey::OreUiCaptureChanged);
            ack = inFlight->id;
            inFlight.reset();
        }
    }
    if (inFlight && !selecting && completedAction() == inFlight->id) {
        ack = inFlight->id;
        inFlight.reset();
        snapshot = getSnapshot();
    }
    // World/dimension changes dismiss a stale save dialog before it can export.
    if (inFlight && (!snapshot.worldAvailable || (selecting && snapshot.revision != inFlight->revision))) {
        outputPicker.cancel();
        ack = inFlight->id;
        inFlight.reset();
        selecting = false;
        error = i18n::tr(i18n::TextKey::OreUiCaptureChanged);
    }
    auto const capture = captureProgress();
    bool const singleplayer = localCaptureAvailable();
    bool const busy = inFlight.has_value() || outputPicker.busy() || actionPending() || capture.active;
    PublishedSelection current{snapshot, capture, singleplayer, i18n::language(), ack, busy, error};
    if (!force && published == current) return std::nullopt;
    published = std::move(current);
    return nlohmann::json{
        {"draft", {{"mode", snapshot.draft.mode == CaptureMode::Singleplayer ? "singleplayer" : "client"},
            {"first", pointJson(snapshot.draft.first)}, {"second", pointJson(snapshot.draft.second)},
            {"includeEntities", snapshot.draft.includeEntities}}},
        {"worldAvailable", snapshot.worldAvailable}, {"singleplayerAvailable", singleplayer},
        {"status", snapshot.status},
        {"revision", snapshot.revision}, {"ack", ack},
        {"busy", busy}, {"error", error},
        {"capture", {{"active", capture.active}, {"ready", capture.ready}, {"selectionLoaded", capture.selectionLoaded},
            {"done", capture.done}, {"total", capture.total},
            {"phase", capture.phase == i18n::TextKey::None ? "" : i18n::tr(capture.phase)}}}
    }.dump();
}
void resetWorldSelectionBindings() {
    std::lock_guard lock(mutex);
    intent.reset();
    outputPicker.cancel();
    if (inFlight) ack = inFlight->id;
    inFlight.reset();
    selecting = false;
    error.clear();
    published.reset();
}
void shutdownWorldSelectionBindings() { resetWorldSelectionBindings(); outputPicker.shutdown(); }
}
