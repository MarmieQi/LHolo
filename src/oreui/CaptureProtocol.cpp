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

std::optional<structure::capture::Request> parseCaptureIntent(std::string_view payload) {
    using namespace structure::capture;
    if (payload.size() > kCaptureIntentMaxBytes) return std::nullopt;
    try {
        auto const value = nlohmann::json::parse(payload);
        auto validId = [](auto const& number) {
            return number.is_number_unsigned() && number.template get<std::uint64_t>() <= 9007199254740991ULL;
        };
        if (!value.is_object() || !validId(value.at("id")) || !validId(value.at("revision"))
            || value.at("id").get<std::uint64_t>() == 0) return std::nullopt;
        Request request;
        request.id = value.at("id").get<std::uint64_t>();
        request.revision = value.at("revision").get<std::uint64_t>();
        auto const action = value.at("action").get<std::string>();
        if (action == "exportCustom") {
            auto custom = parseCustomStructure(value);
            if (!custom) return std::nullopt;
            request.custom = std::move(*custom);
            request.action = Action::ExportCustom;
            return request;
        }
        if (action == "apply") request.action = Action::Apply;
        else if (action == "first") request.action = Action::FirstFromPlayer;
        else if (action == "second") request.action = Action::SecondFromPlayer;
        else if (action == "clear") request.action = Action::Clear;
        else if (action == "export") request.action = Action::Export;
        else return std::nullopt;
        auto const& draft = value.at("draft");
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
        if (request.action == Action::Export && (!request.draft.first || !request.draft.second)) return std::nullopt;
        return request;
    } catch (std::exception const&) { return std::nullopt; }
}
}
