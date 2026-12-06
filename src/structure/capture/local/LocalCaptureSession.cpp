#include "structure/capture/local/LocalCaptureSession.h"
#include "structure/capture/BedrockStructureCapture.h"
#include "structure/capture/CaptureBounds.h"
#include "structure/capture/CaptureChunkLayout.h"
#include "structure/capture/ChunkStructureMerger.h"
#include "structure/capture/McstructureExporter.h"
#include "structure/StructurePaths.h"
#include "plugin/LHolo.h"

#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ServerLevelTickEvent.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/service/Bedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/platform/UUID.h"
#include "mc/util/Bounds.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/dimension/Dimension.h"
#include "mc/world/level/levelgen/structure/StructureTemplate.h"
#include "mc/world/level/ticking/TickingAreasManager.h"

#include <chrono>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace lholo::structure::capture {
namespace {
using i18n::TextKey;

std::uint64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

BlockPos toBlockPos(Point const& point) { return {point.x, point.y, point.z}; }

::Bounds chunkTickingBounds(int chunkX, int chunkZ) {
    ::Bounds area{};
    area.mMin.get().x = chunkX;
    area.mMin.get().y = 0;
    area.mMin.get().z = chunkZ;
    area.mMax.get().x = chunkX;
    area.mMax.get().y = 0;
    area.mMax.get().z = chunkZ;
    area.mDim.get().x = 1;
    area.mDim.get().y = 1;
    area.mDim.get().z = 1;
    area.mArea = 1;
    area.mVolume = 1;
    area.mSide = 16;
    return area;
}

struct PendingStart {
    Bounds bounds;
    std::array<int, 3> size;
    std::uint64_t revision{};
    int dimensionId{};
    bool includeEntities{};
};

struct PendingSave {
    Bounds bounds;
    std::array<int, 3> size;
    std::uint64_t revision{};
    int dimensionId{};
    bool includeEntities{};
    std::filesystem::path output;
};

struct LocalSession {
    std::uint64_t revision{};
    int dimensionId{};
    bool includeEntities{};
    CaptureChunkGrid grid;
    ChunkStructureMerger merger;
    std::optional<CaptureChunkSlice> pendingSlice;
    std::optional<mce::UUID> scopedAreaId;

    LocalSession(PendingStart const& start)
        : revision(start.revision),
          dimensionId(start.dimensionId),
          includeEntities(start.includeEntities),
          grid(start.bounds, start.size),
          merger(start.bounds, start.size, start.includeEntities) {}

    void releaseScopedArea(Level& level) {
        if (!scopedAreaId) return;
        std::vector<mce::UUID> ids{*scopedAreaId};
        scopedAreaId.reset();
        level.getTickingAreasMgr().removeScopedAreas(ids);
    }

