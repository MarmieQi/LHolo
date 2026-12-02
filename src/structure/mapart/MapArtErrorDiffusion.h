#pragma once

#include "structure/mapart/MapArtColorSpace.h"
#include "structure/mapart/MapArtResult.h"

#include <algorithm>

namespace lholo::structure::mapart {

// selectColor takes the adjusted Oklab target and returns the chosen linear RGB.
template <class SelectColor>
void diffuseMapArt(MapPixels const& pixels, MapArtDither dither, SelectColor selectColor) {
    std::vector<Vec3> buffer;
    buffer.reserve(pixels.rgb.size());
    for (auto rgb : pixels.rgb)
        buffer.push_back(rgbToLinear(rgb));

    auto clamp = [](Vec3 const& value, float low, float high) {
        return Vec3{std::clamp(value.x, low, high), std::clamp(value.y, low, high), std::clamp(value.z, low, high)};
    };
    auto addError = [&](int x, int z, Vec3 const& error, float weight) {
        if (x < 0 || x >= pixels.width || z >= pixels.height) return;
        buffer[static_cast<std::size_t>(z) * pixels.width + x] += error * weight;
    };
    bool const floydSteinberg = dither == MapArtDither::FloydSteinberg;
    for (int z = 0; z < pixels.height; ++z) {
        bool const reverse = floydSteinberg && (z & 1) != 0;
        int const dir = reverse ? -1 : 1;
        int const startX = reverse ? pixels.width - 1 : 0;
        int const endX = reverse ? -1 : pixels.width;
        for (int x = startX; x != endX; x += dir) {
            auto const target = clamp(buffer[static_cast<std::size_t>(z) * pixels.width + x], 0.0f, 1.0f);
            auto const chosen = selectColor(x, z, linearToLab(target));
            auto const error = clamp(target - chosen, -0.75f, 0.75f);
            if (floydSteinberg) {
                addError(x + dir, z, error, 7.0f / 16.0f);
                addError(x - dir, z + 1, error, 3.0f / 16.0f);
                addError(x, z + 1, error, 5.0f / 16.0f);
                addError(x + dir, z + 1, error, 1.0f / 16.0f);
            } else {
                constexpr float kWeight = 1.0f / 8.0f;
                addError(x + 1, z, error, kWeight);
                addError(x + 2, z, error, kWeight);
                addError(x - 1, z + 1, error, kWeight);
                addError(x, z + 1, error, kWeight);
                addError(x + 1, z + 1, error, kWeight);
                addError(x, z + 2, error, kWeight);
            }
        }
    }
}

}
