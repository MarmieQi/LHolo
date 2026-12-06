#pragma once

#include "structure/capture/StructureCapture.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace lholo::structure::capture {

constexpr int captureChunkCoordinate(int block) {
    return block / 16 - (block % 16 < 0 ? 1 : 0);
}

constexpr std::size_t captureDestinationIndex(std::size_t index, std::array<int, 3> const& partSize,
    std::array<int, 3> const& offset, std::array<int, 3> const& size) {
    auto const x = index / (static_cast<std::size_t>(partSize[1]) * partSize[2]);
    auto const y = (index / partSize[2]) % partSize[1];
    auto const z = index % partSize[2];
    return ((x + offset[0]) * size[1] + y + offset[1]) * size[2] + z + offset[2];
}

struct CaptureChunkSlice {
    std::size_t id{};
    int chunkX{};
    int chunkZ{};
    Point min;
    Point max;
    std::array<int, 3> partSize{};
};

struct CaptureChunkGrid {
    Bounds bounds;
    std::array<int, 3> size{};
    int firstX{}, lastX{}, firstZ{}, lastZ{};
    std::vector<bool> captured;
    std::size_t done{};

    CaptureChunkGrid(Bounds bounds, std::array<int, 3> size)
        : bounds(bounds),
          size(size),
          firstX(captureChunkCoordinate(bounds.min.x)),
          lastX(captureChunkCoordinate(bounds.max.x)),
          firstZ(captureChunkCoordinate(bounds.min.z)),
          lastZ(captureChunkCoordinate(bounds.max.z)),
          captured(static_cast<std::size_t>(lastX - firstX + 1) * (lastZ - firstZ + 1)) {}

    std::size_t total() const { return captured.size(); }
    bool complete() const { return done == captured.size(); }

    void markCaptured(std::size_t id) {
        if (!captured[id]) {
            captured[id] = true;
            ++done;
        }
    }

    // Returns pending chunks within viewDistance of (feetX, feetZ), ordered nearest-first.
    std::vector<CaptureChunkSlice> candidatesNear(int feetX, int feetZ, int viewDistance) const {
        auto const cx = captureChunkCoordinate(feetX);
        auto const cz = captureChunkCoordinate(feetZ);
        auto const fromX = std::max(firstX, cx - viewDistance);
        auto const toX = std::min(lastX, cx + viewDistance);
        auto const fromZ = std::max(firstZ, cz - viewDistance);
        auto const toZ = std::min(lastZ, cz + viewDistance);
        if (fromX > toX || fromZ > toZ) return {};

        struct Candidate {
            int distSq;
            int x;
            int z;
            std::size_t id;
        };
        std::vector<Candidate> ordered;
        auto const stride = static_cast<std::size_t>(lastZ - firstZ + 1);
        for (int x = fromX; x <= toX; ++x) {
            for (int z = fromZ; z <= toZ; ++z) {
                auto const id = static_cast<std::size_t>(x - firstX) * stride + static_cast<std::size_t>(z - firstZ);
                if (captured[id]) continue;
                int const dx = x - cx;
                int const dz = z - cz;
                ordered.push_back({dx * dx + dz * dz, x, z, id});
            }
        }
        std::sort(ordered.begin(), ordered.end(), [](Candidate const& a, Candidate const& b) {
            if (a.distSq != b.distSq) return a.distSq < b.distSq;
            if (a.x != b.x) return a.x < b.x;
            return a.z < b.z;
        });

        std::vector<CaptureChunkSlice> result;
        result.reserve(ordered.size());
        for (auto const& c : ordered) {
            Point const min{std::max(bounds.min.x, c.x * 16), bounds.min.y, std::max(bounds.min.z, c.z * 16)};
            Point const max{std::min(bounds.max.x, c.x * 16 + 15), bounds.max.y, std::min(bounds.max.z, c.z * 16 + 15)};
            result.push_back({c.id, c.x, c.z, min, max, {max.x - min.x + 1, size[1], max.z - min.z + 1}});
        }
        return result;
    }

    // Returns the single nearest uncaptured chunk across the entire selection.
    std::optional<CaptureChunkSlice> nearestPending(int feetX, int feetZ) const {
        auto const cx = captureChunkCoordinate(feetX);
        auto const cz = captureChunkCoordinate(feetZ);
        auto const stride = static_cast<std::size_t>(lastZ - firstZ + 1);
        std::optional<std::size_t> bestId;
        int bestDistSq = 0, bestX = 0, bestZ = 0;
        for (int x = firstX; x <= lastX; ++x) {
            for (int z = firstZ; z <= lastZ; ++z) {
                auto const id = static_cast<std::size_t>(x - firstX) * stride + static_cast<std::size_t>(z - firstZ);
                if (captured[id]) continue;
                int const dx = x - cx;
                int const dz = z - cz;
                int const distSq = dx * dx + dz * dz;
                if (!bestId || distSq < bestDistSq || (distSq == bestDistSq && (x < bestX || (x == bestX && z < bestZ)))) {
                    bestId = id;
                    bestDistSq = distSq;
                    bestX = x;
                    bestZ = z;
                }
            }
        }
        if (!bestId) return std::nullopt;
        Point const min{std::max(bounds.min.x, bestX * 16), bounds.min.y, std::max(bounds.min.z, bestZ * 16)};
        Point const max{std::min(bounds.max.x, bestX * 16 + 15), bounds.max.y, std::min(bounds.max.z, bestZ * 16 + 15)};
        return CaptureChunkSlice{*bestId, bestX, bestZ, min, max, {max.x - min.x + 1, size[1], max.z - min.z + 1}};
    }
};

} // namespace lholo::structure::capture
