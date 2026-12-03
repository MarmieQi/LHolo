#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace lholo::structure {

// A set bit includes explicit air. Pages follow the file's X/Y/Z linear order.
class CellCoverage {
public:
    static constexpr unsigned pageSize = 1u << 16;

    // Pages arrive in order. Only the final page may be partial.
    void appendPage(std::span<std::uint16_t const> cells, unsigned length) {
        auto& page = mPages.emplace_back();
        if (cells.empty()) return;
        if (cells.size() == length) {
            page = Full{};
            return;
        }
        unsigned runs = 1;
        for (std::size_t i = 1; i < cells.size(); ++i) runs += cells[i] != cells[i - 1] + 1;
        if (runs * sizeof(Run) < std::min(cells.size_bytes(), bitmapBytes)) {
            auto& ranges = page.emplace<std::vector<Run>>();
            ranges.reserve(runs);
            for (auto cell : cells) {
                if (ranges.empty() || ranges.back().last + 1 != cell) ranges.push_back({cell, cell});
                else ranges.back().last = cell;
            }
        } else if (cells.size_bytes() <= bitmapBytes) {
            page.emplace<std::vector<std::uint16_t>>(cells.begin(), cells.end());
        } else {
            auto& words = page.emplace<std::vector<std::uint64_t>>(pageSize / 64);
            for (auto cell : cells) words[cell / 64] |= std::uint64_t{1} << (cell % 64);
        }
    }

    bool contains(std::uint64_t index) const {
        auto const& page = mPages[index / pageSize];
        auto cell = static_cast<std::uint16_t>(index);
        if (auto words = std::get_if<Bitmap>(&page)) return ((*words)[cell / 64] >> (cell % 64)) & 1;
        if (auto cells = std::get_if<Array>(&page)) return std::binary_search(cells->begin(), cells->end(), cell);
        if (auto runs = std::get_if<Runs>(&page)) {
            auto it = firstRun(*runs, cell);
            return it != runs->end() && it->first <= cell;
        }
        return std::holds_alternative<Full>(page);
    }

    template<class Visit>
    void visitRanges(std::uint64_t begin, std::uint64_t end, Visit visit) const {
        while (begin < end) {
            auto base = begin / pageSize * pageSize;
            unsigned lo = static_cast<unsigned>(begin - base);
            unsigned hi = static_cast<unsigned>(std::min(end - base, std::uint64_t{pageSize}));
            auto const& page = mPages[begin / pageSize];
            if (std::holds_alternative<Full>(page)) {
                visit(begin, base + hi);
            } else if (auto runs = std::get_if<Runs>(&page)) {
                for (auto it = firstRun(*runs, lo); it != runs->end() && it->first < hi; ++it)
                    visit(base + std::max<unsigned>(lo, it->first), base + std::min<unsigned>(hi, it->last + 1));
            } else if (auto cells = std::get_if<Array>(&page)) {
                auto it = std::lower_bound(cells->begin(), cells->end(), lo);
                while (it != cells->end() && *it < hi) {
                    unsigned first = *it++, next = first + 1;
                    while (it != cells->end() && *it == next && next < hi) { ++it; ++next; }
                    visit(base + first, base + next);
                }
            } else if (auto words = std::get_if<Bitmap>(&page)) {
                for (unsigned word = lo / 64; word * 64 < hi; ++word) {
                    auto bits = (*words)[word];
                    unsigned first = word * 64;
                    if (lo > first) bits &= (~std::uint64_t{}) << (lo - first);
                    if (hi - first < 64) bits &= (std::uint64_t{1} << (hi - first)) - 1;
                    while (bits) {
                        auto start = std::countr_zero(bits);
                        auto stop = start + std::countr_one(bits >> start);
                        visit(base + first + start, base + first + stop);
                        bits = stop == 64 ? 0 : bits & ((~std::uint64_t{}) << stop);
                    }
                }
            }
            begin = base + hi;
        }
    }

private:
    struct Full {};
    struct Run { std::uint16_t first, last; };
    using Runs = std::vector<Run>;
    using Array = std::vector<std::uint16_t>;
    using Bitmap = std::vector<std::uint64_t>;
    static constexpr std::size_t bitmapBytes = pageSize / 8;
    static Runs::const_iterator firstRun(Runs const& runs, unsigned cell) {
        return std::lower_bound(runs.begin(), runs.end(), cell, [](Run run, unsigned value) { return run.last < value; });
    }
    std::vector<std::variant<std::monostate, Full, Runs, Array, Bitmap>> mPages;
};

} // namespace lholo::structure
