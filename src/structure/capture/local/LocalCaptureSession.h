#pragma once

#include "structure/capture/CaptureActions.h"

namespace lholo::structure::capture {
bool installLocalCapture();
void uninstallLocalCapture();
bool localCaptureAvailable();
void startLocalCapture(Draft const& draft);
void saveLocalCapture(Draft const& draft, std::filesystem::path const& output);
void cancelLocalCapture();
void resetLocalCapture();
CaptureProgress localCaptureProgress();
std::shared_ptr<CaptureChunkOverlay const> localCaptureChunkOverlay();
std::shared_ptr<CompoundTag const> readyLocalCaptureNbt(std::uint64_t revision);
}
