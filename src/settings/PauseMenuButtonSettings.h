#pragma once

#include <optional>

namespace lholo::settings {

struct PauseMenuButtonPosition {
    float x{}, y{}; // Fraction of the available travel, measured from the top left.
    bool operator==(PauseMenuButtonPosition const&) const = default;
};

struct PauseMenuButtonSettings {
    bool locked{true};
    std::optional<PauseMenuButtonPosition> position;
    bool enabled{true};
    bool operator==(PauseMenuButtonSettings const&) const = default;
};

}
