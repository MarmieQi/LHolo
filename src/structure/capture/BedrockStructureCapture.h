#pragma once
#include <memory>

class BlockPos;
class BlockSource;
class StructureTemplate;

namespace lholo::structure::capture {
bool clientCaptureBlocksReady(BlockSource& region, BlockPos const& minimum, BlockPos const& maximum);
std::unique_ptr<StructureTemplate> captureBedrockStructure(
    BlockSource& region, BlockPos const& minimum, BlockPos const& size, bool includeEntities);
}
