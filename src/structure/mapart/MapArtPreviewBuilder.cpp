#include "structure/mapart/MapArtPreviewBuilder.h"

#include "i18n/Translator.h"
#include "structure/StructureLoader.h"

#include "ll/api/service/Bedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace lholo::structure::mapart {
namespace {

constexpr std::size_t kMaxPreviewRenderBlocks = 2'000'000;

} // namespace

capture::PreviewBuildResult buildMapArtPreview(MapArtResult const& art) {
    auto client = ll::service::getClientInstance();
    auto* player = client ? client->getLocalPlayer() : nullptr;
    if (!player) return {{}, i18n::tr(i18n::TextKey::CaptureStatusNoWorld)};

    int const sizeX = art.size[0], sizeY = art.size[1], sizeZ = art.size[2];
    if (sizeX <= 0 || sizeY <= 0 || sizeZ <= 0) return {{}, i18n::tr(i18n::TextKey::PreviewFailed)};

    auto& region = player->getDimensionBlockSource();
    if (sizeY > region.getMaxHeight() - region.getMinHeight())
        return {{}, i18n::tr(i18n::TextKey::PreviewHeightLimit)};

    std::uint64_t const volume = static_cast<std::uint64_t>(sizeX) * sizeY * sizeZ;
    if (volume > kMaxPreviewRenderBlocks || art.indices.size() != volume)
        return {{}, i18n::tr(i18n::TextKey::CaptureStatusSizeLimit)};

    std::vector<Block const*> blocks;
    blocks.reserve(art.palette.size());
    for (auto const& id : art.palette) {
        auto block = Block::tryGetFromRegistry(HashedString{id});
        if (!block) return {{}, i18n::tr(i18n::TextKey::PreviewFailed)};
        blocks.push_back(block.as_ptr());
    }

    auto loaded = std::make_shared<LoadedStructure>();
    loaded->sizeX = sizeX;
    loaded->sizeY = sizeY;
    loaded->sizeZ = sizeZ;
    loaded->volume = volume;
    loaded->renderBlocks.reserve(static_cast<std::size_t>(volume));

    for (int x = 0; x < sizeX; ++x) {
        for (int y = 0; y < sizeY; ++y) {
            for (int z = 0; z < sizeZ; ++z) {
                auto const paletteIndex = art.indices[(static_cast<std::size_t>(x) * sizeY + y) * sizeZ + z];
                if (paletteIndex < 0 || static_cast<std::size_t>(paletteIndex) >= blocks.size()) continue;
                auto const* block = blocks[static_cast<std::size_t>(paletteIndex)];
                if (!block || block->isAir()) continue;
                loaded->renderBlocks.push_back(StructureBlock{x, y, z, block});
            }
        }
    }
    loaded->primaryBlocks = loaded->renderBlocks.size();
    loaded->hasAirCells = loaded->renderBlocks.size() < loaded->volume;
    return {std::move(loaded), {}};
}

} // namespace lholo::structure::mapart
