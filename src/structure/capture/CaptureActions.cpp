#include "structure/capture/CaptureActions.h"
#include "structure/capture/McstructureExporter.h"
#include "structure/capture/client/ClientCaptureSession.h"
#include "structure/capture/local/LocalCaptureSession.h"

#include <mutex>
#include <utility>
#include <gsl/util>

namespace lholo::structure::capture {
namespace {
std::mutex mutex;
std::optional<Request> pendingWorld;
std::optional<Request> pendingCustom;
std::future<bool> customWrite;
bool worldExecuting{};
std::uint64_t activeCustom{};
std::uint64_t completedWorld{};
std::uint64_t completedCustom{};
bool customExported{};

void processCustomExport() {
    std::optional<Request> request;
    {
        std::lock_guard lock(mutex);
        if (customWrite.valid()) {
            if (customWrite.wait_for(std::chrono::seconds{0}) == std::future_status::ready) {
                customExported = customWrite.get();
                completedCustom = std::exchange(activeCustom, 0);
            }
            return;
        }
        if (!pendingCustom) return;
        request = std::exchange(pendingCustom, std::nullopt);
        activeCustom = request->id;
    }
    auto result = startCustomMcstructureExport(request->custom, request->output);
    std::lock_guard lock(mutex);
    if (result.valid()) {
        customWrite = std::move(result);
    } else {
        customExported = false;
        completedCustom = std::exchange(activeCustom, 0);
    }
}
}

bool submitAction(Request request) {
    std::lock_guard lock(mutex);
    if (request.action == Action::ExportCustom) {
        if (pendingCustom || activeCustom) return false;
        pendingCustom = std::move(request);
    } else {
        if (pendingWorld || worldExecuting) return false;
        pendingWorld = std::move(request);
    }
    return true;
}
bool actionPending(bool custom) {
    std::lock_guard lock(mutex);
    return custom ? pendingCustom.has_value() || activeCustom != 0 : pendingWorld.has_value() || worldExecuting;
}
std::uint64_t completedAction(bool custom) {
    std::lock_guard lock(mutex);
    return custom ? completedCustom : completedWorld;
}
bool customExportSucceeded() { std::lock_guard lock(mutex); return customExported; }
bool installLocalCaptureSession() { return installLocalCapture(); }
void uninstallLocalCaptureSession() { uninstallLocalCapture(); }
CaptureProgress captureProgress() {
    return getSnapshot().draft.mode == CaptureMode::Singleplayer ? localCaptureProgress() : clientCaptureProgress();
}
std::shared_ptr<CaptureChunkOverlay const> captureChunkOverlay() {
    return getSnapshot().draft.mode == CaptureMode::Singleplayer ? localCaptureChunkOverlay() : clientCaptureChunkOverlay();
}
std::shared_ptr<CompoundTag const> readyCaptureNbt(std::uint64_t revision) {
    return getSnapshot().draft.mode == CaptureMode::Singleplayer
        ? readyLocalCaptureNbt(revision)
        : readyClientCaptureNbt(revision);
}
void cancelCapture() {
    cancelClientCapture();
    cancelLocalCapture();
}
void resetActions() {
    resetClientCapture();
    resetLocalCapture();
    std::lock_guard lock(mutex);
    pendingWorld.reset();
    pendingCustom.reset();
    customWrite = {};
    activeCustom = 0;
}
void resetWorldActions() {
    resetClientCapture();
    resetLocalCapture();
    std::lock_guard lock(mutex);
    if (pendingWorld) completedWorld = pendingWorld->id;
    pendingWorld.reset();
}
void processActions() {
    processClientCapture();
    processCustomExport();
    std::optional<Request> request;
    {
        std::lock_guard lock(mutex);
        if (!pendingWorld || worldExecuting) return;
        request = std::exchange(pendingWorld, std::nullopt);
        worldExecuting = true;
    }
    auto finish = gsl::finally([&] {
        std::lock_guard lock(mutex);
        completedWorld = request->id;
        worldExecuting = false;
    });
    auto const snapshot = getSnapshot();
    // Context changes and edits made in another UI invalidate an old intent,
    // including a save dialog which completed after changing dimensions.
    if (!snapshot.worldAvailable || snapshot.revision != request->revision) return;
    if (request->action == Action::Clear) {
        clear();
        resetClientCapture();
        resetLocalCapture();
        return;
    }
    updateDraft(request->draft);
    switch (request->action) {
    case Action::Apply: break;
    case Action::FirstFromPlayer: setPointFromPlayer(PointSlot::First); break;
    case Action::SecondFromPlayer: setPointFromPlayer(PointSlot::Second); break;
    case Action::Start:
        if (request->draft.mode == CaptureMode::Singleplayer) {
            resetClientCapture();
            startLocalCapture(request->draft);
        } else {
            resetLocalCapture();
            startClientCapture(request->draft);
        }
        return;
    case Action::Save:
        if (request->draft.mode == CaptureMode::Singleplayer) {
            resetClientCapture();
            saveLocalCapture(request->draft, request->output);
        } else {
            resetLocalCapture();
            saveClientCapture(request->draft, request->output);
        }
        return;
    case Action::Clear: break;
    case Action::ExportCustom: break;
    case Action::Cancel: break;
    }
    if (getSnapshot().revision != snapshot.revision) {
        resetClientCapture();
        resetLocalCapture();
    }
}
}
