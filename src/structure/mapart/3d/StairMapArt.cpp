#include "structure/mapart/3d/StairMapArt.h"

#include "structure/mapart/MapArtDbs.h"
#include "structure/mapart/MapArtErrorDiffusion.h"

namespace lholo::structure::mapart {

StairMapPalette buildStairMapPalette(std::vector<MapArtMaterial> const& materials) {
    StairMapPalette palette;
    constexpr std::array brightness{180, 220, 255};
    for (auto const& material : materials) {
        for (std::size_t shade = 0; shade < brightness.size(); ++shade)
            palette.shades[shade].push_back({shadedMapRgb(material.rgb, brightness[shade]), palette.blocks.size()});
        palette.blocks.push_back(material.block);
    }
    for (auto& colors : palette.shades) {
        std::ranges::stable_sort(colors, {}, &StairMapColor::rgb);
        auto const duplicates = std::ranges::unique(colors, {}, &StairMapColor::rgb);
        colors.erase(duplicates.begin(), duplicates.end());
    }
    return palette;
}

MapArtResult makeStairMapArt(MapPixels const& pixels, StairMapPalette const& palette, int maxHeight, MapArtDither dither) {
    struct Step {
        int y{};
        std::size_t block{};
    };

    std::array<std::vector<Vec3>, 3> lab, linear;
    for (std::size_t shade = 0; shade < lab.size(); ++shade) {
        for (auto const& color : palette.shades[shade]) {
            auto const value = rgbToLinear(color.rgb);
            linear[shade].push_back(value);
            lab[shade].push_back(linearToLab(value));
        }
    }

    // Each height state is two blocks apart. Row zero is the north reference.
    int const levels = (maxHeight + 1) / 2;
    int const depth = pixels.height + 1;
    std::vector<Step> steps(static_cast<std::size_t>(pixels.width) * depth);
    std::vector<std::array<MapColorMatch, 3>> matches(pixels.height);
    std::vector<int> parents(static_cast<std::size_t>(pixels.height) * levels);
    std::vector<double> previous(levels), current(levels);
    MapArtResult result;
    result.preview = {pixels.width, pixels.height, std::vector<std::uint32_t>(pixels.rgb.size())};

    for (int x = 0; x < pixels.width; ++x) {
        std::ranges::fill(previous, 0.0);
        for (int z = 0; z < pixels.height; ++z) {
            auto const target = linearToLab(rgbToLinear(pixels.rgb[static_cast<std::size_t>(z) * pixels.width + x]));
            auto& row = matches[z];
            for (std::size_t shade = 0; shade < row.size(); ++shade)
                row[shade] = nearestMapColor(lab[shade], target);
            for (int level = 0; level < levels; ++level) {
                int best = 1;
                double cost = previous[level] + row[1].error;
                for (int shade : {0, 2}) {
                    int const north = level + 1 - shade;
                    if (north < 0 || north >= levels) continue;
                    auto const candidate = previous[north] + row[shade].error;
                    if (candidate < cost) {
                        best = shade;
                        cost = candidate;
                    }
                }
                current[level] = cost;
                parents[static_cast<std::size_t>(z) * levels + level] = best;
            }
            previous.swap(current);
        }

        int level = static_cast<int>(std::ranges::min_element(previous) - previous.begin());
        auto* column = steps.data() + static_cast<std::size_t>(x) * depth;
        for (int z = pixels.height - 1; z >= 0; --z) {
            int const shade = parents[static_cast<std::size_t>(z) * levels + level];
            auto const& color = palette.shades[shade][matches[z][shade].index];
            column[z + 1] = {2 * level, color.block};
            result.preview.rgb[static_cast<std::size_t>(z) * pixels.width + x] = color.rgb;
            level += 1 - shade;
        }
        column[0] = {2 * level, column[1].block};
    }

    if (dither != MapArtDither::None) {
        auto const initMode = dither == MapArtDither::Dbs ? MapArtDither::FloydSteinberg : dither;
        std::vector<std::uint8_t> pixelShade(dither == MapArtDither::Dbs ? pixels.rgb.size() : 0);
        std::vector<std::size_t> pixelChoice(dither == MapArtDither::Dbs ? pixels.rgb.size() : 0);
        // The solved heights define the only shade each position can reproduce.
        diffuseMapArt(pixels, initMode, [&](int x, int z, Vec3 const& target) {
            auto* column = steps.data() + static_cast<std::size_t>(x) * depth;
            auto& step = column[z + 1];
            int const shade = (step.y - column[z].y) / 2 + 1;
            auto const index = nearestMapColor(lab[shade], target).index;
            auto const& color = palette.shades[shade][index];
            step.block = color.block;
            if (z == 0) column[0].block = color.block;
            auto const flatIdx = static_cast<std::size_t>(z) * pixels.width + x;
            result.preview.rgb[flatIdx] = color.rgb;
            if (dither == MapArtDither::Dbs) {
                pixelShade[flatIdx] = static_cast<std::uint8_t>(shade);
                pixelChoice[flatIdx] = index;
            }
            return linear[shade][index];
        });
        if (dither == MapArtDither::Dbs) {
            refineMapArtDbs(
                pixels,
                [&](int x, int z) -> std::span<Vec3 const> {
                    return linear[pixelShade[static_cast<std::size_t>(z) * pixels.width + x]];
                },
                [&](int x, int z) { return pixelChoice[static_cast<std::size_t>(z) * pixels.width + x]; },
                [&](int x0, int z0, int x1, int z1) {
                    return pixelShade[static_cast<std::size_t>(z0) * pixels.width + x0]
                        == pixelShade[static_cast<std::size_t>(z1) * pixels.width + x1];
                },
                [&](int x, int z, std::size_t index) {
                    auto const flatIdx = static_cast<std::size_t>(z) * pixels.width + x;
                    int const shade = pixelShade[flatIdx];
                    pixelChoice[flatIdx] = index;
                    auto const& color = palette.shades[shade][index];
                    auto* column = steps.data() + static_cast<std::size_t>(x) * depth;
                    column[z + 1].block = color.block;
                    if (z == 0) column[0].block = color.block;
                    result.preview.rgb[flatIdx] = color.rgb;
                }
            );
        }
    }

    auto const bounds = std::ranges::minmax_element(steps, {}, &Step::y);
    int const sizeY = bounds.max->y - bounds.min->y + 1;
    result.size = {pixels.width, sizeY, depth};
    result.indices.assign(static_cast<std::size_t>(pixels.width) * sizeY * depth, -1);
    std::vector<int> paletteIndices(palette.blocks.size(), -1);
    for (std::size_t i = 0; i < steps.size(); ++i) {
        auto const& step = steps[i];
        auto& index = paletteIndices[step.block];
        if (index < 0) {
            index = static_cast<int>(result.palette.size());
            result.palette.push_back(palette.blocks[step.block]);
        }
        auto const y = step.y - bounds.min->y;
        result.indices[(i / depth * sizeY + y) * depth + i % depth] = index;
    }
    return result;
}

}
