#pragma once

#include "structure/mapart/MapArtResult.h"

#include <filesystem>
#include <memory>
#include <optional>

namespace lholo::structure::mapart {

enum class MapArtResample { Area, Perceptual, Nearest };

struct MapArtCrop {
    int x{}, y{}, width{}, height{};
};

struct MapArtImage {
    int width{}, height{};
    std::shared_ptr<unsigned char const[]> rgba;
};

std::optional<MapArtImage> readMapArtImage(std::filesystem::path const&);
MapPixels cropMapArtImage(
    MapArtImage const&, MapArtCrop crop, int targetWidth, int targetHeight,
    MapArtResample resample = MapArtResample::Area
);
std::string encodeMapArtSource(MapArtImage const&);
std::string encodeMapArtPreview(MapPixels const&);

}
