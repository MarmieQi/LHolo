#include "oreui/PauseMenuLauncher.h"

#include "oreui/OreUiScreen.h"
#include "structure/StructureUiState.h"

#include "ll/api/memory/Hook.h"
#include "ll/api/service/Bedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/game/ClientInstanceState.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/gui/ScreenSizeData.h"
#include "mc/client/gui/oreui/interface/ViewState.h"
#include "mc/client/gui/oreui/views/View.h"
#include "mc/client/gui/screens/SceneFactory.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/gui/screens/UIScene.h"
#include "mc/client/gui/screens/interfaces/ISceneStack.h"
#include "nlohmann/json.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace lholo::oreui {
namespace {
constexpr std::string_view kPauseScreenName = "pause_screen";

struct ButtonRect {
    float x{};
    float y{};
    float width{};
    float height{};

    bool contains(glm::vec2 position, Vec2 const& size) const {
        float const u = position.x / size.x;
        float const v = position.y / size.y;
        return u >= x && u < x + width && v >= y && v < y + height;
    }

    bool operator==(ButtonRect const&) const = default;
};

struct ButtonLayout {
    Vec2 viewport;
    glm::vec2 size, travel;

    explicit ButtonLayout(Vec2 const& viewport)
    : viewport(viewport),
      size{std::min(70.0f, viewport.x), std::min(24.0f, viewport.y)},
      travel(glm::vec2{viewport.x, viewport.y} - size) {}

    ButtonRect rect(std::optional<settings::PauseMenuButtonPosition> custom) const {
        // Keep the default corner inset while allowing custom placement to reach every edge.
        auto const inset = glm::min(glm::vec2{10.0f}, travel * 0.5f);
        auto const offset = custom ? travel * glm::vec2{custom->x, custom->y} : glm::vec2{inset.x, travel.y - inset.y};
        return {offset.x / viewport.x, offset.y / viewport.y, size.x / viewport.x, size.y / viewport.y};
    }

    settings::PauseMenuButtonPosition position(glm::vec2 corner) const {
        auto const offset = glm::clamp(corner, glm::vec2{0.0f}, travel);
        return {travel.x > 0 ? offset.x / travel.x : 0.0f, travel.y > 0 ? offset.y / travel.y : 0.0f};
    }
};

struct Presentation {
    ButtonRect rect;
    bool hover{};
    bool pressed{};

    bool operator==(Presentation const&) const = default;
};

struct LauncherInput {
    ScreenView const* host{};
    ButtonLayout layout{Vec2{0.0f, 0.0f}};
    settings::PauseMenuButtonSettings preferences;
    glm::vec2 pointer{}, pressPoint{}, grabOffset{};
    Presentation view{};
    bool captured{}, moved{};
    std::optional<settings::PauseMenuButtonPosition> dragPosition;
    std::optional<Presentation> published;

    void refresh() {
        view.rect = layout.rect(dragPosition ? dragPosition : preferences.position);
        view.hover = view.rect.contains(pointer, layout.viewport);
        view.pressed = captured && !moved && view.hover;
    }

    void movePointer(glm::vec2 position) {
        pointer = position;
        if (captured) {
            auto const delta = pointer - pressPoint;
            moved = moved || glm::dot(delta, delta) >= 25.0f;
            if (moved && !preferences.locked) dragPosition = layout.position(pointer - grabOffset);
        }
        refresh();
    }

    void beginPress() {
        captured = true;
        moved = false;
        pressPoint = pointer;
        grabOffset = pointer - glm::vec2{view.rect.x * layout.viewport.x, view.rect.y * layout.viewport.y};
        refresh();
    }

