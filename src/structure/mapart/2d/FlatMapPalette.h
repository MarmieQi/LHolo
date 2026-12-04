#pragma once

#include "structure/mapart/MapArtColorGroups.h"

namespace lholo::structure::mapart {

using FlatMapPalette = MapArtColorGroups;
FlatMapPalette buildFlatMapPalette(std::vector<MapArtMaterial> const& materials);

}
