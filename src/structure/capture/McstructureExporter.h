#pragma once

#include "structure/capture/CustomStructure.h"
#include "structure/formats/McstructureOutput.h"

#include <future>

class StructureTemplate;

namespace lholo::structure::capture {

bool exportMcstructure(StructureTemplate const& structure, std::filesystem::path const& output);
// Called on the client control thread. An invalid future means preparation failed.
std::future<bool> startIndexedMcstructureExport(
    std::array<int, 3> const& size, std::span<std::string const> blockIds, FillStructureIndices fill,
    std::filesystem::path const& output
);
std::future<bool> startCustomMcstructureExport(CustomStructure const& draft, std::filesystem::path const& output);

void finishMcstructureExports();

} // namespace lholo::structure::capture
