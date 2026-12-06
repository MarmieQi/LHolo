#pragma once

#include "structure/capture/CaptureActions.h"

namespace lholo::structure::capture {
void startClientCapture(Draft const& draft);
void saveClientCapture(Draft const& draft, std::filesystem::path const& output);
void processClientCapture();
void cancelClientCapture();
void resetClientCapture();
CaptureProgress clientCaptureProgress();
std::shared_ptr<CaptureChunkOverlay const> clientCaptureChunkOverlay();
std::shared_ptr<CompoundTag const> readyClientCaptureNbt(std::uint64_t revision);
}
