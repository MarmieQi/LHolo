#include "structure/mapart/MapArtImage.h"

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>

namespace lholo::structure::mapart {
namespace {

std::array<float, 256> const& srgbToLinearLut() {
    static auto const lut = [] {
        std::array<float, 256> table{};
        for (int i = 0; i < 256; ++i) {
            float const v = static_cast<float>(i) / 255.0f;
            table[static_cast<std::size_t>(i)] = v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
        }
        return table;
    }();
    return lut;
}

std::uint32_t linearToSrgbByte(float value) {
    float const clamped = std::clamp(value, 0.0f, 1.0f);
    float const srgb = clamped <= 0.0031308f ? clamped * 12.92f : 1.055f * std::pow(clamped, 1.0f / 2.4f) - 0.055f;
    return static_cast<std::uint32_t>(std::lround(std::clamp(srgb, 0.0f, 1.0f) * 255.0f));
}

} // namespace

std::optional<MapArtImage> readMapArtImage(std::filesystem::path const& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    auto const count = file.tellg();
    if (count <= 0 || count > 64 * 1024 * 1024) return {};
    std::vector<stbi_uc> bytes(static_cast<std::size_t>(count));
    if (!file.seekg(0).read(reinterpret_cast<char*>(bytes.data()), count)) return {};

    MapArtImage image;
    auto* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &image.width, &image.height,
        nullptr, STBI_rgb_alpha);
    if (!pixels) return {};
    image.rgba = std::shared_ptr<unsigned char const[]>(pixels, stbi_image_free);
    return image;
}

MapPixels cropMapArtImage(MapArtImage const& image, MapArtCrop crop, int targetWidth, int targetHeight) {
    auto const [left, top, cropWidth, cropHeight] = crop;
    auto const& lut = srgbToLinearLut();
    MapPixels result{targetWidth, targetHeight, std::vector<std::uint32_t>(static_cast<std::size_t>(targetWidth) * targetHeight)};
    for (int z = 0; z < targetHeight; ++z) {
        int const firstZ = z * cropHeight / targetHeight;
        int const endZ = std::max(firstZ + 1, (z + 1) * cropHeight / targetHeight);
        for (int x = 0; x < targetWidth; ++x) {
            int const firstX = x * cropWidth / targetWidth;
            int const endX = std::max(firstX + 1, (x + 1) * cropWidth / targetWidth);
            std::array<float, 3> sum{};
            for (int row = firstZ; row < endZ; ++row)
                for (int col = firstX; col < endX; ++col) {
                    auto const* pixel = image.rgba.get() + ((top + row) * image.width + left + col) * 4;
                    float const alpha = static_cast<float>(pixel[3]) / 255.0f;
                    float const background = 1.0f - alpha;
                    for (int channel = 0; channel < 3; ++channel)
                        sum[channel] += lut[pixel[channel]] * alpha + background;
                }
            float const invCount = 1.0f / static_cast<float>((endZ - firstZ) * (endX - firstX));
            result.rgb[static_cast<std::size_t>(z) * targetWidth + x] =
                (linearToSrgbByte(sum[0] * invCount) << 16)
                | (linearToSrgbByte(sum[1] * invCount) << 8)
                | linearToSrgbByte(sum[2] * invCount);
        }
    }
    return result;
}

std::string encodeMapArtSource(MapArtImage const& image) {
    constexpr int maxSide = 1024;
    int const longest = std::max({image.width, image.height, maxSide});
    int const width = std::max(1, image.width * maxSide / longest);
    int const height = std::max(1, image.height * maxSide / longest);
    std::vector<unsigned char> bytes(static_cast<std::size_t>(width) * height * 4);
    for (int y = 0; y < height; ++y) {
        int const sourceY = y * image.height / height;
        for (int x = 0; x < width; ++x) {
            int const sourceX = x * image.width / width;
            std::copy_n(image.rgba.get() + (sourceY * image.width + sourceX) * 4, 4, bytes.data() + (y * width + x) * 4);
        }
    }
    std::string png;
    stbi_write_png_to_func([](void* out, void* data, int size) {
        static_cast<std::string*>(out)->append(static_cast<char const*>(data), static_cast<std::size_t>(size));
    }, &png, width, height, 4, bytes.data(), width * 4);
    return png;
}

std::string encodeMapArtPreview(MapPixels const& preview) {
    if (preview.width <= 0 || preview.height <= 0
        || preview.rgb.size() != static_cast<std::size_t>(preview.width) * preview.height)
        return {};
    constexpr int targetSide = 512;
    int const scale = std::max(1, targetSide / std::max(preview.width, preview.height));
    int const width = preview.width * scale;
    int const height = preview.height * scale;
    std::vector<unsigned char> bytes(static_cast<std::size_t>(width) * height * 3);
    for (int y = 0; y < preview.height; ++y) {
        for (int x = 0; x < preview.width; ++x) {
            auto const rgb = preview.rgb[static_cast<std::size_t>(y) * preview.width + x];
            unsigned char const pixel[3]{
                static_cast<unsigned char>((rgb >> 16) & 0xFFu),
                static_cast<unsigned char>((rgb >> 8) & 0xFFu),
                static_cast<unsigned char>(rgb & 0xFFu),
            };
            for (int dy = 0; dy < scale; ++dy) {
                auto* row = bytes.data() + (static_cast<std::size_t>(y * scale + dy) * width + x * scale) * 3;
                for (int dx = 0; dx < scale; ++dx)
                    std::copy_n(pixel, 3, row + dx * 3);
            }
        }
    }
    std::string png;
    stbi_write_png_to_func([](void* out, void* data, int size) {
        static_cast<std::string*>(out)->append(static_cast<char const*>(data), static_cast<std::size_t>(size));
    }, &png, width, height, 3, bytes.data(), width * 3);
    return png;
}

}