    bool write(Level& level, std::filesystem::path const& output) {
        StructureTemplate result{"lholo:local_export", level.getUnknownBlockTypeRegistry()};
        return result.load(merger.assembled()) && exportMcstructure(result, output);
    }
};

ll::event::ListenerPtr listener;
std::mutex queueMutex, progressMutex;
std::optional<PendingStart> pendingStart;
std::optional<PendingSave> pendingSave;
bool cancelRequested{};
bool resetRequested{};

std::optional<LocalSession> session;
CaptureProgress progress;
std::shared_ptr<CompoundTag const> readyNbt;
std::uint64_t readyRevision{};
std::shared_ptr<CaptureChunkOverlay const> chunkOverlay;
std::uint64_t operation{};
std::uint64_t scopeCounter{};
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

void logFailure(std::exception const& error) {
    LHolo::getInstance().getSelf().getLogger().error("[capture/local] {}", error.what());
}

void publish(TextKey phase, bool active, bool ready = false, std::uint64_t doneCount = 0) {
    std::lock_guard lock(progressMutex);
    progress.phase = phase;
    progress.active = active;
    progress.ready = ready;
    progress.finishedAt = active ? 0 : nowMs();
    progress.done = doneCount;
}

void finishSession(Level& level, TextKey phase) {
    std::uint64_t completed{};
    if (session) {
        completed = session->grid.done;
        session->releaseScopedArea(level);
        session.reset();
    }
    {
        std::lock_guard lock(progressMutex);
        readyNbt.reset();
        readyRevision = 0;
        chunkOverlay.reset();
    }
    publish(phase, false, false, completed);
}

struct PreparedSelection {
    Bounds bounds;
    std::array<int, 3> size;
    std::uint64_t revision{};
    int dimensionId{};
};

std::optional<PreparedSelection> prepareFromClient() {
    if (!localCaptureAvailable()) {
        publish(TextKey::CaptureStatusSingleplayerUnsupported, false);
        return {};
    }
    auto client = ll::service::getClientInstance();
    auto* player = client ? client->getLocalPlayer() : nullptr;
    if (!player) {
        publish(TextKey::CaptureStatusNoWorld, false);
        return {};
    }
    auto const snapshot = getSnapshot();
    auto const bounds = getBounds();
    if (!bounds) {
        publish(TextKey::CaptureStatusNeedBothPoints, false);
        return {};
    }
    auto const size = captureSize(*bounds);
    if (!size) {
        publish(TextKey::CaptureStatusSizeLimit, false);
        return {};
    }
    return PreparedSelection{*bounds, *size, snapshot.revision, static_cast<int>(player->getDimensionId())};
}

void updateSelectionProbe(Level& level, Snapshot const& snapshot, std::chrono::steady_clock::time_point now) {
    if (observedRevision != snapshot.revision) {
        observedRevision = snapshot.revision;
        nextLoadProbe = {};
        bool const wasActive = session && !session->grid.complete();
        if (session && session->revision != snapshot.revision) {
            session->releaseScopedArea(level);
            session.reset();
        }
        std::lock_guard lock(progressMutex);
        readyNbt.reset();
        readyRevision = 0;
        chunkOverlay.reset();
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
    if (snapshot.draft.mode != CaptureMode::Singleplayer || session || now < nextLoadProbe) return;
    nextLoadProbe = now + std::chrono::milliseconds{200};
    bool loaded{};
    if (auto const bounds = getBounds(); bounds && captureSize(*bounds)) {
        if (auto* player = level.getPrimaryLocalPlayer()) {
            if (auto dim = level.getDimension(player->getDimensionId()).lock()) {
                auto& region = dim->getBlockSourceFromMainChunkSource();
                loaded = bounds->min.y >= region.getMinHeight() && bounds->max.y < region.getMaxHeight()
                    && region.areChunksFullyLoaded(toBlockPos(bounds->min), toBlockPos(bounds->max));
            }
        }
    }
    std::lock_guard lock(progressMutex);
    progress.selectionLoaded = loaded;
}

void handleSave(Level& level, PendingSave const& save, Snapshot const& snapshot) {
    if (!snapshot.worldAvailable || snapshot.revision != save.revision) {
        finishSession(level, TextKey::CaptureStatusCancelled);
        return;
    }
    auto dim = level.getDimension(DimensionType{save.dimensionId}).lock();
    if (!dim) {
        finishSession(level, TextKey::CaptureStatusNoWorld);
        return;
    }
    auto& region = dim->getBlockSourceFromMainChunkSource();
    if (save.bounds.min.y < region.getMinHeight() || save.bounds.max.y >= region.getMaxHeight()) {
        finishSession(level, TextKey::CaptureStatusHeightLimit);
        return;
    }
    bool const ready = session && session->revision == snapshot.revision && session->grid.complete();
    if (!ready && !region.areChunksFullyLoaded(toBlockPos(save.bounds.min), toBlockPos(save.bounds.max))) {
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
        progress.fileName = detail::pathToUtf8(save.output.filename());
    }
    bool saved{};
    try {
        if (ready) {
            saved = session->write(level, save.output);
        } else {
            auto const [x, y, z] = save.size;
            auto result = captureBedrockStructure(region, toBlockPos(save.bounds.min), {x, y, z}, save.includeEntities);
            saved = exportMcstructure(*result, save.output);
        }
    } catch (std::exception const& error) {
        logFailure(error);
    }
    publish(saved ? TextKey::CaptureStatusExported : TextKey::CaptureStatusWriteFailed, false, ready,
        ready ? session->grid.done : 0);
}

void tickLocalCapture(Level& level) {
    std::optional<PendingStart> start;
    std::optional<PendingSave> save;
    bool cancelled{};
    bool reset{};
    {
        std::lock_guard lock(queueMutex);
        reset = std::exchange(resetRequested, false);
        cancelled = std::exchange(cancelRequested, false);
        start = std::exchange(pendingStart, std::nullopt);
        save = std::exchange(pendingSave, std::nullopt);
    }

    if (reset) {
        if (session) {
            session->releaseScopedArea(level);
            session.reset();
        }
        observedRevision.reset();
        std::lock_guard lock(progressMutex);
        readyNbt.reset();
        readyRevision = 0;
        chunkOverlay.reset();
        progress = {};
        return;
    }

    auto const snapshot = getSnapshot();
    updateSelectionProbe(level, snapshot, std::chrono::steady_clock::now());

    if (cancelled && session && !session->grid.complete()) {
        finishSession(level, TextKey::CaptureStatusCancelled);
        return;
    }

    if (start) {
        if (session) {
            session->releaseScopedArea(level);
            session.reset();
        }
        if (!snapshot.worldAvailable || snapshot.revision != start->revision) {
            finishSession(level, TextKey::CaptureStatusCancelled);
            return;
        }
        auto dim = level.getDimension(DimensionType{start->dimensionId}).lock();
        if (!dim) { finishSession(level, TextKey::CaptureStatusNoWorld); return; }
        auto& region = dim->getBlockSourceFromMainChunkSource();
        if (start->bounds.min.y < region.getMinHeight() || start->bounds.max.y >= region.getMaxHeight()) {
            finishSession(level, TextKey::CaptureStatusHeightLimit);
            return;
        }
        try {
            session.emplace(*start);
            std::lock_guard lock(progressMutex);
            auto const op = progress.operation ? progress.operation : ++operation;
            auto overlay = buildChunkOverlay(op, session->grid);
            progress = {};
            progress.operation = op;
            progress.active = true;
            progress.total = session->grid.total();
            progress.phase = TextKey::CaptureStatusCollecting;
            chunkOverlay = std::move(overlay);
        } catch (std::exception const& error) {
            logFailure(error);
            finishSession(level, TextKey::CaptureStatusTemplateFailed);
            return;
        }
    }

    if (save) {
        handleSave(level, *save, snapshot);
        return;
    }

    if (!session || session->grid.complete()) return;

    auto dim = level.getDimension(DimensionType{session->dimensionId}).lock();
    if (!dim) { finishSession(level, TextKey::CaptureStatusCancelled); return; }
    auto& region = dim->getBlockSourceFromMainChunkSource();

    if (!session->pendingSlice) {
        int feetX = session->grid.bounds.min.x;
        int feetZ = session->grid.bounds.min.z;
        if (auto* player = level.getPrimaryLocalPlayer()) {
            auto const pos = player->getFeetBlockPos();
            feetX = pos.x;
            feetZ = pos.z;
        }
        session->pendingSlice = session->grid.nearestPending(feetX, feetZ);
        if (!session->pendingSlice) return;
    }

    auto const& slice = *session->pendingSlice;
    auto const min = toBlockPos(slice.min);
    auto const max = toBlockPos(slice.max);

    if (!region.areChunksFullyLoaded(min, max)) {
        if (!session->scopedAreaId) {
            auto const uuid = mce::UUID::random();
            auto const scopeKey = ++scopeCounter;
            level.getTickingAreasMgr().addTransientScopedArea(
                DimensionType{session->dimensionId}, "lholo_capture", scopeKey, uuid,
                chunkTickingBounds(slice.chunkX, slice.chunkZ));
            session->scopedAreaId = uuid;
        }
        publish(TextKey::CaptureStatusLoadingChunks, true, false, session->grid.done);
        return;
    }

    try {
        auto part = captureBedrockStructure(
            region, min, BlockPos{slice.partSize[0], slice.partSize[1], slice.partSize[2]}, session->includeEntities);
        auto nbt = part->save();
        if (!nbt) throw std::runtime_error("Failed to serialize captured chunk");
        session->merger.merge(*nbt, slice.min, slice.partSize);
        session->grid.markCaptured(slice.id);
        session->releaseScopedArea(level);
        session->pendingSlice.reset();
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
        publish(ready ? TextKey::CaptureStatusReadyToSave : TextKey::CaptureStatusCollecting,
            !ready, ready, session->grid.done);
    } catch (std::exception const& error) {
        logFailure(error);
        finishSession(level, TextKey::CaptureStatusTemplateFailed);
    }
}
} // namespace

bool installLocalCapture() {
    if (listener) return true;
    listener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ServerLevelTickEvent>(
        [](ll::event::ServerLevelTickEvent& event) { tickLocalCapture(event.level()); });
    return listener != nullptr;
}

void uninstallLocalCapture() {
    if (listener) {
        ll::event::EventBus::getInstance().removeListener(listener);
        listener.reset();
    }
    {
        std::lock_guard lock(queueMutex);
        pendingStart.reset();
        pendingSave.reset();
        cancelRequested = false;
        resetRequested = false;
    }
    session.reset();
    observedRevision.reset();
    std::lock_guard lock(progressMutex);
    readyNbt.reset();
    readyRevision = 0;
    chunkOverlay.reset();
    progress = {};
}

bool localCaptureAvailable() {
    return listener != nullptr && ll::service::getServerInstance().has_value();
}

void startLocalCapture(Draft const& draft) {
    auto prepared = prepareFromClient();
    if (!prepared) return;
    auto const totalChunks = CaptureChunkGrid{prepared->bounds, prepared->size}.total();
    {
        std::lock_guard lock(progressMutex);
        progress = {};
        progress.operation = ++operation;
        progress.active = true;
        progress.total = totalChunks;
        progress.phase = TextKey::CaptureStatusCollecting;
        chunkOverlay.reset();
    }
    std::lock_guard lock(queueMutex);
    pendingStart = PendingStart{prepared->bounds, prepared->size, prepared->revision, prepared->dimensionId, draft.includeEntities};
    pendingSave.reset();
    cancelRequested = false;
    resetRequested = false;
}

void saveLocalCapture(Draft const& draft, std::filesystem::path const& output) {
    auto prepared = prepareFromClient();
    if (!prepared) return;
    {
        std::lock_guard lock(progressMutex);
        progress.fileName = detail::pathToUtf8(output.filename());
        progress.phase = TextKey::CaptureStatusExporting;
        progress.active = true;
    }
    std::lock_guard lock(queueMutex);
    pendingSave = PendingSave{prepared->bounds, prepared->size, prepared->revision, prepared->dimensionId, draft.includeEntities, output};
    resetRequested = false;
}

void cancelLocalCapture() {
    bool cancelledPending{};
    {
        std::lock_guard lock(queueMutex);
        if (pendingStart) {
            pendingStart.reset();
            cancelledPending = true;
        }
        cancelRequested = true;
    }
    if (cancelledPending) {
        std::lock_guard lock(progressMutex);
        progress.phase = TextKey::CaptureStatusCancelled;
        progress.active = false;
        progress.ready = false;
        progress.finishedAt = nowMs();
        chunkOverlay.reset();
    }
}

void resetLocalCapture() {
    {
        std::lock_guard lock(queueMutex);
        pendingStart.reset();
        pendingSave.reset();
        cancelRequested = false;
        resetRequested = true;
    }
    std::lock_guard lock(progressMutex);
    readyNbt.reset();
    readyRevision = 0;
    chunkOverlay.reset();
    progress = {};
}

CaptureProgress localCaptureProgress() {
    std::lock_guard lock(progressMutex);
    return progress;
}

std::shared_ptr<CaptureChunkOverlay const> localCaptureChunkOverlay() {
    std::lock_guard lock(progressMutex);
    return chunkOverlay;
}

std::shared_ptr<CompoundTag const> readyLocalCaptureNbt(std::uint64_t revision) {
    std::lock_guard lock(progressMutex);
    return readyRevision == revision ? readyNbt : nullptr;
}
} // namespace lholo::structure::capture
