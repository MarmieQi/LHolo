#include "structure/capture/CustomBlockCatalog.h"

#include "block/BlockDisplayName.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/registry/BlockTypeRegistry.h"

namespace lholo::structure::capture {

std::vector<CustomBlockEntry> customBlockCatalog(std::string_view localeCode) {
    auto const& blocks = BlockTypeRegistry::get().mBlockLookupMap.get();
    auto const locale = block::blockDisplayLocale(localeCode);
    std::vector<CustomBlockEntry> result;
    result.reserve(blocks.size());
    for (auto const& entry : blocks) {
        auto const* block = entry.second->mDefaultState;
        if (!block || block->isAir()) continue;
        result.push_back({block->getTypeName(), block::localizedBlockName(*entry.second, *block, locale)});
    }
    return result;
}

} // namespace lholo::structure::capture
