#include "structure/mapart/2d/FlatMapPalette.h"

namespace lholo::structure::mapart {

FlatMapPalette buildFlatMapPalette(std::vector<MapArtMaterial> const& materials) {
    return groupMapArtColors(materials, 220);
}

}
