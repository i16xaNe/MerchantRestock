#include "ShopController.h"
#include <imgui.h>

namespace merchant {
using namespace std::chrono_literals;

bool ShopController::isOverlayWindow(HWND foreground) const {
    if (!foreground || foreground == game)
        return false;
    const auto* viewport = ImGui::GetMainViewport();
    const auto native = static_cast<HWND>(viewport->PlatformHandleRaw ? viewport->PlatformHandleRaw
                                                                      : viewport->PlatformHandle);
    if (native && native != game)
        return foreground == native;
    DWORD pid = 0;
    GetWindowThreadProcessId(foreground, &pid);
    return (overlayInput || yieldingInput) && pid == GetCurrentProcessId();
}

void ShopController::frame(const PluginSDK::Context& c) {
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        layout.flush();
    syncLanguage(c);
    icons.setDevice(c.D3DDevice);
    HWND hwnd = c.Game.GetGameWindow();
    auto release = [&] {
        if (overlayInput)
            c.Overlay.SetWantsOverlayInput(false);
        overlayInput = false;
    };
    HWND foreground = GetForegroundWindow();
    if (game && foreground && foreground != game && foreground != hwnd && !isOverlayWindow(foreground)) {
        if (panel || pending || current) {
            if (current &&
                (task == Task::verify || step == Step::awaitingClose || step == Step::dismissing)) {
                if (auto* row = rowFor(current->item)) {
                    row->current = {};
                    row->checked = false;
                }
            }
            auto saved = std::move(focusSnapshot);
            if (inventorySource && !rows.empty())
                saved = FocusSnapshot{*inventorySource, header, std::move(rows)};
            reset(Message("Game focus was lost.", "Игра потеряла фокус."));
            focusSnapshot = std::move(saved);
        }
        release();
        probeAt = {};
        return;
    }
    if (!hwnd || !c.Game.IsInGame()) {
        if (panel || pending || current || focusSnapshot)
            reset(Message("Game window unavailable.", "Окно игры недоступно."));
        release();
        return;
    }
    auto t = Clock::now();
    uint64_t currentArea = c.Game.GetAreaChangeCounter();
    if (hwnd != game || currentArea != area) {
        reset();
        report.clear();
        release();
        game = hwnd;
        area = currentArea;
        probeAt = {};
    }
    auto hideForShopPopup = [&] {
        if (t >= shopPopupProbeAt) {
            shopPopupProbeAt = t + 100ms;
            const bool historyOpen = salesHistoryVisible(c, *panel);
            const bool open = historyOpen || (!ownsDialog && step != Step::opening && priceDialogVisible(c));
            if (open && !shopPopupOpen) {
                if (scanning || current || !jobs.empty())
                    abort(historyOpen ? Message("Sales history opened.", "Открыта история продаж.")
                                      : Message("Manual listing dialog opened.",
                                                "Открыто окно ручного выставления."));
                pending = false;
            }
            if (!open && shopPopupOpen) {
                if (liveListings)
                    fresh = false;
                probeAt = {};
                previewAt = {};
            }
            shopPopupOpen = open;
        }
        if (!shopPopupOpen)
            return false;
        const bool returnFocus = overlayInput && isOverlayWindow(foreground);
        windowBox = {};
        yieldingInput = false;
        release();
        if (returnFocus)
            SetForegroundWindow(game);
        mouseDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        keyDown = false;
        for (int key : {VK_LEFT, VK_RIGHT, VK_NEXT, VK_PRIOR})
            keyDown |= (GetAsyncKeyState(key) & 0x8000) != 0;
        return true;
    };
    if (panel && hideForShopPopup())
        return;
    if (!foreground) {
        if (yieldingInput && t >= focusDeadline)
            abort(Message("Game did not regain focus. Try again in the shop.",
                          "Игра не получила фокус. Повторите команду в лавке."));
        if (panel)
            draw(c, 1);
        return;
    }
    if (foreground != game && !isOverlayWindow(foreground)) {
        release();
        return;
    }
    if (foreground != game && !yieldingInput && (scanning || current || !jobs.empty())) {
        abort(Message("Focus moved to the overlay. Operation stopped.",
                      "Фокус перешёл на оверлей. Операция остановлена."));
    }
    if (foreground != game && yieldingInput) {
        if (t >= focusDeadline)
            abort(Message("Game did not regain focus. Try again in the shop.",
                          "Игра не получила фокус. Повторите команду в лавке."));
        else if (t >= nextFocusAttempt && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
            SetForegroundWindow(game);
            nextFocusAttempt = t + 200ms;
        }
    }
    POINT mouse{};
    GetCursorPos(&mouse);
    ScreenToClient(game, &mouse);
    if (mouse.x != lastMouse.x || mouse.y != lastMouse.y) {
        lastMouse = mouse;
        lastMove = t;
    }
    if (panelMissingSince != Moment{} && t < probeAt) {
        release();
        return;
    }
    if (t >= probeAt && !ownsDialog) {
        probeAt = t + 550ms;
        auto found = seller(c);
        if (!found) {
            if (panel && (current || !jobs.empty() || scanning || c.Inventory.HasItemListing())) {
                if (panelMissingSince == Moment{})
                    panelMissingSince = t;
                const auto grace = current || !jobs.empty() || scanning ? 1200ms : 400ms;
                if (t - panelMissingSince < grace) {
                    probeAt = t + 120ms;
                    release();
                    return;
                }
            }
            if (panel)
                reset(Message("The merchant shop closed.", "Лавка закрылась."));
            release();
            return;
        }
        if (panelMissingSince != Moment{} && c.Inventory.HasItemListing() && !current && jobs.empty()) {
            previewAt = {};
            fresh = false;
        }
        panelMissingSince = {};
        if (panel &&
            (std::abs(panel->rect.x - found->rect.x) > 2 || std::abs(panel->rect.w - found->rect.w) > 2))
            reset(Message("The merchant panel moved.", "Панель лавки сместилась."));

        const bool justOpened = !panel;
        panel = std::move(found);
        if (justOpened && hideForShopPopup())
            return;
        if (!c.Inventory.HasItemListing() && foreground == game && grid.w && !ownsDialog) {
            auto label = activeLabel(c);
            if (!label.empty() && label != header) {
                abort("");
                report.clear();
                header = label;
                rows.clear();
                inventorySource.reset();
                fresh = false;
                detailRetries = 0;
                retryDetailsAt = {};
            }
        }
    }
    if (!panel) {
        release();
        return;
    }
    updatePrices();
    bool click = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    bool nav = false;
    for (int key : {VK_LEFT, VK_RIGHT, VK_NEXT, VK_PRIOR})
        nav |= (GetAsyncKeyState(key) & 0x8000) != 0;
    if (foreground == game && ((!mouseDown && click && !windowBox.contains(float(mouse.x), float(mouse.y)) &&
                                panel->rect.contains(float(mouse.x), float(mouse.y)) &&
                                mouse.y < panel->headerEnd + panel->rect.w * .09f) ||
                               (!keyDown && nav))) {
        reset();
        report.clear();
        release();
        probeAt = t + 250ms;
        mouseDown = click;
        keyDown = nav;
        return;
    }
    mouseDown = click;
    keyDown = nav;
    const bool idle = !scanning && !current && jobs.empty();
    if (foreground == game || (idle && c.Inventory.HasItemListing() && isOverlayWindow(foreground))) {
        if (!pending && idle) {
            if (t >= previewAt)
                request(c);
            else if (fresh && retryDetailsAt != Moment{} && t >= retryDetailsAt) {
                ++detailRetries;
                retryDetailsAt = {};
                request(c);
            }
        }
        advanceQueue(c, *panel, mouse);
    }
    draw(c, 1);
}
}
