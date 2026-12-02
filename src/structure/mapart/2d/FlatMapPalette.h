#pragma once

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
};

using FlatMapPalette = std::vector<FlatMapColor>;
FlatMapPalette buildFlatMapPalette();

}
