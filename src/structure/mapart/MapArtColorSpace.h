#pragma once

#include "mc/deps/core/math/Color.h"

#include <cstdint>
#include <limits>
#include <span>

namespace lholo::structure::mapart {

inline Vec3 linearToLab(Vec3 const& linear) {
    return mce::Color(linear.x, linear.y, linear.z, 1.0f).linearToLMS().LMSToOklab().toVec3();
}

inline Vec3 rgbToLinear(std::uint32_t rgb) {
    return mce::Color(rgb).sRGBToLinear().toVec3();
}

struct MapColorMatch {
    std::size_t index{};
    double error{std::numeric_limits<double>::infinity()};
};

inline MapColorMatch nearestMapColor(std::span<Vec3 const> palette, Vec3 const& target) {
    MapColorMatch best;
    for (std::size_t i = 0; i < palette.size(); ++i) {
        auto const delta = palette[i] - target;
        auto const error = delta.dot(delta);
        if (error < best.error) best = {i, error};
    }
    return best;
}

}
