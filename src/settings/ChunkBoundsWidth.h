#pragma once

namespace lholo::settings {

inline constexpr int kDefaultChunkBoundsWidth = 1;

constexpr bool isChunkBoundsWidth(int width) {
    return width == 1 || width == 3 || width == 4;
}

} // namespace lholo::settings
