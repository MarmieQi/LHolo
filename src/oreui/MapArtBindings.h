#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace lholo::oreui {

bool queueMapArtIntent(std::string_view);
bool cancelMapArtCropOnEscape();
void processMapArtActions();
std::optional<std::string> takeMapArtUpdate(bool force);
std::shared_ptr<std::string const> mapArtCropResource(std::string_view url);
void resetMapArtBindings();
void shutdownMapArtBindings();

}
