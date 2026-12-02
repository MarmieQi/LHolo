#pragma once

#include "structure/mapart/MapArtColorSpace.h"
#include "structure/mapart/MapArtResult.h"

#include <algorithm>
#include <array>
#include <span>
#include <utility>
#include <vector>

namespace lholo::structure::mapart {
namespace detail {

// Linear opponent color space (Rec.709 luminance + red-green & yellow-blue chrominance).
// Linearity preserves exact optical mixing under spatial HVS filtering.
inline Vec3 linearRgbToOpponent(Vec3 const& rgb) {
    float const y = 0.2126f * rgb.x + 0.7152f * rgb.y + 0.0722f * rgb.z;
    float const rg = rgb.x - rgb.y;
    float const yb = 0.5f * (rgb.x + rgb.y) - rgb.z;
    return {y, rg, yb};
}

inline float weightedDot(Vec3 const& a, Vec3 const& b) {
    constexpr float kWeightY = 1.0f;
    constexpr float kWeightRg = 0.35f;
    constexpr float kWeightYb = 0.20f;
    return kWeightY * a.x * b.x + kWeightRg * a.y * b.y + kWeightYb * a.z * b.z;
}

// Autocorrelation c_pp = h * h of the separable 3x3 HVS filter h = [1, 2, 1]/4.
// Exact separable 5x5 kernel [1, 4, 6, 4, 1]/16 x [1, 4, 6, 4, 1]/16.
constexpr std::array<float, 5> kDbsCpp1D{1.0f / 16.0f, 4.0f / 16.0f, 6.0f / 16.0f, 4.0f / 16.0f, 1.0f / 16.0f};
constexpr float kDbsCpp00 = (6.0f / 16.0f) * (6.0f / 16.0f);

} // namespace detail

// Incremental Color Direct Binary Search (Allebach et al.) over an already-initialized halftone.
// - paletteOf(x, z): returns std::span<Vec3 const> of allowed linear RGB colors at (x, z)
// - choiceAt(x, z): returns std::size_t current palette index at (x, z)
// - sameGroup(x0, z0, x1, z1): returns true if (x0, z0) and (x1, z1) share the same palette
// - setChoice(x, z, index): commits an accepted palette index at (x, z)
template <class PaletteOf, class ChoiceAt, class SameGroup, class SetChoice>
void refineMapArtDbs(
    MapPixels const& pixels,
    PaletteOf paletteOf,
    ChoiceAt choiceAt,
    SameGroup sameGroup,
    SetChoice setChoice,
    int maxPasses = 5
) {
    int const width = pixels.width;
    int const height = pixels.height;
    auto const count = static_cast<std::size_t>(width) * height;
    if (count == 0) return;

    // Initial error e = g - f in linear opponent space.
    std::vector<Vec3> err(count);
    for (int z = 0; z < height; ++z) {
        for (int x = 0; x < width; ++x) {
            auto const idx = static_cast<std::size_t>(z) * width + x;
            auto const target = detail::linearRgbToOpponent(rgbToLinear(pixels.rgb[idx]));
            auto const chosen = detail::linearRgbToOpponent(paletteOf(x, z)[choiceAt(x, z)]);
            err[idx] = chosen - target;
        }
    }

    // Cross-correlation c_pe = c_pp * (g - f) via separable 5-tap convolution.
    std::vector<Vec3> temp(count), cpe(count);
    for (int z = 0; z < height; ++z) {
        auto const row = static_cast<std::size_t>(z) * width;
        for (int x = 0; x < width; ++x) {
            Vec3 sum{};
            for (int dx = -2; dx <= 2; ++dx) {
                int const sx = std::clamp(x + dx, 0, width - 1);
                sum += err[row + static_cast<std::size_t>(sx)] * detail::kDbsCpp1D[static_cast<std::size_t>(dx + 2)];
            }
            temp[row + static_cast<std::size_t>(x)] = sum;
        }
    }
    for (int z = 0; z < height; ++z) {
        auto const row = static_cast<std::size_t>(z) * width;
        for (int x = 0; x < width; ++x) {
            Vec3 sum{};
            for (int dz = -2; dz <= 2; ++dz) {
                int const sz = std::clamp(z + dz, 0, height - 1);
                sum += temp[static_cast<std::size_t>(sz) * width + static_cast<std::size_t>(x)]
                    * detail::kDbsCpp1D[static_cast<std::size_t>(dz + 2)];
            }
            cpe[row + static_cast<std::size_t>(x)] = sum;
        }
    }

    auto updateCpe = [&](int cx, int cz, Vec3 const& delta) {
        int const z0 = std::max(0, cz - 2);
        int const z1 = std::min(height - 1, cz + 2);
        int const x0 = std::max(0, cx - 2);
        int const x1 = std::min(width - 1, cx + 2);
        for (int z = z0; z <= z1; ++z) {
            float const wz = detail::kDbsCpp1D[static_cast<std::size_t>(z - cz + 2)];
            auto const row = static_cast<std::size_t>(z) * width;
            for (int x = x0; x <= x1; ++x) {
                float const w = wz * detail::kDbsCpp1D[static_cast<std::size_t>(x - cx + 2)];
                cpe[row + static_cast<std::size_t>(x)] += delta * w;
            }
        }
    };

    constexpr std::array<std::pair<int, int>, 8> kNeighbors{{
        {-1, -1}, {0, -1}, {1, -1},
        {-1,  0},          {1,  0},
        {-1,  1}, {0,  1}, {1,  1},
    }};
    constexpr float kEpsilon = -1e-7f;

    for (int pass = 0; pass < maxPasses; ++pass) {
        std::size_t accepted{};
        for (int z = 0; z < height; ++z) {
            for (int x = 0; x < width; ++x) {
                auto const palette = paletteOf(x, z);
                if (palette.size() <= 1) continue;
                auto const curIdx = choiceAt(x, z);
                auto const curOpp = detail::linearRgbToOpponent(palette[curIdx]);
                auto const& cpe0 = cpe[static_cast<std::size_t>(z) * width + x];

                float bestDeltaE = kEpsilon;
                bool bestIsSwap = false;
                std::size_t bestToggleIdx = curIdx;
                int bestSwapX = x, bestSwapZ = z;
                Vec3 bestDelta{};

                // Evaluate all palette toggles in O(1) per color.
                for (std::size_t cand = 0; cand < palette.size(); ++cand) {
                    if (cand == curIdx) continue;
                    auto const delta = detail::linearRgbToOpponent(palette[cand]) - curOpp;
                    float const dE = detail::weightedDot(delta, delta) * detail::kDbsCpp00
                        + 2.0f * detail::weightedDot(delta, cpe0);
                    if (dE < bestDeltaE) {
                        bestDeltaE = dE;
                        bestIsSwap = false;
                        bestToggleIdx = cand;
                        bestDelta = delta;
                    }
                }

                // Evaluate swaps with 8-connected neighbors in the same palette group.
                for (auto const [dx, dz] : kNeighbors) {
                    int const nx = x + dx, nz = z + dz;
                    if (nx < 0 || nx >= width || nz < 0 || nz >= height) continue;
                    if (!sameGroup(x, z, nx, nz)) continue;
                    auto const nbrIdx = choiceAt(nx, nz);
                    if (nbrIdx == curIdx) continue;
                    auto const delta = detail::linearRgbToOpponent(palette[nbrIdx]) - curOpp;
                    float const cppOff = detail::kDbsCpp1D[static_cast<std::size_t>(dx + 2)]
                        * detail::kDbsCpp1D[static_cast<std::size_t>(dz + 2)];
                    auto const& cpe1 = cpe[static_cast<std::size_t>(nz) * width + nx];
                    float const dE = 2.0f * detail::weightedDot(delta, delta) * (detail::kDbsCpp00 - cppOff)
                        + 2.0f * detail::weightedDot(delta, cpe0 - cpe1);
                    if (dE < bestDeltaE) {
                        bestDeltaE = dE;
                        bestIsSwap = true;
                        bestSwapX = nx;
                        bestSwapZ = nz;
                        bestDelta = delta;
                    }
                }

                if (bestDeltaE < kEpsilon) {
                    ++accepted;
                    if (bestIsSwap) {
                        auto const nbrIdx = choiceAt(bestSwapX, bestSwapZ);
                        setChoice(x, z, nbrIdx);
                        setChoice(bestSwapX, bestSwapZ, curIdx);
                        updateCpe(x, z, bestDelta);
                        updateCpe(bestSwapX, bestSwapZ, bestDelta * -1.0f);
                    } else {
                        setChoice(x, z, bestToggleIdx);
                        updateCpe(x, z, bestDelta);
                    }
                }
            }
        }
        if (accepted == 0) break;
    }
}

} // namespace lholo::structure::mapart
