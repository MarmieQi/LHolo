#include "structure/capture/client/ClientCaptureSession.h"
#include "structure/capture/CaptureChunkLayout.h"
#include "structure/capture/ChunkStructureMerger.h"

#include "structure/StructurePaths.h"
#include "structure/capture/BedrockStructureCapture.h"
#include "structure/capture/CaptureBounds.h"
#include "structure/capture/McstructureExporter.h"
#include "plugin/LHolo.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/service/Bedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/levelgen/structure/StructureTemplate.h"

#include <chrono>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace lholo::structure::capture {
namespace {
using i18n::TextKey;

std::uint64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

BlockPos toBlockPos(Point const& point) { return {point.x, point.y, point.z}; }

struct Session {
    std::uint64_t revision;
    bool includeEntities;
    CaptureChunkGrid grid;
    ChunkStructureMerger merger;
    std::chrono::steady_clock::time_point nextProbe{};

    Session(Bounds bounds, std::array<int, 3> size, std::uint64_t revision, bool includeEntities)
        : revision(revision),
          includeEntities(includeEntities),
          grid(bounds, size),
          merger(bounds, size, includeEntities) {}

    bool captureNext(BlockSource& region, BlockPos const& feet, int viewDistance) {
        for (auto const& slice : grid.candidatesNear(feet.x, feet.z, viewDistance)) {
            auto const min = toBlockPos(slice.min);
            auto const max = toBlockPos(slice.max);
            if (!region.areChunksFullyLoaded(min, max)) continue;
            auto part = captureBedrockStructure(
                region, min, BlockPos{slice.partSize[0], slice.partSize[1], slice.partSize[2]}, includeEntities);
            auto nbt = part->save();
            if (!nbt) throw std::runtime_error("Failed to serialize captured chunk");
            merger.merge(*nbt, slice.min, slice.partSize);
            grid.markCaptured(slice.id);
            return true;
        }
        return false;
    }

