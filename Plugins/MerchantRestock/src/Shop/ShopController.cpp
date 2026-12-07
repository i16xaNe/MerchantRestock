#include "ShopController.h"
#include "../Game/ShopInput.h"
#include <imgui.h>
#include <fstream>

namespace merchant {
using namespace std::chrono_literals;

void ShopController::updatePrices(bool checkConfigNow) {
    const auto now = Clock::now();
    if (checkConfigNow || now >= nextConfigCheck) {
        nextConfigCheck = now + 400ms;
        const auto directory = fixerPricesDirectory();
        auto selected = MarketPrices::configured(directory);
        std::error_code ec;
        const auto modified = selected.source.empty()
                                  ? std::filesystem::file_time_type{}
                                  : std::filesystem::last_write_time(selected.snapshotPath(directory), ec);
        if (selected != marketPrices.selection || modified != snapshotTime) {
            ++priceRevision;
            snapshotTime = modified;
            marketPrices = {};
            marketPrices.selection = std::move(selected);
            blacklistDirty = true;
            nextPriceRead = {};
        }
    }
    if (priceRead.valid()) {
        if (priceRead.wait_for(0ms) != std::future_status::ready)
            return;
        auto loaded = priceRead.get();
        if (loadingRevision == priceRevision) {
            if (loaded.selection == marketPrices.selection) {
                marketPrices = std::move(loaded);
                blacklistDirty = true;
                nextPriceRead = now + 1min;
            } else
                nextPriceRead = now + 1s;
        }
    }
    if (marketPrices.selection.source.empty() || now < nextPriceRead)
        return;
    loadingRevision = priceRevision;
    priceRead = std::async(std::launch::async,
                           [directory = fixerPricesDirectory(), selection = marketPrices.selection] {
                               return MarketPrices::load(directory, selection);
                           });
}

void ShopController::loadSettings(const std::filesystem::path& directory) {
    layout.load(directory);
    history.configure(directory);
    blacklistFile = directory / "recommendation-blacklist.txt";
    settingsSaveFailed = !settings.load(directory);
    excludedUniques.clear();
    blacklistError.clear();
    blacklistDirty = true;
    std::ifstream in(blacklistFile);
    std::string name;
    while (std::getline(in, name))
        if (!name.empty())
            excludedUniques.insert(name);
}

void ShopController::syncLanguage(const PluginSDK::Context& c) {
    const bool now = settings.mode() == 2 || (settings.mode() == 0 && c.Lang.UiLanguage() == "ru");
    if (now == russian)
        return;
    russian = now;
    previewAt = {};
    retryDetailsAt = {};
    detailRetries = 0;
    for (auto& row : rows)
        row.description.clear();
    if (focusSnapshot)
        for (auto& row : focusSnapshot->rows)
            row.description.clear();
}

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

static bool tabNavigationPressed() {
    return shop_input::pressed(VK_LEFT) || shop_input::pressed(VK_RIGHT) ||
           shop_input::pressed(VK_NEXT) || shop_input::pressed(VK_PRIOR);
}

void ShopController::releaseOverlayInput(const PluginSDK::Context& c) {
    if (overlayInput)
        c.Overlay.SetWantsOverlayInput(false);
    overlayInput = false;
}

void ShopController::rememberTabOnFocusLoss() {
    if (!panel && !pending && !current)
        return;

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

bool ShopController::hideForShopPopup(const PluginSDK::Context& c, HWND foreground, Moment now) {
    if (now >= shopPopupProbeAt) {
        shopPopupProbeAt = now + 100ms;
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
    releaseOverlayInput(c);
    if (returnFocus)
        SetForegroundWindow(game);
    mouseDown = shop_input::pressed(VK_LBUTTON);
    keyDown = tabNavigationPressed();
    return true;
}

bool ShopController::refreshPanel(const PluginSDK::Context& c, HWND foreground, Moment now) {
    if (panelMissingSince != Moment{} && now < probeAt)
        return false;
    if (now < probeAt || ownsDialog)
        return panel.has_value();

    probeAt = now + 550ms;
    auto found = seller(c);
    if (!found) {
        if (panel && (current || !jobs.empty() || scanning || c.Inventory.HasItemListing())) {
            if (panelMissingSince == Moment{})
                panelMissingSince = now;
            const auto grace = current || !jobs.empty() || scanning ? 1200ms : 400ms;
            if (now - panelMissingSince < grace) {
                probeAt = now + 120ms;
                return false;
            }
        }
        if (panel)
            reset(Message("The merchant shop closed.", "Лавка закрылась."));
        return false;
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
    if (justOpened && hideForShopPopup(c, foreground, now))
        return false;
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
    return true;
}

void ShopController::frame(const PluginSDK::Context& c) {
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        layout.flush();
    syncLanguage(c);
    icons.setDevice(c.D3DDevice);
    HWND gameWindow = c.Game.GetGameWindow();
    HWND foreground = GetForegroundWindow();
    if (game && foreground && foreground != game && foreground != gameWindow && !isOverlayWindow(foreground)) {
        rememberTabOnFocusLoss();
        releaseOverlayInput(c);
        probeAt = {};
        return;
    }
    if (!gameWindow || !c.Game.IsInGame()) {
        if (panel || pending || current || focusSnapshot)
            reset(Message("Game window unavailable.", "Окно игры недоступно."));
        releaseOverlayInput(c);
        return;
    }
    const auto now = Clock::now();
    const auto currentArea = c.Game.GetAreaChangeCounter();
    if (gameWindow != game || currentArea != area) {
        reset();
        report.clear();
        releaseOverlayInput(c);
        game = gameWindow;
        area = currentArea;
        probeAt = {};
    }
    if (panel && hideForShopPopup(c, foreground, now))
        return;
    if (!foreground) {
        if (yieldingInput && now >= focusDeadline)
            abort(Message("Game did not regain focus. Try again in the shop.",
                          "Игра не получила фокус. Повторите команду в лавке."));
        if (panel)
            draw(c, 1);
        return;
    }
    if (foreground != game && !isOverlayWindow(foreground)) {
        releaseOverlayInput(c);
        return;
    }
    if (foreground != game && !yieldingInput && (scanning || current || !jobs.empty())) {
        abort(Message("Focus moved to the overlay. Operation stopped.",
                      "Фокус перешёл на оверлей. Операция остановлена."));
    }
    if (foreground != game && yieldingInput) {
        if (now >= focusDeadline)
            abort(Message("Game did not regain focus. Try again in the shop.",
                          "Игра не получила фокус. Повторите команду в лавке."));
        else if (now >= nextFocusAttempt && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
            SetForegroundWindow(game);
            nextFocusAttempt = now + 200ms;
        }
    }
    POINT mouse{};
    GetCursorPos(&mouse);
    ScreenToClient(game, &mouse);
    if (mouse.x != lastMouse.x || mouse.y != lastMouse.y) {
        lastMouse = mouse;
        lastMove = now;
    }
    if (!refreshPanel(c, foreground, now)) {
        releaseOverlayInput(c);
        return;
    }
    updatePrices();
    const bool click = shop_input::pressed(VK_LBUTTON);
    const bool nav = tabNavigationPressed();
    const float x = float(mouse.x), y = float(mouse.y);
    const bool clickedTabBar = click && !mouseDown && !windowBox.contains(x, y) &&
                               panel->rect.contains(x, y) && y < panel->headerEnd + panel->rect.w * .09f;
    if (foreground == game && (clickedTabBar || (nav && !keyDown))) {
        reset();
        report.clear();
        releaseOverlayInput(c);
        probeAt = now + 250ms;
        mouseDown = click;
        keyDown = nav;
        return;
    }
    mouseDown = click;
    keyDown = nav;
    const bool idle = !scanning && !current && jobs.empty();
    if (foreground == game || (idle && c.Inventory.HasItemListing() && isOverlayWindow(foreground))) {
        if (!pending && idle) {
            if (now >= previewAt)
                request(c);
            else if (fresh && retryDetailsAt != Moment{} && now >= retryDetailsAt) {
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
