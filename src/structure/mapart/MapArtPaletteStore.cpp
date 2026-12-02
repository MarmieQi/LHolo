#include "structure/mapart/MapArtPaletteStore.h"

#include "nlohmann/json.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <charconv>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <system_error>

namespace lholo::structure::mapart {
namespace {

using Json = nlohmann::ordered_json;

std::string formatHexRgb(std::uint32_t rgb) {
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "#%06X", rgb & 0xFFFFFFu);
    return std::string{buffer, 7};
}

std::uint32_t parseHexRgb(std::string_view text) {
    if (text.size() != 7 || text[0] != '#')
        throw std::invalid_argument("Invalid palette color key: " + std::string{text});
    std::uint32_t rgb{};
    auto const result = std::from_chars(text.data() + 1, text.data() + 7, rgb, 16);
    if (result.ec != std::errc{} || result.ptr != text.data() + 7)
        throw std::invalid_argument("Invalid palette color key: " + std::string{text});
    return rgb;
}

} // namespace

PaletteConfig loadPaletteConfig(std::filesystem::path const& path) {
    if (!std::filesystem::exists(path)) return {};
    std::ifstream stream(path);
    auto data = Json::parse(stream);
    if (!data.is_object()) throw std::invalid_argument("Palette config must be an object");
    auto const version = data.at("version");
    if (!version.is_number_integer() || version.get<int>() != kPaletteConfigVersion)
        throw std::invalid_argument("Unsupported palette config version");

    PaletteConfig config;
    if (data.contains("blocks")) {
        auto const& blocks = data.at("blocks");
        if (!blocks.is_object()) throw std::invalid_argument("Palette blocks must be an object");
        for (auto const& [key, value] : blocks.items()) {
            if (!value.is_string() || value.get_ref<std::string const&>().empty())
                throw std::invalid_argument("Palette block value must be a non-empty string");
            config.blocks[parseHexRgb(key)] = value.get<std::string>();
        }
    }
    if (data.contains("disabled")) {
        auto const& disabled = data.at("disabled");
        if (!disabled.is_array()) throw std::invalid_argument("Palette disabled must be an array");
        for (auto const& value : disabled) {
            if (!value.is_string()) throw std::invalid_argument("Palette disabled entry must be a string");
            config.disabled.insert(parseHexRgb(value.get_ref<std::string const&>()));
        }
    }
    return config;
}

void savePaletteConfig(std::filesystem::path const& path, PaletteConfig const& config) {
    Json blocks = Json::object();
    for (auto const& [rgb, block] : config.blocks)
        blocks[formatHexRgb(rgb)] = block;
    Json disabled = Json::array();
    for (auto const rgb : config.disabled)
        disabled.push_back(formatHexRgb(rgb));
    Json data{{"version", kPaletteConfigVersion}, {"blocks", std::move(blocks)}, {"disabled", std::move(disabled)}};

    std::filesystem::create_directories(path.parent_path());
    auto temporary = path;
    temporary += L".tmp";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream.exceptions(std::ios::failbit | std::ios::badbit);
        stream << data.dump(4) << '\n';
        stream.close();
    }
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Saving palette config");
}

} // namespace lholo::structure::mapart
