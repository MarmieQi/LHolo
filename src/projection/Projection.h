// LHolo - Client-side projection renderer for Minecraft Bedrock Windows
// Copyright (C) 2026  MarmieQi
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

#pragma once

#include <optional>
#include <vector>

#include "projection/ProjectionTypes.h"

class BlockPos;
class LocalPlayer;
class Vec3;

namespace lholo::projection {

bool installHook();
void uninstallHook();

void disable();
float getCorrectionFillOpacity();
void setCorrectionFillOpacity(float opacity);
float getCorrectionOutlineOpacity();
void setCorrectionOutlineOpacity(float opacity);
bool getStructureBoundsEnabled();
void setStructureBoundsEnabled(bool enabled);
bool getChunkBoundsEnabled();
void setChunkBoundsEnabled(bool enabled);
int getChunkBoundsWidth();
void setChunkBoundsWidth(int width);
bool getCorrectionSeeThrough();
void setCorrectionSeeThrough(bool enabled);
bool getMissingSeeThrough();
void setMissingSeeThrough(bool enabled);
// Reports the sticky signal produced by the LevelListener when the active
// world is destroyed. It remains set until world-state cleanup detaches the
// listener, so both Present and the projection render path can observe it.
bool consumeWorldExitRequest();
bool isDimensionSuspended();
BuildProgress getBuildProgress();
// Lightweight version query followed by a conditional snapshot capture. This
// keeps ProjectionState and its lock private while avoiding a large byte-vector
// copy when the caller already holds the current version.
std::optional<MaterialProgressKey> getMaterialProgressKey();
std::optional<MaterialProgressSnapshot> captureMaterialProgress(
    MaterialProgressKey const& expected
);
std::optional<MaterialProgressDelta> takeMaterialProgressDelta(
    MaterialProgressKey const& expected,
    bool requireSameLayer = true
);
bool isLayerVisible(
    int layer,
    structure::LayerDisplayMode layerDisplayMode,
    int displayLayer,
    int materialIndex = -1,
    int secondaryMaterialIndex = -1,
    structure::LayerAxis layerAxis = structure::LayerAxis::Y
);
std::vector<BrokenProjectionCell> takeBrokenProjectionCells(LocalPlayer& player);

ProjectionQuery queryProjection(LocalPlayer& player, BlockPos const& worldPos, bool localPlacement = false);

std::vector<RangeCandidate> queryMissingCellsInRange(
    LocalPlayer& player, Vec3 const& center, float radius, bool localPlacement = false);
std::optional<RangeCandidate> queryCurrentPlacementCandidate(BlockPos const& position, int dimension);

} // namespace lholo::projection
