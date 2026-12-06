#include "MerchantScanner.h"
#include <charconv>
#include <array>
#include <iomanip>
namespace merchant {
using Ui = PluginSDK::UiService;
using Node = uintptr_t;
static Rect bounds(const Ui& ui, Node n) {
    Rect b;
    if (!n || !ui.ComputeScreenRect(n, b.x, b.y, b.w, b.h) || !std::isfinite(b.x + b.y + b.w + b.h) ||
        b.w <= 0 || b.h <= 0)
        return {};
    return b;
}
static std::vector<Node> find(const Ui& ui, const char* s, int limit = 32) {
    auto h = ui.FindElements(0, s, PluginSDK::UiMatchKind::StringId, 32, true, limit);
    if (limit == 1 && !h.empty())
        return h;
    auto root = ui.GetUiRoot();
    if (root && root != ui.GetGameUiRoot()) {
        for (auto n : ui.FindElements(root, s, PluginSDK::UiMatchKind::StringId, 32, true, limit))
            if (std::find(h.begin(), h.end(), n) == h.end())
                h.push_back(n);
    }
    return h;
}
static std::vector<Node> ancestors(const Ui& ui, Node n) {
    std::vector<Node> a;
    for (int i = 0; n && i < 40 && n != ui.GetGameUiRoot() && n != ui.GetUiRoot(); ++i) {
        auto v = ui.Read(n);
        if (!v.Valid || !v.IsVisible)
            return {};
        a.push_back(n);
        n = v.ParentAddress;
    }
    return a;
}
std::optional<Panel> seller(const PluginSDK::Context& c) {

    if (!c.Game.IsInGame())
        return {};
    RECT client{};
    if (!GetClientRect(c.Game.GetGameWindow(), &client))
        return {};
    const auto& ui = c.Ui;
    for (bool ru : {false, true}) {
        auto tt = find(ui, ru ? "Торговля" : "Merchant"), shops = find(ui, ru ? "Лавка" : "Shop");

        if (tt.size() != 1)
            continue;
        for (auto shop : shops) {
            auto sh = bounds(ui, shop);
            auto a = ancestors(ui, shop);
            for (auto n : ancestors(ui, tt[0])) {
                if (std::find(a.begin(), a.end(), n) == a.end())
                    continue;
                auto b = bounds(ui, n);
                if (b.w < client.right * .18f || b.w > client.right * .65f || b.h < b.w * .85f || !sh.h)
                    continue;
                Panel panel{b, sh.y + sh.h};
                bool earnings = false;
                std::vector<Node> nodes{n};
                for (size_t i = 0; i < nodes.size() && i < 1800; ++i) {
                    auto node = nodes[i];
                    if (!ui.IsVisible(node))
                        continue;
                    auto rect = bounds(ui, node);
                    auto s = ui.GetText(node);
                    if (s.empty())
                        s = ui.GetStringId(node);
                    if (!s.empty() && rect.y < b.y + b.h * .30f) {
                        auto marker = s + " " + ui.GetStringId(node);
                        for (const char* word : {"Earnings", "EARNINGS", "Выручк", "ВЫРУЧК", "Доход", "ДОХОД",
                                                 "Прибыль", "ПРИБЫЛЬ"})
                            if (marker.find(word) != marker.npos) {
                                earnings = true;
                                break;
                            }
                    }
                    if (rect.w > b.w * .80f && rect.w <= b.w && std::abs(rect.h - rect.w) < rect.w * .015f &&
                        rect.y >= panel.headerEnd && rect.y < panel.headerEnd + b.w * .20f)
                        panel.grid = rect;
                    if (!s.empty() && s.size() < 80 && s != "+" && rect.h > 0 && rect.w < b.w * .38f &&
                        rect.y + rect.h * .5f > panel.headerEnd &&
                        rect.y + rect.h * .5f < panel.headerEnd + b.w * .078f &&
                        b.contains(rect.x + rect.w / 2, rect.y + rect.h / 2))
                        panel.headers.emplace_back(s, rect);
                    if (nodes.size() < 1800) {
                        auto kids = ui.GetChildren(node);
                        for (auto k : kids)
                            if (nodes.size() < 1800)
                                nodes.push_back(k);
                    }
                }
                if (earnings)
                    return panel;
            }
        }
    }
    return {};
}
static bool fits(const PluginSDK::Inventory& inv, const Panel& p) {
    const auto& g = inv.Grid;
    if (!g.Valid || !std::isfinite(g.CellSize) || g.CellSize <= 0 || inv.TotalBoxesX != 12 ||
        inv.TotalBoxesY != 12)
        return false;
    float w = 12 * g.CellSize;
    return w >= p.rect.w * .75f && w <= p.rect.w * 1.01f && g.GridScreenX >= p.rect.x - 3 &&
           g.GridScreenX + w <= p.rect.x + p.rect.w + 3 && g.GridScreenY >= p.headerEnd &&
           g.GridScreenY <= p.headerEnd + p.rect.w * .23f && g.GridScreenY + w <= p.rect.y + p.rect.h + 3;
}
void Scanner::request(const PluginSDK::Context& c) {
    before.clear();
    area = c.Game.GetAreaChangeCounter();
    for (const auto& inv : c.Inventory.GetAll())
        before[inv.InventoryId] = c.Inventory.ReadSnapshot(inv.InventoryId).ScanStamp;
    before[10003] = c.Inventory.ReadSnapshot(10003).ScanStamp;
    fullRequested = false;
    c.Inventory.Scan(10003);
}
struct ItemPreview {
    std::string magicName, description, iconPath, englishName;
    int rarity{};
    bool retry{};
};
static std::string modText(const PluginSDK::InventoryService& inventory, const PluginSDK::Mod& mod,
                           const char* language, bool& retry) {
    const auto& key = mod.StatKey.empty() ? mod.Name : mod.StatKey;
    if (!key.empty()) {
        bool pending = false;
        auto line = inventory.FormatStatLocalized(key, mod.Value0, mod.Value1, language, &pending);
        retry |= pending;
        if (!line.empty())
            return line;
        line = inventory.FormatStat(key, mod.Value0, mod.Value1);
        if (!line.empty())
            return line;
        retry = true;
    }
    std::string label = key.empty() ? mod.Id : key;
    if (label.empty())
        label = mod.AffixName;
    if (label.empty())
        return {};
    std::replace(label.begin(), label.end(), '_', ' ');
    std::ostringstream line;
    line << label << ": " << mod.Value0;
    if (mod.Value1 != 0)
        line << ", " << mod.Value1;
    return line.str();
}
static market::Lot lot(const PluginSDK::Context& c, const PluginSDK::InventoryItem& i, ItemPreview& preview,
                       const char* language) {
    market::Lot l;
    l.x = i.SlotX;
    l.y = i.SlotY;
    l.w = i.Width;
    l.h = i.Height;
    l.rarity = i.Rarity;
    l.level = i.ItemLevel;
    l.base = i.BaseTypeName.empty() ? c.Inventory.ReadItemBaseTypeName(i.Address) : i.BaseTypeName;
    l.name = i.UniqueName;
    if (l.name.empty() && l.base.empty())
        l.name = c.Inventory.ReadItemUniqueName(i.Address);
    if (l.name.empty())
        l.name = l.base.empty() ? i.Path : l.base;
    const auto pos = i.Path.find("Items/");
    const auto start = pos == i.Path.npos ? 0 : pos + 6;
    l.category = i.Path.substr(start, i.Path.find('/', start) - start);
    auto mods = c.Inventory.ReadItemMods(i.Address);
    std::vector<std::string> rows;
    if (!i.IsIdentified && i.UniqueName.empty() && (i.Rarity == 3 || (mods.Valid && mods.Rarity == 3))) {
        const auto artName = c.Inventory.ReadItemUniqueName(i.Address);
        if (!artName.empty())
            l.name = artName;
    }
    preview.rarity = i.Rarity ? i.Rarity : (mods.Valid ? mods.Rarity : 0);
    if (mods.Valid && (mods.Rarity == 1 || i.Rarity == 1) && l.name == l.base) {
        preview.magicName = l.base;
        for (const auto& mod : mods.ExplicitMods) {
            if (mod.AffixName.empty())
                continue;
            if (mod.GenerationType == 1)
                preview.magicName = mod.AffixName + " " + preview.magicName;
            if (mod.GenerationType == 2)
                preview.magicName += " " + mod.AffixName;
        }
    }
    auto property = [&](const char* label, int value) {
        if (value > 0)
            preview.description += std::string(label) + ": " + std::to_string(value) + "\n";
    };
    const bool ru = std::string_view(language) == "Russian";
    property(ru ? "Уровень предмета" : "Item level", i.ItemLevel ? i.ItemLevel : mods.ItemLevel);
    property(ru ? "Требуемый уровень" : "Required level",
             i.RequiredLevel ? i.RequiredLevel : mods.RequiredLevel);
    const auto base = c.Inventory.ReadItemBaseStats(i.Address);
    if (base.Valid) {
        property(ru ? "Базовая броня" : "Base armour", base.Armour);
        property(ru ? "Базовое уклонение" : "Base evasion", base.Evasion);
        property(ru ? "Базовый энергетический щит" : "Base energy shield", base.EnergyShield);
        property(ru ? "Базовый оберег" : "Base ward", base.Ward);
    }
    preview.retry = !mods.Valid && !i.IsCurrency;

    for (auto group : {&mods.ImplicitMods, &mods.ExplicitMods, &mods.EnchantMods, &mods.HellscapeMods,
                       &mods.CrucibleMods}) {
        bool first = true;
        for (const auto& m : *group) {
            const auto line = modText(c.Inventory, m, language, preview.retry);
            if (!line.empty()) {
                if (first && !preview.description.empty())
                    preview.description += '\n';
                preview.description += line + "\n";
                first = false;
            }

            std::ostringstream s;
            s << int(m.Kind) << ' ' << m.Id << ' ' << m.StatKey << ' ' << std::setprecision(9) << m.Value0
              << ' ' << m.Value1;
            rows.push_back(s.str());
        }
    }
    std::sort(rows.begin(), rows.end());
    for (const auto& row : rows)
        l.mods += row + "\n";
    std::ostringstream key;
    key << std::quoted(i.Path) << ' ' << std::quoted(l.name) << ' ' << i.Rarity << ' ' << i.ItemLevel << ' '
        << i.StackCount << ' ' << i.IsCorrupted << ' ' << i.IsIdentified << ' ' << mods.Valid << ' ' << l.w
        << ' ' << l.h << '\n'
        << l.mods;
    l.fingerprint = key.str();
    const auto value = c.Prices.LookupPriceByItem(i.Address, &preview.englishName);
    if (i.IsCurrency || preview.rarity == 3) {
        preview.iconPath = value.iconPath;
        if (preview.iconPath.empty() && !l.name.empty() && (i.IsCurrency || l.name != l.base))
            preview.iconPath = c.Prices.LookupPrice(l.name).iconPath;
    }
    return l;
}
std::optional<Frame> Scanner::read(const PluginSDK::Context& c, const Panel& panel, bool russian) {
    if (area != c.Game.GetAreaChangeCounter())
        return {};
    if (!fullRequested) {
        fullRequested = true;
        c.Inventory.Scan(-1);
        return {};
    }
    std::set<int> ids{10003};
    for (const auto& inv : c.Inventory.GetAll())
        if (fits(inv, panel) && !PluginSDK::IsGuildStashInventory(inv))
            ids.insert(inv.InventoryId);
    std::optional<Frame> out;
    for (int id : ids) {
        auto snap = c.Inventory.ReadSnapshot(id);
        auto& inv = snap.Value;
        if (!snap.Ready || !snap.Supported || snap.AreaChangeCounter != area || !fits(inv, panel) ||
            (before.contains(id) && before.at(id) == snap.ScanStamp))
            continue;
        if (out)
            return {};
        Frame f;
        f.w = inv.TotalBoxesX;
        f.h = inv.TotalBoxesY;
        f.source = id;
        auto& g = inv.Grid;
        f.grid = {g.GridScreenX, g.GridScreenY, g.CellSize * f.w, g.CellSize * f.h};
        const char* language = russian ? "Russian" : "English";
        std::array<unsigned, 144> occupants{};
        auto validArea = [&](const auto& item) {
            return item.SlotX >= 0 && item.SlotX < f.w && item.SlotY >= 0 && item.SlotY < f.h &&
                   item.Width > 0 && item.Width <= f.w - item.SlotX && item.Height > 0 &&
                   item.Height <= f.h - item.SlotY;
        };
        bool onScreen = false;
        for (const auto& i : inv.Items) {
            if (!validArea(i))
                continue;
            for (int y = i.SlotY; y < i.SlotY + i.Height; ++y)
                for (int x = i.SlotX; x < i.SlotX + i.Width; ++x)
                    if (++occupants[y * f.w + x] > 1)
                        return {};
            if (i.ScreenValid && f.grid.contains(i.ScreenX + i.ScreenW / 2, i.ScreenY + i.ScreenH / 2))
                onScreen = true;
        }
        if (id == 10003 && !inv.Items.empty() && !onScreen)
            return {};
        for (const auto& i : inv.Items) {
            if (!validArea(i)) {
                f.retryDetails = true;
                continue;
            }
            if (!i.Address || i.Path.empty() ||
                (i.ScreenValid && !f.grid.contains(i.ScreenX + i.ScreenW / 2, i.ScreenY + i.ScreenH / 2))) {
                f.retryDetails = true;
                continue;
            }
            f.addresses.emplace(i.SlotY * f.w + i.SlotX, i.Address);
            if (i.ScreenValid && i.ScreenW > 0 && i.ScreenH > 0)
                f.itemRects.emplace(i.SlotY * f.w + i.SlotX,
                                    Rect{i.ScreenX, i.ScreenY, i.ScreenW, i.ScreenH});
            ItemPreview preview;
            f.lots.push_back(lot(c, i, preview, language));
            const int slot = i.SlotY * f.w + i.SlotX;
            if (!preview.englishName.empty())
                f.englishNames.emplace(slot, std::move(preview.englishName));
            if (!preview.iconPath.empty())
                f.iconPaths.emplace(slot, std::move(preview.iconPath));
            f.basePaths.emplace(slot, i.Path);
            if (!i.IsIdentified)
                f.unidentified.insert(slot);
            if (preview.rarity)
                f.rarities.emplace(slot, preview.rarity);
            if (!preview.description.empty())
                f.descriptions.emplace(slot, std::move(preview.description));
            if (!preview.magicName.empty())
                f.magicNames.emplace(slot, std::move(preview.magicName));
            f.retryDetails |= preview.retry;
        }
        out = std::move(f);
    }
    return out;
}
static const char* priceTitle(bool russian) {
    return russian ? "Задать цену предмета" : "Set Item Price";
}
bool priceDialogVisible(const PluginSDK::Context& c) {
    for (bool ru : {false, true})
        if (!find(c.Ui, priceTitle(ru), 1).empty())
            return true;
    return false;
}
std::optional<std::pair<RECT, bool>> priceDialog(const PluginSDK::Context& c) {
    for (bool ru : {false, true})
        for (auto title : find(c.Ui, priceTitle(ru))) {
            auto h = bounds(c.Ui, title);
            for (auto n : ancestors(c.Ui, title)) {
                auto b = bounds(c.Ui, n);
                if (!h.w || b.h < 2 * h.h || b.w < 1.25f * h.w || b.w / b.h < .70f || b.w / b.h > 2.05f ||
                    std::abs(h.x + h.w / 2 - b.x - b.w / 2) > .06 * b.w ||
                    std::abs(h.y + h.h / 2 - b.y - .06 * b.w) > .024 * b.w)
                    continue;
                return std::pair{RECT{LONG(std::lround(b.x)), LONG(std::lround(b.y)),
                                      LONG(std::lround(b.x + b.w)), LONG(std::lround(b.y + b.h))},
                                 ru};
            }
        }
    return {};
}
std::string canonicalCurrency(std::string s) {
    static const std::map<std::string, std::string> names = {{"chaos", "Chaos Orb"},
                                                             {"divine", "Divine Orb"},
                                                             {"exalted", "Exalted Orb"},
                                                             {"exalt", "Exalted Orb"},
                                                             {"alch", "Orb of Alchemy"},
                                                             {"regal", "Regal Orb"},
                                                             {"annul", "Orb of Annulment"},
                                                             {"vaal", "Vaal Orb"},
                                                             {"transmute", "Orb of Transmutation"},
                                                             {"aug", "Orb of Augmentation"},
                                                             {"chance", "Orb of Chance"},
                                                             {"mirror", "Mirror of Kalandra"},
                                                             {"Сфера хаоса", "Chaos Orb"},
                                                             {"Божественная сфера", "Divine Orb"},
                                                             {"Сфера возвышения", "Exalted Orb"},
                                                             {"Сфера алхимии", "Orb of Alchemy"},
                                                             {"Сфера царей", "Regal Orb"},
                                                             {"Сфера отмены", "Orb of Annulment"},
                                                             {"Сфера Ваал", "Vaal Orb"}};
    if (auto it = names.find(s); it != names.end())
        return it->second;
    for (const std::string prefix : {"greater-", "perfect-"}) {
        if (!s.starts_with(prefix))
            continue;
        if (auto it = names.find(s.substr(prefix.size())); it != names.end())
            return (prefix == "greater-" ? "Greater " : "Perfect ") + it->second;
    }
    return s;
}
std::string clipboard(HWND h) {
    if (!OpenClipboard(h))
        return {};
    struct Close {
        ~Close() {
            CloseClipboard();
        }
    } close;
    if (HWND owner = GetClipboardOwner()) {
        DWORD gamePid{}, ownerPid{};
        GetWindowThreadProcessId(h, &gamePid);
        GetWindowThreadProcessId(owner, &ownerPid);
        if (ownerPid != gamePid)
            return {};
    }
    auto handle = GetClipboardData(CF_UNICODETEXT);
    if (!handle || GlobalSize(handle) > 150000)
        return {};
    const auto* p = static_cast<const wchar_t*>(GlobalLock(handle));
    if (!p)
        return {};
    size_t max = GlobalSize(handle) / sizeof(wchar_t), len = wcsnlen(p, max);
    int n = len < max ? WideCharToMultiByte(CP_UTF8, 0, p, int(len), nullptr, 0, nullptr, nullptr) : 0;
    std::string result(n, '\0');
    if (n)
        WideCharToMultiByte(CP_UTF8, 0, p, int(len), result.data(), n, nullptr, nullptr);
    GlobalUnlock(handle);
    return result;
}
bool copyHoveredItem(HWND game) {
    if (GetForegroundWindow() != game)
        return false;
    INPUT keys[4]{};
    const WORD codes[] = {VK_CONTROL, 'C', 'C', VK_CONTROL};
    for (int i = 0; i < 4; ++i) {
        keys[i].type = INPUT_KEYBOARD;
        keys[i].ki.wVk = codes[i];
        if (i >= 2)
            keys[i].ki.dwFlags = KEYEVENTF_KEYUP;
    }
    const UINT sent = SendInput(4, keys, sizeof(INPUT));
    if (sent == 2)
        SendInput(1, &keys[2], sizeof(INPUT));
    if (sent > 0 && sent < 4)
        SendInput(1, &keys[3], sizeof(INPUT));
    return sent == 4;
}
std::optional<market::Lot> copiedItem(std::string text) {
    if (text.size() > 65536)
        return {};
    std::istringstream input(text);
    std::string line;
    market::Lot l;
    std::vector<std::string> names;
    bool header = true, rarity = false;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty() && line.back() == '\\')
            line.pop_back();
        if (line == "--------" || line == "\\--------") {
            header = false;
            continue;
        }
        auto pos = line.find(": ");
        auto val = pos == line.npos ? std::string{} : line.substr(pos + 2);
        if (line.starts_with("Item Class: ") || line.starts_with("Класс предмета: ") ||
            line.starts_with("Класс предметов: ")) {
            l.category = val;
            continue;
        }
        if (line.starts_with("Rarity: ") || line.starts_with("Редкость: ")) {
            rarity = true;
            l.rarity = (val == "Unique" || val.starts_with("Уникальн"))  ? 3
                       : (val == "Rare" || val.starts_with("Редк"))      ? 2
                       : (val == "Magic" || val.starts_with("Магическ")) ? 1
                                                                         : 0;
            continue;
        }
        if (line.starts_with("Item Level: ") || line.starts_with("Уровень предмета: "))
            std::from_chars(val.data(), val.data() + val.size(), l.level);
        if (val.starts_with("\\~"))
            val.erase(0, 1);
        if (!header && (val.starts_with("~price ") || val.starts_with("~b/o "))) {
            std::istringstream note(val);
            std::string tag, amount, currency, extra;
            int number{};
            if (note >> tag >> amount >> currency && !(note >> extra)) {
                const auto end = amount.data() + amount.size();
                const auto parsed = std::from_chars(amount.data(), end, number);
                if (parsed.ec == std::errc{} && parsed.ptr == end && number > 0)
                    l.price = {number, canonicalCurrency(currency)};
            }
            continue;
        }
        if (header && rarity && !line.empty())
            names.push_back(line);
        else if (!header && !line.empty())
            l.mods += line + "\n";
    }
    if (!rarity || names.empty() || names.size() > 3)
        return {};
    l.name = names.front();
    l.base = names.back();
    l.fingerprint =
        l.category + "\n" + l.name + "\n" + l.base + "\n" + std::to_string(l.rarity) + "\n" + l.mods;
    return l;
}
}
