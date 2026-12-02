#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace lholo::structure::mapart {

inline constexpr int kMapSide = 128;
inline constexpr int kMaxMapGridSide = 8;

enum class MapArtDither { None = 0, FloydSteinberg = 1, Atkinson = 2, Dbs = 3 };

struct MapPixels {
    int width{};
    int height{};
    std::vector<std::uint32_t> rgb;
};

struct MapArtResult {
    std::array<int, 3> size{};
    std::vector<std::string> palette;
    std::vector<int> indices;
    MapPixels preview;
};

}
