#pragma once
#include <filesystem>
#include <memory>
#include <string>

namespace lholo::structure {
struct LoadedStructure;
namespace detail {
std::shared_ptr<LoadedStructure> loadMcstructure(std::filesystem::path const& path, std::string& error);
}
}
