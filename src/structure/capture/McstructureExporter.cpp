#include "structure/capture/McstructureExporter.h"
#include "structure/capture/CustomStructureIndices.h"
#include "structure/formats/StructureFileLimits.h"
#include "structure/formats/McstructureExportWriter.h"

#include "mc/deps/core/file/Path.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/deps/nbt/ListTag.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/levelgen/structure/StructureManager.h"
#include "mc/world/level/levelgen/structure/StructureTemplate.h"

namespace lholo::structure::capture {

namespace {
std::optional<McstructureExportWriter> writer;
}

void finishMcstructureExports() { writer.reset(); }

bool exportMcstructure(StructureTemplate const& structure, std::filesystem::path const& output) {
    return StructureManager::exportStructure(structure, Core::Path{output});
}

std::future<bool> startIndexedMcstructureExport(
    std::array<int, 3> const& size, std::span<std::string const> blockIds, FillStructureIndices fill,
    std::filesystem::path const& output
) try {
    auto const volume = mcstructureVolume(size);
    if (!volume) return {};
    ListTag blocks;
    for (auto const& id : blockIds) {
        auto block = Block::tryGetFromRegistry(HashedString{id});
        if (!block || block->getTypeName() != id) return {};
        blocks.add(std::make_unique<CompoundTag>(block->mSerializationId.get()));
    }
    CompoundTag palette;
    palette["block_palette"] = std::move(blocks);
    palette["block_position_data"] = CompoundTag{};
    CompoundTag palettes;
    palettes["default"] = std::move(palette);
    CompoundTag structure;
    structure["entities"] = ListTag{};
    structure["palette"] = std::move(palettes);

    ListTag dimensions, origin;
    for (int extent : size) {
        dimensions.add(std::make_unique<IntTag>(extent));
        origin.add(std::make_unique<IntTag>(0));
    }
    CompoundTag root;
    root["format_version"] = 2;
    root["size"] = std::move(dimensions);
    root["structure_world_origin"] = std::move(origin);
    if (!writer) writer.emplace();
    return writer->submit(output, root.toBinaryNbt(), structure.toBinaryNbt(), *volume, std::move(fill));
} catch (std::exception const&) {
    return {};
}

std::future<bool> startCustomMcstructureExport(CustomStructure const& draft, std::filesystem::path const& output) try {
    auto indices = std::make_shared<CustomStructureIndices const>(draft);
    return startIndexedMcstructureExport(draft.size, indices->palette(), [indices](auto first, auto chunk) {
        indices->fill(first, chunk);
    }, output);
} catch (std::exception const&) {
    return {};
}

} // namespace lholo::structure::capture
