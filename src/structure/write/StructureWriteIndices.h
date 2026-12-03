#pragma once
#include "structure/write/StructureWriteTypes.h"
#include <limits>
#include <stdexcept>
namespace lholo::structure::write {
// An empty secondary vector means the optional extra layer is absent.
struct WriteBlockIndices { std::vector<int> primary, secondary; };
// NBT IntArray lengths are encoded as signed 32-bit integers.
inline std::size_t writeVolume(std::array<int, 3> const& size) {
    std::size_t volume = 1;
    for (int extent : size) {
        if (extent <= 0 || volume > static_cast<std::size_t>(std::numeric_limits<int>::max()) / extent)
            throw std::length_error("Structure exceeds the native template index capacity");
        volume *= extent;
    }
    return volume;
}
// Native palette slot zero is air; absent source cells remain -1.
inline WriteBlockIndices makeWriteIndices(StructureWritePlan const& plan, bool includeSecondary = true) {
    auto const sy = plan.size[1], sz = plan.size[2];
    auto const volume = writeVolume(plan.size);
    WriteBlockIndices result{std::vector<int>(volume, -1), {}};
    auto index = [=](int x, int y, int z) { return (static_cast<std::size_t>(x) * sy + y) * sz + z; };
    if (!plan.skipAir) {
        auto fill = [&](auto first, auto last) {
            std::fill(result.primary.begin() + first, result.primary.begin() + last, 0);
        };
        for (auto const& region : plan.regions) {
            for (int x = region.minimum[0]; x < region.minimum[0] + region.size[0]; ++x) {
                for (int y = region.minimum[1]; y < region.minimum[1] + region.size[1]; ++y) {
                    auto begin = index(x, y, region.minimum[2]);
                    auto end = begin + region.size[2];
                    if (plan.coverage) plan.coverage->visitRanges(begin, end, fill);
                    else fill(begin, end);
                }
            }
        }
    }
    for (auto const& cell : plan.cells) {
        auto const id = index(cell.position[0], cell.position[1], cell.position[2]);
        result.primary[id] = cell.block >= 0 ? cell.block + 1 : cell.liquid + 1;
        if (includeSecondary && cell.block >= 0 && cell.liquid >= 0) {
            if (result.secondary.empty()) result.secondary.assign(volume, -1);
            result.secondary[id] = cell.liquid + 1;
        }
    }
    return result;
}
}