    bool write(BlockSource& region, std::filesystem::path const& output) {
        StructureTemplate result{"lholo:client_export", region.getLevel().getUnknownBlockTypeRegistry()};
        return result.load(merger.assembled()) && exportMcstructure(result, output);
    }
};

std::mutex executionMutex, progressMutex;
std::optional<Session> session;
CaptureProgress progress;
std::shared_ptr<CompoundTag const> readyNbt;
std::uint64_t readyRevision{};
std::shared_ptr<CaptureChunkOverlay const> chunkOverlay;
bool cancelRequested{};
std::uint64_t operation{};
std::optional<std::uint64_t> observedRevision;
std::chrono::steady_clock::time_point nextLoadProbe{};

std::shared_ptr<CaptureChunkOverlay const> buildChunkOverlay(std::uint64_t op, CaptureChunkGrid const& grid) {
    auto overlay = std::make_shared<CaptureChunkOverlay>();
    overlay->operation = op;
    overlay->done = grid.done;
    overlay->bounds = grid.bounds;
    overlay->firstX = grid.firstX;
    overlay->lastX = grid.lastX;
    overlay->firstZ = grid.firstZ;
    overlay->lastZ = grid.lastZ;
    overlay->captured.resize(grid.captured.size());
    for (std::size_t i = 0; i < grid.captured.size(); ++i) {
        overlay->captured[i] = grid.captured[i] ? 1u : 0u;
    }
    return overlay;
}

void publish(TextKey phase, bool active, bool ready = false) {
    auto const completed = session ? session->grid.done : 0;
    std::lock_guard lock(progressMutex);
    progress.phase = phase;
    progress.active = active;
    progress.ready = ready;
    progress.finishedAt = active ? 0 : nowMs();
    progress.done = completed;
}

void finish(TextKey phase) {
    auto const completed = session ? session->grid.done : 0;
    session.reset();
    std::lock_guard lock(progressMutex);
    readyNbt.reset();
    readyRevision = 0;
    chunkOverlay.reset();
    progress.phase = phase;
    progress.active = false;
    progress.ready = false;
    progress.finishedAt = nowMs();
    progress.done = completed;
}

void logFailure(std::exception const& error) {
    LHolo::getInstance().getSelf().getLogger().error("[capture] {}", error.what());
}

void updateSelection(Snapshot const& snapshot, BlockSource* region, std::chrono::steady_clock::time_point now) {
    if (observedRevision != snapshot.revision) {
        observedRevision = snapshot.revision;
        nextLoadProbe = {};
        bool const wasActive = session && !session->grid.complete();
        if (session && session->revision != snapshot.revision) session.reset();
        std::lock_guard lock(progressMutex);
        readyNbt.reset();
        readyRevision = 0;
        chunkOverlay.reset();
        cancelRequested = false;
        if (wasActive) {
            progress.phase = TextKey::CaptureStatusCancelled;
            progress.active = false;
            progress.ready = false;
            progress.selectionLoaded = false;
            progress.finishedAt = nowMs();
        } else {
            progress = {};
        }
    }
    if (snapshot.draft.mode != CaptureMode::Client || session || now < nextLoadProbe) return;
    nextLoadProbe = now + std::chrono::milliseconds{200};
    auto const bounds = getBounds();
    bool const loaded = region && bounds && region->mOwnerThreadID.get() == std::this_thread::get_id()
        && captureSize(*bounds) && bounds->min.y >= region->getMinHeight() && bounds->max.y < region->getMaxHeight()
        && region->areChunksFullyLoaded(toBlockPos(bounds->min), toBlockPos(bounds->max));
    std::lock_guard lock(progressMutex);
    progress.selectionLoaded = loaded;
}

struct Selection {
    Bounds bounds;
    std::array<int, 3> size;
    BlockSource* region;
};

std::optional<Selection> currentSelection(Draft const& draft, LocalPlayer* player) {
    if (!player) { finish(TextKey::CaptureStatusNoWorld); return {}; }
    if (draft.mode != CaptureMode::Client) { finish(TextKey::CaptureStatusSingleplayerUnsupported); return {}; }
    auto const bounds = getBounds();
    if (!bounds) { finish(TextKey::CaptureStatusNeedBothPoints); return {}; }
    auto const size = captureSize(*bounds);
    if (!size) { finish(TextKey::CaptureStatusSizeLimit); return {}; }
    auto& region = player->getDimensionBlockSource();
    if (region.mOwnerThreadID.get() != std::this_thread::get_id()) {
        finish(TextKey::CaptureStatusTemplateFailed);
        return {};
    }
    if (bounds->min.y < region.getMinHeight() || bounds->max.y >= region.getMaxHeight()) {
        finish(TextKey::CaptureStatusHeightLimit);
        return {};
    }
    return Selection{*bounds, *size, &region};
}
} // namespace

CaptureProgress clientCaptureProgress() {
    std::lock_guard lock(progressMutex);
    return progress;
}

std::shared_ptr<CaptureChunkOverlay const> clientCaptureChunkOverlay() {
    std::lock_guard lock(progressMutex);
    return chunkOverlay;
}

std::shared_ptr<CompoundTag const> readyClientCaptureNbt(std::uint64_t revision) {
    std::lock_guard lock(progressMutex);
    return readyRevision == revision ? readyNbt : nullptr;
}

void startClientCapture(Draft const& draft) {
    std::lock_guard execution(executionMutex);
    if (session) return;
    auto const snapshot = getSnapshot();
    auto client = ll::service::getClientInstance();
    auto* player = client ? client->getLocalPlayer() : nullptr;
    auto* region = player ? &player->getDimensionBlockSource() : nullptr;
    updateSelection(snapshot, region, std::chrono::steady_clock::now());
    auto selection = currentSelection(draft, player);
    if (!selection) return;
    try {
        session.emplace(selection->bounds, selection->size, snapshot.revision, draft.includeEntities);
        auto const nextOp = ++operation;
        auto overlay = buildChunkOverlay(nextOp, session->grid);
        std::lock_guard lock(progressMutex);
        progress = {};
        progress.operation = nextOp;
        progress.active = true;
        progress.total = session->grid.total();
        progress.phase = TextKey::CaptureStatusCollecting;
        chunkOverlay = std::move(overlay);
        cancelRequested = false;
    } catch (std::exception const& error) {
        logFailure(error);
        finish(TextKey::CaptureStatusTemplateFailed);
    }
}

