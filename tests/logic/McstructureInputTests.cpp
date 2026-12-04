#include "structure/CellCoverage.h"
#include "structure/formats/McstructureInput.h"
#include "structure/formats/McstructureOutput.h"
#include "structure/formats/McstructureExportWriter.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <windows.h>

namespace {
using namespace std::string_view_literals;
std::string fixture(char const* name) {
    auto folder = std::filesystem::current_path();
    for (;;) {
        std::ifstream input(folder / "tests" / "fixtures" / "mcstructure" / name, std::ios::binary);
        if (input) return {std::istreambuf_iterator<char>{input}, {}};
        auto parent = folder.parent_path();
        if (parent == folder) throw std::runtime_error("Missing mcstructure test fixture");
        folder = parent;
    }
}
void integer(std::string& s, int value) { s.append(reinterpret_cast<char const*>(&value), 4); }
std::string envelope(std::string const& payload, bool compressed, int version = 2) {
    std::string s("\x0a\0\0", 3);
    if (compressed) {
        s += "\x07\x09\0structure"sv;
        integer(s, static_cast<int>(payload.size()));
        s += payload;
        s += "\x03\x0b\0compression"sv;
        integer(s, 1);
    } else {
        s += "\x0a\x09\0structure"sv;
        s += std::string_view(payload).substr(3);
    }
    s += "\x09\x04\0size\x03"sv;
    integer(s, 3);
    for (int i : {3, 3, 3}) integer(s, i);
    s += "\x03\x0e\0format_version"sv;
    integer(s, version);
    s += '\0';
    return s;
}
struct Temporary {
    wchar_t path[MAX_PATH + 1]{};
    Temporary() {
        if (!GetTempFileNameW(std::filesystem::temp_directory_path().c_str(), L"lho", 0, path))
            throw std::runtime_error("Cannot create test file");
    }
    ~Temporary() { DeleteFileW(path); }
    void write(std::string const& bytes) const {
        std::ofstream f(std::filesystem::path{path}, std::ios::binary);
        f.write(bytes.data(), bytes.size());
        f.close();
        if (!f) throw std::runtime_error("Cannot write test fixture");
    }
};
}

