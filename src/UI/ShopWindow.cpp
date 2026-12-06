#include "ShopOverlay.h"
#include "ItemCard.h"
#include "../Art/ItemArt.h"
#include "../Core/TradePrice.h"
#include <plugin_sdk/PluginUi.h>
namespace merchant {
using namespace std::chrono_literals;
static std::optional<market::Price> reduced(const ShopRow& row, int percent, int floor, TradeRates trade = {},
                                            Message* issue = nullptr) {
    const auto& price = row.current;
    if (row.reserved || price.amount <= 0 || percent < 1 || percent > 100)
        return {};
    const int64_t hundredths = int64_t(price.amount) * (100 - percent);
    const int rounded = std::max(floor, static_cast<int>((hundredths + 50) / 100));
    const bool divine = price.currency == "Divine Orb", exalted = price.currency == "Exalted Orb";
    if (!divine && !exalted && price.currency != "Chaos Orb") {
        if (rounded >= price.amount)
            return {};
        return market::Price{rounded, price.currency};
    }
    if (!hundredths)
        return {};
    if (divine && hundredths % 100 == 0 && hundredths / 100 >= floor)
        return market::Price{static_cast<int>(hundredths / 100), price.currency};
    const double unit = trade.inChaos(price.currency);
    if (!validCurrencyRate(unit)) {
        if (exalted && hundredths <= int64_t(trade.exaltedLimit) * 100 && rounded <= trade.exaltedLimit &&
            rounded < price.amount)
            return market::Price{rounded, price.currency};
        if (issue)
            *issue = divine ? Message("Divine rate unavailable", "Нет курса божественной сферы")
                            : Message("Exalted rate unavailable", "Нет курса сферы возвышения");
        return {};
    }
    const double target = hundredths * unit / 100.0;
    auto result = trade.listing(target, price.amount * unit, floor, price.currency);
    if (!result && issue && !exalted && snapCurrencyInteger(target) < 1)
        *issue = !validCurrencyRate(trade.exalted)
                     ? Message("Exalted rate unavailable", "Нет курса сферы возвышения")
                     : Message("No lower whole price within the Exalted limit",
                               "Нет меньшей целой цены в пределах лимита Exalted");
    return result;
}
bool ShopOverlay::isOverlayWindow(HWND foreground) const {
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
static int rowGroup(const ShopRow& row) {
    if (row.cardRarity == 3)
        return row.reserved ? 1 : 0;
    return row.reserved ? 3 : 2;
}
static bool listOrder(const ShopRow* a, const ShopRow* b) {
    return std::tuple{rowGroup(*a), a->lot.x, a->lot.y} < std::tuple{rowGroup(*b), b->lot.x, b->lot.y};
}
void ShopOverlay::startBatch() {
    batchSize = int(jobs.size()) + int(report.size());
    confirmed = 0;
}
void ShopOverlay::progress(const ImGuiViewport* vp, float sx, float sy) {
    std::string label;
    if (scanning) {
        label = current ? tr(russian, "Scanning · ", "Сканирую · ") + listingName(current->item).get(russian)
                        : tr(russian, "Scanning tab", "Сканирую вкладку");
    } else {
        const auto& job = current ? *current : jobs.front();
        const char* action = tr(russian, "Checking listing", "Проверяю лот");
        if (task == Task::verify && current)
            action = tr(russian, "Verifying listed price", "Сверяю выставленную цену");
        else if (step == Step::awaitingClose || step == Step::confirming)
            action = tr(russian, "Listing", "Выставляю");
        else if (step == Step::cancelling || step == Step::dismissing)
            action = tr(russian, "Closing price dialog", "Закрываю окно цены");
        else if (ownsDialog)
            action = tr(russian, "Checking currency and amount", "Проверяю валюту и сумму");
        label = std::to_string(report.size() + 1) + "/" + std::to_string(batchSize) + "  " + action + " · " +
                listingName(job.item).get(russian) + "  (" + std::to_string(job.item.x + 1) + ", " +
                std::to_string(job.item.y + 1) + ")";
    }
    ImGui::SetNextWindowPos(
        {vp->Pos.x + grid.x * sx,
         std::max(vp->WorkPos.y, vp->Pos.y + panel->rect.y * sy + ImGui::GetStyle().ItemSpacing.y)});
    ImGui::SetNextWindowSize({std::min(grid.w * sx, vp->WorkSize.x), 0});
    ImGui::Begin("###MerchantActivity", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                     ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::TextWrapped("%s", label.c_str());
    ImGui::End();
}
bool ShopOverlay::drawLots(int floor, const Rect& cells, const ImGuiViewport* vp, float sx, float sy) {
    const auto trade = marketPrices.tradeRates(settings.exaltedLimit());
    auto discount = [&](const ShopRow& row, Message& issue) -> std::optional<market::Price> {
        const auto& currency = row.current.currency;
        if (marketPrices.currencies.empty() &&
            (currency == "Divine Orb" || currency == "Chaos Orb" || currency == "Exalted Orb")) {
            issue = Message("Waiting for Fixer prices", "Ожидаю цены Fixer");
            return {};
        }
        return reduced(row, percent, floor, trade, &issue);
    };
    const auto& style = ImGui::GetStyle();
    bool startAction = false;

    if (!scanning) {
        if (ImGui::Button(tr(russian, "Scan tab", "Сканировать вкладку"))) {
            for (auto& row : rows) {
                row.attempted = false;
                row.readIssue.clear();
            }
            const auto p = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize();
            const Rect box{(p.x - vp->Pos.x) / sx, (p.y - vp->Pos.y) / sy, sz.x / sx, sz.y / sy};
            hideDuringScan = box.x < cells.x + cells.w && cells.x < box.x + box.w &&
                             box.y < cells.y + cells.h && cells.y < box.y + box.h;
            scanning = true;
            fresh = false;
            next = {};
            status.clear();
            startAction = true;
        }
    } else if (scanning && !fresh)
        ImGui::TextUnformatted(tr(russian, "Reading shop grid…", "Читаю сетку лавки…"));
    const auto priced =
        std::count_if(rows.begin(), rows.end(), [](const auto& r) { return r.current.amount > 0; });
    const auto count =
        std::to_string(priced) + "/" + std::to_string(rows.size()) + tr(russian, " priced", " с ценой");
    if (ImGui::GetContentRegionAvail().x > ImGui::GetFontSize() * 24 && !scanning)
        ImGui::SameLine();
    PluginUi::StatusPill(count.c_str(), ImGui::GetColorU32(PluginUi::Colors().Accent));
    if (current && step != Step::awaitingClose) {
        if (task == Task::verify)
            ImGui::TextWrapped(tr(russian, "Verifying new price: %s", "Проверяю новую цену: %s"),
                               listingName(current->item).get(russian).c_str());
        else
            ImGui::TextWrapped(tr(russian, "Reading price: %s", "Читаю цену: %s"),
                               listingName(current->item).get(russian).c_str());
    }
    if (!report.empty() && !scanning) {
        ImGui::Text(tr(russian, "Confirmed %d of %d", "Подтверждено %d из %d"), confirmed, batchSize);
        if (ImGui::CollapsingHeader(tr(russian, "Repricing details", "Подробности переоценки"),
                                    ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::BeginChild(
                tr(russian, "Report", "Отчёт"),
                {0, std::min(report.size(), size_t(4)) * ImGui::GetTextLineHeightWithSpacing() + 8});
            for (const auto& line : report)
                ImGui::TextWrapped("%s", line.get(russian).c_str());
            ImGui::EndChild();
        }
    }
    if (!status.empty())
        ImGui::TextWrapped("%s", status.get(russian).c_str());
    const float rowHeight = ImGui::GetFrameHeightWithSpacing();
    const bool uniqueActions =
        std::any_of(rows.begin(), rows.end(), [](const auto& r) { return r.checked && r.cardRarity == 3; });
    const float remaining = ImGui::GetContentRegionAvail().y;
    const float controls = (uniqueActions ? 6 : 4) * rowHeight + style.ItemSpacing.y;
    const float tableHeight = std::max(2 * rowHeight, remaining - controls);
    std::vector<ShopRow*> visible;
    for (auto& row : rows) {
        if (row.cardRarity == 0 && row.copiedKey.empty() &&
            marketPrices.matchesUniqueBase(row.lot, row.englishName))
            row.cardRarity = 3;
        visible.push_back(&row);
    }
    std::sort(visible.begin(), visible.end(), listOrder);
    if (ImGui::BeginTable("LiveLots", 4,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV,
                          {0, tableHeight})) {
        ImGui::TableSetupColumn("##choice", ImGuiTableColumnFlags_WidthFixed, 27);
        ImGui::TableSetupColumn(tr(russian, "Item", "Предмет"), ImGuiTableColumnFlags_WidthStretch, 1.3f);
        ImGui::TableSetupColumn(tr(russian, "Listing price", "Цена лота"));
        ImGui::TableSetupColumn(tr(russian, "New price", "Новая цена"));
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (auto* item : visible) {
            auto& row = *item;
            ImGui::PushID(row.lot.y * 12 + row.lot.x);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (row.reserved)
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1,
                                       ImGui::GetColorU32(ImVec4(.85f, .20f, .22f, .16f)));
            ImGui::BeginDisabled(scanning || row.reserved || !row.current.amount);
            ImGui::Checkbox("##lot", &row.checked);
            ImGui::EndDisabled();
            ImGui::TableSetColumnIndex(1);
            ImGui::BeginGroup();
            if (!row.icon.empty()) {
                icons.draw(row.icon, row.artTile >= 0 ? std::to_string(row.artTile) : row.iconPath,
                           ImGui::GetFrameHeight());
                ImGui::SameLine();
            }
            ImGui::TextWrapped("%s", rowLabel(row, russian).c_str());
            ImGui::EndGroup();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
                drawItemCard(row, icons, russian);
            ImGui::TableSetColumnIndex(2);
            if (row.reserved)
                ImGui::TextColored(PluginUi::Colors().Warning, tr(russian, "Reserved", "Занят"));
            else if (!row.readIssue.empty())
                ImGui::TextWrapped("%s", row.readIssue.get(russian).c_str());
            else if (row.current.amount)
                ImGui::TextWrapped("%s", priceMessage(row.current).get(russian).c_str());
            else
                ImGui::TextUnformatted(row.attempted ? tr(russian, "Unread", "Не считана") : "…");
            const auto advice = priceAdvice(marketPrices, row.cardRarity, row.englishName, row.lot,
                                            row.artName.empty() ? row.copiedName : row.artName, row.current,
                                            floor, row.unidentified, excludedUniques, trade.exaltedLimit);
            if (advice) {
                ImGui::PushStyleColor(ImGuiCol_Text, PluginUi::Colors().Warning);
                ImGui::TextWrapped("%s: %s", marketPrices.selection.sourceName(),
                                   quoteLabel(marketPrices.displayPrice(advice->chaos), russian).c_str());
                ImGui::PopStyleColor();
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip(
                        tr(russian, "Estimate by item name. Rolls can affect its price.\n%s  %s",
                           "Оценка по названию предмета. Роллы могут влиять на цену.\n%s  %s"),
                        marketPrices.selection.league.c_str(), marketPrices.generatedAt.c_str());
            }
            Message discountIssue;
            auto target = discount(row, discountIssue);
            ImGui::TableSetColumnIndex(3);
            if (row.checked && target)
                ImGui::TextWrapped("%s", priceMessage(*target).get(russian).c_str());
            else if (row.checked && !discountIssue.empty())
                ImGui::TextWrapped("%s", discountIssue.get(russian).c_str());
            else
                ImGui::TextUnformatted("—");
            if (advice && advice->target) {
                ImGui::TextWrapped(tr(russian, "Suggested: %s", "Рекомендация: %s"),
                                   priceMessage(*advice->target).get(russian).c_str());
                ImGui::BeginDisabled(scanning || !fresh || row.reserved || !advice->canLower ||
                                     !row.readIssue.empty());
                if (ImGui::SmallButton(tr(russian, "List item###suggested", "Выставить###suggested"))) {
                    report.clear();
                    jobs.push_back(
                        {row.lot, row.current, *advice->target, row.copiedKey, marketPrices.selection});
                    startBatch();
                    status = Message("Checking selected listing.", "Проверяю цену выбранного лота.");
                    startAction = true;
                }
                ImGui::EndDisabled();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    const auto selected = std::count_if(rows.begin(), rows.end(), [](const auto& r) { return r.checked; });
    const auto actionHeading =
        tr(russian, "Repricing · selected ", "Переоценка · выбрано ") + std::to_string(selected);
    PluginUi::Heading(nullptr, actionHeading.c_str());
    ImGui::BeginDisabled(scanning);
    const auto eligible = [](const auto& r) { return !r.reserved && r.current.amount > 0; };
    auto selectGroup = [&](bool unique, const char* select, const char* clear) {
        auto belongs = [&](const ShopRow& r) { return (r.cardRarity == 3) == unique && eligible(r); };
        const bool all =
            std::any_of(rows.begin(), rows.end(), belongs) &&
            std::none_of(rows.begin(), rows.end(), [&](const auto& r) { return belongs(r) && !r.checked; });
        if (ImGui::SmallButton(all ? clear : select))
            for (auto& r : rows)
                if (belongs(r))
                    r.checked = !all;
    };
    selectGroup(false, tr(russian, "Select all", "Выбрать все"),
                tr(russian, "Clear non-uniques", "Снять обычные"));
    ImGui::SameLine();
    selectGroup(true, tr(russian, "Select all uniques", "Выбрать все уники"),
                tr(russian, "Clear uniques", "Снять уники"));
    ImGui::SetNextItemWidth(55);
    ImGui::InputInt(tr(russian, "Discount, %", "Скидка, %"), &percent, 0);
    percent = std::clamp(percent, 1, 100);
    auto action = [&](const char* label, bool uniqueOnly, bool useSuggested) {
        auto selected = [&](const ShopRow& r) {
            return r.checked && eligible(r) && (!uniqueOnly || r.cardRarity == 3);
        };
        ImGui::BeginDisabled(!fresh || !std::any_of(rows.begin(), rows.end(), selected));
        if (ImGui::Button(label)) {
            report.clear();
            for (const auto* item : visible) {
                const auto& r = *item;
                if (!selected(r))
                    continue;
                Message discountIssue;
                std::optional<market::Price> target;
                if (useSuggested) {
                    const auto advice =
                        priceAdvice(marketPrices, r.cardRarity, r.englishName, r.lot,
                                    r.artName.empty() ? r.copiedName : r.artName, r.current, floor,
                                    r.unidentified, excludedUniques, trade.exaltedLimit);
                    if (!advice) {
                        const auto* quote = marketPrices.findUnique(
                            r.lot, r.artName.empty() ? r.copiedName : r.artName, r.englishName);
                        if (quote && excludedUniques.contains(quote->name)) {
                            report.push_back(listingName(r.lot) +
                                             Message(" — excluded from recommendations",
                                                     " — в списке исключений рекомендаций"));
                            continue;
                        }
                    }
                    target = advice && advice->canLower ? advice->target : std::nullopt;
                } else
                    target = discount(r, discountIssue);
                if (target) {
                    const bool usesMarket = useSuggested || r.current.currency == "Divine Orb" ||
                                            r.current.currency == "Chaos Orb" ||
                                            r.current.currency == "Exalted Orb";
                    jobs.push_back({r.lot, r.current, *target, r.copiedKey,
                                    usesMarket ? std::optional{marketPrices.selection} : std::nullopt});
                } else if (!discountIssue.empty())
                    report.push_back(listingName(r.lot) + " — " + discountIssue);
                else
                    report.push_back(listingName(r.lot) +
                                     (useSuggested ? Message(" — no recommendation below the current price",
                                                             " — нет рекомендации ниже цены лота")
                                                   : Message(" — no lower price available",
                                                             " — нет допустимой меньшей цены")));
            }
            startBatch();
            startAction = !jobs.empty();
            status = startAction ? Message("Checking the original price.", "Проверяю исходную цену.")
                                 : Message("No listings to reprice.", "Нет лотов для переоценки.");
        }
        ImGui::EndDisabled();
    };
    action(tr(russian, "Discount selected", "Снизить цену выбранных"), false, false);
    if (uniqueActions) {
        action(tr(russian, "Uniques: discount by %", "Уники: снизить на %"), true, false);
        if (ImGui::GetItemRectSize().x + style.ItemSpacing.x +
                ImGui::CalcTextSize(
                    tr(russian, "Uniques: apply suggested prices", "Уники: выставить по рекомендации"))
                    .x +
                2 * style.FramePadding.x <=
            ImGui::GetContentRegionAvail().x)
            ImGui::SameLine();
        action(tr(russian, "Uniques: apply suggested prices", "Уники: выставить по рекомендации"), true,
               true);
    }
    ImGui::EndDisabled();
    if (scanning) {
        ImGui::SameLine();
        if (ImGui::SmallButton(tr(russian, "Stop", "Остановить")))
            abort(Message("Stopped.", "Остановлено."));
    }

    return startAction;
}
void ShopOverlay::draw(const PluginSDK::Context& c, int floor) {
    RECT client{};
    if (!GetClientRect(game, &client) || !panel || !client.right || !client.bottom)
        return;
    const auto* vp = ImGui::GetMainViewport();
    const float sx = vp->Size.x / client.right, sy = vp->Size.y / client.bottom;
    const auto& cells = grid.w > 0 ? grid : panel->grid;
    if (cells.w <= 0 || cells.h <= 0)
        return;
    const auto& style = ImGui::GetStyle();
    const bool applying = !jobs.empty() || (current && task != Task::inspect);
    if (applying || (scanning && hideDuringScan)) {
        windowBox = {};
        if (overlayInput)
            c.Overlay.SetWantsOverlayInput(false);
        overlayInput = false;
        if (GetForegroundWindow() == game)
            yieldingInput = false;
        progress(vp, sx, sy);
        return;
    }
    const float x = std::clamp(vp->Pos.x + (panel->rect.x + panel->rect.w) * sx + style.ItemSpacing.x,
                               vp->WorkPos.x, vp->WorkPos.x + std::max(0.f, vp->WorkSize.x - 300.f));
    const float top = std::max(vp->WorkPos.y, vp->Pos.y + panel->rect.y * sy) + style.ItemSpacing.y;
    const float width = vp->WorkPos.x + vp->WorkSize.x - x;
    const float height = vp->WorkPos.y + vp->WorkSize.y - top - style.ItemSpacing.y;
    if (width <= 0 || height <= 0) {
        windowBox = {};
        if (overlayInput)
            c.Overlay.SetWantsOverlayInput(false);
        overlayInput = false;
        return;
    }
    layout.apply(*vp, {x, top}, {std::min(630.f, width), std::min(560.f, height)});
    bool startAction = false;
    if (ImGui::Begin(tr(russian, "Ange's shop###MerchantLiveShop", "Лавка Ange###MerchantLiveShop"), nullptr,
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoFocusOnAppearing)) {
        if (ImGui::BeginTabBar("##merchantViews", ImGuiTabBarFlags_FittingPolicyScroll)) {
            const auto& selection = marketPrices.selection;
            const std::string source =
                selection.source.empty() ? tr(russian, "Price source unavailable", "Источник цен недоступен")
                                         : selection.league + " · " + selection.sourceName();
            const auto lotsTab = (header.empty() ? std::string(tr(russian, "Listings", "Лоты"))
                                                 : (tr(russian, "Tab ", "Вкладка ") + header)) +
                                 " · " + source + "###shopLots";
            if (ImGui::BeginTabItem(lotsTab.c_str(), nullptr, ImGuiTabItemFlags_NoPushId)) {
                startAction = drawLots(floor, cells, vp, sx, sy);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(tr(russian, "Exclusions###shopExclusions", "Исключения###shopExclusions"),
                                    nullptr, ImGuiTabItemFlags_NoPushId)) {
                drawBlacklist(c);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        auto pos = ImGui::GetWindowPos();
        auto size = ImGui::GetWindowSize();
        layout.observe(*vp, pos, size);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            layout.flush();
        windowBox = {(pos.x - vp->Pos.x) / sx, (pos.y - vp->Pos.y) / sy, size.x / sx, size.y / sy};
    }
    ImGui::End();
    POINT mouse{};
    GetCursorPos(&mouse);
    ScreenToClient(game, &mouse);
    const bool overPanel = windowBox.contains(float(mouse.x), float(mouse.y));
    if (startAction) {
        yieldingInput = true;
        nextFocusAttempt = Clock::now();
        focusDeadline = nextFocusAttempt + 1500ms;
    } else if (GetForegroundWindow() == game && (!overPanel || (!scanning && jobs.empty() && !current))) {
        yieldingInput = false;
    }
    const bool finishingClick =
        overlayInput && ImGui::IsAnyItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    const bool wants = (overPanel || finishingClick) && !yieldingInput;
    if (wants != overlayInput) {
        const bool returningToGame =
            !wants && !yieldingInput && PtInRect(&client, mouse) && isOverlayWindow(GetForegroundWindow());
        c.Overlay.SetWantsOverlayInput(wants);
        overlayInput = wants;
        if (returningToGame)
            SetForegroundWindow(game);
    }
}
void ShopOverlay::frame(const PluginSDK::Context& c) {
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
            reset();
            focusSnapshot = std::move(saved);
        }
        release();
        probeAt = {};
        return;
    }
    if (!hwnd || !c.Game.IsInGame()) {
        if (panel || pending || current || focusSnapshot)
            reset();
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
    auto hideForManualDialog = [&] {
        if (ownsDialog || step == Step::opening)
            return false;
        if (t >= manualDialogProbeAt) {
            manualDialogProbeAt = t + 100ms;
            const bool open = priceDialogVisible(c);
            if (open && !manualPriceOpen) {
                if (scanning || current || !jobs.empty())
                    abort(Message("Manual listing dialog opened.", "Открыто окно ручного выставления."));
                pending = false;
            }
            if (!open && manualPriceOpen) {
                probeAt = {};
                previewAt = {};
            }
            manualPriceOpen = open;
        }
        if (!manualPriceOpen)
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
    if (panel && hideForManualDialog())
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
            if (panel && (current || !jobs.empty() || scanning)) {
                if (panelMissingSince == Moment{})
                    panelMissingSince = t;
                if (t - panelMissingSince < 1200ms) {
                    probeAt = t + 120ms;
                    release();
                    return;
                }
            }
            if (panel)
                reset();
            release();
            return;
        }
        panelMissingSince = {};
        if (panel &&
            (std::abs(panel->rect.x - found->rect.x) > 2 || std::abs(panel->rect.w - found->rect.w) > 2))
            reset();

        const bool justOpened = !panel;
        panel = std::move(found);
        if (justOpened && hideForManualDialog())
            return;
        if (foreground == game && grid.w && !ownsDialog) {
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
    if (foreground == game) {
        if (!pending && !scanning && !current && jobs.empty()) {
            if (t >= previewAt)
                request(c);
            else if (fresh && retryDetailsAt != Moment{} && t >= retryDetailsAt) {
                ++detailRetries;
                retryDetailsAt = {};
                request(c);
            }
        }
        one(c, *panel, mouse);
    }
    draw(c, 1);
}
}
