#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace lholo::structure {

// Sets the mod cache root (e.g. `<dataDir>/cache`) used for compressed
// `.mcstructure` inflate spools under `<cache>/mcstructure/`.
void setMcstructureCacheDir(std::filesystem::path directory);
std::filesystem::path mcstructureCacheDir();

namespace detail {

// Index layers remain in the file. A compressed structure uses a seekable,
// delete-on-close spool because the palette and second layer may follow the first.
class McstructureInput {
public:
    explicit McstructureInput(std::filesystem::path const& path);
    std::array<int, 3> size{}, origin{};
    int version{}, layers{};
    bool listLayers{};
    std::uint32_t volume{};
    std::string paletteNbt() const;
    std::string entityNbt(std::uint32_t index) const;
    std::size_t actorCount() const { return mActors.size(); }
    std::string actorNbt(std::size_t index) const;
    void readLayer(int layer, std::uint32_t first, std::span<int> destination) const;

private:
    using File = std::unique_ptr<std::FILE, decltype(&std::fclose)>;
    struct Range { std::int64_t offset{}, length{}; };
    File mFile{nullptr, &std::fclose};
    Range mPalette, mCompressed;
    std::unordered_map<std::uint32_t, Range> mEntities;
    std::vector<Range> mActors;
    std::array<Range, 2> mIndices{};
    std::int64_t mLength{};
    void readStructure();
    void readPalette();
    void readPositions();
    void inflateStructure();
    std::int64_t position() const;
    void seek(std::int64_t offset) const;
    void read(void* out, std::size_t bytes) const;
    template<class T> T number() const {
        T value;
        read(&value, sizeof(value));
        return value;
    }
    int count() const;
    std::string name() const;
    void skip(unsigned type, unsigned depth = 0) const;
    std::string bytes(Range range) const;
};

} // namespace detail
} // namespace lholo::structure
