#pragma once

#include "structure/mapart/MapArtMaterials.h"

#include <algorithm>
#include <utility>

namespace lholo::structure::mapart {

struct MapArtColorGroup {
    std::string block;
    std::uint32_t rgb{};
    std::uint32_t baseRgb{};
    std::vector<MapArtMaterial> blocks;
    bool disabled{};

    MapArtMaterial const& selectedMaterial() const {
        return *std::ranges::find(blocks, block, &MapArtMaterial::block);
    }
};

using MapArtColorGroups = std::vector<MapArtColorGroup>;

inline MapArtColorGroups groupMapArtColors(std::vector<MapArtMaterial> const& materials, int brightness) {
    std::vector<std::pair<std::uint32_t, MapArtMaterial const*>> colors;
    colors.reserve(materials.size());
    for (auto const& material : materials)
        colors.emplace_back(shadedMapRgb(material.rgb, brightness), &material);
    std::ranges::stable_sort(colors, {}, [](auto const& color) { return color.first; });

    MapArtColorGroups groups;
    for (auto const& [rgb, material] : colors) {
        if (groups.empty() || groups.back().rgb != rgb)
            groups.push_back({material->block, rgb, shadedMapRgb(material->rgb, 255), {}, false});
        groups.back().blocks.push_back(*material);
    }
    return groups;
}

}
