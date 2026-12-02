#pragma once

#include <memory>
#include <string>
#include <string_view>

class Block;
class BlockType;
class Localization;

namespace lholo::block {

[[nodiscard]] std::shared_ptr<Localization const> blockDisplayLocale(std::string_view localeCode);
[[nodiscard]] std::string localizedBlockName(
    BlockType const& type,
    Block const& block,
    std::shared_ptr<Localization const> const& locale
);
[[nodiscard]] std::string localizedBlockName(
    std::string_view blockId,
    std::shared_ptr<Localization const> const& locale
);

} // namespace lholo::block
