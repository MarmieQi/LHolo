// LHolo - Client-side projection renderer for Minecraft Bedrock Windows
// Copyright (C) 2026  MarmieQi

#include "structure/capture/CapturePreviewBuilder.h"

#include "i18n/Translator.h"
#include "structure/StructureLoader.h"
#include "structure/capture/BedrockStructureCapture.h"
#include "structure/capture/CaptureActions.h"
#include "structure/capture/CaptureBounds.h"
#include "structure/formats/StructureFileLimits.h"

#include "ll/api/service/Bedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/world/item/SaveContext.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/block/actor/BlockActor.h"
#include "mc/world/level/material/Material.h"
#include "mc/world/level/levelgen/structure/StructureBlockPalette.h"
#include "mc/world/level/levelgen/structure/StructureTemplate.h"
#include "mc/world/level/levelgen/structure/StructureTemplateData.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

namespace lholo::structure::capture {
namespace {

constexpr std::size_t kMaxPreviewRenderBlocks = 2'000'000;

LocalPlayer* currentLocalPlayer() {
    auto client = ll::service::getClientInstance();
    return client ? client->getLocalPlayer() : nullptr;
}

PreviewBuildResult buildPreviewFromCapturedNbt(CompoundTag const& nbt, LocalPlayer& player) {
    auto& region = player.getDimensionBlockSource();
    StructureTemplate native{"lholo:capture_preview", player.getLevel().getUnknownBlockTypeRegistry()};
    if (!native.load(nbt)) return {{}, i18n::tr(i18n::TextKey::PreviewFailed)};
    auto const& data = native.mStructureTemplateData.get();
    auto const size = data.mSize.get();
    if (size.x <= 0 || size.y <= 0 || size.z <= 0) return {{}, i18n::tr(i18n::TextKey::PreviewFailed)};
    if (size.y > region.getMaxHeight() - region.getMinHeight()) {
        return {{}, i18n::tr(i18n::TextKey::PreviewHeightLimit)};
    }
    auto const* palette = data.getPalette("default");
    if (!palette) return {{}, i18n::tr(i18n::TextKey::PreviewFailed)};
    auto const& main = data.mBlockIndices.get();
    auto const& extra = data.mExtraBlockIndices.get();
    auto const volume = static_cast<std::uint64_t>(size.x) * size.y * size.z;
    if (main.size() != volume || (extra && extra->size() != volume)) {
        return {{}, i18n::tr(i18n::TextKey::PreviewFailed)};
    }

    auto const paletteCount = palette->mStructurePaletteIdToSerializationId.get().size();
    std::vector<Block const*> resolvedPalette(paletteCount, nullptr);
    auto const& unknownRegistry = native.mUnknownBlockRegistry.get();
    for (std::size_t id = 0; id < paletteCount; ++id) {
        resolvedPalette[id] = palette->tryGetBlock(static_cast<int>(id), unknownRegistry);
    }
    auto resolve = [&](int id) -> Block const* {
        if (id < 0 || static_cast<std::size_t>(id) >= resolvedPalette.size()) return nullptr;
        return resolvedPalette[static_cast<std::size_t>(id)];
    };

    auto loaded = std::make_shared<LoadedStructure>();
    loaded->sizeX = size.x;
    loaded->sizeY = size.y;
    loaded->sizeZ = size.z;
    loaded->volume = volume;
    auto const& posData = palette->mBlockPositionData.get();
    auto const yz = static_cast<std::size_t>(size.y) * size.z;

    for (std::size_t index = 0; index < volume; ++index) {
        auto const* primary = resolve(main[index]);
        auto const* secondary = extra ? resolve((*extra)[index]) : nullptr;
        Block const* body{};
        Block const* extraLiquid{};
        if (primary && !primary->isAir()) {
            if (primary->getBlockType().mMaterial->mLiquid) extraLiquid = primary;
            else body = primary;
        }
        if (secondary && !secondary->isAir() && secondary->getBlockType().mMaterial->mLiquid) extraLiquid = secondary;
        if (!body && !extraLiquid) continue;

        if (loaded->renderBlocks.size() >= kMaxPreviewRenderBlocks) {
            return {{}, i18n::tr(i18n::TextKey::CaptureStatusSizeLimit)};
        }

        std::shared_ptr<CompoundTag const> blockEntity;
        if (body) {
            if (auto it = posData.find(index); it != posData.end() && it->second.mBlockEntityData.get()) {
                blockEntity = std::make_shared<CompoundTag>(*it->second.mBlockEntityData.get());
            }
        }
        int const x = static_cast<int>(index / yz);
        int const y = static_cast<int>((index / size.z) % size.y);
        int const z = static_cast<int>(index % size.z);
        loaded->renderBlocks.push_back(StructureBlock{x, y, z, body, extraLiquid, std::move(blockEntity)});
        if (body) ++loaded->primaryBlocks;
        if (extraLiquid) ++loaded->secondaryBlocks;
    }
    loaded->hasAirCells = loaded->renderBlocks.size() < loaded->volume;
    return {std::move(loaded), {}};
}

} // namespace

PreviewBuildResult buildWorldSelectionPreview(Draft const& draft) {
    auto* player = currentLocalPlayer();
    if (!player) return {{}, i18n::tr(i18n::TextKey::CaptureStatusNoWorld)};
    if (!draft.first || !draft.second) return {{}, i18n::tr(i18n::TextKey::CaptureStatusNeedBothPoints)};

    auto const snapshot = getSnapshot();
    if (auto const capturedNbt = readyCaptureNbt(snapshot.revision)) {
        return buildPreviewFromCapturedNbt(*capturedNbt, *player);
    }

    Bounds const bounds{
        {std::min(draft.first->x, draft.second->x),
         std::min(draft.first->y, draft.second->y),
         std::min(draft.first->z, draft.second->z)},
        {std::max(draft.first->x, draft.second->x),
         std::max(draft.first->y, draft.second->y),
         std::max(draft.first->z, draft.second->z)},
    };

    auto& region = player->getDimensionBlockSource();
    if (region.mOwnerThreadID.get() != std::this_thread::get_id()) {
        return {{}, i18n::tr(i18n::TextKey::PreviewUnavailable)};
    }
    auto const size = captureSize(bounds);
    if (!size) return {{}, i18n::tr(i18n::TextKey::CaptureStatusSizeLimit)};

    BlockPos const min{bounds.min.x, bounds.min.y, bounds.min.z};
    BlockPos const max{bounds.max.x, bounds.max.y, bounds.max.z};
    if (min.y < region.getMinHeight() || max.y >= region.getMaxHeight()) {
        return {{}, i18n::tr(i18n::TextKey::CaptureStatusHeightLimit)};
    }
    if ((*size)[1] > region.getMaxHeight() - region.getMinHeight()) {
        return {{}, i18n::tr(i18n::TextKey::PreviewHeightLimit)};
    }
    bool const loadedRegion = draft.mode == CaptureMode::Client
        ? clientCaptureBlocksReady(region, min, max) : region.areChunksFullyLoaded(min, max);
    if (!loadedRegion) {
        return {{}, i18n::tr(i18n::TextKey::CaptureStatusRegionNotLoaded)};
    }

    auto loaded = std::make_shared<LoadedStructure>();
    loaded->sizeX = (*size)[0];
    loaded->sizeY = (*size)[1];
    loaded->sizeZ = (*size)[2];
    loaded->volume = static_cast<std::uint64_t>(loaded->sizeX) * loaded->sizeY * loaded->sizeZ;

    SaveContext const saveContext{};
    for (int x = 0; x < loaded->sizeX; ++x) {
        for (int y = 0; y < loaded->sizeY; ++y) {
            for (int z = 0; z < loaded->sizeZ; ++z) {
                BlockPos const pos{min.x + x, min.y + y, min.z + z};
                auto const& primary = region.getBlock(pos);
                auto const& liquid = region.getLiquidBlock(pos);

                Block const* body{};
                Block const* extraLiquid{};
                if (!primary.isAir()) {
                    if (&primary == &liquid) {
                        extraLiquid = &primary;
                    } else {
                        body = &primary;
                        if (!liquid.isAir()) extraLiquid = &liquid;
                    }
                } else if (!liquid.isAir()) {
                    extraLiquid = &liquid;
                }
                if (!body && !extraLiquid) continue;

                if (loaded->renderBlocks.size() >= kMaxPreviewRenderBlocks) {
                    return {{}, i18n::tr(i18n::TextKey::CaptureStatusSizeLimit)};
                }

                std::shared_ptr<CompoundTag const> nbt;
                if (body) {
                    if (auto const* actor = region.getBlockEntity(pos)) {
                        auto tag = std::make_shared<CompoundTag>();
                        if (actor->save(*tag, saveContext)) nbt = std::move(tag);
                    }
                }
                loaded->renderBlocks.push_back(StructureBlock{x, y, z, body, extraLiquid, std::move(nbt)});
                if (body) ++loaded->primaryBlocks;
                if (extraLiquid) ++loaded->secondaryBlocks;
            }
        }
    }
    loaded->hasAirCells = loaded->renderBlocks.size() < loaded->volume;
    return {std::move(loaded), {}};
}

PreviewBuildResult buildCustomStructurePreview(CustomStructure const& draft) {
    auto* player = currentLocalPlayer();
    if (!player) return {{}, i18n::tr(i18n::TextKey::CaptureStatusNoWorld)};

    auto const volume = mcstructureVolume(draft.size);
    if (!volume) return {{}, i18n::tr(i18n::TextKey::CaptureStatusSizeLimit)};

    auto& region = player->getDimensionBlockSource();
    if (draft.size[1] > region.getMaxHeight() - region.getMinHeight()) {
        return {{}, i18n::tr(i18n::TextKey::PreviewHeightLimit)};
    }

    struct ResolvedLayer {
        int y{};
        int endY{};
        Block const* block{};
    };
    std::vector<ResolvedLayer> resolved;
    resolved.reserve(draft.layers.size());
    std::uint64_t const layerArea = static_cast<std::uint64_t>(draft.size[0]) * draft.size[2];
    std::uint64_t totalBlocks{};
    for (auto const& layer : draft.layers) {
        auto block = Block::tryGetFromRegistry(HashedString{layer.block});
        if (!block || block->getTypeName() != layer.block) {
            return {{}, i18n::tr(i18n::TextKey::PreviewFailed)};
        }
        if (block->isAir()) continue;
        auto const layerCount = static_cast<std::uint64_t>(layer.endY - layer.y + 1);
        if (layerCount > kMaxPreviewRenderBlocks / std::max<std::uint64_t>(1, layerArea)
            || totalBlocks > kMaxPreviewRenderBlocks - layerCount * layerArea) {
            return {{}, i18n::tr(i18n::TextKey::CaptureStatusSizeLimit)};
        }
        totalBlocks += layerCount * layerArea;
        resolved.push_back({layer.y, layer.endY, block.as_ptr()});
    }

    auto loaded = std::make_shared<LoadedStructure>();
    loaded->sizeX = draft.size[0];
    loaded->sizeY = draft.size[1];
    loaded->sizeZ = draft.size[2];
    loaded->volume = static_cast<std::uint64_t>(*volume);

    for (auto const& layer : resolved) {
        for (int y = layer.y; y <= layer.endY; ++y) {
            for (int x = 0; x < loaded->sizeX; ++x) {
                for (int z = 0; z < loaded->sizeZ; ++z) {
                    loaded->renderBlocks.push_back(StructureBlock{x, y, z, layer.block});
                }
            }
        }
    }
    loaded->primaryBlocks = loaded->renderBlocks.size();
    loaded->hasAirCells = loaded->renderBlocks.size() < loaded->volume;
    return {std::move(loaded), {}};
}

} // namespace lholo::structure::capture
