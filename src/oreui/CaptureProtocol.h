#pragma once
#include "structure/capture/CaptureActions.h"
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string_view>

namespace lholo::oreui {
inline constexpr std::size_t kCaptureIntentMaxBytes = 256 * 1024;
inline constexpr std::size_t kWorldSelectionIntentMaxBytes = 4096;
std::optional<structure::capture::CustomStructure> parseCustomStructure(nlohmann::json const& value);
std::optional<structure::capture::Request> parseCaptureIntent(std::string_view payload);
std::optional<structure::capture::Request> parseWorldSelectionIntent(std::string_view payload);
}
