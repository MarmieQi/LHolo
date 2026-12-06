#pragma once

#include "i18n/TextKeys.h"
#include "structure/capture/CustomStructure.h"
#include "structure/capture/StructureCapture.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

class CompoundTag;

namespace lholo::structure::capture {
enum class Action { Apply, FirstFromPlayer, SecondFromPlayer, Clear, Start, Save, ExportCustom, Cancel };
struct Request {
    Action action{};
    Draft draft;
    std::uint64_t revision{};
    std::uint64_t id{};
    std::filesystem::path output;
    CustomStructure custom;
};

struct CaptureProgress {
    std::uint64_t operation{}, done{}, total{}, finishedAt{};
    bool active{}, ready{}, selectionLoaded{};
    std::string fileName;
    i18n::TextKey phase{i18n::TextKey::None};
    bool operator==(CaptureProgress const&) const = default;
};

struct CaptureChunkOverlay {
    std::uint64_t operation{};
    std::uint64_t done{};
    Bounds bounds{};
    int firstX{}, lastX{}, firstZ{}, lastZ{};
    std::vector<std::uint8_t> captured;
};

// Producers only enqueue data; the client logic update drains the queue.
// No UI/protocol dependencies.
bool submitAction(Request request);
// Client logic thread only: actions may read the player's BlockSource.
void processActions();
void resetActions();
void resetWorldActions();
bool actionPending(bool custom = false);
std::uint64_t completedAction(bool custom = false);
bool customExportSucceeded();
bool installLocalCaptureSession();
void uninstallLocalCaptureSession();
bool localCaptureAvailable();
CaptureProgress captureProgress();
std::shared_ptr<CaptureChunkOverlay const> captureChunkOverlay();
std::shared_ptr<CompoundTag const> readyCaptureNbt(std::uint64_t revision);
void cancelCapture();
}
