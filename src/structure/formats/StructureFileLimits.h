#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace lholo::structure {
inline constexpr std::size_t kMaximumLitematicFileSize = 512ull * 1024 * 1024;
// An NBT IntArray stores its element count as a signed 32-bit integer.
inline constexpr auto kMaximumMcstructureCells = std::numeric_limits<std::int32_t>::max();

inline std::optional<std::int32_t> mcstructureVolume(std::array<int, 3> const& size) {
    std::int32_t volume = 1;
    for (int extent : size) {
        if (extent <= 0 || volume > kMaximumMcstructureCells / extent) return {};
        volume *= extent;
    }
    return volume;
}
}
