#include "structure/formats/McstructureOutput.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <vector>
#include <windows.h>

namespace lholo::structure {
bool writeIndexedMcstructure(std::filesystem::path const& output, std::string prefix,
                             std::string_view tail, std::int32_t count, FillStructureIndices const& fill) {
    prefix.pop_back(); // Append the structure compound before the root's end tag.
    using namespace std::string_view_literals;
    prefix += "\x0a\x09\0structure"sv;
    prefix += "\x09\x0d\0block_indices\x0b\x01\0\0\0"sv;
    prefix.append(reinterpret_cast<char const*>(&count), sizeof(count));
    // Only the compound payload (entities, palette, end) follows the index layer.
    auto suffix = tail.substr(3);

    wchar_t temporary[MAX_PATH + 1]{};
    auto directory = std::filesystem::absolute(output).parent_path();
    if (!GetTempFileNameW(directory.c_str(), L"lho", 0, temporary)) return false;
    struct RemoveTemporary {
        wchar_t const* path;
        ~RemoveTemporary() { DeleteFileW(path); }
    } cleanup{temporary};
    std::ofstream file(std::filesystem::path{temporary}, std::ios::binary);
    file.write(prefix.data(), prefix.size());
    auto const volume = static_cast<std::size_t>(count);
    std::vector<int> buffer(std::min<std::size_t>(volume, 65536));
    for (std::size_t first = 0; file && first < volume; first += buffer.size()) {
        auto chunk = std::span(buffer).first(std::min(buffer.size(), volume - first));
        fill(first, chunk);
        file.write(reinterpret_cast<char const*>(chunk.data()), chunk.size_bytes());
    }
    file.write(suffix.data(), suffix.size());
    file.put(0);
    file.close();
    return file && MoveFileExW(temporary, output.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
}
