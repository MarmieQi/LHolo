#include "oreui/CaptureProtocol.h"
#include "structure/formats/StructureFileLimits.h"
#include "nlohmann/json.hpp"
#include <algorithm>
#include <limits>
#include <utility>

namespace lholo::oreui {
std::optional<structure::capture::CustomStructure> parseCustomStructure(nlohmann::json const& value) {
    using namespace structure::capture;
    CustomStructure custom;
    auto const& size = value.at("size");
    std::array const axes{"x", "y", "z"};
    for (std::size_t index = 0; index < axes.size(); ++index) {
        auto const& extent = size.at(axes[index]);
        if (!extent.is_number_unsigned()) return std::nullopt;
        auto const length = extent.get<std::uint64_t>();
        if (length == 0 || length > std::numeric_limits<int>::max()) return std::nullopt;
        custom.size[index] = static_cast<int>(length);
    }
    if (!structure::mcstructureVolume(custom.size)) return std::nullopt;
    auto const& layers = value.at("layers");
    if (!layers.is_array() || layers.size() > static_cast<std::size_t>(custom.size[1])) return std::nullopt;
    auto& fills = custom.layers;
    fills.reserve(layers.size());
    for (auto const& layer : layers) {
        auto const& y = layer.at("y");
        auto const& endY = layer.at("endY");
        if (!y.is_number_unsigned() || !endY.is_number_unsigned()
            || y.get<std::uint64_t>() > endY.get<std::uint64_t>()
            || endY.get<std::uint64_t>() >= static_cast<unsigned>(custom.size[1]))
            return std::nullopt;
        auto const& block = layer.at("block").get_ref<std::string const&>();
        if (block.empty()) return std::nullopt;
        fills.push_back({y.get<int>(), endY.get<int>(), block});
    }
    std::ranges::sort(fills, {}, &CustomLayerFill::y);
    for (std::size_t i = 1; i < fills.size(); ++i)
        if (fills[i - 1].endY >= fills[i].y) return std::nullopt;
    return custom;
}

namespace {
bool validId(nlohmann::json const& value) {
    return value.is_number_unsigned() && value.get<std::uint64_t>() <= 9007199254740991ULL;
}
}

std::optional<structure::capture::Request> parseCaptureIntent(std::string_view payload) {
    using namespace structure::capture;
    if (payload.size() > kCaptureIntentMaxBytes) return std::nullopt;
    try {
        auto const value = nlohmann::json::parse(payload);
        if (value.at("action") != "exportCustom" || !validId(value.at("id")) || value.at("id") == 0)
            return std::nullopt;
        auto custom = parseCustomStructure(value);
        if (!custom) return std::nullopt;
        Request request;
        request.action = Action::ExportCustom;
        request.id = value.at("id").get<std::uint64_t>();
        request.custom = std::move(*custom);
        return request;
    } catch (std::exception const&) { return std::nullopt; }
}

std::optional<structure::capture::Request> parseWorldSelectionIntent(std::string_view payload) {
    using namespace structure::capture;
    if (payload.size() > kWorldSelectionIntentMaxBytes) return std::nullopt;
    try {
        auto const value = nlohmann::json::parse(payload);
        auto const action = value.at("action").get<std::string>();
        if (action == "cancel") {
            Request request;
            request.action = Action::Cancel;
            return request;
        }
        if (!validId(value.at("id")) || value.at("id") == 0 || !validId(value.at("revision")))
            return std::nullopt;
        Request request;
        request.id = value.at("id").get<std::uint64_t>();
        request.revision = value.at("revision").get<std::uint64_t>();
        auto parseMode = [](nlohmann::json const& modeValue) -> std::optional<CaptureMode> {
            if (!modeValue.is_string()) return std::nullopt;
            auto const mode = modeValue.get<std::string>();
            if (mode == "client") return CaptureMode::Client;
            if (mode == "singleplayer") return CaptureMode::Singleplayer;
            return std::nullopt;
        };
        if (action == "apply") request.action = Action::Apply;
        else if (action == "first") request.action = Action::FirstFromPlayer;
        else if (action == "second") request.action = Action::SecondFromPlayer;
        else if (action == "clear") request.action = Action::Clear;
        else if (action == "start" || action == "save") {
            auto const mode = parseMode(value.at("mode"));
            if (!mode) return std::nullopt;
            request.action = action == "start" ? Action::Start : Action::Save;
            request.draft.mode = *mode;
        }
        else return std::nullopt;
        auto const& draft = value.at("draft");
        if (draft.contains("mode")) {
            auto const draftMode = parseMode(draft.at("mode"));
            if (!draftMode) return std::nullopt;
            if ((request.action == Action::Start || request.action == Action::Save) && *draftMode != request.draft.mode)
                return std::nullopt;
            request.draft.mode = *draftMode;
        }
        if (!draft.at("includeEntities").is_boolean()) return std::nullopt;
        request.draft.includeEntities = draft.at("includeEntities").get<bool>();
        auto parsePoint = [](auto const& point) -> std::optional<Point> {
            if (point.is_null()) return std::nullopt;
            auto coordinate = [](auto const& number) {
                if (number.is_number_unsigned() && number.template get<std::uint64_t>() > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) throw std::invalid_argument("coordinate range");
                if (!number.is_number_integer()) throw std::invalid_argument("coordinate");
                auto const n = number.template get<std::int64_t>();
                if (n < std::numeric_limits<int>::min() || n > std::numeric_limits<int>::max())
                    throw std::invalid_argument("coordinate range");
                return static_cast<int>(n);
            };
            return Point{coordinate(point.at("x")), coordinate(point.at("y")), coordinate(point.at("z"))};
        };
        request.draft.first = parsePoint(draft.at("first"));
        request.draft.second = parsePoint(draft.at("second"));
        if ((request.action == Action::Start || request.action == Action::Save) && (!request.draft.first || !request.draft.second)) return std::nullopt;
        return request;
    } catch (std::exception const&) { return std::nullopt; }
}
}
