// LHolo - Client-side projection renderer for Minecraft Bedrock Windows
// Copyright (C) 2026  MarmieQi
//
// Shared block identity and block-to-item rules used by projection correction,
// placement execution and the material tracker. Keep name compatibility rules
// here so those three consumers cannot drift apart.

#pragma once

#include <memory>
#include <array>
#include <string>
#include <string_view>

class Block;
class BlockActor;
class ItemStack;
class ItemStackBase;
class CompoundTag;
class Level;
class BlockType;

namespace lholo::block {

struct PlacementItem {
    std::string displayName;
    std::string itemId;
    int         stackSize{64};
    bool        valid{false};
    std::shared_ptr<ItemStack const> displayItem; // Native pick result, including item NBT.
};

// Blueprint-space offset to the start of one placement. A null type means an
// independent cell. This describes placement parts, not connected containers.
struct PlacementPart {
    BlockType const* type{};
    std::array<int, 3> toStart{};
    int index{};
    int direction{};
};

// Reads immutable native states/components on the game thread, once per palette
// state. The resulting value can be used by background material counting.
[[nodiscard]] PlacementPart placementPart(Block const& block);
[[nodiscard]] bool isDoubleSlab(Block const& block);
[[nodiscard]] bool sameLiquid(Block const& first, Block const& second);

// Maps game-driven runtime variants to the block form the player can actually
// place. Names without a runtime-only variant are returned unchanged.
[[nodiscard]] inline std::string_view placeableBaseName(std::string_view name) {
    if (name == "minecraft:lit_redstone_lamp")          return "minecraft:redstone_lamp";
    if (name == "minecraft:lit_redstone_ore")           return "minecraft:redstone_ore";
    if (name == "minecraft:lit_deepslate_redstone_ore") return "minecraft:deepslate_redstone_ore";
    if (name == "minecraft:lit_furnace")                return "minecraft:furnace";
    if (name == "minecraft:lit_blast_furnace")          return "minecraft:blast_furnace";
    if (name == "minecraft:lit_smoker")                 return "minecraft:smoker";
    if (name == "minecraft:unlit_redstone_torch")       return "minecraft:redstone_torch";
    if (name == "minecraft:powered_repeater")           return "minecraft:unpowered_repeater";
    if (name == "minecraft:powered_comparator")         return "minecraft:unpowered_comparator";
    return name;
}

// Converts a runtime-only block variant (e.g. powered_repeater, lit_furnace)
// into its placeable base block while preserving shared player-controlled
// states (direction, delay, mode) via Bedrock's native BlockType::mStates.
// Returns nullptr for non-placeable derived blocks (piston arms, moving_block,
// bubble_column).
[[nodiscard]] Block const* placeableBlock(Block const& block);

// Maps a placeable block name to a differently named inventory item. An empty
// result means the block and its inventory item use the same name.
[[nodiscard]] inline std::string_view placementItemName(std::string_view blockName) {
    if (blockName == "minecraft:redstone_wire") return "minecraft:redstone";
    if (blockName == "minecraft:unpowered_comparator"
        || blockName == "minecraft:powered_comparator") {
        return "minecraft:comparator";
    }
    if (blockName == "minecraft:unpowered_repeater"
        || blockName == "minecraft:powered_repeater") {
        return "minecraft:repeater";
    }
    if (blockName == "minecraft:unlit_redstone_torch") return "minecraft:redstone_torch";
    return {};
}

// Returns the stable identity used to group a runtime block in material lists
// and material-layer projection. An empty key means the runtime-only block
// does not represent a collectible material. This function deliberately uses
// names only, so structure parsing never has to access the item registry.
[[nodiscard]] inline std::string materialKey(std::string_view blockName) {
    if (blockName == "minecraft:bubble_column"
        || blockName == "minecraft:piston_arm_collision"
        || blockName == "minecraft:sticky_piston_arm_collision"
        || blockName == "minecraft:moving_block") {
        return {};
    }
    if (blockName == "minecraft:water" || blockName == "minecraft:flowing_water") {
        return "minecraft:water";
    }
    if (blockName == "minecraft:lava" || blockName == "minecraft:flowing_lava") {
        return "minecraft:lava";
    }

    auto const baseName = placeableBaseName(blockName);
    auto const itemName = placementItemName(baseName);
    auto const identity = itemName.empty() ? baseName : itemName;
    return "item:" + std::string{identity};
}

// Builds the neutral inventory item used to place a block. World orientation
// states are intentionally not copied into the item stack.
[[nodiscard]] ItemStack makePlacementItem(Block const& block);

// Native NBT loading may leave count/valid set with no resolved Item (missing
// add-ons). isNull() alone does not protect name, identity or renderer calls.
[[nodiscard]] bool hasUsableItem(ItemStackBase const& item);

// Resolves the real inventory item represented by a block. Must run on the game
// tick thread because it touches the Bedrock item registry/localization data.
[[nodiscard]] PlacementItem resolvePlacementItem(Block const& block, BlockActor const* blockActor = nullptr);
// Shared native pick path for blueprint block-entity data (beds, banners, etc.).
[[nodiscard]] PlacementItem resolvePlacementItem(Block const& block, CompoundTag const& nbt, Level& level);

// Material aggregation and inventory availability share the same native item
// comparison; banners use native type/pattern reads to normalize default NBT.
// Stack count and banner display names do not change the material identity.
[[nodiscard]] bool sameMaterialItem(ItemStack const& left, ItemStack const& right);

[[nodiscard]] std::string stripMinecraftFormatting(std::string_view text);

} // namespace lholo::block
