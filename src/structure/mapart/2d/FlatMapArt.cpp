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
    result.size = {kMapSide, 1, kMapSide};
    result.indices.resize(pixels.size());
    for (auto const& color : palette) {
        colors.push_back(toLab(color.rgb));
        result.palette.push_back(color.block);
    }
    for (int z = 0; z < kMapSide; ++z) {
        for (int x = 0; x < kMapSide; ++x) {
            auto const i = z * kMapSide + x;
            auto const pixel = toLab(pixels[i]);
            auto distance = [&](Vec3 const& candidate) {
                auto const delta = candidate - pixel;
                return delta.dot(delta);
            };
            auto const index = std::min_element(colors.begin(), colors.end(), [&](Vec3 const& a, Vec3 const& b) {
                return distance(a) < distance(b);
            }) - colors.begin();
            result.indices[x * kMapSide + z] = static_cast<int>(index);
        }
    }
    return result;
}

}
