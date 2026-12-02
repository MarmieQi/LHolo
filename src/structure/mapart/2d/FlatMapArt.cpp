#include "structure/mapart/2d/FlatMapArt.h"

#include "mc/deps/core/math/Color.h"

#include <algorithm>

namespace lholo::structure::mapart {

MapArtResult makeFlatMapArt(MapPixels const& pixels, FlatMapPalette const& palette) {
    auto toLab = [](std::uint32_t rgb) {
        return mce::Color(rgb).sRGBToLinear().linearToLMS().LMSToOklab().toVec3();
    };
    std::vector<Vec3> colors;
    MapArtResult result;
    result.size = {pixels.width, 1, pixels.height};
    result.indices.resize(pixels.rgb.size());
    result.preview = {pixels.width, pixels.height, std::vector<std::uint32_t>(pixels.rgb.size())};
    for (auto const& color : palette) {
        colors.push_back(toLab(color.rgb));
        result.palette.push_back(color.block);
    }
    for (int z = 0; z < pixels.height; ++z) {
        for (int x = 0; x < pixels.width; ++x) {
            auto const i = static_cast<std::size_t>(z) * pixels.width + x;
            auto const pixel = toLab(pixels.rgb[i]);
            auto distance = [&](Vec3 const& candidate) {
                auto const delta = candidate - pixel;
                return delta.dot(delta);
            };
            auto const index = std::min_element(colors.begin(), colors.end(), [&](Vec3 const& a, Vec3 const& b) {
                return distance(a) < distance(b);
            }) - colors.begin();
            result.indices[static_cast<std::size_t>(x) * pixels.height + z] = static_cast<int>(index);
            result.preview.rgb[i] = palette[static_cast<std::size_t>(index)].rgb;
        }
    }
    return result;
}

}
