#include "MapArtTestIndices.h"
#include "structure/mapart/2d/FlatMapArt.h"
#include "structure/mapart/MapArtImage.h"
#include "structure/mapart/MapArtPaletteStore.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>

int runFlatMapArtTests() {
    using namespace lholo::structure::mapart;
    constexpr int x = 3, z = 11;
    FlatMapPalette const palette{{"minecraft:red_concrete", 0xb02020}, {"minecraft:blue_concrete", 0x2020b0}};
    MapPixels image{kMapSide, kMapSide, std::vector<std::uint32_t>(kMapSide * kMapSide, 0xb12121)};
    image.rgb[z * kMapSide + x] = 0x2424b4;

    auto const result = makeFlatMapArt(image, palette);
    auto const resultIndices = mapArtTestIndices(result);
    if (result.size != std::array{kMapSide, 1, kMapSide} || resultIndices.size() != image.rgb.size()
        || result.palette.size() != 2)
        throw std::runtime_error("Flat map art must generate one 128 by 128 block layer");
    if (resultIndices[x * kMapSide + z] != 1 || resultIndices[z * kMapSide + x] != 0)
        throw std::runtime_error("Exported X/Z indices must use the closest colors in the correct order");

    MapPixels wide{kMapSide * 2, kMapSide, std::vector<std::uint32_t>(kMapSide * 2 * kMapSide, 0xb12121)};
    wide.rgb[z * wide.width + (kMapSide + x)] = 0x2424b4;
    auto const wideResult = makeFlatMapArt(wide, palette);
    auto const wideResultIndices = mapArtTestIndices(wideResult);
    if (wideResult.size != std::array{kMapSide * 2, 1, kMapSide} || wideResultIndices.size() != wide.rgb.size()
        || wideResultIndices[(kMapSide + x) * kMapSide + z] != 1
        || wideResult.preview.width != kMapSide * 2 || wideResult.preview.height != kMapSide
        || wideResult.preview.rgb[z * wide.width + (kMapSide + x)] != 0x2020b0)
        throw std::runtime_error("Multi-map flat art must preserve width, X/Z index order, and preview colors");

    auto const previewPng = encodeMapArtPreview(wideResult.preview);
    if (previewPng.size() < 8 || previewPng[0] != '\x89' || previewPng[1] != 'P' || previewPng[2] != 'N' || previewPng[3] != 'G')
        throw std::runtime_error("Encoded map art preview must be a valid PNG");

    FlatMapPalette const bwPalette{{"minecraft:black_concrete", 0x000000}, {"minecraft:white_concrete", 0xffffff}};
    MapPixels midGray{16, 16, std::vector<std::uint32_t>(16 * 16, 0xbcbcbc)};
    for (auto const mode : {MapArtDither::FloydSteinberg, MapArtDither::Atkinson, MapArtDither::Dbs}) {
        auto const dithered = makeFlatMapArt(midGray, bwPalette, mode);
        auto const ditheredIndices = mapArtTestIndices(dithered);
        auto const blacks = std::ranges::count(ditheredIndices, 0);
        auto const whites = std::ranges::count(ditheredIndices, 1);
        if (blacks == 0 || whites == 0)
            throw std::runtime_error("Dithering must mix palette colors for mid-tones");
    }

    auto rgba = std::make_shared<unsigned char[]>(1 * 3 * 4);
    unsigned char const stripes[]{255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255};
    std::copy_n(stripes, std::size(stripes), rgba.get());
    for (auto const& source : {MapArtImage{1, 3, rgba}, MapArtImage{3, 1, rgba}}) {
        auto const horizontal = source.width > source.height;
        if (cropMapArtImage(source, {0, 0, 1, 1}, kMapSide, kMapSide).rgb.front() != 0xff0000
            || cropMapArtImage(source, {horizontal ? 1 : 0, horizontal ? 0 : 1, 1, 1}, kMapSide, kMapSide).rgb.front() != 0x00ff00
            || cropMapArtImage(source, {horizontal ? 2 : 0, horizontal ? 0 : 2, 1, 1}, kMapSide, kMapSide).rgb.back() != 0x0000ff)
            throw std::runtime_error("Dragging the crop selects the correct source pixels along both axes");
    }

    auto stripeRgba = std::make_shared<unsigned char[]>(16 * 16 * 4);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
            unsigned char const v = (x == 6 || x == 7) ? 0 : 255;
            auto* p = stripeRgba.get() + (y * 16 + x) * 4;
            p[0] = p[1] = p[2] = v;
            p[3] = 255;
        }
    MapArtImage const stripeImg{16, 16, stripeRgba};
    auto const areaOut = cropMapArtImage(stripeImg, {0, 0, 16, 16}, 4, 4, MapArtResample::Area);
    auto const perceptualOut = cropMapArtImage(stripeImg, {0, 0, 16, 16}, 4, 4, MapArtResample::Perceptual);
    auto const nearestOut = cropMapArtImage(stripeImg, {0, 0, 16, 16}, 4, 4, MapArtResample::Nearest);
    if ((perceptualOut.rgb[1] & 0xffu) >= (areaOut.rgb[1] & 0xffu))
        throw std::runtime_error("Perceptual downscaling must preserve stronger thin-stripe contrast than Area");
    if (nearestOut.rgb[1] != 0x000000 && nearestOut.rgb[1] != 0xffffff)
        throw std::runtime_error("Nearest resampling must pick exact unblended source colors");
    auto solidRgba = std::make_shared<unsigned char[]>(8 * 8 * 4);
    for (int i = 0; i < 64; ++i) {
        solidRgba[i * 4 + 0] = 80; solidRgba[i * 4 + 1] = 140; solidRgba[i * 4 + 2] = 200; solidRgba[i * 4 + 3] = 255;
    }
    auto const solidPerceptual = cropMapArtImage({8, 8, solidRgba}, {0, 0, 8, 8}, 4, 4, MapArtResample::Perceptual);
    if (solidPerceptual.rgb.front() != 0x508cc8)
        throw std::runtime_error("Perceptual downscaling must leave uniform colors unchanged");

    auto const built = buildFlatMapPalette({
        {"minecraft:white_concrete", {1.0f, 1.0f, 1.0f}},
        {"minecraft:white_wool", {1.0f, 1.0f, 1.0f}},
    });
    if (built.size() != 1 || built.front().blocks.size() != 2 || built.front().rgb != 0xdcdcdc
        || built.front().baseRgb != 0xffffff || shadedMapRgb(built.front().rawRgb, 180) != 0xb4b4b4)
        throw std::runtime_error("Built flat palette must group substitutes and preserve raw RGB for 3D shades");

    auto const tempDir = std::filesystem::temp_directory_path() / "lholo_palette_store_tests";
    std::filesystem::remove_all(tempDir);
    auto const configPath = tempDir / "palette.json";
    if (!loadPaletteConfig(configPath).blocks.empty())
        throw std::runtime_error("Missing palette config must load as empty");

    PaletteConfig saved;
    saved.blocks[0x5CDBD5] = "minecraft:prismarine_bricks";
    saved.blocks[0x707070] = "minecraft:cobblestone";
    saved.disabled.insert(0x00D93A);
    savePaletteConfig(configPath, saved);
    if (loadPaletteConfig(configPath) != saved)
        throw std::runtime_error("Saved palette config must round-trip by base RGB");

    saved.blocks.erase(0x707070);
    saved.disabled.clear();
    savePaletteConfig(configPath, saved);
    if (loadPaletteConfig(configPath) != saved)
        throw std::runtime_error("Updating palette config must remove cleared defaults");

    {
        std::ofstream bad(configPath, std::ios::binary | std::ios::trunc);
        bad << R"({"version": 99, "blocks": {}})";
    }
    bool rejected{};
    try {
        (void)loadPaletteConfig(configPath);
    } catch (std::invalid_argument const&) {
        rejected = true;
    }
    std::filesystem::remove_all(tempDir);
    if (!rejected) throw std::runtime_error("Unsupported palette config version must be rejected");
    return 0;
}
