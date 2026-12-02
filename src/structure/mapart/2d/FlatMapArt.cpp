#include "structure/mapart/2d/FlatMapArt.h"

#include "structure/mapart/MapArtDbs.h"
#include "structure/mapart/MapArtErrorDiffusion.h"

namespace lholo::structure::mapart {

MapArtResult makeFlatMapArt(MapPixels const& pixels, FlatMapPalette const& palette, MapArtDither dither) {
    std::vector<Vec3> paletteLinear;
    std::vector<Vec3> paletteLab;
    paletteLinear.reserve(palette.size());
    paletteLab.reserve(palette.size());

    MapArtResult result;
    result.size = {pixels.width, 1, pixels.height};
    result.indices.resize(pixels.rgb.size());
    result.preview = {pixels.width, pixels.height, std::vector<std::uint32_t>(pixels.rgb.size())};
    result.palette.reserve(palette.size());
    for (auto const& color : palette) {
        auto const linear = rgbToLinear(color.rgb);
        paletteLinear.push_back(linear);
        paletteLab.push_back(linearToLab(linear));
        result.palette.push_back(color.block);
    }

    auto selectColor = [&](int x, int z, Vec3 const& target) {
        auto const index = nearestMapColor(paletteLab, target).index;
        result.indices[static_cast<std::size_t>(x) * pixels.height + z] = static_cast<int>(index);
        result.preview.rgb[static_cast<std::size_t>(z) * pixels.width + x] = palette[index].rgb;
        return paletteLinear[index];
    };
    if (dither == MapArtDither::Dbs) {
        diffuseMapArt(pixels, MapArtDither::FloydSteinberg, selectColor);
        refineMapArtDbs(
            pixels,
            [&](int, int) -> std::span<Vec3 const> { return paletteLinear; },
            [&](int x, int z) { return static_cast<std::size_t>(result.indices[static_cast<std::size_t>(x) * pixels.height + z]); },
            [](int, int, int, int) { return true; },
            [&](int x, int z, std::size_t index) {
                result.indices[static_cast<std::size_t>(x) * pixels.height + z] = static_cast<int>(index);
                result.preview.rgb[static_cast<std::size_t>(z) * pixels.width + x] = palette[index].rgb;
            }
        );
    } else if (dither != MapArtDither::None) {
        diffuseMapArt(pixels, dither, selectColor);
    } else {
        for (int z = 0; z < pixels.height; ++z)
            for (int x = 0; x < pixels.width; ++x)
                selectColor(x, z, linearToLab(rgbToLinear(pixels.rgb[static_cast<std::size_t>(z) * pixels.width + x])));
    }
    return result;
}

}
