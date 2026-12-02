#include "structure/mapart/2d/FlatMapPalette.h"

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

std::uint32_t flatMapRgb(mce::Color const& color) {
    // The native terrain sampler uses 220/255 for equal-height solid blocks.
    auto byte = [](float channel) {
        return static_cast<std::uint32_t>(std::clamp(channel * (220.0f / 255.0f), 0.0f, 1.0f) * 255.0f);
    };
    return (byte(color.r) << 16) | (byte(color.g) << 8) | byte(color.b);
}

}

FlatMapPalette buildFlatMapPalette() {
    FlatMapPalette palette;
    for (auto const& entry : BlockTypeRegistry::get().mBlockLookupMap.get()) {
        auto const& type = *entry.second;
        auto const* block = type.mDefaultState;
        if (!block || !type.mIsVanilla || !type.mIsOpaqueFullBlock || type.mFalling || type.mIsHiddenInCommands)
            continue;

        auto const& color = type.mMapColor.get();
        if (type.mTintMethod != TintMethod::None || color.a <= 0.0f) continue;

        palette.push_back({block->getTypeName(), flatMapRgb(color)});
    }

    std::ranges::sort(palette, [](FlatMapColor const& a, FlatMapColor const& b) {
        if (a.rgb != b.rgb) return a.rgb < b.rgb;
        return std::tuple{materialPriority(a.block), std::string_view{a.block}}
            < std::tuple{materialPriority(b.block), std::string_view{b.block}};
    });
    auto duplicates = std::ranges::unique(palette, {}, &FlatMapColor::rgb);
    palette.erase(duplicates.begin(), duplicates.end());
    return palette;
}

}
