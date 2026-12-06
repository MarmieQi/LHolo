#include "structure/capture/ChunkStructureMerger.h"
#include "structure/capture/CaptureChunkLayout.h"

#include "mc/deps/nbt/CompoundTagVariant.h"

#include <stdexcept>
#include <utility>
#include <zlib.h>

namespace lholo::structure::capture {
namespace {

void unpackStructure(CompoundTag& root) {
    if (!root.contains("compression") || root.at("compression").get<IntTag>().data == 0) return;
    if (root.at("compression").get<IntTag>().data != 1)
        throw std::runtime_error("Unsupported captured structure compression");
    auto const& bytes = root.at("structure").get<ByteArrayTag>();
    z_stream stream{};
    stream.next_in = const_cast<Bytef*>(bytes.data());
    stream.avail_in = static_cast<uInt>(bytes.size());
    if (inflateInit(&stream) != Z_OK) throw std::runtime_error("Failed to initialize structure decompression");
    struct EndInflate {
        z_stream& stream;
        ~EndInflate() { inflateEnd(&stream); }
    } end{stream};
    std::string decoded;
    std::array<Bytef, 32768> buffer;
    int status;
    do {
        stream.next_out = buffer.data();
        stream.avail_out = static_cast<uInt>(buffer.size());
        status = inflate(&stream, Z_NO_FLUSH);
        if (status != Z_OK && status != Z_STREAM_END) throw std::runtime_error("Invalid compressed captured structure");
        decoded.append(reinterpret_cast<char const*>(buffer.data()), buffer.size() - stream.avail_out);
    } while (status != Z_STREAM_END);
    auto structure = CompoundTag::fromBinaryNbt(decoded);
    if (!structure) throw std::runtime_error("Invalid captured structure NBT");
    root["structure"] = std::move(*structure);
    root.erase("compression");
}

ListTag coordinates(int x, int y, int z) {
    ListTag result;
    for (int value : {x, y, z}) result.add(std::make_unique<IntTag>(value));
    return result;
}

} // namespace

ChunkStructureMerger::ChunkStructureMerger(Bounds bounds, std::array<int, 3> size, bool includeEntities)
    : bounds_(bounds), size_(size), includeEntities_(includeEntities) {}

void ChunkStructureMerger::merge(CompoundTag& source, Point const& start, std::array<int, 3> const& partSize) {
    unpackStructure(source);
    auto& structure = source.at("structure").get<CompoundTag>();
    auto& layers = structure.at("block_indices").get<ListTag>();
    auto& defaults = structure.at("palette").get<CompoundTag>().at("default").get<CompoundTag>();
    auto& sourcePalette = defaults.at("block_palette").get<ListTag>();
    auto const volume = static_cast<std::size_t>(size_[0]) * size_[1] * size_[2];
    auto const partVolume = static_cast<std::size_t>(partSize[0]) * partSize[1] * partSize[2];
    if (layers.empty() || layers.size() > 2) throw std::runtime_error("Invalid captured block layers");
    if (primary_.empty()) primary_.resize(volume, -1);

    std::vector<int> remap;
    remap.reserve(sourcePalette.size());
    for (auto& block : sourcePalette) {
        auto signature = block.get<CompoundTag>().toBinaryNbt(true);
        auto const [entry, added] = paletteIds_.try_emplace(std::move(signature), static_cast<int>(palette_.size()));
        if (added) palette_.add(std::move(block));
        remap.push_back(entry->second);
    }

    std::array const offset{start.x - bounds_.min.x, start.y - bounds_.min.y, start.z - bounds_.min.z};
    auto targetIndex = [&](std::size_t index) {
        return captureDestinationIndex(index, partSize, offset, size_);
    };
    for (std::size_t layer = 0; layer < layers.size(); ++layer) {
        auto const& indices = layers[layer];
        if (indices.size() != partVolume) throw std::runtime_error("Invalid captured block index count");
        auto& target = layer == 0 ? primary_ : secondary_;
        auto copy = [&](auto const& input, auto read) {
            for (std::size_t index = 0; index < input.size(); ++index) {
                int const id = read(input[index]);
                if (id < 0) continue;
                if (target.empty()) target.resize(volume, -1);
                target[targetIndex(index)] = remap.at(id);
            }
        };
        if (indices.getId() == Tag::IntArray) copy(indices.get<IntArrayTag>(), [](int id) { return id; });
        else copy(indices.get<ListTag>(), [](UniqueTagPtr const& tag) { return tag.get<IntTag>().data; });
    }

    // Block entity payloads and ordinary entity positions remain in world coordinates.
    // Only position-data keys (linear indices) and the structure origin change.
    if (defaults.contains("block_position_data")) {
        for (auto& [index, entry] : defaults.at("block_position_data").get<CompoundTag>()) {
            auto const localIndex = std::stoull(index);
            if (localIndex >= partVolume) throw std::runtime_error("Invalid captured block position");
            positions_[std::to_string(targetIndex(localIndex))] = std::move(entry);
        }
    }
    if (includeEntities_) {
        for (auto& entity : structure.at("entities").get<ListTag>()) {
            auto const& tag = entity.get<CompoundTag>();
            if (tag.contains("UniqueID", Tag::Int64) && !entityIds_.insert(tag.at("UniqueID").get<Int64Tag>().data).second)
                continue;
            entities_.add(std::move(entity));
        }
    }
    if (root_.empty()) {
        source.erase("structure");
        root_ = std::move(source);
    }
}

std::shared_ptr<CompoundTag const> ChunkStructureMerger::assembledShared() {
    if (assembled_) return assembled_;
    ListTag layers;
    layers.add(std::make_unique<IntArrayTag>(std::move(primary_)));
    if (!secondary_.empty()) layers.add(std::make_unique<IntArrayTag>(std::move(secondary_)));
    CompoundTag defaults, palettes, structure;
    defaults["block_palette"] = std::move(palette_);
    defaults["block_position_data"] = std::move(positions_);
    palettes["default"] = std::move(defaults);
    structure["palette"] = std::move(palettes);
    structure["entities"] = std::move(entities_);
    structure["block_indices"] = std::move(layers);
    root_["format_version"] = 2;
    root_["size"] = coordinates(size_[0], size_[1], size_[2]);
    root_["structure_world_origin"] = coordinates(bounds_.min.x, bounds_.min.y, bounds_.min.z);
    root_["structure"] = std::move(structure);
    assembled_ = std::make_shared<CompoundTag>(std::move(root_));
    return assembled_;
}

CompoundTag const& ChunkStructureMerger::assembled() {
    return *assembledShared();
}

} // namespace lholo::structure::capture
