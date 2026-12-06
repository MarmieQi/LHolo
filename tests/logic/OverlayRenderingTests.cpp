#include "render/BoxWireframeMesh.h"
#include "render/ScopedShaderColor.h"

#include <array>
#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>
#include <type_traits>
#include <utility>

int runOverlayRenderingTests() {
    using namespace lholo::render;
    int checks{}, failures{};
    auto check = [&](bool value) { ++checks; if (!value) ++failures; };
    using Point = std::array<float, 3>;
    for (auto const& bounds : std::array<std::pair<Vec3, Vec3>, 3>{{
        {{0,0,0}, {1,1,1}}, {{0,0,0}, {32,8,16}},
        {{-64,-16,-32}, {16,32,64}}
    }}) {
        auto const vertices = boxWireframeVertices(bounds.first, bounds.second);
        std::map<Point, int> degree;
        std::set<std::pair<Point, Point>> edges;
        std::array<int, 3> axisEdges{};
        Point minimum{bounds.first.x, bounds.first.y, bounds.first.z};
        Point maximum{bounds.second.x, bounds.second.y, bounds.second.z};
        for (std::size_t index = 0; index < vertices.size(); index += 2) {
            Point a{vertices[index].x, vertices[index].y, vertices[index].z};
            Point b{vertices[index+1].x, vertices[index+1].y, vertices[index+1].z};
            int changedAxes{};
            for (std::size_t axis = 0; axis < 3; ++axis) {
                check((a[axis] == minimum[axis] || a[axis] == maximum[axis])
                      && (b[axis] == minimum[axis] || b[axis] == maximum[axis]));
                if (a[axis] != b[axis]) { ++changedAxes; ++axisEdges[axis]; }
            }
            check(changedAxes == 1);
            ++degree[a]; ++degree[b];
            if (b < a) std::swap(a, b);
            check(edges.emplace(a, b).second);
        }
        check(edges.size() == 12 && degree.size() == 8);
        for (auto const& [point, count] : degree) check(count == 3);
        for (auto count : axisEdges) check(count == 4);
        for (std::size_t edge = 0; edge < kBoxWireframeEdgeAxes.size(); ++edge) {
            Point a{vertices[edge * 2].x, vertices[edge * 2].y, vertices[edge * 2].z};
            Point b{vertices[edge * 2 + 1].x, vertices[edge * 2 + 1].y, vertices[edge * 2 + 1].z};
            int const axis = kBoxWireframeEdgeAxes[edge];
            check(a[axis] != b[axis]);
            for (int other = 0; other < 3; ++other) if (other != axis) check(a[other] == b[other]);
        }
        auto const shell = boxShellVertices(bounds.first, bounds.second);
        check(shell.size() == 48);
        std::array<int, 6> faceCounts{};
        for (std::size_t q = 0; q < shell.size(); q += 4) {
            for (int axis = 0; axis < 3; ++axis) {
                auto coord = [&](std::size_t i) { return axis == 0 ? shell[i].x : axis == 1 ? shell[i].y : shell[i].z; };
                float const v0 = coord(q);
                if (coord(q + 1) == v0 && coord(q + 2) == v0 && coord(q + 3) == v0) {
                    if (v0 == minimum[axis]) ++faceCounts[static_cast<std::size_t>(axis * 2)];
                    else if (v0 == maximum[axis]) ++faceCounts[static_cast<std::size_t>(axis * 2 + 1)];
                }
            }
        }
        for (int count : faceCounts) check(count == 2);
    }

    {
        // Single captured chunk: 6 double-sided faces = 48 vertices.
        std::array<std::uint8_t, 1> single{1};
        auto const v1 = capturedChunksShellVertices(0, 64, 0, 15, 70, 15, 0, 0, 0, 0, single, 0.005f);
        check(v1.size() == 48);

        // Two adjacent captured chunks along X: 2*(top+bottom) + 6 outer walls = 10 double-sided faces = 80 vertices.
        std::array<std::uint8_t, 2> pair{1, 1};
        auto const v2 = capturedChunksShellVertices(0, 64, 0, 31, 70, 15, 0, 1, 0, 0, pair, 0.005f);
        check(v2.size() == 80);

        // L-shape 3 captured chunks in a 2x2 grid: 3*(top+bottom) + 8 outer walls = 14 double-sided faces = 112 vertices.
        std::array<std::uint8_t, 4> lshape{1, 1, 1, 0};
        auto const v3 = capturedChunksShellVertices(0, 64, 0, 31, 70, 31, 0, 1, 0, 1, lshape, 0.005f, true);
        check(v3.size() == 112);
        // Complement (the 1 pending chunk in the same 2x2 grid): 6 double-sided faces = 48 vertices.
        auto const v3Pending = capturedChunksShellVertices(0, 64, 0, 31, 70, 31, 0, 1, 0, 1, lshape, 0.004f, false);
        check(v3Pending.size() == 48);

        // Non-16-aligned selection clipped across 2 chunks: shared seam stays exact (11.0f), outer walls expand.
        auto const v4 = capturedChunksShellVertices(5, 64, 0, 20, 70, 15, 0, 1, 0, 0, pair, 0.005f);
        check(v4.size() == 80);
        bool hasExactSeam{}, hasExpandedWest{}, hasExpandedEast{};
        for (auto const& pt : v4) {
            if (pt.x == 11.0f) hasExactSeam = true;
            if (pt.x == -0.005f) hasExpandedWest = true;
            if (pt.x == 16.005f) hasExpandedEast = true;
        }
        check(hasExactSeam && hasExpandedWest && hasExpandedEast);
    }

    for (int chunks : {1, 3, 5}) {
        int const side = chunks * 16;
        auto const vertices = boundaryGridVertices(side, 2, side, 16);
        std::set<std::pair<Point, Point>> edges;
        for (std::size_t i = 0; i < vertices.size(); i += 2) {
            Point a{vertices[i].x, vertices[i].y, vertices[i].z};
            Point b{vertices[i+1].x, vertices[i+1].y, vertices[i+1].z};
            check(edges.emplace(a, b).second);
        }
        auto const end = static_cast<float>(side);
        for (int plane = 0; plane <= side; plane += 16) {
            auto const p = static_cast<float>(plane);
            for (int y = 0; y <= 2; ++y) {
                auto const h = static_cast<float>(y);
                check(edges.contains({{p,h,0}, {p,h,end}}));
                check(edges.contains({{0,h,p}, {end,h,p}}));
            }
            for (int block = 0; block <= side; ++block) {
                auto const b = static_cast<float>(block);
                check(edges.contains({{p,0,b}, {p,2,b}}));
                check(edges.contains({{b,0,p}, {b,2,p}}));
            }
        }
        check(!edges.contains({{1,0,1}, {1,2,1}}));
        check(edges.size() == static_cast<std::size_t>(2 * (chunks + 1) * (side + 4) - (chunks + 1) * (chunks + 1)));
    }

    static_assert(!std::is_copy_constructible_v<ScopedShaderColor>);
    static_assert(!std::is_move_constructible_v<ScopedShaderColor>);
    ShaderColor shader{};
    shader.color = mce::Color{0.2f, 0.3f, 0.4f, 0.5f};
    shader.dirty = false;
    auto isColor = [&](float r, float g, float b, float a) {
        auto const& color = shader.color.get();
        return color.r == r && color.g == g && color.b == b && color.a == a;
    };
    {
        ScopedShaderColor cyan{shader, 0xFFFFD633U};
        check(isColor(51.f/255.f, 214.f/255.f, 1.f, 1.f));
        check(shader.dirty);
        shader.dirty = false; // simulate a draw synchronizing the GPU constant
        {
            ScopedShaderColor neutral{shader};
            check(isColor(1,1,1,1) && shader.dirty);
            shader.dirty = false;
        }
        check(isColor(51.f/255.f, 214.f/255.f, 1.f, 1.f) && shader.dirty);
        shader.dirty = false;
    }
    check(isColor(0.2f,0.3f,0.4f,0.5f) && shader.dirty);
    try {
        ScopedShaderColor red{shader, 0xFF0000FFU};
        check(isColor(1,0,0,1));
        shader.dirty = false;
        throw std::runtime_error("draw failed");
    } catch (std::runtime_error const&) {}
    check(isColor(0.2f,0.3f,0.4f,0.5f) && shader.dirty);
    {
        ScopedShaderColor alpha{shader, 0x400000FFU};
        check(isColor(1,0,0,64.f/255.f));
    }
    check(isColor(0.2f,0.3f,0.4f,0.5f) && shader.dirty);
    std::printf("OverlayRenderingTests: %d checks, %d failures\n", checks, failures);
    return failures;
}
