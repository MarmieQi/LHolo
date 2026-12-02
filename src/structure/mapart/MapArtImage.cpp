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

std::uint32_t packLinearRgb(std::array<float, 3> const& color) {
    return (linearToSrgbByte(color[0]) << 16) | (linearToSrgbByte(color[1]) << 8) | linearToSrgbByte(color[2]);
}

std::array<float, 3> sampleLinearPixel(
    unsigned char const* pixel, std::array<float, 256> const& lut
) {
    float const alpha = static_cast<float>(pixel[3]) / 255.0f;
    float const background = 1.0f - alpha;
    return {
        lut[pixel[0]] * alpha + background,
        lut[pixel[1]] * alpha + background,
        lut[pixel[2]] * alpha + background,
    };
}

std::vector<std::array<float, 3>> blur3x3(
    std::vector<std::array<float, 3>> const& src, int width, int height
) {
    auto const count = static_cast<std::size_t>(width) * height;
    std::vector<std::array<float, 3>> temp(count), out(count);
    for (int y = 0; y < height; ++y) {
        auto const row = static_cast<std::size_t>(y) * width;
        for (int x = 0; x < width; ++x) {
            auto const& left = src[row + static_cast<std::size_t>(std::max(0, x - 1))];
            auto const& center = src[row + static_cast<std::size_t>(x)];
            auto const& right = src[row + static_cast<std::size_t>(std::min(width - 1, x + 1))];
            for (int c = 0; c < 3; ++c)
                temp[row + static_cast<std::size_t>(x)][c] = 0.25f * left[c] + 0.5f * center[c] + 0.25f * right[c];
        }
    }
    for (int y = 0; y < height; ++y) {
        auto const up = static_cast<std::size_t>(std::max(0, y - 1)) * width;
        auto const mid = static_cast<std::size_t>(y) * width;
        auto const down = static_cast<std::size_t>(std::min(height - 1, y + 1)) * width;
        for (int x = 0; x < width; ++x) {
            auto const col = static_cast<std::size_t>(x);
            for (int c = 0; c < 3; ++c)
                out[mid + col][c] = 0.25f * temp[up + col][c] + 0.5f * temp[mid + col][c] + 0.25f * temp[down + col][c];
        }
    }
    return out;
}

MapPixels resampleNearest(MapArtImage const& image, MapArtCrop crop, int targetWidth, int targetHeight) {
    auto const [left, top, cropWidth, cropHeight] = crop;
    auto const& lut = srgbToLinearLut();
    MapPixels result{targetWidth, targetHeight, std::vector<std::uint32_t>(static_cast<std::size_t>(targetWidth) * targetHeight)};
    for (int z = 0; z < targetHeight; ++z) {
        int const row = std::min(cropHeight - 1, (2 * z + 1) * cropHeight / (2 * targetHeight));
        for (int x = 0; x < targetWidth; ++x) {
            int const col = std::min(cropWidth - 1, (2 * x + 1) * cropWidth / (2 * targetWidth));
            auto const* pixel = image.rgba.get() + ((top + row) * image.width + left + col) * 4;
            result.rgb[static_cast<std::size_t>(z) * targetWidth + x] = pixel[3] == 255
                ? (static_cast<std::uint32_t>(pixel[0]) << 16)
                    | (static_cast<std::uint32_t>(pixel[1]) << 8)
                    | static_cast<std::uint32_t>(pixel[2])
                : packLinearRgb(sampleLinearPixel(pixel, lut));
        }
    }
    return result;
}

MapPixels resampleAreaOrPerceptual(
    MapArtImage const& image, MapArtCrop crop, int targetWidth, int targetHeight, bool perceptual
) {
    auto const [left, top, cropWidth, cropHeight] = crop;
    auto const& lut = srgbToLinearLut();
    auto const count = static_cast<std::size_t>(targetWidth) * targetHeight;
    std::vector<std::array<float, 3>> mean(count);
    std::vector<std::array<float, 3>> meanSq(perceptual ? count : 0);

    for (int z = 0; z < targetHeight; ++z) {
        int const firstZ = z * cropHeight / targetHeight;
        int const endZ = std::max(firstZ + 1, (z + 1) * cropHeight / targetHeight);
        for (int x = 0; x < targetWidth; ++x) {
            int const firstX = x * cropWidth / targetWidth;
            int const endX = std::max(firstX + 1, (x + 1) * cropWidth / targetWidth);
            std::array<float, 3> sum{}, sumSq{};
            for (int row = firstZ; row < endZ; ++row) {
                for (int col = firstX; col < endX; ++col) {
                    auto const* pixel = image.rgba.get() + ((top + row) * image.width + left + col) * 4;
                    auto const linear = sampleLinearPixel(pixel, lut);
                    for (int c = 0; c < 3; ++c) {
                        sum[c] += linear[c];
                        if (perceptual) sumSq[c] += linear[c] * linear[c];
                    }
                }
            }
            float const invCount = 1.0f / static_cast<float>((endZ - firstZ) * (endX - firstX));
            auto const idx = static_cast<std::size_t>(z) * targetWidth + x;
            for (int c = 0; c < 3; ++c) {
                mean[idx][c] = sum[c] * invCount;
                if (perceptual) meanSq[idx][c] = sumSq[c] * invCount;
            }
        }
    }

    MapPixels result{targetWidth, targetHeight, std::vector<std::uint32_t>(count)};
    if (!perceptual) {
        for (std::size_t i = 0; i < count; ++i)
            result.rgb[i] = packLinearRgb(mean[i]);
        return result;
    }

    // Closed-form SSIM-based perceptual downscaling (Oztireli & Gross, SIGGRAPH 2015).
    std::vector<std::array<float, 3>> downSq(count);
    for (std::size_t i = 0; i < count; ++i)
        for (int c = 0; c < 3; ++c) downSq[i][c] = mean[i][c] * mean[i][c];
    auto const muD = blur3x3(mean, targetWidth, targetHeight);
    auto const mDSq = blur3x3(downSq, targetWidth, targetHeight);
    auto const mISq = blur3x3(meanSq, targetWidth, targetHeight);

    constexpr float kVarEpsilon = 1e-4f;
    constexpr float kMaxGain = 2.5f;
    for (std::size_t i = 0; i < count; ++i) {
        std::array<float, 3> out{};
        for (int c = 0; c < 3; ++c) {
            float const mu = muD[i][c];
            float const muSq = mu * mu;
            float const varD = std::max(0.0f, mDSq[i][c] - muSq);
            float const varI = std::max(0.0f, mISq[i][c] - muSq);
            float const gain = varD > 1e-6f
                ? std::clamp(std::sqrt(varI / (varD + kVarEpsilon)), 1.0f, kMaxGain)
                : 1.0f;
            out[c] = mu + gain * (mean[i][c] - mu);
        }
        result.rgb[i] = packLinearRgb(out);
    }
    return result;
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

MapPixels cropMapArtImage(
    MapArtImage const& image, MapArtCrop crop, int targetWidth, int targetHeight, MapArtResample resample
) {
    if (resample == MapArtResample::Nearest)
        return resampleNearest(image, crop, targetWidth, targetHeight);
    return resampleAreaOrPerceptual(image, crop, targetWidth, targetHeight, resample == MapArtResample::Perceptual);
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
