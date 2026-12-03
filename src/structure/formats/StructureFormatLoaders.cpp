// LHolo - Client-side projection renderer for Minecraft Bedrock Windows
// Copyright (C) 2026  MarmieQi
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

#include "structure/formats/StructureFormatLoaders.h"
#include "structure/formats/LitematicNbt.h"
#include "structure/formats/LitematicInput.h"
#include "structure/formats/McstructureLoader.h"
#include "structure/formats/StructureFileLimits.h"
#include "structure/StructureLoader.h"
#include "block/BlockPlacementRules.h"
#include "structure/java_to_bedrock/JavaBlockEntityToBedrock.h"
#include "structure/java_to_bedrock/JavaToBedrock.h"

#include <algorithm>
#include <array>
#include "structure/StructureGeneration.h"
#include <bit>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>


#include "ll/api/service/Bedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/block/actor/BlockActorType.h"
#include "mc/world/level/block/registry/BlockTypeRegistry.h"
#include "mc/world/level/material/Material.h"
#include "mc/world/level/Level.h"

namespace lholo::structure::detail {
namespace {

void assignMaterialIndices(LoadedStructure& loaded) {
    std::map<std::string, std::uint64_t> bodyCounts;
    std::map<std::string, std::uint64_t> liquidCounts;
    std::unordered_map<Block const*, std::string> cachedKeys;
    std::string const emptyKey;
    auto const keyFor = [&](Block const* value) -> std::string const& {
        if (!value) return emptyKey;
        return cachedKeys.try_emplace(value, block::materialKey(value->getTypeName()))
            .first->second;
    };
    loaded.renderBlocks.forEachCountedValue([&](auto const& entry, std::uint64_t count) {
        auto const& body = keyFor(entry.block);
        auto const& liquid = keyFor(entry.liquid);
        if (!body.empty()) bodyCounts[body] += count;
        if (!liquid.empty()) liquidCounts[liquid] += count;
    });
    auto sortedKeys = [](auto const& counts) {
        std::vector<std::string> keys;
        for (auto const& [key, count] : counts) {
            (void)count;
            keys.push_back(key);
        }
        std::sort(keys.begin(), keys.end(), [&](auto const& left, auto const& right) {
            if (counts.at(left) != counts.at(right)) return counts.at(left) > counts.at(right);
            return left < right;
        });
        return keys;
    };
    auto const bodyKeys = sortedKeys(bodyCounts);
    auto const liquidKeys = sortedKeys(liquidCounts);
    std::map<std::string, int> bodyIndices;
    std::map<std::string, int> liquidIndices;
    for (std::size_t index = 0; index < bodyKeys.size(); ++index) {
        bodyIndices.emplace(bodyKeys[index], static_cast<int>(index));
    }
    for (std::size_t index = 0; index < liquidKeys.size(); ++index) {
        liquidIndices.emplace(
            liquidKeys[index], static_cast<int>(bodyKeys.size() + index)
        );
    }
    loaded.renderBlocks.forEachValue([&](auto& entry) {
        if (auto const found = bodyIndices.find(keyFor(entry.block)); found != bodyIndices.end()) {
            entry.materialIndex = found->second;
        }
        if (auto const found = liquidIndices.find(keyFor(entry.liquid)); found != liquidIndices.end()) {
            entry.liquidMaterialIndex = found->second;
        }
    });
    loaded.materialCount = bodyKeys.size() + liquidKeys.size();
}

std::optional<std::string> readFile(std::filesystem::path const& path, std::size_t maximumSize, std::string& error) {
    std::error_code filesystemError;
    if (!std::filesystem::is_regular_file(path, filesystemError)) {
        error = filesystemError ? filesystemError.message() : "路径不是普通文件";
        return std::nullopt;
    }
    auto const size = std::filesystem::file_size(path, filesystemError);
    if (filesystemError) {
        error = filesystemError.message();
        return std::nullopt;
    }
    if (size == 0 || size > maximumSize) {
        error = "文件为空或超过 " + std::to_string(maximumSize / (1024 * 1024)) + " MiB 限制";
        return std::nullopt;
    }
    if (size > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max())) {
        error = "文件过大";
        return std::nullopt;
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "无法打开文件";
        return std::nullopt;
    }
    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (!input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) {
        error = "读取文件失败";
        return std::nullopt;
    }
    return bytes;
}

template <class T>
T const* javaValue(JavaNbtTag::Compound const& compound, std::string_view name) {
    auto const found = compound.find(std::string{name});
    if (found == compound.end()) return nullptr;
    return std::get_if<T>(&found->second.value);
}

bool readJavaVec3(JavaNbtTag::Compound const& parent, std::string_view name, int& x, int& y, int& z) {
    auto const* compound = javaValue<JavaNbtTag::Compound>(parent, name);
    if (!compound) return false;
    auto const* xValue = javaValue<std::int32_t>(*compound, "x");
    auto const* yValue = javaValue<std::int32_t>(*compound, "y");
    auto const* zValue = javaValue<std::int32_t>(*compound, "z");
    if (!xValue || !yValue || !zValue) return false;
    x = *xValue;
    y = *yValue;
    z = *zValue;
    return true;
}

std::optional<bool> readJavaBoolean(JavaNbtTag::Compound const& parent, std::string_view name) {
    if (auto const* value = javaValue<std::int8_t>(parent, name)) return *value != 0;
    return std::nullopt;
}

bool readJavaSignSide(JavaNbtTag::Compound const& parent, std::string_view name, JavaSignSideData& output) {
    auto const* side = javaValue<JavaNbtTag::Compound>(parent, name);
    if (!side) return false;
    if (auto const* messages = javaValue<JavaNbtTag::List>(*side, "messages")) {
        auto const count = std::min(messages->size(), output.messages.size());
        for (std::size_t line = 0; line < count; ++line) {
            if (auto const* message = std::get_if<std::string>(&(*messages)[line].value)) {
                output.messages[line] = *message;
            }
        }
    }
    if (auto const glowing = readJavaBoolean(*side, "has_glowing_text")) output.glowing = *glowing;
    return true;
}

std::optional<JavaSignBlockEntityData> readJavaSignBlockEntity(JavaNbtTag::Compound const& entity) {
    JavaSignBlockEntityData result;
    bool const hasModernFront = readJavaSignSide(entity, "front_text", result.front);
    bool const hasModernBack = readJavaSignSide(entity, "back_text", result.back);
    bool       hasLegacyText{};
    if (!hasModernFront) {
        static constexpr std::array<std::string_view, 4> legacyLines{"Text1", "Text2", "Text3", "Text4"};
        for (std::size_t line = 0; line < legacyLines.size(); ++line) {
            if (auto const* message = javaValue<std::string>(entity, legacyLines[line])) {
                result.front.messages[line] = *message;
                hasLegacyText = true;
            }
        }
        if (auto const glowing = readJavaBoolean(entity, "GlowingText")) result.front.glowing = *glowing;
    }
    if (auto const waxed = readJavaBoolean(entity, "is_waxed")) result.waxed = *waxed;
    return hasModernFront || hasModernBack || hasLegacyText
        ? std::optional<JavaSignBlockEntityData>{std::move(result)} : std::nullopt;
}

std::uint64_t localCellIndex(int x, int y, int z, int sizeY, int sizeZ) {
    return (static_cast<std::uint64_t>(x) * static_cast<std::uint64_t>(sizeY)
            + static_cast<std::uint64_t>(y))
        * static_cast<std::uint64_t>(sizeZ) + static_cast<std::uint64_t>(z);
}


ResolvedJavaBlock resolveJavaBlock(JavaNbtTag const& paletteEntry, int javaDataVersion) {
    auto const* compound = std::get_if<JavaNbtTag::Compound>(&paletteEntry.value);
    if (!compound) return {};
    auto const* name = javaValue<std::string>(*compound, "Name");
    if (!name || name->empty()) return {};
    // Carry the Java `Properties` (all string values) into the mapper so that
    // orientation and other stored states survive the Java -> Bedrock crossing.
    std::vector<std::pair<std::string, std::string>> properties;
    if (auto const* props = javaValue<JavaNbtTag::Compound>(*compound, "Properties")) {
        properties.reserve(props->size());
        for (auto const& [key, value] : *props) {
            if (auto const* text = std::get_if<std::string>(&value.value)) {
                properties.emplace_back(key, *text);
            }
        }
    }
    return resolveJavaBlockState(*name, properties, javaDataVersion);
}


std::shared_ptr<LoadedStructure> loadLitematic(std::filesystem::path const& path, std::string& error) try {
    if (!ll::service::getMultiPlayerLevel()) {
        error = "尚未进入世界，无法解析结构";
        return nullptr;
    }

    // The Java-to-Bedrock mapper caches non-owning Block pointers while resolving one
    // palette. Minecraft rebuilds those registry-owned permutations across a
    // world teardown, so a cache from the previous world must never be reused.
    resetJavaBlockMappingCache();

    auto compressed = readFile(path, kMaximumLitematicFileSize, error);
    if (!compressed) return nullptr;
    auto bytes = inflateGzip(*compressed, error);
    if (!bytes) return nullptr;
    compressed.reset();

    auto root = JavaNbtReader{*bytes}.readRoot();
    auto const* storedFormatVersion = javaValue<std::int32_t>(root, "Version");
    int const litematicVersion = storedFormatVersion ? *storedFormatVersion : 0;
    auto const* storedDataVersion = javaValue<std::int32_t>(root, "MinecraftDataVersion");
    int const javaDataVersion = storedDataVersion ? *storedDataVersion : 0;
    auto const* regions = javaValue<JavaNbtTag::Compound>(root, "Regions");
    if (!regions || regions->empty()) {
        error = "Litematic 缺少 Regions 或没有区域";
        return nullptr;
    }

    struct Region {
        int posX{}, posY{}, posZ{};
        int signedX{}, signedY{}, signedZ{};
        int sizeX{}, sizeY{}, sizeZ{};
        unsigned bits{};
        std::vector<ResolvedJavaBlock> palette;
        JavaNbtTag::LongArray const* states{};
        std::unordered_map<std::uint64_t, JavaNbtTag::Compound const*> blockEntities;
    };
    std::vector<Region> parsedRegions;
    parsedRegions.reserve(regions->size());
    std::int64_t minX = std::numeric_limits<std::int64_t>::max();
    std::int64_t minY = minX;
    std::int64_t minZ = minX;
    std::int64_t maxX = std::numeric_limits<std::int64_t>::min();
    std::int64_t maxY = maxX;
    std::int64_t maxZ = maxX;
    std::uint64_t paletteEntries{}, blockEntityEntries{};

    for (auto const& [regionName, regionTag] : *regions) {
        auto const* compound = std::get_if<JavaNbtTag::Compound>(&regionTag.value);
        if (!compound) continue;
        Region region;
        if (!readJavaVec3(*compound, "Position", region.posX, region.posY, region.posZ)
            || !readJavaVec3(*compound, "Size", region.signedX, region.signedY, region.signedZ)
            || region.signedX == 0 || region.signedY == 0 || region.signedZ == 0
            || region.signedX == std::numeric_limits<int>::min()
            || region.signedY == std::numeric_limits<int>::min()
            || region.signedZ == std::numeric_limits<int>::min()) {
            error = "Litematic 区域 " + regionName + " 的 Position/Size 无效";
            return nullptr;
        }
        region.sizeX = std::abs(region.signedX);
        region.sizeY = std::abs(region.signedY);
        region.sizeZ = std::abs(region.signedZ);
        auto const* storedRegionDataVersion = javaValue<std::int32_t>(*compound, "DataVersion");
        int const regionDataVersion = storedRegionDataVersion ? *storedRegionDataVersion : javaDataVersion;
        auto const* palette = javaValue<JavaNbtTag::List>(*compound, "BlockStatePalette");
        region.states = javaValue<JavaNbtTag::LongArray>(*compound, "BlockStates");
        if (!palette || palette->empty() || !region.states || region.states->empty()) {
            error = "Litematic 区域 " + regionName + " 缺少方块调色板或 BlockStates";
            return nullptr;
        }
        region.palette.reserve(palette->size());
        for (auto const& entry : *palette) {
            region.palette.push_back(resolveJavaBlock(entry, regionDataVersion));
        }
        region.bits = std::max(2u,static_cast<unsigned>(std::bit_width(region.palette.size()-1)));
        paletteEntries += palette->size();

        if (auto const* blockEntities = javaValue<JavaNbtTag::List>(*compound, "TileEntities")) {
            blockEntityEntries += blockEntities->size();
            region.blockEntities.reserve(blockEntities->size());
            for (auto const& entry : *blockEntities) {
                auto const* wrapper = std::get_if<JavaNbtTag::Compound>(&entry.value);
                if (!wrapper) continue;
                auto const* x = javaValue<std::int32_t>(*wrapper, "x");
                auto const* y = javaValue<std::int32_t>(*wrapper, "y");
                auto const* z = javaValue<std::int32_t>(*wrapper, "z");
                if (!x || !y || !z || *x < 0 || *y < 0 || *z < 0
                    || *x >= region.sizeX || *y >= region.sizeY || *z >= region.sizeZ) {
                    continue;
                }
                auto const* entity = litematicVersion == 1
                    ? javaValue<JavaNbtTag::Compound>(*wrapper, "TileNBT") : wrapper;
                if (!entity || entity->empty()) continue;
                region.blockEntities.insert_or_assign(
                    localCellIndex(*x, *y, *z, region.sizeY, region.sizeZ), entity
                );
            }
        }

        auto const endX = static_cast<std::int64_t>(region.posX)
            + (region.signedX < 0 ? -(static_cast<std::int64_t>(region.sizeX) - 1) : region.sizeX - 1);
        auto const endY = static_cast<std::int64_t>(region.posY)
            + (region.signedY < 0 ? -(static_cast<std::int64_t>(region.sizeY) - 1) : region.sizeY - 1);
        auto const endZ = static_cast<std::int64_t>(region.posZ)
            + (region.signedZ < 0 ? -(static_cast<std::int64_t>(region.sizeZ) - 1) : region.sizeZ - 1);
        minX = std::min({minX, static_cast<std::int64_t>(region.posX), endX});
        minY = std::min({minY, static_cast<std::int64_t>(region.posY), endY});
        minZ = std::min({minZ, static_cast<std::int64_t>(region.posZ), endZ});
        maxX = std::max({maxX, static_cast<std::int64_t>(region.posX), endX});
        maxY = std::max({maxY, static_cast<std::int64_t>(region.posY), endY});
        maxZ = std::max({maxZ, static_cast<std::int64_t>(region.posZ), endZ});
        parsedRegions.push_back(std::move(region));
    }
    if (parsedRegions.empty()) {
        error = "Litematic 没有可加载的区域";
        return nullptr;
    }

    auto const extentX = maxX - minX + 1;
    auto const extentY = maxY - minY + 1;
    auto const extentZ = maxZ - minZ + 1;
    if (extentX <= 0 || extentY <= 0 || extentZ <= 0
        || extentX > std::numeric_limits<int>::max()
        || extentY > std::numeric_limits<int>::max()
        || extentZ > std::numeric_limits<int>::max()) {
        error = "Litematic 合并后的结构尺寸无效或过大";
        return nullptr;
    }

    auto loaded = std::make_shared<LoadedStructure>();
    loaded->sizeX = static_cast<int>(extentX);
    loaded->sizeY = static_cast<int>(extentY);
    loaded->sizeZ = static_cast<int>(extentZ);
    if (static_cast<std::uint64_t>(extentX) > std::numeric_limits<std::uint64_t>::max() /
        static_cast<std::uint64_t>(extentY) / static_cast<std::uint64_t>(extentZ)) {
        error = "Litematic 合并体积超出支持范围";
        return nullptr;
    }
    loaded->volume = static_cast<std::uint64_t>(extentX)
        * static_cast<std::uint64_t>(extentY) * static_cast<std::uint64_t>(extentZ);
    loaded->paletteEntries = paletteEntries;
    loaded->regions.reserve(parsedRegions.size());
    // Count actual mapped cells before reserving. Metadata is untrusted and
    // must never drive a multi-gigabyte allocation. No cell objects are created.
    std::size_t largestRegion{};
    for (auto const& region : parsedRegions) {
        auto volume = static_cast<std::uint64_t>(region.sizeX) * region.sizeY * region.sizeZ;
        auto bits = region.bits;
        std::size_t occupied{};
        if (volume > (std::numeric_limits<std::uint64_t>::max() - 63) / bits ||
            (volume * bits + 63) / 64 > region.states->size()) {
            error = "Litematic 的 BlockStates 数量与区域尺寸不匹配";
            return nullptr;
        }
        for (std::uint64_t i = 0; i < volume; ++i) {
            auto id = packedPaletteIndex(*region.states, i, bits);
            if (id < region.palette.size()) {
                auto const& value = region.palette[id];
                if (value.mapped && (value.block || value.liquid)) ++occupied;
            }
        }
        largestRegion = std::max(largestRegion,occupied);
    }
    if (!loaded->renderBlocks.beginCompact(loaded->sizeY, loaded->sizeZ, loaded->volume - 1,
                                          paletteEntries + blockEntityEntries)) {
        error = "Litematic 坐标或调色板超出紧凑存储范围";
        return nullptr;
    }
    loaded->renderBlocks.reserveCompact(largestRegion);

    for (auto const& region : parsedRegions) {
        auto const regionVolume = static_cast<std::uint64_t>(region.sizeX)
            * static_cast<std::uint64_t>(region.sizeY) * static_cast<std::uint64_t>(region.sizeZ);
        // Litematica stores BlockStates from the region's minimum corner even
        // when Size is negative. The sign only records which selection corner
        // is Position; it must not mirror the block data.
        auto const regionMinX = static_cast<std::int64_t>(region.posX)
            - (region.signedX < 0 ? static_cast<std::int64_t>(region.sizeX) - 1 : 0);
        auto const regionMinY = static_cast<std::int64_t>(region.posY)
            - (region.signedY < 0 ? static_cast<std::int64_t>(region.sizeY) - 1 : 0);
        auto const regionMinZ = static_cast<std::int64_t>(region.posZ)
            - (region.signedZ < 0 ? static_cast<std::int64_t>(region.sizeZ) - 1 : 0);
        loaded->regions.push_back({
            static_cast<int>(regionMinX - minX),
            static_cast<int>(regionMinY - minY),
            static_cast<int>(regionMinZ - minZ),
            region.sizeX,
            region.sizeY,
            region.sizeZ,
        });
        auto const bits = region.bits;
        std::vector<std::uint32_t> paletteIds;
        paletteIds.reserve(region.palette.size());
        for (auto const& value : region.palette)
            paletteIds.push_back(loaded->renderBlocks.addPalette({0, 0, 0, value.block, value.liquid}));
        for (std::uint64_t index = 0; index < regionVolume; ++index) {
            auto const paletteIndex = packedPaletteIndex(*region.states, index, bits);
            if (paletteIndex >= region.palette.size()) {
                ++loaded->unmappedBlocks;
                continue;
            }
            auto const& resolved = region.palette[paletteIndex];
            if (!resolved.mapped) {
                ++loaded->unmappedBlocks;
                continue;
            }
            if (!resolved.block && !resolved.liquid) {
                loaded->hasAirCells = true;
                continue;
            }
            auto const layer = static_cast<std::uint64_t>(region.sizeX) * region.sizeZ;
            auto const localY = index / layer;
            auto const remainder = index % layer;
            auto const localZ = remainder / static_cast<std::uint64_t>(region.sizeX);
            auto const localX = remainder % static_cast<std::uint64_t>(region.sizeX);
            auto const worldX = regionMinX + static_cast<std::int64_t>(localX);
            auto const worldY = regionMinY + static_cast<std::int64_t>(localY);
            auto const worldZ = regionMinZ + static_cast<std::int64_t>(localZ);
            auto const x = static_cast<std::uint64_t>(worldX - minX);
            auto const y = static_cast<std::uint64_t>(worldY - minY);
            auto const z = static_cast<std::uint64_t>(worldZ - minZ);
            auto const mergedIndex = (x * static_cast<std::uint64_t>(loaded->sizeY) + y)
                * static_cast<std::uint64_t>(loaded->sizeZ) + z;
            std::shared_ptr<CompoundTag const> blockEntityNbt;
            auto const blockEntity = region.blockEntities.find(
                localCellIndex(
                    static_cast<int>(localX), static_cast<int>(localY), static_cast<int>(localZ),
                    region.sizeY, region.sizeZ
                )
            );
            if (resolved.block && blockEntity != region.blockEntities.end()) {
                auto const actorType = resolved.block->getBlockType().getBlockEntityType();
                if (actorType == BlockActorType::Sign || actorType == BlockActorType::HangingSign) {
                    if (auto const signData = readJavaSignBlockEntity(*blockEntity->second)) {
                        blockEntityNbt = convertJavaSignBlockEntity(
                            *signData,
                            actorType == BlockActorType::HangingSign
                                ? JavaSignBlockEntityKind::HangingSign : JavaSignBlockEntityKind::Sign,
                            static_cast<int>(x), static_cast<int>(y), static_cast<int>(z)
                        );
                    }
                }
            }
            auto paletteId = paletteIds[paletteIndex];
            if (blockEntityNbt)
                paletteId = loaded->renderBlocks.addPalette({0, 0, 0, resolved.block, resolved.liquid,
                                                            std::move(blockEntityNbt)});
            loaded->renderBlocks.appendCompact(mergedIndex, paletteId);
        }
        if (parsedRegions.size() > 1) loaded->renderBlocks.mergeCompactRegion();
    }
    // LongArray views and entity pointers end here, before releasing their
    // backing bytes. Published storage owns its native block-entity data.
    parsedRegions.clear();
    root.clear();
    bytes.reset();
    loaded->renderBlocks.finishCompact();
    loaded->primaryBlocks = loaded->renderBlocks.size();
    assignMaterialIndices(*loaded);
    loaded->generation = nextStructureGeneration();
    loaded->sourcePath = path;
    return loaded;
} catch (std::exception const& exception) {
    error = exception.what();
    return nullptr;
}

} // namespace

std::shared_ptr<LoadedStructure> loadStructureFile(std::filesystem::path const& path, std::string& error) {
    auto extension = path.extension().wstring();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](wchar_t value) {
        return static_cast<wchar_t>(std::towlower(value));
    });
    std::shared_ptr<LoadedStructure> loaded;
    if (extension == L".litematic") loaded = loadLitematic(path, error);
    else if (extension == L".mcstructure") {
        loaded = loadMcstructure(path, error);
        if (loaded) {
            assignMaterialIndices(*loaded);
            loaded->generation = nextStructureGeneration();
            loaded->sourcePath = path;
        }
    }
    else {
        error = "不支持的文件格式，请选择 .mcstructure 或 .litematic";
        return nullptr;
    }
    if (loaded && !loaded->hasProjectionContent()) {
        error = "结构中没有可投影方块";
        return nullptr;
    }
    return loaded;
}

} // namespace lholo::structure::detail
