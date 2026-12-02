#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace lholo::structure::mapart {

inline constexpr int kMapSide = 128;
using MapPixels = std::array<std::uint32_t, kMapSide * kMapSide>;

struct MapArtResult {
    std::array<int, 3> size{};
    std::vector<std::string> palette;
    std::vector<int> indices;
};

}