void saveClientCapture(Draft const& draft, std::filesystem::path const& output) {
    std::lock_guard execution(executionMutex);
    auto const snapshot = getSnapshot();
    auto client = ll::service::getClientInstance();
    auto* player = client ? client->getLocalPlayer() : nullptr;
    auto* region = player ? &player->getDimensionBlockSource() : nullptr;
    updateSelection(snapshot, region, std::chrono::steady_clock::now());
    auto selection = currentSelection(draft, player);
    if (!selection) return;

    bool const ready = session && session->revision == snapshot.revision && session->grid.complete();
    if (!ready && !selection->region->areChunksFullyLoaded(toBlockPos(selection->bounds.min), toBlockPos(selection->bounds.max))) {
        {
            std::lock_guard lock(progressMutex);
            progress.selectionLoaded = false;
        }
        publish(TextKey::CaptureStatusWaitingChunks, false);
        return;
    }
    {
        std::lock_guard lock(progressMutex);
        if (!ready) {
            progress = {};
            progress.operation = ++operation;
            progress.selectionLoaded = true;
        }
        progress.fileName = detail::pathToUtf8(output.filename());
    }
    bool saved{};
    try {
        if (ready) {
            saved = session->write(*selection->region, output);
        } else {
            auto const [x, y, z] = selection->size;
            auto result = captureBedrockStructure(*selection->region, toBlockPos(selection->bounds.min), {x, y, z}, draft.includeEntities);
            saved = exportMcstructure(*result, output);
        }
    } catch (std::exception const& error) {
        logFailure(error);
    }
    publish(saved ? TextKey::CaptureStatusExported : TextKey::CaptureStatusWriteFailed, false, ready);
}

void processClientCapture() {
    std::lock_guard execution(executionMutex);
    auto const snapshot = getSnapshot();
    auto client = ll::service::getClientInstance();
    auto* player = client ? client->getLocalPlayer() : nullptr;
    auto* region = player ? &player->getDimensionBlockSource() : nullptr;
    auto const now = std::chrono::steady_clock::now();
    updateSelection(snapshot, region, now);
    if (!session) return;
    if (!region) {
        finish(TextKey::CaptureStatusCancelled);
        return;
    }
    if (session->grid.complete()) return;
    bool cancelled;
    {
        std::lock_guard lock(progressMutex);
        cancelled = std::exchange(cancelRequested, false);
    }
    if (cancelled) { finish(TextKey::CaptureStatusCancelled); return; }
    if (region->mOwnerThreadID.get() != std::this_thread::get_id()) {
        finish(TextKey::CaptureStatusTemplateFailed);
        return;
    }
    if (now < session->nextProbe) return;
    try {
        if (session->captureNext(*region, player->getFeetBlockPos(), client->getOptions().getViewDistanceChunks())) {
            bool const ready = session->grid.complete();
            if (ready) {
                auto nbt = session->merger.assembledShared();
                std::lock_guard lock(progressMutex);
                readyNbt = std::move(nbt);
                readyRevision = session->revision;
                chunkOverlay.reset();
            } else {
                auto overlay = buildChunkOverlay(operation, session->grid);
                std::lock_guard lock(progressMutex);
                chunkOverlay = std::move(overlay);
            }
            publish(ready ? TextKey::CaptureStatusReadyToSave : TextKey::CaptureStatusCollecting, !ready, ready);
        } else {
            session->nextProbe = now + std::chrono::milliseconds{200};
            publish(TextKey::CaptureStatusWaitingChunks, true);
        }
    } catch (std::exception const& error) {
        logFailure(error);
        finish(TextKey::CaptureStatusTemplateFailed);
    }
}

void cancelClientCapture() {
    std::lock_guard lock(progressMutex);
    if (progress.active) cancelRequested = true;
}

void resetClientCapture() {
    std::lock_guard execution(executionMutex);
    session.reset();
    observedRevision.reset();
    std::lock_guard lock(progressMutex);
    readyNbt.reset();
    readyRevision = 0;
    chunkOverlay.reset();
    progress = {};
    cancelRequested = false;
}
}
