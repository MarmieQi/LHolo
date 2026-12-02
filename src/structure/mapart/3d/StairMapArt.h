#pragma once

#include "structure/formats/StructureFileLimits.h"
#include "structure/mapart/MapArtMaterials.h"
#include "structure/mapart/MapArtResult.h"

#include <algorithm>

namespace lholo::structure::mapart {

inline constexpr int kStairDefaultHeight = 128;
inline constexpr int kStairMinHeight = 3;
inline constexpr int kStairMaxHeight = 320;
inline constexpr int kStairMaxMapGridSide = kMaxMapGridSide;

inline int stairMaxHeightForGrid(int mapsX, int mapsZ) {
    constexpr std::size_t kMaxCells = (kMaximumMcstructureFileSize - 1024) / sizeof(int);
    std::size_t const footprint = static_cast<std::size_t>(mapsX * kMapSide) * (static_cast<std::size_t>(mapsZ * kMapSide) + 1);
    if (footprint == 0) return kStairMaxHeight;
    auto const limit = static_cast<int>(std::min<std::size_t>(kStairMaxHeight, kMaxCells / footprint));
    return std::max(kStairMinHeight, limit);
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
