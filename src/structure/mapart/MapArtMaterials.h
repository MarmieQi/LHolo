#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace lholo::structure::mapart {

struct MapArtMaterial {
    std::string block;
    std::array<float, 3> rgb;
};

std::vector<MapArtMaterial> collectMapArtMaterials();

inline std::uint32_t shadedMapRgb(std::array<float, 3> const& rgb, int brightness) {
    auto const byte = [factor = brightness / 255.0f](float channel) {
        return static_cast<std::uint32_t>(std::clamp(channel * factor, 0.0f, 1.0f) * 255.0f);
    };
    return (byte(rgb[0]) << 16) | (byte(rgb[1]) << 8) | byte(rgb[2]);
}

}
