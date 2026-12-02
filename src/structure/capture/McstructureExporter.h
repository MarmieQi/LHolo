#pragma once

#include "structure/capture/CustomStructure.h"
#include <filesystem>

class StructureTemplate;

namespace lholo::structure::capture {

bool exportMcstructure(StructureTemplate const& structure, std::filesystem::path const& output);
bool exportIndexedMcstructure(
    std::array<int, 3> const& size, std::span<std::string const> blockIds, std::vector<int> indices,
    std::filesystem::path const& output
);
bool exportCustomMcstructure(CustomStructure const& draft, std::filesystem::path const& output);

} // namespace lholo::structure::capture
