#pragma once
#include "structure/LayerSettings.h"
#include <cstddef>
#include <variant>
#include <vector>

namespace lholo::app {
enum class RenderField { Bounds, ChunkBounds, ChunkBoundsWidth, Axis, Mode, Layer, Fill, Outline, CorrectionSeeThrough, MissingSeeThrough };
inline constexpr std::size_t kRenderFieldCount = static_cast<std::size_t>(RenderField::MissingSeeThrough) + 1;
using RenderValue = std::variant<bool, int>;
struct RenderValues {
    bool bounds{}, chunkBounds{};
    int chunkBoundsWidth{};
    structure::LayerSettings layers;
    int fill{}, outline{}; // UI percentages; projection retains its float API
    bool correctionSeeThrough{}, missingSeeThrough{};
    bool operator==(RenderValues const&) const = default;
};
struct RenderFieldEdit { RenderField field; RenderValue expected, value; };
struct RenderSettingsEdit {
    std::uint64_t id{}, context{};
    structure::LayerAxis axis{structure::LayerAxis::Y};
    std::vector<RenderFieldEdit> changes;
};
struct RenderSettingsState {
    RenderValues values;
    std::array<int, 3> maximum{};
    std::uint64_t context{}, ack{};
    bool accepted{};
    bool operator==(RenderSettingsState const&) const = default;
};
RenderValue renderValue(RenderValues const& values, RenderField field);
bool validRenderEdit(RenderSettingsEdit const& edit);
}
