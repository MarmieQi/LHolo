#include "structure/capture/BedrockStructureCapture.h"
#include "structure/capture/CaptureChunkLayout.h"

#include "mc/world/level/BlockSource.h"
#include "mc/world/level/ChunkPos.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/chunk/ChunkSource.h"
#include "mc/world/level/chunk/LevelChunk.h"
#include "mc/world/level/chunk/SubChunk.h"
#include "mc/world/level/levelgen/structure/StructureSettings.h"
#include "mc/world/level/levelgen/structure/StructureTemplate.h"

#include <mutex>

namespace lholo::structure::capture {

bool clientCaptureBlocksReady(BlockSource& region, BlockPos const& minimum, BlockPos const& maximum) {
    auto& source = region.getChunkSource();
    auto const firstY = captureChunkCoordinate(minimum.y);
    auto const lastY = captureChunkCoordinate(maximum.y);
    auto const lastX = captureChunkCoordinate(maximum.x);
    auto const lastZ = captureChunkCoordinate(maximum.z);
    using State = SubChunk::SubChunkState;

    for (int x = captureChunkCoordinate(minimum.x); x <= lastX; ++x) {
        for (int z = captureChunkCoordinate(minimum.z); z <= lastZ; ++z) {
            ChunkPos const pos{x, z};
            auto const chunk = source.getAvailableChunk(pos);
            if (!chunk || chunk->mLoadState->load() != ChunkState::Loaded) return false;
            // Client-generated columns can be Loaded. The native capture also needs the same column.
            if (chunk->mIsClientGenerated || region.getChunk(pos) != chunk.get()) return false;

            // Normal includes sections delivered in the LevelChunk and sections above the
            // server's request limit. Requested sections become ProcessedSubChunk after insertion.
            for (int y = firstY; y <= lastY; ++y) {
                auto* section = chunk->getSubChunk(static_cast<short>(y));
                if (!section) return false;

                std::lock_guard lock(section->mWriteLock.get());
                State const state = section->mSubChunkState;
                bool const ready =
                    (state == State::Normal || state == State::ProcessedSubChunk || state == State::RequestFinished)
                    && section->mIsInitialized && section->mBlocksReadPtr[0] && !section->isPlaceHolderSubChunk();
                if (!ready) return false;
            }
        }
    }
    return true;
}

std::unique_ptr<StructureTemplate> captureBedrockStructure(
    BlockSource& region, BlockPos const& minimum, BlockPos const& size, bool includeEntities) {
    // The SDK's create(region, bounds) helper default-initializes settings and
    // assigns only four fields. Never pass indeterminate flags/enums to native
    // capture. Use the region's Level so client/remote capture keeps working.
    StructureSettings settings{};
    settings.mPaletteName = std::string{"default"};
    settings.mIgnoreEntities = !includeEntities;
    settings.mReloadActorEquipment = false;
    settings.mIgnoreBlocks = false;
    settings.mIsWaterLogged = false;
    settings.mIgnoreJigsawBlocks = false;
    settings.mAllowNonTickingPlayerAndTickingAreaChunks = false;
    settings.mLastTouchedByPlayer = ActorUniqueID::INVALID_ID();
    settings.mStructureSize = size;
    settings.mStructureOffset = BlockPos{0, 0, 0};
    settings.mPivot = Vec3{0, 0, 0};
    settings.mMirror = Mirror::None;
    settings.mRotation = Rotation::None;
    settings.mAnimationMode = AnimationMode::None;
    settings.mAnimationSeconds = 0.0f;
    settings.mIntegrityValue = 100.0f;
    settings.mIntegritySeed = 0;
    auto structure = std::make_unique<StructureTemplate>(
        "lholo:client_export", region.getLevel().getUnknownBlockTypeRegistry());
    structure->fillFromWorld(region, minimum, settings);
    return structure;
}
}
