#include "structure/capture/McstructureExporter.h"
#include "structure/capture/CaptureBounds.h"

#include "mc/deps/core/file/Path.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/deps/nbt/IntArrayTag.h"
#include "mc/deps/nbt/ListTag.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/levelgen/structure/StructureManager.h"
#include "mc/world/level/levelgen/structure/StructureTemplate.h"
#include <fstream>
#include <unordered_map>

namespace lholo::structure::capture {

bool exportMcstructure(StructureTemplate const& structure, std::filesystem::path const& output) {
    return StructureManager::exportStructure(structure, Core::Path{output});
}

bool exportIndexedMcstructure(
    std::array<int, 3> const& size, std::span<std::string const> blockIds, std::vector<int> indices,
    std::filesystem::path const& output
) try {
    auto const volume = customStructureVolume(size);
    if (!volume || static_cast<std::size_t>(*volume) != indices.size()) return false;
    ListTag blocks;
    for (auto const& id : blockIds) {
        auto block = Block::tryGetFromRegistry(HashedString{id});
        if (!block || block->getTypeName() != id) return false;
        blocks.add(std::make_unique<CompoundTag>(block->mSerializationId.get()));
    }
    ListTag layers;
    layers.add(std::make_unique<IntArrayTag>(std::move(indices)));
    CompoundTag palette;
    palette["block_palette"] = std::move(blocks);
    palette["block_position_data"] = CompoundTag{};
    CompoundTag palettes;
    palettes["default"] = std::move(palette);
    CompoundTag structure;
    structure["block_indices"] = std::move(layers);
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
    root["structure"] = std::move(structure);
    auto const bytes = root.toBinaryNbt();
    if (bytes.size() > kMaximumMcstructureFileSize) return false;
    std::ofstream file(output, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    file.close();
    return static_cast<bool>(file);
} catch (std::exception const&) {
    return false;
}

bool exportCustomMcstructure(CustomStructure const& draft, std::filesystem::path const& output) try {
    auto const volume = customStructureVolume(draft.size);
    if (!volume) return false;
    std::vector<std::string> blocks{"minecraft:air"};
    std::unordered_map<std::string, int> paletteIndices;
    for (auto const& layer : draft.layers)
        if (paletteIndices.try_emplace(layer.block, static_cast<int>(blocks.size())).second)
            blocks.push_back(layer.block);

    std::vector<int> indices(*volume, 0);
    for (auto const& layer : draft.layers)
        fillCustomLayers(indices, draft.size, layer, paletteIndices.at(layer.block));
    return exportIndexedMcstructure(draft.size, blocks, std::move(indices), output);
} catch (std::exception const&) {
    return false;
}

} // namespace lholo::structure::capture
