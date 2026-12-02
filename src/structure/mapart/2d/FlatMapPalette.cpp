#include "structure/mapart/2d/FlatMapPalette.h"

#include <algorithm>

namespace lholo::structure::mapart {

FlatMapPalette buildFlatMapPalette(std::vector<MapArtMaterial> const& materials) {
    FlatMapPalette palette;
    for (auto const& material : materials)
        palette.push_back({
            material.block, shadedMapRgb(material.rgb, 220), shadedMapRgb(material.rgb, 255), {}, false, material.rgb
        });
    std::ranges::stable_sort(palette, {}, &FlatMapColor::rgb);

    FlatMapPalette grouped;
    for (auto& entry : palette) {
        if (!grouped.empty() && grouped.back().rgb == entry.rgb) {
            grouped.back().blocks.push_back(std::move(entry.block));
        } else {
            auto block = entry.block;
            grouped.push_back({std::move(block), entry.rgb, entry.baseRgb, {std::move(entry.block)}, false, entry.rawRgb});
        }
    }
    return grouped;
}

}
