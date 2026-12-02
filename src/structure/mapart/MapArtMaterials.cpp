#include "structure/mapart/MapArtMaterials.h"

#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/registry/BlockTypeRegistry.h"

#include <algorithm>
#include <string_view>
#include <tuple>

namespace lholo::structure::mapart {
namespace {

int materialPriority(std::string_view id) {
    if (id.ends_with("_concrete")) return 0;
    if (id.ends_with("_wool")) return 1;
    if (id.ends_with("_terracotta")) return 2;
    return 3;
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
