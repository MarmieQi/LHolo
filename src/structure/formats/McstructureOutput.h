#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>

namespace lholo::structure {
using FillStructureIndices = std::function<void(std::size_t first, std::span<int> output)>;

// Both metadata arguments are unnamed little-endian NBT compounds.
bool writeIndexedMcstructure(std::filesystem::path const& output, std::string prefix,
                             std::string_view tail, std::int32_t count, FillStructureIndices const& fill);
}