    void endPress() {
        captured = moved = false;
        dragPosition.reset();
        refresh();
    }
};

std::atomic_bool installed{};
std::atomic<UIScene const*> renderHost{};
std::mutex sceneMutex;
std::shared_ptr<AbstractScene> overlay;
std::array<float, 6> overlaySize{};

// View updates can run during scene rendering; their state uses a separate lock.
std::mutex inputMutex;
LauncherInput input;
std::optional<settings::PauseMenuButtonPosition> completedPosition;

void closeOverlay() {
    renderHost = nullptr;
    {
        std::lock_guard lock(inputMutex);
        input = {};
    }
    if (overlay) {
        overlay->terminate();
        overlay.reset();
    }
}

LL_TYPE_INSTANCE_HOOK(PauseLauncherRender, ll::memory::HookPriority::Normal,
    UIScene, &UIScene::$render, void, ScreenContext& screen, FrameRenderObject const& frame) {
    origin(screen, frame);
    if (this != renderHost.load()) return;
    std::lock_guard lock(sceneMutex);
    if (this != renderHost.load()) return;
    overlay->preRenderUpdate(screen);
    overlay->prepareFrame(screen);
    overlay->render(screen, frame);
    overlay->postRenderUpdate(screen);
}

LL_TYPE_INSTANCE_HOOK(PauseLauncherPointer, ll::memory::HookPriority::Normal,
    ScreenView, &ScreenView::_handlePointerLocation, void, glm::vec2 const& position,
    FocusImpact impact, bool motionless, bool rightStick) {
    {
        std::lock_guard lock(inputMutex);
        if (this == input.host) input.movePointer(position);
    }
    origin(position, impact, motionless, rightStick);
}

LL_TYPE_INSTANCE_HOOK(PauseLauncherButton, ll::memory::HookPriority::Normal,
    ScreenView, &ScreenView::handleButtonEvent, void, uint button, ButtonState state, FocusImpact impact) {
    bool playPressSound{};
    bool activate{};
    bool consumed{};
    if (button == mPointerButtonIds.get()[0]) {
        std::lock_guard lock(inputMutex);
        if (this == input.host) {
            if (state == ButtonState::Down) {
                playPressSound = !input.captured && input.published && input.view.hover;
                if (playPressSound) input.beginPress();
                consumed = input.captured;
            } else if (state == ButtonState::Up && input.captured) {
                consumed = true;
                activate = !input.moved && input.view.hover;
                if (input.dragPosition) {
                    input.preferences.position = input.dragPosition;
                    completedPosition = input.dragPosition;
                }
                input.endPress();
            }
        }
    }
    if (playPressSound) {
        if (auto client = ll::service::getClientInstance()) client->playUI("random.click", 1.0f, 1.0f);
    }
    if (activate) requestMenuOpen();
    if (!consumed) origin(button, state, impact);
}

LL_TYPE_INSTANCE_HOOK(PauseLauncherFocusLost, ll::memory::HookPriority::Normal,
    UIScene, &UIScene::$onFocusLost, void) {
    if (this == renderHost.load()) {
        std::lock_guard lock(inputMutex);
        if (input.captured) input.endPress();
    }
    origin();
}

LL_TYPE_INSTANCE_HOOK(PauseLauncherView, ll::memory::HookPriority::Normal,
    OreUI::View, &OreUI::View::$update, void, double time) {
    origin(time);
    if (mUrl.get() != kPauseMenuLauncherUrl || mState != OreUI::ViewState::ActiveFirstMeaningfulPaintHappened) return;

    Presentation view;
    {
        std::lock_guard lock(inputMutex);
        if (!input.host || input.published == input.view) return;
        view = input.view;
        input.published = view;
    }
    $triggerEvent("lholo:pause-launcher", nlohmann::json{
        {"x", view.rect.x}, {"y", view.rect.y}, {"width", view.rect.width}, {"height", view.rect.height},
        {"hover", view.hover}, {"pressed", view.pressed}
    }.dump());
}

}

bool installPauseMenuLauncher() {
    bool const render = PauseLauncherRender::hook() == 0;
    bool const pointer = PauseLauncherPointer::hook() == 0;
    bool const button = PauseLauncherButton::hook() == 0;
    bool const view = PauseLauncherView::hook() == 0;
    bool const focus = PauseLauncherFocusLost::hook() == 0;
    if (render && pointer && button && view && focus) {
        installed = true;
        return true;
    }
    if (focus) PauseLauncherFocusLost::unhook();
    if (view) PauseLauncherView::unhook();
    if (button) PauseLauncherButton::unhook();
    if (pointer) PauseLauncherPointer::unhook();
    if (render) PauseLauncherRender::unhook();
    return false;
}

void updatePauseMenuLauncher() {
    if (!installed) return;
    auto const preferences = structure::detail::StructureUiState::getInstance().pauseMenuButtonSettings();
    auto client = ll::service::getClientInstance();
    auto* top = preferences.enabled && client && client->$getClientInstanceState() == ClientInstanceState::Playing
        ? client->$getCurrentSceneStack().get()->getTopScene() : nullptr;
    if (!top || top->getScreenName() != kPauseScreenName) {
        if (renderHost.load()) {
            std::lock_guard lock(sceneMutex);
            closeOverlay();
        }
        return;
    }

    auto* host = static_cast<UIScene*>(top);
    auto* screenView = host->mScreenView.get();
    auto const& screenSize = client->$getGuiData()->mScreenSizeData.get();
    auto const guiSize = screenSize.clientUIScreenSize.get();
    if (guiSize.x <= 0 || guiSize.y <= 0) return;
    std::array const size{
        screenSize.totalScreenSize->x, screenSize.totalScreenSize->y,
        screenSize.clientScreenSize->x, screenSize.clientScreenSize->y, guiSize.x, guiSize.y
    };
    std::lock_guard sceneLock(sceneMutex);
    if (host != renderHost.load()) {
        closeOverlay();
        overlay = client->$getSceneFactory().createSceneFromUrl(
            std::string{kPauseMenuLauncherPath}, OreUI::RouteMode::Overlay);
        if (!overlay) return;
        overlay->init(screenSize);
        overlaySize = size;
    } else if (overlaySize != size) {
        overlay->setSize(screenSize);
        overlaySize = size;
    }

    {
        std::lock_guard inputLock(inputMutex);
        if (screenView != input.host) {
            input = {};
            input.host = screenView;
            input.pointer = screenView->mPointerLocationPrevious.get();
        }
        input.layout = ButtonLayout{guiSize};
        input.preferences = preferences;
        if (completedPosition) input.preferences.position = completedPosition;
        input.refresh();
    }
    renderHost = host;
}

std::optional<settings::PauseMenuButtonPosition> takePauseMenuButtonPosition() {
    std::lock_guard lock(inputMutex);
    return std::exchange(completedPosition, std::nullopt);
}

void uninstallPauseMenuLauncher() {
    if (!installed.exchange(false)) return;
    PauseLauncherFocusLost::unhook();
    PauseLauncherView::unhook();
    PauseLauncherButton::unhook();
    PauseLauncherPointer::unhook();
    PauseLauncherRender::unhook();
    std::lock_guard lock(sceneMutex);
    closeOverlay();
}

}
