#pragma once

#include "structure/mapart/MapArtResult.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace lholo::oreui {

bool queueMapArtIntent(std::string_view);
bool cancelMapArtCropOnEscape();
void processMapArtActions();
std::optional<std::string> takeMapArtUpdate(bool force);
std::shared_ptr<std::string const> mapArtResource(std::string_view url);
std::optional<std::pair<structure::mapart::MapArtResult, std::string>> currentMapArtForPreview();
void resetMapArtBindings();
void shutdownMapArtBindings();

}
