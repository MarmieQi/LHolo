// LHolo - Local-space box geometry; callers own transforms and mesh lifetime.
#pragma once

#include <array>
#include <memory>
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

// Neutral vertex color; the selection material receives the box's color at
// submission via ScopedShaderColor. UVs always sample the white texture center.
// Called only on the render thread; section workers never build/upload this mesh.
std::unique_ptr<mce::Mesh> buildBoxWireframeMesh(
    Tessellator& tessellator, Vec3 const& minimum, Vec3 const& maximum,
    std::string_view debugName
);

std::unique_ptr<mce::Mesh> buildBoundaryGridMesh(
    Tessellator& tessellator, int width, int height, int depth, int planeSpacing
);

} // namespace lholo::render
