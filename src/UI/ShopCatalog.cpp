#include "ShopOverlay.h"
#include <fstream>
#include <winrt/base.h>
#include <imgui/IconsFontAwesome6.h>
#include <plugin_sdk/PluginUi.h>

namespace merchant {
using namespace std::chrono_literals;
void ShopOverlay::updatePrices(bool checkConfigNow) {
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
void ShopOverlay::loadSettings(const std::filesystem::path& directory) {
    layout.load(directory);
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
void ShopOverlay::syncLanguage(const PluginSDK::Context& c) {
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
void ShopOverlay::drawLanguage(const PluginSDK::Context& c) {
    PluginUi::BeginCard("languageCard");
    PluginUi::Heading(ICON_FA_SLIDERS, tr(russian, "Menu language", "Язык меню"));
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x, 15.f * ImGui::GetFontSize()));
    int mode = settings.mode();
    if (PluginUi::Combo("##language", mode,
                        {tr(russian, "Follow Fixer", "Как в Fixer"), "English", "Русский"})) {
        settingsSaveFailed = !settings.save(mode, settings.exaltedLimit());
        syncLanguage(c);
    }
    if (settingsSaveFailed)
        PluginUi::Hint(
            tr(russian, "Check access to config/settings.json.", "Проверьте доступ к config/settings.json."));
    PluginUi::EndCard();
}
void ShopOverlay::drawPricingSettings() {
    PluginUi::BeginCard("exaltedLimitCard");
    PluginUi::Heading(ICON_FA_SLIDERS, tr(russian, "Maximum Exalted per listing", "Максимум Exalted за лот"));
    int limit = settings.exaltedLimit();
    ImGui::BeginDisabled(!jobs.empty() || (current && !scanning));
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x, 8.f * ImGui::GetFontSize()));
    if (ImGui::InputInt("##exaltedLimit", &limit, 0))
        settingsSaveFailed = !settings.save(settings.mode(), std::max(0, limit));
    ImGui::EndDisabled();
    PluginUi::Hint(
        tr(russian, "Above this limit, round down to whole Chaos. Set 0 to turn off Exalted prices.",
           "Выше лимита цена округляется вниз в Chaos. Введите 0, чтобы отключить цены в Exalted."));
    if (settingsSaveFailed)
        PluginUi::Hint(
            tr(russian, "Check access to config/settings.json.", "Проверьте доступ к config/settings.json."));
    PluginUi::EndCard();
}
bool ShopOverlay::saveBlacklist(const std::set<std::string>& names) {
    auto temp = blacklistFile;
    temp += ".tmp";
    std::ofstream out(temp, std::ios::trunc);
    for (const auto& name : names)
        out << name << '\n';
    out.close();
    if (!out || !MoveFileExW(temp.c_str(), blacklistFile.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        blacklistError = Message("Could not save exclusions in the plugin directory.",
                                 "Не удалось сохранить исключения в папке плагина.");
        return false;
    }
    blacklistError.clear();
    return true;
}
static constexpr struct {
    const char* key;
    const char* en;
    const char* ru;
} uniqueCategories[] = {{"", "All categories", "Все категории"},
                        {"weapon", "Weapons", "Оружие"},
                        {"armour", "Armour and shields", "Броня и щиты"},
                        {"accessory", "Jewellery and belts", "Украшения и пояса"},
                        {"jewel", "Jewels", "Самоцветы"},
                        {"flask", "Flasks", "Флаконы"},
                        {"charm", "Charms", "Обереги"},
                        {"map", "Tablets and maps", "Плитки и карты"},
                        {"sanctum", "Relics", "Реликвии"},
                        {"other", "Other", "Прочее"}};
static std::wstring searchKey(const std::string& value) {
    auto wide = winrt::to_hstring(value);
    std::wstring result(wide.data(), wide.size());
    if (!result.empty())
        CharLowerBuffW(result.data(), DWORD(result.size()));
    return result;
}
void ShopOverlay::rebuildBlacklist() {
    std::map<std::string, BlacklistRow> entries;
    for (const auto& [name, art] : inventoryUniques()) {
        auto& row = entries[name];
        row.reference = &art;
        row.display = art.displayName;
        row.category = art.category;
        row.tile = art.tile;
    }
    for (const auto& [name, quote] : marketPrices.uniquePrices) {
        auto& row = entries[name];
        const auto price = marketPrices.displayPrice(quote.low, quote.high);
        row.priceLabel = {price, quoteLabel(price, true)};
        row.high = quote.high;
        if (row.category.empty())
            row.category = quote.category;
    }
    for (const auto& name : excludedUniques)
        entries.try_emplace(name);
    blacklistRows.clear();
    for (auto& [name, row] : entries) {
        row.name = name;
        if (row.display.empty())
            row.display = name;
        if (std::none_of(std::begin(uniqueCategories) + 1, std::end(uniqueCategories),
                         [&](const auto& category) { return row.category == category.key; }))
            row.category = "other";
        row.searchKey = searchKey(row.reference ? row.name + " " + row.reference->ru.name + " " +
                                                      row.reference->ru.base + " " + row.reference->en.base
                                                : row.name);
        blacklistRows.push_back(std::move(row));
    }
    std::sort(blacklistRows.begin(), blacklistRows.end(), [](const auto& a, const auto& b) {
        return a.high != b.high ? a.high > b.high : a.name < b.name;
    });
    blacklistDirty = false;
}
void ShopOverlay::drawBlacklist(const PluginSDK::Context& c) {
    icons.setDevice(c.D3DDevice);
    updatePrices();
    if (blacklistDirty)
        rebuildBlacklist();
    const auto theme = PluginUi::Colors();
    const auto& style = ImGui::GetStyle();
    const float available = ImGui::GetContentRegionAvail().x, font = ImGui::GetFontSize();
    float categoryTextWidth = 0;
    for (const auto& cat : uniqueCategories)
        categoryTextWidth = std::max(categoryTextWidth, ImGui::CalcTextSize(tr(russian, cat.en, cat.ru)).x);
    const float columnGap = std::max(style.ItemSpacing.x, font * .5f);
    const char* priceHeading = tr(russian, "Market price", "Рыночная цена");
    float quoteWidth = ImGui::CalcTextSize(priceHeading).x + columnGap;
    for (const auto& entry : blacklistRows)
        if (!entry.priceLabel.empty())
            quoteWidth = std::max(quoteWidth,
                                  ImGui::CalcTextSize(entry.priceLabel.get(russian).c_str()).x + columnGap);
    const float controls = ImGui::GetFrameHeight() + style.ScrollbarSize + 8 * style.CellPadding.x;
    const float categoryColumn = std::ceil(categoryTextWidth + columnGap);
    const bool wide = available >= controls + font * 15 + categoryColumn + quoteWidth;
    const float priceColumn =
        wide ? quoteWidth : std::min(quoteWidth, std::max(font * 4, (available - controls) * .45f));
    const float categoryWidth = std::min(available, categoryColumn + ImGui::GetFrameHeight());
    ImGui::SetNextItemWidth(wide ? available - categoryWidth - style.ItemSpacing.x : -1);
    ImGui::InputTextWithHint("##uniqueSearch",
                             tr(russian, "Search by name or base", "Поиск по названию или базе"),
                             uniqueSearch, sizeof uniqueSearch);
    if (wide)
        ImGui::SameLine();
    ImGui::SetNextItemWidth(wide ? categoryWidth : -1);
    if (ImGui::BeginCombo("##uniqueCategory", tr(russian, uniqueCategories[blacklistCategory].en,
                                                 uniqueCategories[blacklistCategory].ru))) {
        for (int i = 0; i < int(std::size(uniqueCategories)); ++i) {
            if (ImGui::Selectable(tr(russian, uniqueCategories[i].en, uniqueCategories[i].ru),
                                  i == blacklistCategory))
                blacklistCategory = i;
        }
        ImGui::EndCombo();
    }
    const auto query = searchKey(uniqueSearch);
    std::vector<BlacklistRow*> matches;
    for (auto& row : blacklistRows) {
        if (onlyExcluded && !excludedUniques.contains(row.name))
            continue;
        if ((!blacklistCategory || row.category == uniqueCategories[blacklistCategory].key) &&
            row.searchKey.find(query) != query.npos)
            matches.push_back(&row);
    }
    ImGui::Checkbox(tr(russian, "Excluded only", "Только исключённые"), &onlyExcluded);
    if (wide)
        ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(theme.TextSecondary,
                       tr(russian, "Matches %zu   ·   Excluded %zu", "Найдено %zu   ·   Исключено %zu"),
                       matches.size(), excludedUniques.size());
    if (!marketPrices.selection.source.empty()) {
        const auto label = marketPrices.selection.league + " · " + marketPrices.selection.sourceName();
        if (wide && available > ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x +
                                    ImGui::CalcTextSize(label.c_str()).x + font * 3)
            ImGui::SameLine();
        PluginUi::StatusPill(label.c_str(), ImGui::GetColorU32(theme.Accent));
    }
    const float line =
        ImGui::GetTextLineHeight() + ImGui::GetTextLineHeightWithSpacing() + 2 * style.CellPadding.y;
    const float height =
        std::clamp(ImGui::GetContentRegionAvail().y, 2 * line, line * (matches.size() + 2.f));
    if (matches.empty())
        ImGui::TextDisabled(tr(russian, "No matches", "Совпадений нет"));
    else if (ImGui::BeginTable("##uniqueNames", wide ? 4 : 3,
                               ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                                   ImGuiTableFlags_BordersInnerH,
                               {0, height})) {
        ImGui::TableSetupColumn("##excluded", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
        ImGui::TableSetupColumn(tr(russian, "Item", "Предмет"), ImGuiTableColumnFlags_WidthStretch);
        if (wide)
            ImGui::TableSetupColumn(tr(russian, "Category", "Категория"), ImGuiTableColumnFlags_WidthFixed,
                                    categoryColumn);
        ImGui::TableSetupColumn(priceHeading, ImGuiTableColumnFlags_WidthFixed, priceColumn);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(int(matches.size()));
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                auto& row = *matches[i];
                ImGui::TableNextRow(0, line);
                ImGui::TableSetColumnIndex(0);
                ImGui::PushID(row.name.c_str());
                bool checked = excludedUniques.contains(row.name);
                ImGui::BeginDisabled(!jobs.empty() || (current && task != Task::inspect));
                if (ImGui::Checkbox("##exclude", &checked)) {
                    auto changed = excludedUniques;
                    if (checked)
                        changed.insert(row.name);
                    else
                        changed.erase(row.name);
                    if (saveBlacklist(changed)) {
                        excludedUniques = std::move(changed);
                        blacklistDirty = true;
                    }
                }
                ImGui::EndDisabled();
                ImGui::PopID();
                if (ImGui::TableSetColumnIndex(1)) {
                    if (!row.iconLoaded) {
                        row.icon = row.tile >= 0 ? inventoryArtPixels(row.tile)
                                                 : readItemIcon(c.Prices.LookupPrice(row.name).iconPath,
                                                                ShopRow::iconSize);
                        row.iconLoaded = true;
                    }
                    ImGui::BeginGroup();
                    const float side = line - 2 * style.CellPadding.y;
                    if (!row.icon.empty())
                        icons.draw(row.icon, "catalog/" + row.name, side);
                    else
                        ImGui::Dummy({side, side});
                    ImGui::SameLine();
                    ImGui::BeginGroup();
                    ImGui::TextUnformatted(row.reference ? row.reference->text(russian).name.c_str()
                                                         : row.display.c_str());
                    if (row.reference) {
                        const auto& subtitle = row.reference->text(russian).base;
                        ImGui::TextColored(theme.TextSecondary, "%s", subtitle.c_str());
                    }
                    ImGui::EndGroup();
                    ImGui::EndGroup();
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && row.reference)
                        drawUniqueCard(*row.reference, row.priceLabel.get(russian),
                                       marketPrices.selection.sourceName(), russian);
                }
                if (wide && ImGui::TableSetColumnIndex(2)) {
                    for (const auto& cat : uniqueCategories)
                        if (row.category == cat.key) {
                            ImGui::TextColored(theme.TextSecondary, "%s", tr(russian, cat.en, cat.ru));
                            break;
                        }
                }
                if (ImGui::TableSetColumnIndex(wide ? 3 : 2)) {
                    ImGui::AlignTextToFramePadding();
                    if (row.priceLabel.empty())
                        ImGui::TextDisabled(tr(russian, "No estimate", "Нет оценки"));
                    else {
                        const auto& price = row.priceLabel.get(russian);
                        const auto dash = price.find(" – ");
                        ImGui::BeginGroup();
                        if (dash != price.npos &&
                            ImGui::CalcTextSize(price.c_str()).x > ImGui::GetContentRegionAvail().x) {
                            ImGui::TextUnformatted(price.data(), price.data() + dash);
                            ImGui::TextUnformatted(price.c_str() + dash + 1);
                        } else
                            ImGui::TextUnformatted(price.c_str());
                        ImGui::EndGroup();
                        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
                            ImGui::SetTooltip("%s", price.c_str());
                    }
                }
            }
        ImGui::EndTable();
    }
    if (!blacklistError.empty())
        ImGui::TextWrapped("%s", blacklistError.get(russian).c_str());
}
}
