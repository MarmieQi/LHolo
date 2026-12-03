#pragma once

#include "structure/capture/CustomStructure.h"
#include <algorithm>
#include <span>
#include <unordered_map>

namespace lholo::structure::capture {

// Sorted, non-overlapping Y layers produce the same sequence of Z rows for each X.
class CustomStructureIndices {
public:
    explicit CustomStructureIndices(CustomStructure const& draft)
    : mColumnSize(std::size_t(draft.size[1]) * draft.size[2]) {
        std::unordered_map<std::string, int> ids;
        auto const depth = static_cast<std::size_t>(draft.size[2]);
        std::size_t end = 0;
        for (auto const& layer : draft.layers) {
            auto [it, added] = ids.try_emplace(layer.block, static_cast<int>(mPalette.size()));
            if (added) mPalette.push_back(layer.block);
            auto start = std::size_t(layer.y) * depth;
            if (start > end) mRuns.push_back({start, 0});
            end = (std::size_t(layer.endY) + 1) * depth;
            mRuns.push_back({end, it->second});
        }
        if (end < mColumnSize) mRuns.push_back({mColumnSize, 0});
    }

    auto const& palette() const { return mPalette; }

    void fill(std::size_t first, std::span<int> output) const {
        auto pos = first % mColumnSize;
        auto run = std::ranges::upper_bound(mRuns, pos, {}, &Run::end);
        auto const period = std::min(output.size(), mColumnSize);
        std::size_t written = 0;
        while (written < period) {
            auto length = std::min(run->end - pos, period - written);
            std::fill_n(output.begin() + written, length, run->id);
            written += length;
            pos += length;
            if (++run == mRuns.end()) { run = mRuns.begin(); pos = 0; }
        }
        // Short columns may repeat thousands of times in a single output buffer.
        while (written < output.size()) {
            auto length = std::min(written, output.size() - written);
            std::copy_n(output.begin(), length, output.begin() + written);
            written += length;
        }
    }

private:
    struct Run { std::size_t end; int id; };
    std::size_t mColumnSize;
    std::vector<Run> mRuns;
    std::vector<std::string> mPalette{"minecraft:air"};
};
}
