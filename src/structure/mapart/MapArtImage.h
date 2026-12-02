#pragma once

#include "structure/mapart/MapArtResult.h"

#include <filesystem>
#include <memory>
#include <optional>

namespace lholo::structure::mapart {

struct MapArtCrop {
    int x{}, y{}, size{};
};

struct MapArtImage {
    int width{}, height{};
    std::shared_ptr<unsigned char const[]> rgba;
};

std::optional<MapArtImage> readMapArtImage(std::filesystem::path const&);
MapPixels cropMapArtImage(MapArtImage const&, MapArtCrop crop);
std::string encodeMapArtSource(MapArtImage const&);

}
