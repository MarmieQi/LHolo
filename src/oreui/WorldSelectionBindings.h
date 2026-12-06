#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace lholo::oreui {
bool queueWorldSelectionIntent(std::string_view payload);
std::optional<std::string> takeWorldSelectionUpdate(bool force = false);
void resetWorldSelectionBindings();
void shutdownWorldSelectionBindings();
}
