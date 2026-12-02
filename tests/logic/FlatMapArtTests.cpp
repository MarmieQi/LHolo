#include "structure/mapart/2d/FlatMapArt.h"
#include "structure/mapart/MapArtImage.h"

#include <algorithm>
#include <stdexcept>

int runFlatMapArtTests() {
    using namespace lholo::structure::mapart;
    constexpr int x = 3, z = 11;
    FlatMapPalette const palette{{"minecraft:red_concrete", 0xb02020}, {"minecraft:blue_concrete", 0x2020b0}};
    MapPixels image;
    image.fill(0xb12121);
    image[z * kMapSide + x] = 0x2424b4;

    auto const result = makeFlatMapArt(image, palette);
    if (result.size != std::array{kMapSide, 1, kMapSide} || result.indices.size() != image.size()
        || result.palette.size() != 2)
        throw std::runtime_error("Flat map art must generate one 128 by 128 block layer");
    if (result.indices[x * kMapSide + z] != 1 || result.indices[z * kMapSide + x] != 0)
        throw std::runtime_error("Exported X/Z indices must use the closest colors in the correct order");
    auto rgba = std::make_shared<unsigned char[]>(1 * 3 * 4);
    unsigned char const stripes[]{255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255};
    std::copy_n(stripes, std::size(stripes), rgba.get());
    for (auto const& source : {MapArtImage{1, 3, rgba}, MapArtImage{3, 1, rgba}}) {
        auto const horizontal = source.width > source.height;
        if (cropMapArtImage(source, {0, 0, 1}).front() != 0xff0000
            || cropMapArtImage(source, {horizontal ? 1 : 0, horizontal ? 0 : 1, 1}).front() != 0x00ff00
            || cropMapArtImage(source, {horizontal ? 2 : 0, horizontal ? 0 : 2, 1}).back() != 0x0000ff)
            throw std::runtime_error("Dragging the square selects the correct source pixels along both axes");
    }
    return 0;
}
