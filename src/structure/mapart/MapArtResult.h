#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace lholo::structure::mapart {

inline constexpr int kMapSide = 128;
inline constexpr int kMaxMapGridSide = 20;

enum class MapArtDither { None = 0, FloydSteinberg = 1, Atkinson = 2, Dbs = 3 };

struct MapPixels {
    int width{};
    int height{};
    std::vector<std::uint32_t> rgb;
};

struct MapArtStep {
    int y{}, block{};
};

struct MapArtResult {
    std::array<int, 3> size{};
    std::vector<std::string> palette;
    std::vector<MapArtStep> steps; // One surface block per X/Z, including the north reference row.
    std::unordered_map<std::uint32_t, int> flatColorIds;
    MapPixels preview;

    void fillIndices(std::size_t first, std::span<int> output) const {
        auto const depth = static_cast<std::size_t>(size[2]);
        if (steps.empty()) {
            // Flat art already owns the final dithered RGB image in screen order.
            for (auto& value : output) {
                auto x = first / depth, z = first % depth;
                value = flatColorIds.at(preview.rgb[z * size[0] + x]);
                ++first;
            }
            return;
        }

        std::ranges::fill(output, -1);
        auto const stride = std::size_t(size[1]) * depth;
        auto const end = first + output.size();
        for (auto x = first / stride; x * stride < end; ++x) {
            auto const column = std::span(steps).subspan(x * depth, depth);
            for (std::size_t z = 0; z < depth; ++z) {
                auto const& step = column[z];
                auto const index = x * stride + std::size_t(step.y) * depth + z;
                if (first <= index && index < end) output[index - first] = step.block;
            }
        }
    }
};

}
