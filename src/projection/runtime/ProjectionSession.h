// LHolo - Client-side projection renderer for Minecraft Bedrock Windows
// Copyright (C) 2026  MarmieQi
//
// Projection-session ownership and synchronization. Projection algorithms run
// through withLockedState, so the mutex, state and world wireframes cannot be
// acquired or retained independently.

#pragma once

#include "overlay/BoundsWireframe.h"
#include "overlay/SelectionBoxOverlay.h"
#include "settings/ChunkBoundsWidth.h"
#include "projection/core/ProjectionState.h"
#include "projection/runtime/ProjectionDimensionRules.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>

namespace lholo::projection::detail {

struct ProjectionAnchor {
    int x{};
    int y{};
    int z{};
};

struct WorldWireframes {
    overlay::SelectionBoxOverlay capture;
    overlay::BoundsWireframe     chunk;
};

class ProjectionSession {
public:
    static ProjectionSession& getInstance();

    ProjectionSession(ProjectionSession const&)            = delete;
    ProjectionSession(ProjectionSession&&)                 = delete;
    ProjectionSession& operator=(ProjectionSession const&) = delete;
    ProjectionSession& operator=(ProjectionSession&&)      = delete;

    template <class Operation>
    decltype(auto) withLockedState(Operation&& operation) {
        using Result = std::invoke_result_t<
            Operation,
            ProjectionState&,
            WorldWireframes&
        >;
        static_assert(!std::is_reference_v<Result> && !std::is_pointer_v<Result>);
        std::lock_guard lock(mStateMutex);
        return std::invoke(
            std::forward<Operation>(operation),
            mState,
            mWorldWireframes
        );
    }

    [[nodiscard]] float correctionFillOpacity() const;
    void setCorrectionFillOpacity(float opacity);
    [[nodiscard]] float correctionOutlineOpacity() const;
    void setCorrectionOutlineOpacity(float opacity);
    [[nodiscard]] bool structureBoundsEnabled() const;
    void setStructureBoundsEnabled(bool enabled);
    [[nodiscard]] bool chunkBoundsEnabled() const;
    void setChunkBoundsEnabled(bool enabled);
    [[nodiscard]] int chunkBoundsWidth() const;
    void setChunkBoundsWidth(int width);
    void clearWorldWireframes();
    // Independent X-ray controls for wrong-state and missing-block markers.
    [[nodiscard]] bool correctionSeeThrough() const;
    void setCorrectionSeeThrough(bool enabled);
    [[nodiscard]] bool missingSeeThrough() const;
    void setMissingSeeThrough(bool enabled);
    [[nodiscard]] std::optional<ProjectionAnchor> consumeAnchor();
    void requestAnchor(int x, int y, int z);
    void cancelAnchorRequest();
    void suspendForDimension(
        std::uint64_t structureGeneration,
        int dimensionId,
        ProjectionAnchor anchor
    );
    // Returning to the retained dimension prepares the original anchor and
    // reports Resuming until projection activation succeeds. A replacement
    // task generation reports Rebuilding and uses its own load origin.
    DimensionActivationStatus prepareDimensionActivation(
        std::uint64_t structureGeneration,
        int dimensionId
    );
    [[nodiscard]] bool dimensionSuspended() const;
    void cancelDimensionSuspension();

private:
    ProjectionSession() = default;

    std::atomic<float> mCorrectionFillOpacity{0.15f};
    std::atomic<float> mCorrectionOutlineOpacity{1.0f};
    std::atomic_bool   mStructureBoundsEnabled{true};
    std::atomic_bool   mChunkBoundsEnabled{false};
    std::atomic_int    mChunkBoundsWidth{settings::kDefaultChunkBoundsWidth};
    std::atomic_bool   mCorrectionSeeThrough{false};
    std::atomic_bool   mMissingSeeThrough{false};
    std::atomic_bool   mPendingAnchor{false};
    std::atomic_int    mPendingAnchorX{0};
    std::atomic_int    mPendingAnchorY{0};
    std::atomic_int    mPendingAnchorZ{0};
    std::atomic_bool   mDimensionSuspended{false};
    std::atomic_uint64_t mSuspendedStructureGeneration{0};
    std::atomic_int    mSuspendedDimensionId{0};
    std::atomic_int    mSuspendedAnchorX{0};
    std::atomic_int    mSuspendedAnchorY{0};
    std::atomic_int    mSuspendedAnchorZ{0};

    std::mutex               mStateMutex;
    ProjectionState          mState;
    WorldWireframes          mWorldWireframes;
};

} // namespace lholo::projection::detail
