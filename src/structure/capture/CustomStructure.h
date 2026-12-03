#pragma once

#include <array>
#include <string>
#include <vector>

namespace lholo::structure::capture {

struct CustomLayerFill {
    int y;
    int endY;
    std::string block;

    bool operator==(CustomLayerFill const&) const = default;
};

struct CustomStructure {
    std::array<int, 3> size{};
    std::vector<CustomLayerFill> layers;
};

} // namespace lholo::structure::capture