int runMcstructureInputTests() try {
    using namespace lholo::structure;
    using detail::McstructureInput;
    auto check = [](bool ok, char const* message) { if (!ok) throw std::runtime_error(message); };
    Temporary file;
    auto const plain = fixture("native-format-2.nbt");
    auto const zipped = fixture("native-format-2.zlib");
    std::array<int, 27> reference{};
    for (bool compressed : {false, true}) {
        file.write(envelope(compressed ? zipped : plain, compressed));
        McstructureInput input(file.path);
        check(input.volume == 27 && input.layers == 1 && !input.listLayers, "format 2 shape");
        check(input.paletteNbt().find("minecraft:smooth_stone") != std::string::npos, "palette survives streaming");
        std::array<int, 27> cells{};
        input.readLayer(0, 0, cells);
        if (!compressed) reference = cells;
        check(cells == reference && std::count(cells.begin(), cells.end(), 1) == 5, "native index layer");
    }
    // Compressed spool uses `<cacheDir>/mcstructure/` and auto-deletes on close.
    {
        auto const cacheRoot = std::filesystem::path{file.path}.parent_path() / "lholo_test_cache";
        std::error_code ec;
        std::filesystem::remove_all(cacheRoot, ec);
        struct ResetCacheDir {
            std::filesystem::path const& root;
            ~ResetCacheDir() {
                setMcstructureCacheDir({});
                std::error_code removeEc;
                std::filesystem::remove_all(root, removeEc);
            }
        } guard{cacheRoot};
        setMcstructureCacheDir(cacheRoot);
        file.write(envelope(zipped, true));
        {
            McstructureInput input(file.path);
            auto const spoolDir = cacheRoot / "mcstructure";
            check(std::filesystem::is_directory(spoolDir), "compressed inflate creates cache/mcstructure");
            auto it = std::filesystem::directory_iterator(spoolDir);
            check(it != std::filesystem::directory_iterator{}, "compressed spool exists while input is open");
            auto const spoolName = it->path().filename().string();
            check(spoolName.starts_with(".lholo_tmp_") && spoolName.size() == 17,
                  "compressed spool filename matches .lholo_tmp_XXXXXX");
            std::array<int, 27> cells{};
            input.readLayer(0, 0, cells);
            check(cells == reference, "compressed inflate reads from cache/mcstructure spool");
        }
        check(std::filesystem::directory_iterator(cacheRoot / "mcstructure") == std::filesystem::directory_iterator{},
              "delete-on-close removes spool when input closes");
    }
    // The production writer supplies the index layer between two small native metadata compounds.
    auto prefix = envelope(plain, false);
    prefix.erase(3, 12 + plain.size() - 3);
    auto tail = plain;
    tail.erase(3, tail.find("entities") - 3 - 3);
    auto pos = tail.find("block_position_data") + sizeof("block_position_data") - 1;
    auto actor = std::string("\x08\x02\0id\x05\0Chest\0"sv);
    tail.insert(pos, std::string("\x0a\x02\0" "26\x0a\x11\0block_entity_data"sv) + actor + '\0');
    check(writeIndexedMcstructure(file.path, prefix, tail, static_cast<int>(reference.size()), [&](auto first, auto out) {
        std::copy_n(reference.begin() + first, out.size(), out.begin());
    }), "write indexed structure");
    {
        McstructureInput input(file.path);
        std::array<int, 27> roundtrip{};
        input.readLayer(0, 0, roundtrip);
        check(roundtrip == reference, "streamed writer index round trip");
        check(input.entityNbt(26) == std::string("\x0a\0\0", 3) + actor && input.entityNbt(25).empty(),
              "entity NBT belongs to its original linear coordinate");
    }
    // A generation failure after the first full chunk must preserve the previous output.
    std::size_t generated = 0;
    bool interrupted = false;
    try {
        writeIndexedMcstructure(file.path, prefix, tail, 65537, [&](auto first, auto out) {
            check(first == generated, "contiguous export chunks");
            generated += out.size();
            if (first == 65536 && out.size() == 1) throw std::runtime_error("stop generation");
            std::ranges::fill(out, 0);
        });
    } catch (std::runtime_error const& error) {
        interrupted = std::string_view(error.what()) == "stop generation";
    }
    check(interrupted && generated == 65537, "split a full chunk and a one-cell tail");
    {
        McstructureInput previous(file.path);
        std::array<int, 27> cells{};
        previous.readLayer(0, 0, cells);
        check(previous.volume == 27 && cells == reference, "failed generation preserves the previous file");
    }
    {
        using namespace std::chrono_literals;
        auto const caller = std::this_thread::get_id();
        std::promise<void> entered, resume;
        auto release = resume.get_future().share();
        auto started = entered.get_future();
        std::future<bool> first, second, failed;
        {
            McstructureExportWriter writer;
            first = writer.submit(file.path, prefix, tail, 27, [&](auto, auto out) {
                entered.set_value();
                if (std::this_thread::get_id() == caller || release.wait_for(5s) != std::future_status::ready)
                    throw std::runtime_error("export did not run independently");
                std::ranges::fill(out, 1);
            });
            check(started.wait_for(5s) == std::future_status::ready, "worker reached the index producer");
            failed = writer.submit(file.path, prefix, tail, 27, [](auto, auto) { throw std::runtime_error("write failure"); });
            second = writer.submit(file.path, prefix, tail, 27, [reference](auto, auto out) {
                std::ranges::copy(reference, out.begin());
            });
            check(first.wait_for(0s) == std::future_status::timeout && second.wait_for(0s) == std::future_status::timeout,
                  "a blocked writer leaves the caller free to submit and poll");
            resume.set_value();
        }
        check(first.get() && !failed.get() && second.get(), "shutdown drains queued saves including failed jobs");
        McstructureInput finalFile(file.path);
        std::array<int, 27> cells{};
        finalFile.readLayer(0, 0, cells);
        check(cells == reference, "last submitted save wins for a shared destination");
    }
    // Replace one IntArray with two TAG_List<Int> layers of the same size.
    auto legacy = plain;
    auto type = legacy.find("block_indices") + sizeof("block_indices") - 1;
    legacy[type] = 9;
    legacy[type + 1] = 2;
    legacy.insert(type + 5, 1, '\x03');
    std::string second(1, '\x03');
    integer(second, 27);
    for (int i = 0; i < 27; ++i) integer(second, i == 26 ? 0 : -1);
    legacy.insert(type + 10 + 27 * 4, second);
    file.write(envelope(legacy, false, 1));
    {
        McstructureInput input(file.path);
        std::array<int, 2> tail{};
        input.readLayer(1, 25, tail);
        check(input.listLayers && input.layers == 2 && tail == std::array{-1, 0}, "legacy dual-layer slice");
    }
    auto reject = [&](std::string const& data) {
        file.write(data);
        try { McstructureInput invalid(file.path); }
        catch (std::exception const&) { return; }
        throw std::runtime_error("accepted invalid mcstructure");
    };
    reject(envelope(zipped.substr(0, zipped.size() - 1), true));
    auto corrupt = zipped;
    corrupt.back() ^= 1;
    reject(envelope(corrupt, true));
    reject(envelope(zipped + "extra", true));
    reject(envelope(zipped + zipped, true));
    reject(envelope(plain, true));
    auto bad = envelope(plain, false);
    bad.resize(50);
    reject(bad);
    auto mismatch = envelope(plain, false);
    mismatch[mismatch.find("size") + 9] = 4;
    reject(mismatch);

    CellCoverage coverage;
    std::vector<bool> expected;
    for (unsigned page = 0; page < 6; ++page) {
        auto n = page == 5 ? 101u : CellCoverage::pageSize;
        std::vector<std::uint16_t> cells;
        for (unsigned i = 0; i < n; ++i) {
            bool present = page == 1 || (page == 2 && i % 97 == 0) || (page == 3 && i % 2 == 0)
                || (page == 4 && i >= 500 && i < 65535) || (page == 5 && i == 100);
            expected.push_back(present);
            if (present) cells.push_back(static_cast<std::uint16_t>(i));
        }
        coverage.appendPage(cells, n);
    }
    for (unsigned i = 0; i < expected.size(); ++i) check(coverage.contains(i) == expected[i], "coverage lookup");
    std::vector<bool> visited(expected.size());
    for (std::size_t start = 0; start < visited.size(); start += 149) {
        auto end = std::min(visited.size(), start + 149);
        coverage.visitRanges(start, end, [&](auto lo, auto hi) {
            check(start <= lo && lo < hi && hi <= end, "range clipping");
            std::fill(visited.begin() + lo, visited.begin() + hi, true);
        });
    }
    check(visited == expected, "coverage range enumeration");
    std::puts("McstructureInputTests: passed");
    return 0;
} catch (std::exception const& e) {
    std::fprintf(stderr, "McstructureInputTests: %s\n", e.what());
    return 1;
}
