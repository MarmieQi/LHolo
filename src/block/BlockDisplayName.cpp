#include "block/BlockDisplayName.h"

#include "mc/deps/core/string/HashedString.h"
#include "mc/locale/I18n.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/block/registry/BlockTypeRegistry.h"

#include <vector>

namespace lholo::block {

std::shared_ptr<Localization const> blockDisplayLocale(std::string_view localeCode) {
    return ::getI18n().getLocaleFor(std::string{localeCode});
}

std::string localizedBlockName(
    BlockType const& type,
    Block const& block,
    std::shared_ptr<Localization const> const& locale
) {
    auto key = type.buildDescriptionId(block);
    if (!key.ends_with(".name")) key += ".name";
    auto name = locale ? ::getI18n().get(key, std::vector<std::string>{}, locale) : std::string{};
    if (name.empty() || name == key) return block.getTypeName();
    return name;
}

std::string localizedBlockName(std::string_view blockId, std::shared_ptr<Localization const> const& locale) {
    auto const& blocks = BlockTypeRegistry::get().mBlockLookupMap.get();
    auto const it = blocks.find(HashedString{blockId});
    if (it == blocks.end() || !it->second || !it->second->mDefaultState) return std::string{blockId};
    return localizedBlockName(*it->second, *it->second->mDefaultState, locale);
}

} // namespace lholo::block
