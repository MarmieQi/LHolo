#include "MapArtTestIndices.h"
#include "structure/mapart/2d/FlatMapPalette.h"
#include "structure/mapart/3d/StairMapArt.h"
#include "structure/mapart/MapArtColorSpace.h"

#include <cmath>
#include <stdexcept>

int runStairMapArtTests() {
    using namespace lholo::structure::mapart;
    auto const palette = buildStairMapPalette({{"minecraft:white_concrete", {1.0f, 1.0f, 1.0f}}});
    if (palette.shades[0].front().rgb != 0xb4b4b4 || palette.shades[1].front().rgb != 0xdcdcdc
        || palette.shades[2].front().rgb != 0xffffff)
        throw std::runtime_error("The three shades must use Bedrock map multipliers");

    std::vector<MapArtMaterial> const materials{
        {"first", {0.5f, 0.5f, 0.5f}}, {"second", {0.502f, 0.502f, 0.502f}},
    };
    auto const groups = groupStairMapColors(materials);
    if (buildFlatMapPalette(materials).size() != 1 || groups.size() != 2
        || groups[0].rgb != 0x7f7f7f || groups[1].rgb != 0x808080)
        throw std::runtime_error("3D color groups must use base RGB even if their flat RGB matches");
    auto const colliding = buildStairMapPalette({groups[0].selectedMaterial(), groups[1].selectedMaterial()});
    if (colliding.shades[1].size() != 1 || colliding.shades[2].size() != 2)
        throw std::runtime_error("A flat RGB collision must not remove a distinct bright shade");

    auto substitutes = groupStairMapColors({
        {"first", {1.1f / 255, 1.1f / 255, 1.1f / 255}},
        {"second", {1.9f / 255, 1.9f / 255, 1.9f / 255}},
    });
    if (substitutes.size() != 1 || substitutes.front().blocks.size() != 2)
        throw std::runtime_error("Blocks with the same base RGB must remain selectable in one 3D group");
    auto& group = substitutes.front();
    group.block = "second";
    auto const& material = group.selectedMaterial();
    auto const swatches = stairMapShades(material);
    auto const changed = makeStairMapArt({1, 1, {0x010101}}, buildStairMapPalette({material}), 3);
    if (swatches[1] != 0x010101 || changed.preview.rgb.front() != swatches[1] || changed.palette.front() != "second")
        throw std::runtime_error("The selected block must supply the 3D swatches and preview RGB");

    MapPixels const image{2, 3, {0xffffff, 0xb4b4b4, 0xdcdcdc, 0xdcdcdc, 0xb4b4b4, 0xffffff}};
    auto const stairs = makeStairMapArt(image, palette, 3);
    auto const stairsIndices = mapArtTestIndices(stairs);
    if (stairs.size != std::array{2, 3, 4} || stairs.preview.rgb != image.rgb
        || stairs.palette != palette.blocks || std::ranges::count(stairsIndices, 0) != 8)
        throw std::runtime_error("Each column must realize all three shades with one extra north sample");
    for (int x = 0; x < 2; ++x) {
        auto height = [&](int z) {
            for (int y = 0; y < stairs.size[1]; ++y)
                if (stairsIndices[(x * stairs.size[1] + y) * stairs.size[2] + z] == 0) return y;
            throw std::runtime_error("Each map sample needs a surface block");
        };
        int const delta = x == 0 ? 2 : -2;
        if (height(1) - height(0) != delta || height(2) != height(1) || height(3) - height(2) != -delta)
            throw std::runtime_error("Structure indices must preserve north-to-south shades");
    }

    MapPixels const bright{kMapSide, kMapSide, std::vector<std::uint32_t>(kMapSide * kMapSide, 0xffffff)};
    auto const bounded = makeStairMapArt(bright, palette, kStairDefaultHeight);
    if (bounded.size[1] > kStairDefaultHeight || bounded.size[2] != kMapSide + 1
        || std::ranges::count(bounded.preview.rgb, 0xffffff) == 0
        || std::ranges::count(bounded.preview.rgb, 0xffffff) == static_cast<std::ptrdiff_t>(bright.rgb.size()))
        throw std::runtime_error("A long run of bright pixels must fit the height budget by changing some shades");

    auto const fullHeight = makeStairMapArt(bright, palette, kStairMaxHeight);
    if (fullHeight.size != std::array{kMapSide, 2 * kMapSide + 1, kMapSide + 1} || fullHeight.preview.rgb != bright.rgb)
        throw std::runtime_error("The maximum height must preserve a complete column of bright pixels");

    constexpr int stitchedSide = 2 * kMapSide;
    constexpr int stitchedDepth = stitchedSide + 1;
    MapPixels stitched{stitchedSide, stitchedSide, std::vector<std::uint32_t>(stitchedSide * stitchedSide, 0xdcdcdc)};
    stitched.rgb[(kMapSide - 1) * stitchedSide + kMapSide] = 0xffffff;
    stitched.rgb[kMapSide * stitchedSide + kMapSide] = 0xb4b4b4;
    auto const tiles = makeStairMapArt(stitched, palette, 3);
    auto const tilesIndices = mapArtTestIndices(tiles);
    if (tiles.size != std::array{stitchedSide, 3, stitchedDepth} || tiles.preview.rgb != stitched.rgb
        || std::ranges::count(tilesIndices, 0) != stitchedSide * stitchedDepth)
        throw std::runtime_error("A stitched stair map must have one north reference row and preserve its preview size");
    auto const seamColumn = kMapSide * 3 * stitchedDepth;
    if (tilesIndices[seamColumn + 2 * stitchedDepth + kMapSide] != 0
        || tilesIndices[seamColumn + kMapSide + 1] != 0)
        throw std::runtime_error("The first row of the southern map must shade against the preceding map");

    auto const grayPalette = buildStairMapPalette({
        {"gray_a", {0.4f, 0.4f, 0.4f}}, {"gray_b", {0.42f, 0.42f, 0.42f}},
    });
    constexpr int patchSide = 32, window = 8;
    constexpr std::uint32_t midGray = 0x5a5a5a;
    MapPixels const patch{patchSide, patchSide, std::vector<std::uint32_t>(patchSide * patchSide, midGray)};
    auto const plain = makeStairMapArt(patch, grayPalette, 3);
    auto const targetLinear = rgbToLinear(midGray).x;
    auto localError = [&](MapPixels const& preview) {
        double error = 0;
        for (int z = 0; z < patchSide; z += window) {
            for (int x = 0; x < patchSide; x += window) {
                double sum = 0;
                for (int dz = 0; dz < window; ++dz)
                    for (int dx = 0; dx < window; ++dx)
                        sum += rgbToLinear(preview.rgb[(z + dz) * patchSide + x + dx]).x;
                error += std::abs(sum / (window * window) - targetLinear);
            }
        }
        return error;
    };
    for (auto mode : {MapArtDither::FloydSteinberg, MapArtDither::Atkinson, MapArtDither::Dbs}) {
        auto const dithered = makeStairMapArt(patch, grayPalette, 3, mode);
        auto const ditheredIndices = mapArtTestIndices(dithered);
        if (dithered.size != std::array{patchSide, 1, patchSide + 1} || dithered.palette.size() != 2
            || localError(dithered.preview) >= localError(plain.preview))
            throw std::runtime_error("3D error diffusion must improve local tone without changing the solved surface");
        for (int x = 0; x < patchSide; ++x) {
            for (int z = 0; z < patchSide; ++z) {
                auto const index = ditheredIndices[x * (patchSide + 1) + z + 1];
                auto const block = dithered.palette[index];
                auto const color = grayPalette.shades[1][block == "gray_a" ? 0 : 1].rgb;
                if (color != dithered.preview.rgb[z * patchSide + x])
                    throw std::runtime_error("Dithered preview must retain the exported block's actual shade");
            }
        }
        auto const ditheredSeam = makeStairMapArt(stitched, palette, 3, mode);
        auto const ditheredSeamIndices = mapArtTestIndices(ditheredSeam);
        if (ditheredSeamIndices != tilesIndices || ditheredSeam.preview.rgb != stitched.rgb)
            throw std::runtime_error("Dithering must preserve exact palette colors and heights across tile joins");
    }
    return 0;
}
