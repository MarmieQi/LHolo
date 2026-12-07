// LHolo - Retained transparent geometry and its render-thread submission cache.
#pragma once

#include "projection/core/ProjectionTransparentOrder.h"
#include "mc/deps/minecraft_renderer/renderer/Mesh.h"

#include <array>
#include <memory>
#include <vector>

namespace lholo::projection::detail {

struct ProjectionTransparentVertex {
    std::array<float, 3> position{}, normal{};
    std::array<float, 2> uv{};
    std::uint32_t color{0xFFFFFFFFU};
};
struct ProjectionTransparentQuad {
    std::array<ProjectionTransparentVertex, 4> vertices;
    std::array<float, 3> center{};
    // Nonzero for faces with explicit single-sided visibility: complete translucent
    // cube faces (glass, ice, etc.) and liquid bottoms. Independent of shader lighting normals.
    std::array<float, 3> facingNormal{};
    bool hidden{};
};
struct ProjectionTransparentGeometry {
    std::vector<ProjectionTransparentQuad> quads;
};
struct ProjectionTransparentSection {
    ProjectionTransparentGeometry terrain, liquid;
};

struct ProjectionTransparentSectionCache {
    // Retains ownership of the section geometry while cached face pointers remain live.
    std::shared_ptr<ProjectionTransparentSection const> source;
    std::vector<ProjectionTransparentQuad const*> faces;
    std::vector<ProjectionTransparentFaceKey> keys;
    std::vector<std::uint32_t> order;
    std::vector<std::uint32_t> singleSidedFaces;
    std::array<float, 3> eye{};
    bool hasEye{};
    std::unique_ptr<mce::Mesh> mesh;
};

} // namespace lholo::projection::detail
