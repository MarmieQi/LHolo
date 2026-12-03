#pragma once
#include "structure/mapart/MapArtResult.h"

// Assemble small test images from deliberately unaligned export chunks.
inline std::vector<int> mapArtTestIndices(lholo::structure::mapart::MapArtResult const& art) {
    std::vector<int> cells(std::size_t(art.size[0]) * art.size[1] * art.size[2]);
    for (std::size_t first = 0; first < cells.size(); first += 257) {
        art.fillIndices(first, std::span(cells).subspan(first, std::min<std::size_t>(257, cells.size() - first)));
    }
    return cells;
}
