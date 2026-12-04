#pragma once

#include "structure/mapart/MapArtColorGroups.h"
#include "structure/mapart/MapArtResult.h"

#include <algorithm>

namespace lholo::structure::mapart {

inline constexpr int kStairDefaultHeight = 128;
inline constexpr int kStairMinHeight = 3;
inline constexpr int kStairMaxHeight = 320;

inline std::array<std::uint32_t, 3> stairMapShades(MapArtMaterial const& material) {
    return {shadedMapRgb(material.rgb, 180), shadedMapRgb(material.rgb, 220), shadedMapRgb(material.rgb, 255)};
}

inline MapArtColorGroups groupStairMapColors(std::vector<MapArtMaterial> const& materials) {
    return groupMapArtColors(materials, 255);
}

struct StairMapColor {
    std::uint32_t rgb;
    std::size_t block;
};

struct StairMapPalette {
    std::vector<std::string> blocks;
    // Dark, level and bright. Height deltas are -2, 0 and +2.
    std::array<std::vector<StairMapColor>, 3> shades;
};

StairMapPalette buildStairMapPalette(std::vector<MapArtMaterial> const& materials);
MapArtResult makeStairMapArt(
    MapPixels const& pixels, StairMapPalette const& palette, int maxHeight, MapArtDither dither = MapArtDither::None
);

}
