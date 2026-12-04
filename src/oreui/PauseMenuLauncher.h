#pragma once

#include "settings/PauseMenuButtonSettings.h"

#include <string_view>

namespace lholo::oreui {

inline constexpr std::string_view kPauseMenuLauncherUrl = "ui://./hbui/lholo-pause-launcher.html";
inline constexpr auto kPauseMenuLauncherPath = kPauseMenuLauncherUrl.substr(std::string_view{"ui://."}.size());

bool installPauseMenuLauncher();
void updatePauseMenuLauncher();
std::optional<settings::PauseMenuButtonPosition> takePauseMenuButtonPosition();
void uninstallPauseMenuLauncher();

}
