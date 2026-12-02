#pragma once

#include "structure/mapart/MapArtResult.h"
#include "structure/mapart/2d/FlatMapPalette.h"

namespace lholo::structure::mapart {

MapArtResult makeFlatMapArt(
    MapPixels const& pixels,
    FlatMapPalette const& palette,
    MapArtDither dither = MapArtDither::None
);

}
