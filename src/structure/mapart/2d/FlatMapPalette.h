#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace lholo::structure::mapart {

struct FlatMapColor {
    std::string block;
    std::uint32_t rgb{};
};

using FlatMapPalette = std::vector<FlatMapColor>;
FlatMapPalette buildFlatMapPalette();

}
