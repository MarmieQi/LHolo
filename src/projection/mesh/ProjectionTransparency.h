// LHolo - Transparent CPU capture and render-thread submission.
#pragma once

#include "projection/core/ProjectionTransparentGeometry.h"

#include <array>
#include <cstddef>

class BaseActorRenderContext;
namespace mce { class MeshData; }

namespace lholo::projection::detail {
struct ProjectionState;

struct PreparedTransparentMesh {
    mce::Mesh* mesh{};
    unsigned vertexCount{};
};

// Capture before Tessellator::end/upload can release CPU fields. Unsupported
// topology returns false so its original native mesh remains available.
bool captureProjectionTransparency(ProjectionTransparentGeometry& output, mce::MeshData const& data);
PreparedTransparentMesh prepareProjectionSectionTransparency(
    ProjectionState& state, std::size_t section, std::array<float, 3> const& eyeLocal,
    BaseActorRenderContext& context);
} // namespace lholo::projection::detail
