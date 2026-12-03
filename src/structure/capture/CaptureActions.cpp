#include "structure/capture/CaptureActions.h"
#include "structure/capture/McstructureExporter.h"

#include <mutex>
#include <utility>
#include <gsl/util>

namespace lholo::structure::capture {
namespace {
std::mutex mutex;
std::optional<Request> pending;
std::future<bool> customWrite;
bool executing{};
std::uint64_t activeId{};
std::uint64_t completed{};
bool customExported{};

void complete(bool saved) {
    customExported = saved;
    completed = activeId;
    executing = false;
}
}
bool submitAction(Request request) {
    std::lock_guard lock(mutex);
    if (pending || executing) return false;
    pending = std::move(request);
    return true;
}
bool actionPending() { std::lock_guard lock(mutex); return pending.has_value() || executing; }
std::uint64_t completedAction() { std::lock_guard lock(mutex); return completed; }
bool customExportSucceeded() { std::lock_guard lock(mutex); return customExported; }
void resetActions() {
    std::lock_guard lock(mutex);
    pending.reset();
    if (customWrite.valid()) {
        customWrite = {};
        executing = false;
    }
}
void resetWorldActions() {
    std::lock_guard lock(mutex);
    if (pending && pending->action != Action::ExportCustom) pending.reset();
}
void processActions() {
    std::optional<Request> request;
    {
        std::lock_guard lock(mutex);
        if (customWrite.valid()) {
            if (customWrite.wait_for(std::chrono::seconds{0}) == std::future_status::ready)
                complete(customWrite.get());
            return;
        }
        if (!pending || executing) return;
        request = std::exchange(pending, std::nullopt);
        activeId = request->id;
        executing = true;
    }
    if (request->action == Action::ExportCustom) {
        auto result = startCustomMcstructureExport(request->custom, request->output);
        std::lock_guard lock(mutex);
        if (result.valid()) customWrite = std::move(result);
        else complete(false);
        return;
    }
    auto finish = gsl::finally([&] {
        std::lock_guard lock(mutex);
        complete(false);
    });
    auto const snapshot = getSnapshot();
    // Context changes and edits made in another UI invalidate an old intent,
    // including a save dialog which completed after changing dimensions.
    if (!snapshot.worldAvailable || snapshot.revision != request->revision) return;
    if (request->action == Action::Clear) { clear(); return; }
    updateDraft(request->draft);
    switch (request->action) {
    case Action::Apply: break;
    case Action::FirstFromPlayer: setPointFromPlayer(PointSlot::First); break;
    case Action::SecondFromPlayer: setPointFromPlayer(PointSlot::Second); break;
    case Action::Export: exportStructure(request->draft, request->output); break;
    case Action::Clear: break;
    case Action::ExportCustom: break;
    }
}
}
