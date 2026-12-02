#include "structure/mapart/2d/FlatMapArt.h"

#include "mc/deps/core/math/Color.h"

#include <algorithm>

namespace lholo::structure::mapart {
namespace {

constexpr float kErrorClamp = 0.75f;

Vec3 linearToLab(Vec3 const& linear) {
    return mce::Color(linear.x, linear.y, linear.z, 1.0f).linearToLMS().LMSToOklab().toVec3();
}

Vec3 rgbToLinear(std::uint32_t rgb) {
    return mce::Color(rgb).sRGBToLinear().toVec3();
}

Vec3 clampUnit(Vec3 const& value) {
    return {
        std::clamp(value.x, 0.0f, 1.0f),
        std::clamp(value.y, 0.0f, 1.0f),
        std::clamp(value.z, 0.0f, 1.0f),
    };
}

Vec3 clampError(Vec3 const& value) {
    return {
        std::clamp(value.x, -kErrorClamp, kErrorClamp),
        std::clamp(value.y, -kErrorClamp, kErrorClamp),
        std::clamp(value.z, -kErrorClamp, kErrorClamp),
    };
}

} // namespace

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

    auto nearestIndex = [&](Vec3 const& lab) {
        auto distance = [&](Vec3 const& candidate) {
            auto const delta = candidate - lab;
            return delta.dot(delta);
        };
        return static_cast<std::size_t>(
            std::min_element(paletteLab.begin(), paletteLab.end(), [&](Vec3 const& a, Vec3 const& b) {
                return distance(a) < distance(b);
            }) - paletteLab.begin()
        );
    };

    if (dither == MapArtDither::None) {
        for (int z = 0; z < pixels.height; ++z) {
            for (int x = 0; x < pixels.width; ++x) {
                auto const i = static_cast<std::size_t>(z) * pixels.width + x;
                auto const index = nearestIndex(linearToLab(rgbToLinear(pixels.rgb[i])));
                result.indices[static_cast<std::size_t>(x) * pixels.height + z] = static_cast<int>(index);
                result.preview.rgb[i] = palette[index].rgb;
            }
        }
        return result;
    }

    std::vector<Vec3> buffer(pixels.rgb.size());
    for (std::size_t i = 0; i < pixels.rgb.size(); ++i)
        buffer[i] = rgbToLinear(pixels.rgb[i]);

    auto addError = [&](int nx, int nz, Vec3 const& error, float weight) {
        if (nx < 0 || nx >= pixels.width || nz < 0 || nz >= pixels.height) return;
        buffer[static_cast<std::size_t>(nz) * pixels.width + nx] += error * weight;
    };

    for (int z = 0; z < pixels.height; ++z) {
        bool const reverse = dither == MapArtDither::FloydSteinberg && (z & 1) != 0;
        int const dir = reverse ? -1 : 1;
        int const startX = reverse ? pixels.width - 1 : 0;
        int const endX = reverse ? -1 : pixels.width;
        for (int x = startX; x != endX; x += dir) {
            auto const i = static_cast<std::size_t>(z) * pixels.width + x;
            auto const target = clampUnit(buffer[i]);
            auto const index = nearestIndex(linearToLab(target));
            result.indices[static_cast<std::size_t>(x) * pixels.height + z] = static_cast<int>(index);
            result.preview.rgb[i] = palette[index].rgb;

            auto const error = clampError(target - paletteLinear[index]);
            if (dither == MapArtDither::FloydSteinberg) {
                addError(x + dir, z, error, 7.0f / 16.0f);
                addError(x - dir, z + 1, error, 3.0f / 16.0f);
                addError(x, z + 1, error, 5.0f / 16.0f);
                addError(x + dir, z + 1, error, 1.0f / 16.0f);
            } else {
                constexpr float kAtkinson = 1.0f / 8.0f;
                addError(x + 1, z, error, kAtkinson);
                addError(x + 2, z, error, kAtkinson);
                addError(x - 1, z + 1, error, kAtkinson);
                addError(x, z + 1, error, kAtkinson);
                addError(x + 1, z + 1, error, kAtkinson);
                addError(x, z + 2, error, kAtkinson);
            }
        }
    }
    return result;
}

}
