#include "structure/mapart/MapArtMaterials.h"

#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/registry/BlockTypeRegistry.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <tuple>

namespace lholo::structure::mapart {
namespace {

constexpr std::array<std::string_view, 13> kPreferredBlocks{
    "minecraft:sculk_catalyst",
    "minecraft:warped_nylium",
    "minecraft:tuff",
    "minecraft:warped_planks",
    "minecraft:warped_hyphae",
    "minecraft:dark_prismarine",
    "minecraft:cobbled_deepslate",
    "minecraft:nether_brick",
    "minecraft:spruce_planks",
    "minecraft:oak_planks",
    "minecraft:jungle_planks",
    "minecraft:birch_planks",
    "minecraft:diorite",
};

int materialPriority(std::string_view id) {
    if (std::ranges::find(kPreferredBlocks, id) != kPreferredBlocks.end()) return 0;
    if (id.ends_with("_concrete")) return 1;
    if (id.ends_with("_wool")) return 2;
    if (id.ends_with("_terracotta")) return 3;
    if (id.ends_with("_planks")) return 4;
    return 5;
}

}

std::vector<MapArtMaterial> collectMapArtMaterials() {
    std::vector<MapArtMaterial> materials;
    for (auto const& entry : BlockTypeRegistry::get().mBlockLookupMap.get()) {
        auto const& type = *entry.second;
        auto const* block = type.mDefaultState;
        if (!block || !type.mIsOpaqueFullBlock || type.mFalling || type.mIsHiddenInCommands)
            continue;
        auto const& color = type.mMapColor.get();
        if (type.mTintMethod != TintMethod::None || color.a <= 0.0f) continue;
        materials.push_back({block->getTypeName(), {color.r, color.g, color.b}});
    }
    std::ranges::sort(materials, [](MapArtMaterial const& a, MapArtMaterial const& b) {
        return std::tuple{materialPriority(a.block), std::string_view{a.block}}
            < std::tuple{materialPriority(b.block), std::string_view{b.block}};
    });
    return materials;
}

}
