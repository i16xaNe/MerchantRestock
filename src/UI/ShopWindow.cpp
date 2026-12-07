#include "ShopOverlay.h"
#include "ItemCard.h"
#include "SelectionCheckbox.h"
#include "../Art/ItemArt.h"
#include "../Core/TradePrice.h"
#include <imgui/IconsFontAwesome6.h>
#include <plugin_sdk/PluginUi.h>
#include <span>
namespace merchant {
using namespace std::chrono_literals;
static Message missingExchangeRate() {
    return {"Waiting for a Fixer exchange rate", "Ожидаю курс валюты от Fixer"};
}
static std::optional<market::Price> reduced(const ShopRow& row, int percent, int floor, TradeRates trade = {},
                                            Message* issue = nullptr) {
    const auto& price = row.current;
    if (!row.canReprice() || percent < 1 || percent > 100)
        return {};
    const double discounted = percent == 100 ? double(floor) : price.amount * (100 - percent) / 100.0;
    if (!isTradeCurrency(price.currency) || (price.currency == "Divine Orb" && discounted >= 1)) {
        const double count = price.currency == "Divine Orb" ? std::floor(snapCurrencyInteger(discounted))
                                                            : std::max(double(floor), std::round(discounted));
        if (count < floor || count >= price.amount || count > std::numeric_limits<int>::max())
            return {};
        return market::Price{count, price.currency};
    }
    const double unit = trade.inChaos(price.currency);
    if (!validCurrencyRate(unit)) {
        if (issue)
            *issue = missingExchangeRate();
        return {};
    }
    bool missingRate = false;
    auto target = trade.roundedListing(discounted * unit, price.amount * unit, floor, &missingRate);
    if (issue && missingRate)
        *issue = missingExchangeRate();
    return target;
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
        return row.isLocked() ? 1 : 0;
    return row.isLocked() ? 3 : 2;
}
struct ListingView {
    ShopRow* row;
    std::optional<PriceAdvice> advice;
    double chaos;
};
static ListingView listingView(ShopRow& row, const MarketPrices& prices, int floor,
                               const std::set<std::string>& exclusions) {
    if (row.cardRarity != 3)
        return {&row, {}, prices.valueInChaos(row.current)};
    auto advice = priceAdvice(prices, row.cardRarity, row.englishName, row.lot, row.marketName(), row.current,
                              floor, row.unidentified, exclusions);
    const double value = advice && advice->target ? prices.valueInChaos(*advice->target) : 0;
    return {&row, std::move(advice), value};
}
static bool categoryHeader(std::span<const ListingView> group, bool russian, bool scanning,
                           int actionColumn) {
    const bool unique = group.front().row->cardRarity == 3;
    const auto eligible =
        std::count_if(group.begin(), group.end(), [](const auto& v) { return v.row->canReprice(); });
    auto selected = std::count_if(group.begin(), group.end(), [](const auto& v) { return v.row->checked; });
    const char* title =
        tr(russian, unique ? "Uniques" : "Other items", unique ? "Уникальные" : "Остальные предметы");
    ImGui::TableNextRow();
    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(PluginUi::Colors().SurfaceVariant));
    ImGui::PushID(unique ? "uniques" : "otherItems");
    ImGui::TableSetColumnIndex(1);
    ImGui::AlignTextToFramePadding();
    const auto count = selected ? std::to_string(selected) + "/" + std::to_string(group.size())
                                : std::to_string(group.size());
    if (!unique && ImGui::CalcTextSize((std::string(title) + " (" + count + ")").c_str()).x +
                           ImGui::GetTreeNodeToLabelSpacing() >
                       ImGui::GetContentRegionAvail().x)
        title = tr(russian, "Other", "Остальные");
    ImGui::PushStyleColor(ImGuiCol_Text, PluginUi::Colors().Accent);
    const bool open =
        ImGui::TreeNodeEx("##category",
                          ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_NoTreePushOnOpen |
                              ImGuiTreeNodeFlags_NoAutoOpenOnLog | ImGuiTreeNodeFlags_SpanAvailWidth,
                          "%s (%s)", title, count.c_str());
    ImGui::PopStyleColor();
    ImGui::TableSetColumnIndex(actionColumn);
    const bool all = eligible > 0 && selected == eligible;
    const char* action = all ? tr(russian, "Clear", "Снять") : tr(russian, "Select all", "Выбрать все");
    if (!all && PluginUi::ButtonWidth(action) > ImGui::GetContentRegionAvail().x)
        action = tr(russian, "All", "Все");
    PluginUi::AlignRight(PluginUi::ButtonWidth(action));
    ImGui::BeginDisabled(scanning || eligible == 0);
    if (ImGui::Button((std::string(action) + "###selectGroup").c_str())) {
        for (const auto& item : group)
            if (item.row->canReprice())
                item.row->checked = !all;
    }
    ImGui::EndDisabled();
    PluginUi::Tip(tr(russian, "Select or clear all available listings in this category.",
                     "Выбрать или снять выбор со всех доступных лотов этой категории."));
    ImGui::PopID();
    return open;
}
static const char* lockLabel(ListingLock lock, bool russian) {
    switch (lock) {
    case ListingLock::recentlyListed:
        return tr(russian, "Recently listed", "Недавно выставлен");
    case ListingLock::reservedByBuyer:
        return tr(russian, "Reserved by a buyer", "Зарезервирован покупателем");
    case ListingLock::locked:
        return tr(russian, "Locked", "Заблокирован");
    case ListingLock::unknown:
        return tr(russian, "Status unavailable", "Статус недоступен");
    case ListingLock::available:
        return "";
    }
    return "";
}
static bool listOrder(const ListingView& a, const ListingView& b) {
    const auto& left = *a.row;
    const auto& right = *b.row;
    if (rowGroup(left) != rowGroup(right))
        return rowGroup(left) < rowGroup(right);
    if (a.chaos != b.chaos)
        return a.chaos > b.chaos;
    if (!a.chaos && left.cardRarity != 3) {
        const auto& p = left.current;
        const auto& q = right.current;
        if ((p.amount > 0) != (q.amount > 0))
            return p.amount > 0;
        if (p.currency != q.currency)
            return p.currency < q.currency;
        if (p.amount != q.amount)
            return p.amount > q.amount;
    }
    return std::tie(left.lot.x, left.lot.y) < std::tie(right.lot.x, right.lot.y);
}
void ShopOverlay::startBatch() {
    std::sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) {
        return std::tie(a.item.x, a.item.y) < std::tie(b.item.x, b.item.y);
    });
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
    if (!scanning && batchSize > 0) {
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, PluginUi::Colors().Accent);
        ImGui::ProgressBar(std::clamp(float(report.size()) / batchSize, 0.f, 1.f),
                           {-1, std::max(2.f, ImGui::GetFontSize() * .2f)}, "");
        ImGui::PopStyleColor();
    }
    ImGui::End();
}
void ShopOverlay::drawMarketLine(const std::string& count) const {
    const auto& selection = marketPrices.selection;
    std::string context;
    if (!header.empty())
        context = tr(russian, "Tab ", "Вкладка ") + header + " · ";
    context += selection.source.empty() ? tr(russian, "Price source unavailable", "Источник цен недоступен")
                                        : selection.league + " · " + selection.sourceName();
    const auto theme = PluginUi::Colors();
    const auto& style = ImGui::GetStyle();
    const float pill = ImGui::CalcTextSize(count.c_str()).x + 1.5f * style.FramePadding.x;
    const bool inlineCount = ImGui::CalcTextSize(context.c_str()).x + style.ItemSpacing.x + pill <=
                             ImGui::GetContentRegionAvail().x;
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, theme.TextSecondary);
    ImGui::TextWrapped("%s", context.c_str());
    ImGui::PopStyleColor();
    if (!count.empty()) {
        if (inlineCount) {
            ImGui::SameLine();
            PluginUi::AlignRight(pill);
        }
        PluginUi::StatusPill(count.c_str(), ImGui::GetColorU32(theme.Accent));
    }
}
bool ShopOverlay::drawLots(int floor, const Rect& cells, const ImGuiViewport* vp, float sx, float sy) {
    const auto trade = marketPrices.tradeRates();
    auto discount = [&](const ShopRow& row, Message& issue) -> std::optional<market::Price> {
        if (percent == 0)
            return {};
        if (percent < 100 && marketPrices.currencies.empty() && isTradeCurrency(row.current.currency)) {
            issue = Message("Waiting for Fixer prices", "Ожидаю цены Fixer");
            return {};
        }
        return reduced(row, percent, floor, trade, &issue);
    };
    const auto& style = ImGui::GetStyle();
    const auto theme = PluginUi::Colors();
    bool startAction = false;

    const auto priced =
        std::count_if(rows.begin(), rows.end(), [](const auto& r) { return r.current.amount > 0; });
    const auto count =
        std::to_string(priced) + "/" + std::to_string(rows.size()) + tr(russian, " priced", " с ценой");
    drawMarketLine(!rows.empty() && (!liveListings || fresh) ? count : "");
    if (!scanning && !liveListings) {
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
    if (liveListings && !fresh) {
        if (const auto visibleItems = scanner.waitingForItems(); visibleItems && *visibleItems > 0)
            ImGui::TextDisabled(tr(russian, "Waiting for listings from Fixer (%zu items in the tab)…",
                                   "Жду данные лотов от Fixer. Предметов во вкладке: %zu…"),
                                *visibleItems);
        else
            ImGui::TextDisabled("%s", tr(russian, "Reading shop tab…", "Читаю вкладку лавки…"));
    } else if (liveListings && rows.empty()) {
        ImGui::TextDisabled("%s", emptyTabConfirmed ? tr(russian, "This tab is empty.", "Вкладка пуста.")
                                                    : tr(russian, "Fixer has not returned any listings yet.",
                                                         "Fixer пока не вернул лоты."));
    }
    const auto ageLabel = tr(russian, "Time at this price", "Время без смены цены");
    PluginUi::LabelColumn ageColumn({ageLabel});
    const auto ageFormat = std::string("%d ") + ageUnit(minimumAge, ageInDays, russian);
    PluginUi::SliderIntRow(ageColumn, ageLabel, ageInDays ? "##ageDays" : "##ageHours", &minimumAge, 0,
                           ageInDays ? dayRange : 24, ageFormat.c_str(),
                           tr(russian,
                              "Show listings at this price for at least this long. 24 hours switches to "
                              "days; 0 days returns to hours.",
                              "Показать лоты, у которых цена не менялась указанное время. 24 часа "
                              "переключают на дни, 0 дней возвращает часы."));
    if (!ImGui::IsItemActive()) {
        if (!ageInDays && minimumAge == 24) {
            ageInDays = true;
            minimumAge = 1;
        } else if (ageInDays && minimumAge == 0) {
            ageInDays = false;
        } else if (ageInDays && minimumAge == dayRange) {
            dayRange = static_cast<int>(
                std::min<HistoryTime>(HistoryTime(dayRange) * 2, std::numeric_limits<int>::max() / 2));
        }
    }
    if (history.unavailable())
        ImGui::TextWrapped("%s", tr(russian, "Price history is unavailable.", "История цен недоступна."));
    if (current && step != Step::awaitingClose) {
        if (task == Task::verify)
            ImGui::TextWrapped(tr(russian, "Verifying new price: %s", "Проверяю новую цену: %s"),
                               listingName(current->item).get(russian).c_str());
        else
            ImGui::TextWrapped(tr(russian, "Reading price: %s", "Читаю цену: %s"),
                               listingName(current->item).get(russian).c_str());
    }
    bool statusInReport = false;
    if (!report.empty() && !scanning) {
        const auto reportTitle = tr(russian, "Confirmed ", "Подтверждено ") + std::to_string(confirmed) +
                                 tr(russian, " of ", " из ") + std::to_string(batchSize) + "###priceReport";
        if (ImGui::CollapsingHeader(reportTitle.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::BeginChild(
                tr(russian, "Report", "Отчёт"),
                {0, std::min(report.size(), size_t(4)) * ImGui::GetTextLineHeightWithSpacing() + 8});
            for (const auto& line : report)
                ImGui::TextWrapped("%s", line.get(russian).c_str());
            ImGui::EndChild();
            statusInReport = status.get(russian) == report.back().get(russian);
        }
    }
    if (!status.empty() && !statusInReport)
        ImGui::TextWrapped("%s", status.get(russian).c_str());
    const auto now = historyNow();
    const HistoryTime hours = HistoryTime(minimumAge) * (ageInDays ? 24 : 1);
    auto matchesFilter = [&](const ShopRow& r) {
        return hours == 0 || (r.current.amount > 0 && r.age.matchesHours(hours, now));
    };
    std::vector<ListingView> visible;
    visible.reserve(rows.size());
    for (auto& row : rows) {
        if (row.cardRarity == 0 && row.copiedKey.empty() &&
            marketPrices.matchesUniqueBase(row.lot, row.englishName))
            row.cardRarity = 3;
        if (matchesFilter(row))
            visible.push_back(listingView(row, marketPrices, floor, excludedUniques));
        else
            row.checked = false;
    }
    std::sort(visible.begin(), visible.end(), listOrder);
    if (hours > 0 && fresh && !rows.empty() && visible.empty())
        ImGui::TextDisabled("%s", tr(russian, "No listings match this filter.", "Подходящих лотов нет."));
    const float rowHeight = ImGui::GetFrameHeightWithSpacing();
    const float font = ImGui::GetFontSize();
    const bool compact = ImGui::GetContentRegionAvail().x < 37.f * font;
    const bool uniqueActions = std::any_of(visible.begin(), visible.end(), [](const auto& v) {
        return v.row->checked && v.row->cardRarity == 3;
    });
    const float remaining = ImGui::GetContentRegionAvail().y;
    const auto discountLabel = tr(russian, "Discount selected", "Снизить цену выбранных");
    const auto suggestionLabel = tr(russian, "Apply suggestions", "По рекомендации");
    const auto sliderLabel = tr(russian, "Discount", "Скидка");
    const float cardWidth = ImGui::GetContentRegionAvail().x - 2 * style.WindowPadding.x;
    const float actionsWidth =
        PluginUi::ButtonWidth(discountLabel) +
        (uniqueActions ? style.ItemSpacing.x + PluginUi::ButtonWidth(suggestionLabel) : 0);
    const bool stackActions = uniqueActions && actionsWidth > cardWidth;
    const bool inlineActions =
        cardWidth >= actionsWidth + ImGui::CalcTextSize(sliderLabel).x + 3 * style.ItemSpacing.x + 8 * font;
    const float controls = (inlineActions  ? 2
                            : stackActions ? 4
                                           : 3) *
                               rowHeight +
                           2 * style.WindowPadding.y + 2 * style.SeparatorTextPadding.y + style.ItemSpacing.y;
    const float tableHeight = std::max(2 * rowHeight, remaining - controls);
    auto showCard = [&](const ShopRow& row) {
        if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
            return;
        const auto& events = history.prices(row.age);
        if (hoveredHistoryId != row.age.id) {
            hoveredHistoryId = row.age.id;
            historyOffset = 0;
        }
        if (ImGui::GetIO().KeyShift) {
            const float wheel = ImGui::GetIO().MouseWheel;
            historyOffset += wheel < 0 ? 1 : wheel > 0 ? -1 : 0;
        }
        historyOffset = std::clamp(historyOffset, 0, std::max(0, int(events.size()) - historyPageSize));
        drawItemCard(row, icons, russian, events, historyOffset, now);
    };
    const ImVec2 cellPadding{std::max(style.CellPadding.x, font * .32f),
                             std::max(style.CellPadding.y, font * .19f)};
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, cellPadding);
    if (ImGui::BeginTable("LiveLots", compact ? 3 : 5,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersOuterH,
                          {0, tableHeight})) {
        ImGui::TableSetupColumn("##choice", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
        ImGui::TableSetupColumn(tr(russian, "Item", "Предмет"), ImGuiTableColumnFlags_WidthStretch,
                                compact ? 1.2f : 1.5f);
        ImGui::TableSetupColumn(compact ? tr(russian, "Price", "Цена")
                                        : tr(russian, "Listing price", "Цена лота"),
                                ImGuiTableColumnFlags_WidthStretch, 1.f);
        const auto* ageHeading = tr(russian, "Price age", "Срок цены");
        if (!compact) {
            ImGui::TableSetupColumn(tr(russian, "New price", "Новая цена"),
                                    ImGuiTableColumnFlags_WidthStretch, 1.f);
            ImGui::TableSetupColumn(ageHeading, ImGuiTableColumnFlags_WidthFixed,
                                    std::max(ImGui::CalcTextSize(ageHeading).x,
                                             ImGui::CalcTextSize(tr(russian, "999 days", "999 дней")).x) +
                                        style.CellPadding.x);
        }
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        const auto firstOther = std::partition_point(visible.begin(), visible.end(),
                                                     [](const auto& v) { return v.row->cardRarity == 3; });
        const std::span<const ListingView> sorted(visible);
        const auto uniques = static_cast<size_t>(firstOther - visible.begin());
        for (auto group : {sorted.first(uniques), sorted.subspan(uniques)}) {
            if (group.empty() || !categoryHeader(group, russian, scanning, compact ? 2 : 3))
                continue;
            for (const auto& item : group) {
                auto& row = *item.row;
                ImGui::PushID(row.lot.y * 12 + row.lot.x);
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                if (row.isLocked() && row.lock != ListingLock::unknown) {
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1,
                                           ImGui::GetColorU32({.85f, .20f, .22f, .16f}));
                    ImGui::AlignTextToFramePadding();
                    const float offset =
                        (ImGui::GetFrameHeight() - ImGui::CalcTextSize(ICON_FA_LOCK).x) * .5f;
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, offset));
                    ImGui::TextColored(theme.Warning, "%s", ICON_FA_LOCK);
                    PluginUi::Tip(lockLabel(row.lock, russian));
                } else {
                    ImGui::BeginDisabled(scanning || !row.canReprice());
                    selectionCheckbox("##lot", row.checked);
                    ImGui::EndDisabled();
                }
                if (row.checked && !row.isLocked())
                    highlightSelectedRow();
                ImGui::TableSetColumnIndex(1);
                ImGui::BeginGroup();
                const float artSide = compact ? font * 1.25f : ImGui::GetFrameHeight();
                if (!row.icon.empty()) {
                    icons.draw(row.icon, row.artTile >= 0 ? std::to_string(row.artTile) : row.iconPath,
                               artSide);
                } else
                    ImGui::Dummy({artSide, artSide});
                ImGui::SameLine(0, cellPadding.x);
                ImGui::BeginGroup();
                ImGui::TextWrapped("%s", rowLabel(row, russian).c_str());
                const auto age = elapsedLabel(row.current.amount > 0 ? row.age.priceSince : 0, now, russian);
                if (compact && row.age.priceSince && row.current.amount > 0) {
                    ImGui::PushStyleColor(ImGuiCol_Text, theme.TextSecondary);
                    ImGui::TextWrapped("%s · %s", ageHeading, age.c_str());
                    ImGui::PopStyleColor();
                }
                ImGui::EndGroup();
                ImGui::EndGroup();
                showCard(row);
                ImGui::TableSetColumnIndex(2);
                if (row.current.amount)
                    ImGui::TextWrapped("%s", priceMessage(row.current).get(russian).c_str());
                if (row.isLocked()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, theme.Warning);
                    ImGui::TextWrapped("%s", lockLabel(row.lock, russian));
                    ImGui::PopStyleColor();
                } else if (!row.readIssue.empty())
                    ImGui::TextWrapped("%s", row.readIssue.get(russian).c_str());
                else if (!row.current.amount)
                    ImGui::TextUnformatted(row.attempted ? tr(russian, "Unread", "Не считана") : "…");
                const auto& advice = item.advice;
                const bool showSuggestion =
                    advice && advice->target && (advice->canLower || row.current.amount == 0);
                if (advice) {
                    ImGui::PushStyleColor(ImGuiCol_Text, theme.TextSecondary);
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
                auto target = row.checked ? discount(row, discountIssue) : std::nullopt;
                if (!compact)
                    ImGui::TableSetColumnIndex(3);
                if (row.checked && target) {
                    ImGui::PushStyleColor(ImGuiCol_Text, theme.Success);
                    ImGui::TextWrapped("%s%s", compact ? tr(russian, "New · ", "Новая · ") : "",
                                       priceMessage(*target).get(russian).c_str());
                    ImGui::PopStyleColor();
                } else if (row.checked && !discountIssue.empty())
                    ImGui::TextWrapped("%s", discountIssue.get(russian).c_str());
                if (advice && advice->missingRate)
                    ImGui::TextWrapped("%s", missingExchangeRate().get(russian).c_str());
                else if (showSuggestion) {
                    ImGui::TextWrapped(tr(russian, "Suggested: %s", "Рекомендация: %s"),
                                       priceMessage(*advice->target).get(russian).c_str());
                    ImGui::BeginDisabled(scanning || !fresh || row.isLocked() || !advice->canLower ||
                                         !row.readIssue.empty());
                    if (ImGui::SmallButton(tr(russian, "List item###suggested", "Выставить###suggested"))) {
                        report.clear();
                        jobs.push_back({row.lot, row.current, *advice->target, row.copiedKey,
                                        marketPrices.selection, row.address});
                        startBatch();
                        status = Message("Checking selected listing.", "Проверяю цену выбранного лота.");
                        startAction = true;
                    }
                    ImGui::EndDisabled();
                }
                if (!compact) {
                    ImGui::TableSetColumnIndex(4);
                    ImGui::TextColored(theme.TextSecondary, "%s", age.c_str());
                    showCard(row);
                }
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
    const auto selected = std::count_if(rows.begin(), rows.end(), [](const auto& r) { return r.checked; });
    const auto actionHeading =
        tr(russian, "Repricing · selected ", "Переоценка · выбрано ") + std::to_string(selected);
    PluginUi::BeginCard("repricing");
    PluginUi::Heading(ICON_FA_SLIDERS, actionHeading.c_str());
    ImGui::BeginDisabled(scanning);
    PluginUi::LabelColumn discountColumn({sliderLabel});
    discountColumn.RowNoWidth(sliderLabel);
    const float sliderSpace =
        ImGui::GetContentRegionAvail().x - (inlineActions ? actionsWidth + style.ItemSpacing.x : 0);
    ImGui::SetNextItemWidth(std::max(1.f, sliderSpace));
    ImGui::SliderInt("##discount", &percent, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    PluginUi::Tip(tr(russian, "0% keeps the price. 100% lowers it to one unit of the listing currency.",
                     "0% сохраняет цену. При 100% цена снижается до одной единицы валюты лота."));
    auto drawAction = [&](const char* label, bool useSuggested) {
        auto selected = [&](const ShopRow& r) {
            return r.checked && r.canReprice() && (!useSuggested || r.cardRarity == 3);
        };
        ImGui::BeginDisabled(!fresh || (!useSuggested && percent == 0) ||
                             !std::any_of(rows.begin(), rows.end(), selected));
        if (useSuggested ? PluginUi::SubtleButton(label) : ImGui::Button(label)) {
            report.clear();
            for (const auto& item : visible) {
                const auto& r = *item.row;
                if (!selected(r))
                    continue;
                Message discountIssue;
                std::optional<market::Price> target;
                if (useSuggested) {
                    const auto& advice = item.advice;
                    if (!advice) {
                        const auto* quote = marketPrices.findUnique(r.lot, r.marketName(), r.englishName);
                        if (quote && excludedUniques.contains(quote->name)) {
                            report.push_back(listingName(r.lot) +
                                             Message(" — excluded from recommendations",
                                                     " — в списке исключений рекомендаций"));
                            continue;
                        }
                    }
                    if (advice && advice->missingRate)
                        discountIssue = missingExchangeRate();
                    target = advice && advice->canLower ? advice->target : std::nullopt;
                } else
                    target = discount(r, discountIssue);
                if (target) {
                    const bool usesMarket = useSuggested || target->currency != r.current.currency ||
                                            (percent < 100 && isTradeCurrency(r.current.currency));
                    jobs.push_back({r.lot, r.current, *target, r.copiedKey,
                                    usesMarket ? std::optional{marketPrices.selection} : std::nullopt,
                                    r.address});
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
    if (inlineActions)
        ImGui::SameLine();
    drawAction(discountLabel, false);
    if (uniqueActions) {
        if (!stackActions)
            ImGui::SameLine();
        drawAction(suggestionLabel, true);
        PluginUi::Tip(tr(russian, "Apply lower market suggestions to selected uniques.",
                         "Применить более низкие рыночные рекомендации к выбранным уникам."));
    }
    ImGui::EndDisabled();
    PluginUi::EndCard();
    if (scanning) {
        if (ImGui::SmallButton(tr(russian, "Stop", "Остановить")))
            abort(Message("Stopped.", "Остановлено."));
    }

    return startAction;
}
void ShopOverlay::draw(const PluginSDK::Context& c, int floor) {
    if (c.Inventory.HasItemListing())
        liveListings = true;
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
            if (ImGui::BeginTabItem(tr(russian, "Listings###shopLots", "Лоты###shopLots"), nullptr,
                                    ImGuiTabItemFlags_NoPushId)) {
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
