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
    if (result.size != std::array{kMapSide, 1, kMapSide} || result.indices.size() != image.rgb.size()
        || result.palette.size() != 2)
        throw std::runtime_error("Flat map art must generate one 128 by 128 block layer");
    if (result.indices[x * kMapSide + z] != 1 || result.indices[z * kMapSide + x] != 0)
        throw std::runtime_error("Exported X/Z indices must use the closest colors in the correct order");

    MapPixels wide{kMapSide * 2, kMapSide, std::vector<std::uint32_t>(kMapSide * 2 * kMapSide, 0xb12121)};
    wide.rgb[z * wide.width + (kMapSide + x)] = 0x2424b4;
    auto const wideResult = makeFlatMapArt(wide, palette);
    if (wideResult.size != std::array{kMapSide * 2, 1, kMapSide} || wideResult.indices.size() != wide.rgb.size()
        || wideResult.indices[(kMapSide + x) * kMapSide + z] != 1
        || wideResult.preview.width != kMapSide * 2 || wideResult.preview.height != kMapSide
        || wideResult.preview.rgb[z * wide.width + (kMapSide + x)] != 0x2020b0)
        throw std::runtime_error("Multi-map flat art must preserve width, X/Z index order, and preview colors");

    auto const previewPng = encodeMapArtPreview(wideResult.preview);
    if (previewPng.size() < 8 || previewPng[0] != '\x89' || previewPng[1] != 'P' || previewPng[2] != 'N' || previewPng[3] != 'G')
        throw std::runtime_error("Encoded map art preview must be a valid PNG");

    FlatMapPalette const bwPalette{{"minecraft:black_concrete", 0x000000}, {"minecraft:white_concrete", 0xffffff}};
    MapPixels midGray{16, 16, std::vector<std::uint32_t>(16 * 16, 0xbcbcbc)};
    for (auto const mode : {MapArtDither::FloydSteinberg, MapArtDither::Atkinson}) {
        auto const dithered = makeFlatMapArt(midGray, bwPalette, mode);
        auto const blacks = std::ranges::count(dithered.indices, 0);
        auto const whites = std::ranges::count(dithered.indices, 1);
        if (blacks == 0 || whites == 0)
            throw std::runtime_error("Error diffusion dithering must mix palette colors for mid-tones");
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
