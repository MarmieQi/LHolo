#include "structure/capture/StructureCapture.h"

#include "i18n/Message.h"

#include <algorithm>
#include <mutex>

#include "ll/api/service/Bedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/dimension/Dimension.h"

namespace lholo::structure::capture {
namespace {

std::mutex    gMutex;
Draft         gDraft;
i18n::Message gStatus{i18n::TextKey::CaptureStatusNeedTwoPoints};
Level*        gLevel{};
Dimension*    gDimension{};
std::uint64_t gRevision{};

struct ClientContext {
    LocalPlayer* player{};
    Level*       level{};
    Dimension*   dimension{};
};

ClientContext currentContext() {
    auto client = ll::service::getClientInstance();
    auto* player = client ? client->getLocalPlayer() : nullptr;
    if (!player) return {};
    return {player, &player->getLevel(), &player->getDimension()};
}

CaptureMode defaultMode() {
    return ll::service::getServerInstance().has_value() ? CaptureMode::Singleplayer : CaptureMode::Client;
}

void resetLocked() {
    gDraft = {};
    gDraft.mode = defaultMode();
    gStatus = i18n::Message{i18n::TextKey::CaptureStatusNeedTwoPoints};
    ++gRevision;
}

void syncContextLocked(ClientContext const& context) {
    if (!context.player) {
        if (gLevel || gDimension || gDraft.first || gDraft.second) resetLocked();
        gLevel = nullptr;
        gDimension = nullptr;
        return;
    }
    if (!gLevel) {
        auto const mode = defaultMode();
        if (gDraft.mode != mode) {
            gDraft.mode = mode;
            ++gRevision;
        }
    } else if (gLevel != context.level || gDimension != context.dimension) {
        resetLocked();
    }
    gLevel = context.level;
    gDimension = context.dimension;
}

Bounds normalizedBounds(Draft const& draft) {
    auto const& first = *draft.first;
    auto const& second = *draft.second;
    return {
        {std::min(first.x, second.x), std::min(first.y, second.y), std::min(first.z, second.z)},
        {std::max(first.x, second.x), std::max(first.y, second.y), std::max(first.z, second.z)}
    };
}

} // namespace

Snapshot getSnapshot() {
    auto const context = currentContext();
    std::lock_guard lock(gMutex);
    syncContextLocked(context);
    return {gDraft, static_cast<bool>(context.player), i18n::format(gStatus), gRevision};
}

std::optional<Bounds> getBounds() {
    auto const context = currentContext();
    std::lock_guard lock(gMutex);
    syncContextLocked(context);
    if (!context.player || !gDraft.first || !gDraft.second) return std::nullopt;
    return normalizedBounds(gDraft);
}

void updateDraft(Draft const& draft) {
    auto const context = currentContext();
    std::lock_guard lock(gMutex);
    syncContextLocked(context);
    if (!context.player) return;
    if (gDraft == draft) return;
    gDraft = draft;
    if (gDraft.first && gDraft.second) {
        gStatus = i18n::Message{i18n::TextKey::CaptureStatusSelectionReady};
    } else if (gDraft.first || gDraft.second) {
        gStatus = i18n::Message{i18n::TextKey::CaptureStatusNeedOtherPoint};
    } else {
        gStatus = i18n::Message{i18n::TextKey::CaptureStatusNeedTwoPoints};
    }
    ++gRevision;
}

void setPointFromPlayer(PointSlot slot) {
    auto const context = currentContext();
    if (!context.player) {
        std::lock_guard lock(gMutex);
        gStatus = i18n::Message{i18n::TextKey::CaptureStatusNoWorld};
        return;
    }
    auto const position = context.player->getFeetBlockPos();

    std::lock_guard lock(gMutex);
    syncContextLocked(context);
    auto& point = slot == PointSlot::First ? gDraft.first : gDraft.second;
    point = Point{position.x, position.y, position.z};
    gStatus = i18n::Message{
        slot == PointSlot::First
            ? i18n::TextKey::CaptureStatusPoint1Recorded
            : i18n::TextKey::CaptureStatusPoint2Recorded
    };
    ++gRevision;
}

void clear() {
    std::lock_guard lock(gMutex);
    resetLocked();
}

} // namespace lholo::structure::capture
