#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>

namespace lholo::structure::mapart {

inline constexpr int kPaletteConfigVersion = 1;

struct PaletteConfig {
    // Keyed by base map RGB (255/255 mMapColor), shared across 2D and 3D modes.
    std::map<std::uint32_t, std::string> blocks;
    std::set<std::uint32_t> disabled;
    bool operator==(PaletteConfig const&) const = default;
};

[[nodiscard]] PaletteConfig loadPaletteConfig(std::filesystem::path const& path);
void savePaletteConfig(std::filesystem::path const& path, PaletteConfig const& config);

} // namespace lholo::structure::mapart
