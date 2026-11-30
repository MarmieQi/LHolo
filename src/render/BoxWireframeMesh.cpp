#include "render/BoxWireframeMesh.h"

#include "mc/client/renderer/SupplementaryFieldAutoGenerationMode.h"
#include "mc/client/renderer/Tessellator.h"
#include "mc/deps/core/math/Vec2.h"
#include "mc/deps/minecraft_renderer/renderer/Mesh.h"
#include <limits>
#include <span>
#include <stdexcept>

namespace lholo::render {
namespace {

std::unique_ptr<mce::Mesh> buildWireframeMesh(
    Tessellator& tessellator, std::span<Vec3 const> vertices, std::string_view debugName
) {
    if (vertices.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw std::length_error("Too many wireframe vertices");
    tessellator.begin(Tessellator::DebugContextCallback{}, mce::PrimitiveMode::LineList,
        static_cast<int>(vertices.size()), false);
    tessellator.color(1.f, 1.f, 1.f, 1.f);
    for (auto const& vertex : vertices) {
        tessellator.tex2({0.5f, 0.5f});
        tessellator.vertex(vertex.x, vertex.y, vertex.z);
    }
    return std::make_unique<mce::Mesh>(tessellator.end(
        Tessellator::UploadMode::Buffered, debugName, SupplementaryFieldAutoGenerationMode{0}));
}

} // namespace

std::unique_ptr<mce::Mesh> buildBoxWireframeMesh(
    Tessellator& tessellator, Vec3 const& minimum, Vec3 const& maximum, std::string_view debugName
) {
    return buildWireframeMesh(tessellator, boxWireframeVertices(minimum, maximum), debugName);
}

std::unique_ptr<mce::Mesh> buildBoundaryGridMesh(
    Tessellator& tessellator, int width, int height, int depth, int planeSpacing
) {
    return buildWireframeMesh(tessellator, boundaryGridVertices(width, height, depth, planeSpacing),
        "LHoloChunkBounds");
}

} // namespace lholo::render
