// LHolo - Local-space box geometry; callers own transforms and mesh lifetime.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>
#include "mc/deps/core/math/Vec3.h"

class Tessellator;
namespace mce { class Mesh; }

namespace lholo::render {

inline std::array<Vec3, 24> boxWireframeVertices(Vec3 const& minimum, Vec3 const& maximum) {
    auto const x0 = minimum.x, y0 = minimum.y, z0 = minimum.z;
    auto const x1 = maximum.x, y1 = maximum.y, z1 = maximum.z;
    return {{
        {x0,y0,z0}, {x1,y0,z0}, {x1,y0,z0}, {x1,y1,z0},
        {x1,y1,z0}, {x0,y1,z0}, {x0,y1,z0}, {x0,y0,z0},
        {x0,y0,z1}, {x1,y0,z1}, {x1,y0,z1}, {x1,y1,z1},
        {x1,y1,z1}, {x0,y1,z1}, {x0,y1,z1}, {x0,y0,z1},
        {x0,y0,z0}, {x0,y0,z1}, {x1,y0,z0}, {x1,y0,z1},
        {x1,y1,z0}, {x1,y1,z1}, {x0,y1,z0}, {x0,y1,z1}
    }};
}

// Parallel axis index (0=X, 1=Y, 2=Z) for each of the 12 edges in boxWireframeVertices.
inline constexpr std::array<int, 12> kBoxWireframeEdgeAxes{
    0, 1, 0, 1,
    0, 1, 0, 1,
    2, 2, 2, 2
};

// Double-sided 6-face quad shell (12 quads = 48 vertices) so selection walls
// remain visible from both outside and inside the selected volume.
inline std::array<Vec3, 48> boxShellVertices(Vec3 const& minimum, Vec3 const& maximum) {
    auto const x0 = minimum.x, y0 = minimum.y, z0 = minimum.z;
    auto const x1 = maximum.x, y1 = maximum.y, z1 = maximum.z;
    return {{
        // -Y (bottom)
        {x0,y0,z0}, {x1,y0,z0}, {x1,y0,z1}, {x0,y0,z1},
        {x0,y0,z1}, {x1,y0,z1}, {x1,y0,z0}, {x0,y0,z0},
        // +Y (top)
        {x0,y1,z1}, {x1,y1,z1}, {x1,y1,z0}, {x0,y1,z0},
        {x0,y1,z0}, {x1,y1,z0}, {x1,y1,z1}, {x0,y1,z1},
        // -Z (north)
        {x0,y0,z0}, {x0,y1,z0}, {x1,y1,z0}, {x1,y0,z0},
        {x1,y0,z0}, {x1,y1,z0}, {x0,y1,z0}, {x0,y0,z0},
        // +Z (south)
        {x1,y0,z1}, {x1,y1,z1}, {x0,y1,z1}, {x0,y0,z1},
        {x0,y0,z1}, {x0,y1,z1}, {x1,y1,z1}, {x1,y0,z1},
        // -X (west)
        {x0,y0,z1}, {x0,y1,z1}, {x0,y1,z0}, {x0,y0,z0},
        {x0,y0,z0}, {x0,y1,z0}, {x0,y1,z1}, {x0,y0,z1},
        // +X (east)
        {x1,y0,z0}, {x1,y1,z0}, {x1,y1,z1}, {x1,y0,z1},
        {x1,y0,z1}, {x1,y1,z1}, {x1,y1,z0}, {x1,y0,z0}
    }};
}

// Wall planes are shared by adjacent cells. Lines run across each full wall
// or height, so intersections form unit squares without subdividing vertices.
inline std::vector<Vec3> boundaryGridVertices(int width, int height, int depth, int planeSpacing) {
    float const xMax = static_cast<float>(width);
    float const yMax = static_cast<float>(height);
    float const zMax = static_cast<float>(depth);
    std::vector<Vec3> vertices;
    for (int y = 0; y <= height; ++y) {
        float const fy = static_cast<float>(y);
        for (int x = 0; x <= width; x += planeSpacing) {
            float const fx = static_cast<float>(x);
            vertices.emplace_back(fx, fy, 0.f);
            vertices.emplace_back(fx, fy, zMax);
        }
        for (int z = 0; z <= depth; z += planeSpacing) {
            float const fz = static_cast<float>(z);
            vertices.emplace_back(0.f, fy, fz);
            vertices.emplace_back(xMax, fy, fz);
        }
    }
    for (int x = 0; x <= width; ++x) {
        for (int z = 0; z <= depth; ++z) {
            if (x % planeSpacing != 0 && z % planeSpacing != 0) continue;
            float const fx = static_cast<float>(x), fz = static_cast<float>(z);
            vertices.emplace_back(fx, 0.f, fz);
            vertices.emplace_back(fx, yMax, fz);
        }
    }
    return vertices;
}

// Neighbor-culled double-sided quad shell for captured chunks inside a selection.
// Local coordinates are relative to (minX, minY, minZ). Exposed faces are expanded
// outward by `expand`; shared edges between adjacent captured chunks stay exact so
// top/bottom faces join seamlessly with zero overlap.
inline std::vector<Vec3> capturedChunksShellVertices(
    int minX, int minY, int minZ,
    int maxX, int maxY, int maxZ,
    int firstChunkX, int lastChunkX,
    int firstChunkZ, int lastChunkZ,
    std::span<std::uint8_t const> captured,
    float expand,
    bool matchCaptured = true
) {
    std::vector<Vec3> vertices;
    if (firstChunkX > lastChunkX || firstChunkZ > lastChunkZ) return vertices;
    auto const stride = static_cast<std::size_t>(lastChunkZ - firstChunkZ + 1);
    auto const expected = static_cast<std::size_t>(lastChunkX - firstChunkX + 1) * stride;
    if (captured.size() < expected) return vertices;

    auto matches = [&](int cx, int cz) -> bool {
        if (cx < firstChunkX || cx > lastChunkX || cz < firstChunkZ || cz > lastChunkZ) return false;
        auto const id = static_cast<std::size_t>(cx - firstChunkX) * stride + static_cast<std::size_t>(cz - firstChunkZ);
        return (captured[id] != 0) == matchCaptured;
    };
    auto addDoubleFace = [&](Vec3 const& a, Vec3 const& b, Vec3 const& c, Vec3 const& d) {
        vertices.push_back(a); vertices.push_back(b); vertices.push_back(c); vertices.push_back(d);
        vertices.push_back(d); vertices.push_back(c); vertices.push_back(b); vertices.push_back(a);
    };

    float const fy0 = -expand;
    float const fy1 = static_cast<float>(maxY - minY + 1) + expand;
    for (int cx = firstChunkX; cx <= lastChunkX; ++cx) {
        for (int cz = firstChunkZ; cz <= lastChunkZ; ++cz) {
            if (!matches(cx, cz)) continue;
            float const x0 = static_cast<float>(std::max(minX, cx * 16) - minX);
            float const x1 = static_cast<float>(std::min(maxX, cx * 16 + 15) - minX + 1);
            float const z0 = static_cast<float>(std::max(minZ, cz * 16) - minZ);
            float const z1 = static_cast<float>(std::min(maxZ, cz * 16 + 15) - minZ + 1);
            bool const nx = !matches(cx - 1, cz);
            bool const px = !matches(cx + 1, cz);
            bool const nz = !matches(cx, cz - 1);
            bool const pz = !matches(cx, cz + 1);
            float const fx0 = nx ? (x0 - expand) : x0;
            float const fx1 = px ? (x1 + expand) : x1;
            float const fz0 = nz ? (z0 - expand) : z0;
            float const fz1 = pz ? (z1 + expand) : z1;
            // -Y (bottom) and +Y (top)
            addDoubleFace({fx0, fy0, fz0}, {fx1, fy0, fz0}, {fx1, fy0, fz1}, {fx0, fy0, fz1});
            addDoubleFace({fx0, fy1, fz1}, {fx1, fy1, fz1}, {fx1, fy1, fz0}, {fx0, fy1, fz0});
            // Outer horizontal walls only where neighbor is uncaptured
            if (nz) addDoubleFace({fx0, fy0, fz0}, {fx0, fy1, fz0}, {fx1, fy1, fz0}, {fx1, fy0, fz0});
            if (pz) addDoubleFace({fx1, fy0, fz1}, {fx1, fy1, fz1}, {fx0, fy1, fz1}, {fx0, fy0, fz1});
            if (nx) addDoubleFace({fx0, fy0, fz1}, {fx0, fy1, fz1}, {fx0, fy1, fz0}, {fx0, fy0, fz0});
            if (px) addDoubleFace({fx1, fy0, fz0}, {fx1, fy1, fz0}, {fx1, fy1, fz1}, {fx1, fy0, fz1});
        }
    }
    return vertices;
}

// Neutral vertex color; the selection material receives the box's color at
// submission via ScopedShaderColor. UVs always sample the white texture center.
// Called only on the render thread; section workers never build/upload this mesh.
std::unique_ptr<mce::Mesh> buildBoxWireframeMesh(
    Tessellator& tessellator, Vec3 const& minimum, Vec3 const& maximum,
    std::string_view debugName
);

std::unique_ptr<mce::Mesh> buildAxisColoredBoxWireframeMesh(
    Tessellator& tessellator, Vec3 const& minimum, Vec3 const& maximum,
    std::array<std::array<float, 4>, 3> const& axisColors, std::string_view debugName
);

std::unique_ptr<mce::Mesh> buildBoxShellMesh(
    Tessellator& tessellator, Vec3 const& minimum, Vec3 const& maximum,
    std::array<float, 4> const& color, std::string_view debugName
);

std::unique_ptr<mce::Mesh> buildQuadShellMesh(
    Tessellator& tessellator, std::span<Vec3 const> vertices,
    std::array<float, 4> const& color, std::string_view debugName
);

std::unique_ptr<mce::Mesh> buildBoundaryGridMesh(
    Tessellator& tessellator, int width, int height, int depth, int planeSpacing
);

} // namespace lholo::render
