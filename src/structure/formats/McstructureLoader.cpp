#include "structure/formats/McstructureLoader.h"
#include "structure/formats/McstructureInput.h"
#include "structure/StructureLoader.h"

#include "ll/api/service/Bedrock.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/FloatTag.h"
#include "mc/deps/nbt/IntArrayTag.h"
#include "mc/deps/nbt/IntTag.h"
#include "mc/deps/nbt/ListTag.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/material/Material.h"
#include "mc/world/level/levelgen/structure/StructureTemplate.h"
#include "mc/world/level/levelgen/structure/StructureBlockPalette.h"

#include <unordered_map>

namespace lholo::structure::detail {
namespace {
ListTag threeInts(std::array<int, 3> values) {
    ListTag result;
    for (int value : values) result.add(std::make_unique<IntTag>(value));
    return result;
}

struct PairState {
    StructureBlock cell;
    std::uint32_t compactId{};
    bool render{}, air{}, covered{};
};

PairState classify(Block const* primary, Block const* secondary) {
    PairState state;
    for (auto block : {primary, secondary}) {
        if (!block) continue;
        if (block->isAir()) state.air = true;
        else if (block->getBlockType().mMaterial->mLiquid) state.cell.liquid = block;
        else if (!state.cell.block) state.cell.block = block;
    }
    for (auto block : {primary, secondary}) {
        if (!block || block->getTypeName() != "minecraft:bubble_column") continue;
        state.cell.block = block;
        auto other = block == primary ? secondary : primary;
        state.cell.liquid = other && !other->isAir() && other->getBlockType().mMaterial->mLiquid ? other : nullptr;
        break;
    }
    state.render = state.cell.block || state.cell.liquid;
    state.air &= !state.render;
    return state;
}

// The game upgrades the observed primary/extra index combinations using the
// file's format and palette. A representative cell per combination keeps the
// native template bounded while preserving its normalized pair of indices.
void resolvePairs(std::vector<std::uint64_t> const& keys, McstructureInput const& input,
                  StructureTemplate& native, CompoundTag& root, StructureBlocks& blocks,
                  std::unordered_map<std::uint64_t, PairState>& states) {
    auto& structure = root["structure"].get<CompoundTag>();
    ListTag layers;
    for (int layer = 0; layer < input.layers; ++layer) {
        std::vector<int> values;
        values.reserve(keys.size());
        for (auto key : keys) values.push_back(static_cast<std::int32_t>(layer ? key : key >> 32));
        if (input.listLayers) {
            auto list = std::make_unique<ListTag>();
            for (auto value : values) list->add(std::make_unique<IntTag>(value));
            layers.add(std::move(list));
        } else layers.add(std::make_unique<IntArrayTag>(std::move(values)));
    }
    structure["block_indices"] = std::move(layers);
    root["size"] = threeInts({int(keys.size()), 1, 1});
    if (!native.load(root)) throw std::runtime_error("原版 StructureTemplate 无法解析结构调色板与索引");
    auto const& data = native.mStructureTemplateData.get();
    auto palette = data.getPalette(StructureTemplateData::DEFAULT_PALETTE_NAME());
    auto const& main = data.mBlockIndices.get();
    auto const& extra = data.mExtraBlockIndices.get();
    if (!extra && std::any_of(keys.begin(), keys.end(), [](auto key) { return static_cast<std::int32_t>(key) >= 0; }))
        throw std::runtime_error("原版 StructureTemplate 未返回文件中使用的副层");
    if (!palette || main.size() != keys.size() || (extra && extra->size() != keys.size()))
        throw std::runtime_error("原版 StructureTemplate 的调色板或索引无效");
    auto resolve = [&](int id) {
        return id < 0 ? nullptr : palette->tryGetBlock(id, native.mUnknownBlockRegistry.get());
    };
    for (std::size_t i = 0; i < keys.size(); ++i) {
        auto second = extra ? (*extra)[i] : -1;
        auto state = classify(resolve(main[i]), resolve(second));
        state.covered = main[i] >= 0 || second >= 0;
        if (state.render) state.compactId = blocks.addPalette(state.cell);
        states.at(keys[i]) = std::move(state);
    }
}
}

std::shared_ptr<LoadedStructure> loadMcstructure(std::filesystem::path const& path, std::string& error) try {
    McstructureInput input(path);
    auto level = ll::service::getMultiPlayerLevel();
    if (!level) throw std::runtime_error("尚未进入世界，无法解析结构");
    auto decoded = CompoundTag::fromBinaryNbt(input.paletteNbt(), true);
    if (!decoded) throw std::runtime_error("无法解析 mcstructure 方块调色板");
    auto& palette = *decoded;
    auto count = palette["block_palette"].get<ListTag>().size();
    palette["block_position_data"] = CompoundTag{};
    CompoundTag palettes, structure, root;
    palettes["default"] = std::move(palette);
    structure["palette"] = std::move(palettes);
    structure["entities"] = ListTag{};
    root["structure"] = std::move(structure);
    root["format_version"] = input.version;
    root["structure_world_origin"] = threeInts(input.origin);

    auto loaded = std::make_shared<LoadedStructure>();
    auto [sx, sy, sz] = input.size;
    loaded->sizeX = sx;
    loaded->sizeY = sy;
    loaded->sizeZ = sz;
    loaded->volume = input.volume;
    loaded->sourceWorldOrigin = input.origin;
    loaded->paletteEntries = count;
    loaded->regions.push_back({0, 0, 0, sx, sy, sz});
    // Each retained palette entry represents at least one input cell, plus
    // possibly its entity-specific variant. Coordinate and ID each fit 32 bits.
    loaded->renderBlocks.beginCompact(sy, sz, input.volume - 1, 2ULL * input.volume);

    std::unordered_map<std::uint64_t, PairState> states;
    auto coverage = std::make_shared<CellCoverage>();
    std::vector<std::uint16_t> covered;
    std::vector<std::uint64_t> newPairs;
    std::vector<int> primary(CellCoverage::pageSize), secondary(CellCoverage::pageSize, -1);
    bool hasHoles = false;
    for (std::uint32_t start = 0; start < input.volume; start += CellCoverage::pageSize) {
        auto length = std::min(CellCoverage::pageSize, input.volume - start);
        input.readLayer(0, start, std::span(primary).first(length));
        if (input.layers == 2) input.readLayer(1, start, std::span(secondary).first(length));
        auto keyAt = [&](unsigned i) {
            return (std::uint64_t(std::uint32_t(primary[i])) << 32) | std::uint32_t(secondary[i]);
        };
        newPairs.clear();
        for (unsigned i = 0; i < length; ++i) {
            int a = primary[i], b = secondary[i];
            if (a < -1 || b < -1 || (a >= 0 && std::size_t(a) >= count) || (b >= 0 && std::size_t(b) >= count))
                throw std::runtime_error("mcstructure 方块索引超出调色板范围");
            loaded->primaryBlocks += a >= 0;
            loaded->secondaryBlocks += b >= 0;
            if (a < 0 && b < 0) continue;
            auto key = keyAt(i);
            if (states.try_emplace(key).second) newPairs.push_back(key);
        }
        if (!newPairs.empty()) {
            StructureTemplate native("lholo:projection", level->getUnknownBlockTypeRegistry());
            resolvePairs(newPairs, input, native, root, loaded->renderBlocks, states);
        }
        covered.clear();
        for (unsigned i = 0; i < length; ++i) {
            if (primary[i] < 0 && secondary[i] < 0) continue;
            auto const& state = states.at(keyAt(i));
            if (state.covered) covered.push_back(static_cast<std::uint16_t>(i));
            loaded->hasAirCells |= state.air;
            if (!state.render) continue;
            auto index = start + i;
            auto id = state.compactId;
            auto entity = input.entityNbt(index);
            if (!entity.empty()) {
                auto tag = CompoundTag::fromBinaryNbt(entity, true);
                if (!tag) throw std::runtime_error("无法解析 mcstructure 方块实体 NBT");
                auto cell = state.cell;
                cell.blockEntityNbt = std::make_shared<CompoundTag const>(std::move(*tag));
                id = loaded->renderBlocks.addPalette(std::move(cell));
            }
            loaded->renderBlocks.appendCompact(index, id);
        }
        coverage->appendPage(covered, length);
        hasHoles |= covered.size() != length;
    }
    if (hasHoles) loaded->coverage = std::move(coverage);
    loaded->renderBlocks.finishOrderedCompact();
    loaded->entities.reserve(input.actorCount());
    for (std::size_t i = 0; i < input.actorCount(); ++i) {
        auto raw = input.actorNbt(i);
        auto tag = CompoundTag::fromBinaryNbt(raw, true);
        if (!tag || !tag->contains("Pos", Tag::List)) continue;
        auto const& posList = tag->at("Pos").get<ListTag>();
        if (posList.size() != 3 || posList[0].getId() != Tag::Float
            || posList[1].getId() != Tag::Float || posList[2].getId() != Tag::Float)
            continue;
        std::array<float, 3> const localPos{
            posList[0].get<FloatTag>().data - static_cast<float>(input.origin[0]),
            posList[1].get<FloatTag>().data - static_cast<float>(input.origin[1]),
            posList[2].get<FloatTag>().data - static_cast<float>(input.origin[2]),
        };
        loaded->entities.push_back({localPos, tag->toBinaryNbt()});
    }
    return loaded;
} catch (std::exception const& e) {
    error = e.what();
    return {};
}
} // namespace lholo::structure::detail
