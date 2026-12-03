#include "structure/formats/McstructureInput.h"

#include <algorithm>
#include <charconv>
#include "structure/formats/StructureFileLimits.h"
#include <share.h>
#include <stdexcept>
#include <windows.h>
#include <zlib.h>

namespace lholo::structure::detail {
namespace {
void require(bool ok, char const* message) {
    if (!ok) throw std::runtime_error(message);
}
constexpr int widths[] = {0, 1, 2, 4, 8, 4, 8};
}

std::int64_t McstructureInput::position() const {
    auto p = _ftelli64(mFile.get());
    require(p >= 0, "无法获取 mcstructure 文件位置");
    return p;
}

void McstructureInput::seek(std::int64_t offset) const {
    require(offset >= 0 && offset <= mLength && _fseeki64(mFile.get(), offset, SEEK_SET) == 0,
            "mcstructure NBT 数据被截断");
}

void McstructureInput::read(void* out, std::size_t size) const {
    require(fread(out, 1, size, mFile.get()) == size, "无法读取完整的 mcstructure NBT");
}

int McstructureInput::count() const {
    int n = number<std::int32_t>();
    require(n >= 0, "mcstructure NBT 长度无效");
    return n;
}

std::string McstructureInput::name() const {
    std::string s(number<std::uint16_t>(), '\0');
    read(s.data(), s.size());
    return s;
}

std::string McstructureInput::bytes(Range r) const {
    seek(r.offset);
    std::string s(static_cast<std::size_t>(r.length), '\0');
    read(s.data(), s.size());
    return s;
}

void McstructureInput::skip(unsigned type, unsigned depth) const {
    require(depth <= 512, "mcstructure NBT 嵌套过深");
    if (type >= 1 && type <= 6) { seek(position() + widths[type]); return; }
    if (type == 7 || type == 11 || type == 12) {
        auto length = std::int64_t{count()} * (type == 7 ? 1 : type == 11 ? 4 : 8);
        seek(position() + length);
    } else if (type == 8) {
        auto length = number<std::uint16_t>();
        seek(position() + length);
    } else if (type == 9) {
        auto element = number<std::uint8_t>();
        auto n = count();
        require(element <= 12 && (element || !n), "mcstructure NBT 列表类型无效");
        if (element <= 6) seek(position() + std::int64_t{n} * widths[element]);
        else for (int i = 0; i < n; ++i) skip(element, depth + 1);
    } else if (type == 10) {
        while (auto child = number<std::uint8_t>()) {
            auto length = number<std::uint16_t>();
            seek(position() + length);
            skip(child, depth + 1);
        }
    } else throw std::runtime_error("mcstructure NBT 标签类型无效");
}

void McstructureInput::readPositions() {
    while (auto type = number<std::uint8_t>()) {
        auto key = name();
        std::uint32_t index{};
        auto parsed = std::from_chars(key.data(), key.data() + key.size(), index);
        if (type != 10 || parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size()) {
            skip(type);
            continue;
        }
        while (auto child = number<std::uint8_t>()) {
            auto field = name();
            auto start = position();
            skip(child);
            if (child == 10 && field == "block_entity_data") mEntities[index] = {start, position() - start};
        }
    }
}

void McstructureInput::readPalette() {
    while (auto type = number<std::uint8_t>()) {
        if (name() != "default" || type != 10) { skip(type); continue; }
        while (auto field = number<std::uint8_t>()) {
            auto start = position() - 1;
            auto key = name();
            if (field == 10 && key == "block_position_data") readPositions();
            else {
                skip(field);
                if (field == 9 && key == "block_palette") mPalette = {start, position() - start};
            }
        }
    }
}

void McstructureInput::readStructure() {
    while (auto type = number<std::uint8_t>()) {
        auto key = name();
        if (key == "palette" && type == 10) readPalette();
        else if (key == "block_indices" && type == 9) {
            auto kind = number<std::uint8_t>();
            layers = count();
            require((kind == 9 || kind == 11) && (layers == 1 || layers == 2), "mcstructure 索引层类型或数量无效");
            listLayers = kind == 9;
            for (int i = 0; i < layers; ++i) {
                if (listLayers) require(number<std::uint8_t>() == 3, "mcstructure 索引层需为整数列表");
                auto length = count();
                mIndices[i] = {position(), length};
                seek(mIndices[i].offset + 4LL * length);
            }
        } else skip(type);
    }
}

void McstructureInput::inflateStructure() {
    wchar_t directory[MAX_PATH + 1]{}, path[MAX_PATH + 1]{};
    auto length = GetTempPathW(MAX_PATH + 1, directory);
    require(length && length <= MAX_PATH && GetTempFileNameW(directory, L"lho", 0, path),
            "无法创建 mcstructure 解压临时文件");
    File decoded{_wfsopen(path, L"w+bD", _SH_DENYRW), &std::fclose};
    if (!decoded) { DeleteFileW(path); throw std::runtime_error("无法打开 mcstructure 解压临时文件"); }
    seek(mCompressed.offset);
    std::int64_t remaining = mCompressed.length;
    std::array<Bytef, 65536> in, out;
    z_stream stream{};
    require(inflateInit(&stream) == Z_OK, "无法初始化 mcstructure 解压器");
    struct End { z_stream& stream; ~End() { inflateEnd(&stream); } } end{stream};
    int status;
    do {
        if (!stream.avail_in && remaining) {
            auto n = static_cast<uInt>(std::min<std::int64_t>(in.size(), remaining));
            read(in.data(), n);
            stream.next_in = in.data();
            stream.avail_in = n;
            remaining -= n;
        }
        stream.next_out = out.data();
        stream.avail_out = static_cast<uInt>(out.size());
        status = inflate(&stream, Z_NO_FLUSH);
        require(status == Z_OK || status == Z_STREAM_END, "mcstructure zlib 数据损坏或不完整");
        auto n = out.size() - stream.avail_out;
        require(fwrite(out.data(), 1, n, decoded.get()) == n, "无法写入 mcstructure 解压临时文件");
    } while (status != Z_STREAM_END);
    require(!remaining && !stream.avail_in, "mcstructure zlib 包含多余数据");
    require(fflush(decoded.get()) == 0, "无法完成 mcstructure 解压临时文件");
    mFile = std::move(decoded);
    mLength = position();
    seek(0);
}

McstructureInput::McstructureInput(std::filesystem::path const& path)
: mFile(_wfsopen(path.c_str(), L"rb", _SH_DENYWR), &std::fclose) {
    require(bool(mFile), "无法打开 mcstructure 文件");
    require(_fseeki64(mFile.get(), 0, SEEK_END) == 0, "无法读取 mcstructure 长度");
    mLength = position();
    seek(0);
    require(number<std::uint8_t>() == 10, "mcstructure 根标签需为 Compound");
    name();
    int compression = 0;
    bool plain = false;
    while (auto type = number<std::uint8_t>()) {
        auto key = name();
        if (key == "size" || key == "structure_world_origin") {
            require(type == 9 && number<std::uint8_t>() == 3 && count() == 3, "mcstructure 坐标或尺寸无效");
            auto& values = key == "size" ? size : origin;
            read(values.data(), sizeof(int) * 3);
        } else if (key == "format_version" || key == "compression") {
            require(type == 3, "mcstructure 版本或压缩标签无效");
            (key == "compression" ? compression : version) = number<int>();
        } else if (key == "structure" && type == 10) {
            plain = true;
            readStructure();
        } else if (key == "structure" && type == 7) {
            auto length = count();
            mCompressed = {position(), length};
            seek(mCompressed.offset + length);
        } else skip(type);
    }
    if (compression == 1 && !plain && mCompressed.length) {
        inflateStructure();
        require(number<std::uint8_t>() == 10, "mcstructure 解压后的结构标签无效");
        name();
        readStructure();
        require(position() == mLength, "mcstructure 解压结构包含多余数据");
    } else require(!compression && plain && !mCompressed.length, "mcstructure 压缩方式与结构标签不匹配");
    require(layers && mPalette.length, "mcstructure 缺少索引或方块调色板");
    auto count = mcstructureVolume(size);
    require(count.has_value(), "mcstructure 尺寸超过 NBT 索引层可表示范围");
    volume = *count;
    for (int i = 0; i < layers; ++i)
        require(mIndices[i].length == volume, "mcstructure 索引数量与尺寸不匹配");
}

void McstructureInput::readLayer(int layer, std::uint32_t first, std::span<int> destination) const {
    if (layer < 0 || layer >= layers || first > volume || destination.size() > volume - first)
        throw std::out_of_range("mcstructure 索引读取超出层范围");
    seek(mIndices[layer].offset + 4LL * first);
    read(destination.data(), destination.size_bytes());
}

std::string McstructureInput::paletteNbt() const {
    // Feed the retained named block_palette list to the game's normal NBT decoder.
    return std::string("\x0a\0\0", 3) + bytes(mPalette) + '\0';
}

std::string McstructureInput::entityNbt(std::uint32_t index) const {
    auto found = mEntities.find(index);
    if (found == mEntities.end()) return {};
    return std::string("\x0a\0\0", 3) + bytes(found->second);
}
} // namespace lholo::structure::detail
