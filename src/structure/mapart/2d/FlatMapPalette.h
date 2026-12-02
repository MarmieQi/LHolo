#pragma once

#include "structure/mapart/MapArtMaterials.h"

#include <cstdint>
#include <string>
#include <vector>

namespace lholo::structure::mapart {

struct FlatMapColor {
    std::string block;
    std::uint32_t rgb{};
    std::uint32_t baseRgb{};
    std::vector<std::string> blocks;
    bool disabled{};
    std::array<float, 3> rawRgb{};
};

using FlatMapPalette = std::vector<FlatMapColor>;
FlatMapPalette buildFlatMapPalette(std::vector<MapArtMaterial> const& materials);

}
