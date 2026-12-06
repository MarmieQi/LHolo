#include "oreui/CaptureBindings.h"
#include "oreui/CaptureProtocol.h"
#include "structure/formats/StructureFileLimits.h"
#include "structure/capture/CustomBlockCatalog.h"
#include "i18n/Translator.h"
#include "ui/StructureFilePicker.h"
#include "nlohmann/json.hpp"
#include <mutex>
#include <utility>

namespace lholo::oreui {
namespace {
struct PublishedCapture {
    bool worldAvailable{};
    i18n::TextKey customStatus{};
    i18n::Language language{};
    std::uint64_t ack{};
    bool busy{};
    std::string error;
    bool operator==(PublishedCapture const&) const = default;
};
std::mutex mutex;
std::optional<structure::capture::Request> intent;
ui::StructureFilePicker outputPicker{ui::selectMcstructureOutput, ui::StructureFileTypes::Mcstructure};
std::optional<structure::capture::Request> inFlight;
std::optional<PublishedCapture> published;
std::string error;
i18n::TextKey customStatus{};
std::uint64_t ack{};
bool selecting{};

}
bool queueCaptureIntent(std::string_view payload) {
    std::lock_guard lock(mutex);
    if (intent || inFlight || outputPicker.busy()) return false;
    auto request = parseCaptureIntent(payload);
    if (!request || request->id <= ack) return false;
    intent = std::move(request);
    return true;
}

std::string buildCustomBlockCatalog() {
    auto entries = nlohmann::json::array();
    for (auto const& block : structure::capture::customBlockCatalog(i18n::languageCode(i18n::language())))
        entries.push_back({{"id", block.id}, {"name", block.name}});
    return entries.dump();
}

std::optional<std::string> takeCaptureUpdate(bool force) {
    using namespace structure::capture;
    std::lock_guard lock(mutex);
    if (auto request = std::exchange(intent, std::nullopt)) {
        error.clear();
        customStatus = i18n::TextKey::None;
        try {
            if (outputPicker.start({})) { inFlight = std::move(request); selecting = true; }
            else ack = request->id;
        } catch (std::exception const&) {
            ack = request->id;
            error = i18n::tr(i18n::TextKey::OreUiSaveFailed);
        }
    }
    if (auto result = outputPicker.takeResult(); result && inFlight && selecting) {
        selecting = false;
        if (result->path) {
            inFlight->output = std::move(*result->path);
            if (!submitAction(*inFlight)) { ack = inFlight->id; inFlight.reset(); }
            else customStatus = i18n::TextKey::CaptureStatusExporting;
        } else {
            if (result->errorCode) error = i18n::tr(i18n::TextKey::OreUiSaveFailed);
            ack = inFlight->id;
            inFlight.reset();
        }
    }
    if (inFlight && !selecting && completedAction(true) == inFlight->id) {
        customStatus = customExportSucceeded() ? i18n::TextKey::CaptureStatusExported : i18n::TextKey::CaptureStatusWriteFailed;
        ack = inFlight->id;
        inFlight.reset();
    }
    bool const busy = inFlight.has_value() || outputPicker.busy() || actionPending(true);
    PublishedCapture current{getSnapshot().worldAvailable, customStatus, i18n::language(), ack, busy, error};
    if (!force && published == current) return std::nullopt;
    published = std::move(current);
    return nlohmann::json{
        {"worldAvailable", published->worldAvailable}, {"customStatus", i18n::tr(customStatus)},
        {"ack", ack}, {"maxCustomCells", structure::kMaximumMcstructureCells},
        {"maxRequestBytes", kCaptureIntentMaxBytes},
        {"busy", busy}, {"error", error}
    }.dump();
}
static void resetCaptureState(bool shutdown) {
    std::lock_guard lock(mutex);
    intent.reset();
    outputPicker.cancel();
    bool const exporting = inFlight && !selecting;
    if (shutdown || !exporting) {
        if (inFlight) ack = inFlight->id;
        inFlight.reset();
        customStatus = i18n::TextKey::None;
    }
    selecting = false;
    error.clear();
    published.reset();
}
void resetCaptureBindings() { resetCaptureState(false); }
void shutdownCaptureBindings() { resetCaptureState(true); outputPicker.shutdown(); }
}
