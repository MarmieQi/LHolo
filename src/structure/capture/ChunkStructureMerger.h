#pragma once

#include "structure/capture/StructureCapture.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/ListTag.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace lholo::structure::capture {

// Merges chunk-sized native StructureTemplate NBT snapshots into a single
// format-2 structure NBT without touching game threads or world objects.
class ChunkStructureMerger {
public:
    ChunkStructureMerger(Bounds bounds, std::array<int, 3> size, bool includeEntities);

    void merge(CompoundTag& source, Point const& start, std::array<int, 3> const& partSize);
    CompoundTag const& assembled();
    std::shared_ptr<CompoundTag const> assembledShared();

private:
    Bounds bounds_;
    std::array<int, 3> size_;
    bool includeEntities_;
    std::vector<int> primary_;
    std::vector<int> secondary_;
    ListTag palette_;
    ListTag entities_;
    CompoundTag positions_;
    CompoundTag root_;
    std::shared_ptr<CompoundTag> assembled_;
    std::unordered_map<std::string, int> paletteIds_;
    std::unordered_set<std::int64_t> entityIds_;
};

} // namespace lholo::structure::capture
