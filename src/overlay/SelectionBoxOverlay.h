#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "mc/world/level/BlockPos.h"

class BaseActorRenderContext;
namespace mce { class Mesh; }

namespace lholo::overlay {

enum class SelectionVisualState : std::uint8_t { Idle, Ready };

struct ChunkProgressSnapshot {
    std::uint64_t                 operation{};
    std::uint64_t                 done{};
    BlockPos                      boundsMin{};
    BlockPos                      boundsMax{};
    int                           firstChunkX{};
    int                           lastChunkX{};
    int                           firstChunkZ{};
    int                           lastChunkZ{};
    std::span<std::uint8_t const> captured;
};

// Renders the world-selection box in Litematica's 3-layer style:
// translucent double-sided shell (tinted by capture state), RGB axis-colored
// outer edges, red/blue/magenta 1x1x1 corner shells & outlines for point 1 / point 2,
// and optional per-chunk capture progress shells (green captured / red pending).
class SelectionBoxOverlay {
public:
    SelectionBoxOverlay() = default;
    ~SelectionBoxOverlay();

    SelectionBoxOverlay(SelectionBoxOverlay const&) = delete;
    SelectionBoxOverlay& operator=(SelectionBoxOverlay const&) = delete;

    void setSelection(
        std::optional<BlockPos> first,
        std::optional<BlockPos> second,
        SelectionVisualState    state = SelectionVisualState::Idle
    );
    void setChunkProgress(std::optional<ChunkProgressSnapshot> const& progress);
    void clear();
    void render(BaseActorRenderContext& renderContext, bool renderAlphaLayer);

private:
    std::optional<BlockPos>    mFirst;
    std::optional<BlockPos>    mSecond;
    SelectionVisualState       mState{SelectionVisualState::Idle};
    BlockPos                   mMin{};
    BlockPos                   mSize{};
    bool                       mHasArea{};
    std::unique_ptr<mce::Mesh> mOutlineMesh;
    std::unique_ptr<mce::Mesh> mTintedOutlineMesh;
    std::unique_ptr<mce::Mesh> mShellMesh;
    std::unique_ptr<mce::Mesh> mCornerMesh;
    std::unique_ptr<mce::Mesh> mCorner1ShellMesh;
    std::unique_ptr<mce::Mesh> mCorner2ShellMesh;
    std::unique_ptr<mce::Mesh> mOverlapShellMesh;

    std::uint64_t              mChunkOperation{};
    std::uint64_t              mChunkDone{};
    BlockPos                   mChunkBoundsMin{};
    BlockPos                   mChunkBoundsMax{};
    int                        mChunkFirstX{};
    int                        mChunkLastX{};
    int                        mChunkFirstZ{};
    int                        mChunkLastZ{};
    std::vector<std::uint8_t>  mChunkCaptured;
    bool                       mChunkProgressDirty{};
    std::unique_ptr<mce::Mesh> mCapturedChunksMesh;
    std::unique_ptr<mce::Mesh> mPendingChunksMesh;
};

} // namespace lholo::overlay
