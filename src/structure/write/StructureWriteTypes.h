#pragma once
#include "structure/CellCoverage.h"
#include <memory>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace lholo::structure::write {
inline int chunkCoordinate(int value) { return value / 16 - (value % 16 < 0); }
enum class WriteMode { LocalWorld, ServerCommands };
enum class WriteResult { None, Complete, NoLocalWorld, NoCommandWorld, CommandUnsupported, ContextChanged, NoSelection, UnmappedBlocks, RegionNotLoaded, HeightLimit, CoordinateLimit, TemplateFailed, Failed };
enum class WriteState { Idle, Running, WaitingChunks, WaitingDimension, Paused, Unknown, Complete, Cancelled };
struct WriteProgress {
    WriteState state{WriteState::Idle};
    bool active{}, canResume{};
    std::uint64_t done{}, total{};
    std::string error;
    std::uint64_t failedSkipped{};
    bool operator==(WriteProgress const&) const = default;
};
struct WriteCompletion { WriteResult result; std::string detail; };
struct WriteTarget {
    std::array<int, 3> position{};
    int dimension{}, rotation{}, mirror{};
};
// Transport data owns its NBT bytes. No client registry/Level pointers cross threads.
struct WriteCell {
    std::array<int, 3> position{};
    int block{-1}, liquid{-1};
    std::string blockEntityNbt;
};
struct WriteEntity {
    std::array<float, 3> localPos{};
    std::string nbt;
};
struct WriteRegion { std::array<int, 3> minimum{}, size{}; };
struct StructureWritePlan {
    WriteTarget target;
    std::array<int, 3> size{};
    std::array<int, 3> sourceWorldOrigin{};
    std::vector<WriteRegion> regions;
    std::shared_ptr<CellCoverage const> coverage;
    std::vector<std::string> palette;
    std::vector<WriteCell> cells;
    std::vector<WriteEntity> entities;
    bool skipAir{};
};
}
