#include "MerchantScanner.h"
#include "PriceScreen.h"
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
    const auto gameRoot = ui.GetGameUiRoot(), uiRoot = ui.GetUiRoot();
    for (int i = 0; n && i < 40 && n != gameRoot && n != uiRoot; ++i) {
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
        const auto titles = find(ui, ru ? "Торговля" : "Merchant");
        if (titles.size() != 1)
            continue;
        const auto parents = ancestors(ui, titles.front());
        for (auto shop : find(ui, ru ? "Лавка" : "Shop")) {
            auto sh = bounds(ui, shop);
            auto a = ancestors(ui, shop);
            for (auto n : parents) {
                if (std::find(a.begin(), a.end(), n) == a.end())
                    continue;
                auto b = bounds(ui, n);
                if (b.w < client.right * .18f || b.w > client.right * .65f || b.h < b.w * .85f || !sh.h)
                    continue;
                Panel panel{b, sh.y + sh.h};
                panel.root = n;
                bool earnings = false;
                std::vector<Node> nodes{n};
                for (size_t i = 0; i < nodes.size() && i < 1800; ++i) {
                    auto node = nodes[i];
                    if (!ui.IsVisible(node))
                        continue;
                    auto rect = bounds(ui, node);
                    if (rect.w > b.w * .80f && rect.w <= b.w && std::abs(rect.h - rect.w) < rect.w * .015f &&
                        rect.y >= panel.headerEnd && rect.y < panel.headerEnd + b.w * .20f) {
                        panel.grid = rect;
                        if (ui.GetControlName(node) == "pages_container")
                            panel.pages = node;
                        if (rect.y >= panel.headerEnd + b.w * .035f)
                            continue;
                    }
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
static bool fits(const PluginSDK::Inventory& inv, const Panel& p, bool nativeTab = false) {
    const auto& g = inv.Grid;
    if (!g.Valid || !std::isfinite(g.CellSize) || g.CellSize <= 0 || inv.TotalBoxesX != 12 ||
        inv.TotalBoxesY != 12)
        return false;
    if (nativeTab)
        return p.rect.contains(g.GridScreenX, g.GridScreenY) && g.GridScreenY >= p.headerEnd;
    float w = 12 * g.CellSize;
    return w >= p.rect.w * .75f && w <= p.rect.w * 1.01f && g.GridScreenX >= p.rect.x - 3 &&
           g.GridScreenX + w <= p.rect.x + p.rect.w + 3 && g.GridScreenY >= p.headerEnd &&
           g.GridScreenY <= p.headerEnd + p.rect.w * .23f && g.GridScreenY + w <= p.rect.y + p.rect.h + 3;
}
void Scanner::request(const PluginSDK::Context& c, std::optional<int> listingTab, bool repricing) {
    before.clear();
    emptySource = 0;
    waitingForCount.reset();
    const auto currentArea = c.Game.GetAreaChangeCounter();
    if (area != currentArea)
        lastMerchantScan = {};
    area = currentArea;
    merchantScanInterval = std::chrono::milliseconds(repricing ? 250 : 350);
    fullRequested = false;
    const auto name = c.Inventory.GetName(PSDK_INVENTORY_ID_MERCHANT_TAB_FIRST);
    merchantTabs = c.Inventory.HasItemListing() || (name && std::string_view{name} == "MerchantTab");
    if (merchantTabs) {
        const bool single = listingTab && PluginSDK::IsMerchantTabInventoryId(*listingTab);
        const int first = single ? *listingTab : PSDK_INVENTORY_ID_MERCHANT_TAB_FIRST;
        const int count = single ? 1 : PSDK_INVENTORY_ID_MERCHANT_TAB_COUNT;
        for (int id = first; id < first + count; ++id) {
            const auto observed = std::chrono::steady_clock::now();
            before.emplace(id, Publication{c.Inventory.ReadSnapshot(id).ScanStamp, observed});
        }
        scanMerchantTabs(c);
        return;
    }
    for (const auto& inv : c.Inventory.GetAll())
        before[inv.InventoryId].stamp = c.Inventory.ReadSnapshot(inv.InventoryId).ScanStamp;
    before[10003].stamp = c.Inventory.ReadSnapshot(10003).ScanStamp;
    c.Inventory.Scan(10003);
}
void Scanner::scanMerchantTabs(const PluginSDK::Context& c) {
    const auto now = std::chrono::steady_clock::now();
    if (lastMerchantScan == std::chrono::steady_clock::time_point{} ||
        now - lastMerchantScan >= merchantScanInterval) {
        c.Inventory.ScanMerchantTabs();
        lastMerchantScan = now;
    }
}
struct ItemPreview {
    std::string magicName, description, iconPath, englishName;
    int rarity{};
    bool retry{}, identified{};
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
                       const char* language, bool nativeListings) {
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
    preview.identified = nativeListings && mods.Valid ? mods.IsIdentified : i.IsIdentified;
    std::vector<std::string> rows;
    if (!i.IsIdentified && i.UniqueName.empty() && (i.Rarity == 3 || (mods.Valid && mods.Rarity == 3))) {
        const auto artName = c.Inventory.ReadItemUniqueName(i.Address);
        if (!artName.empty())
            l.name = artName;
    }
    preview.rarity = i.Rarity ? i.Rarity : (mods.Valid ? mods.Rarity : 0);
    if (nativeListings && mods.Valid) {
        l.rarity = preview.rarity;
        l.level = i.ItemLevel ? i.ItemLevel : mods.ItemLevel;
    }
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
    key << std::quoted(i.Path) << ' ' << std::quoted(l.name) << ' ' << l.rarity << ' ' << l.level << ' '
        << i.StackCount << ' ' << (i.IsCorrupted || mods.IsCorrupted) << ' ' << preview.identified << ' '
        << mods.Valid << ' ' << l.w << ' ' << l.h << '\n'
        << l.mods;
    l.fingerprint = key.str();
    if (mods.Valid) {
        std::ostringstream identity;
        identity << std::quoted(i.UniqueName) << ' ' << mods.Rarity << ' ' << mods.ItemLevel << ' '
                 << mods.IsCorrupted << ' ' << mods.IsIdentified << ' ' << l.mods;
        l.historySignature = identity.str();
    }
    const auto value = c.Prices.LookupPriceByItem(i.Address, &preview.englishName);
    if (i.IsCurrency || preview.rarity == 3) {
        preview.iconPath = value.iconPath;
        if (preview.iconPath.empty() && !l.name.empty() && (i.IsCurrency || l.name != l.base))
            preview.iconPath = c.Prices.LookupPrice(l.name).iconPath;
    }
    return l;
}
std::optional<Frame> Scanner::read(const PluginSDK::Context& c, const Panel& panel, bool russian,
                                   std::optional<int> slot) {
    if (area != c.Game.GetAreaChangeCounter())
        return {};
    if (!merchantTabs && !fullRequested) {
        fullRequested = true;
        c.Inventory.Scan(-1);
        return {};
    }
    auto frame = readPublished(c, panel, russian, slot);
    if (merchantTabs && !frame)
        scanMerchantTabs(c);
    return frame;
}
struct ShopPage {
    Rect grid;
    std::map<int, std::pair<int, int>> slots;
};

static std::optional<ShopPage> visiblePage(const Ui& ui, Node pages) {
    if (!pages || !ui.IsVisible(pages) || ui.GetControlName(pages) != "pages_container")
        return {};
    Node container = pages;
    for (int level = 0; level < 3; ++level) {
        const auto children = ui.GetChildren(container);
        const auto parent = ui.Read(container);
        if (!parent.Valid || parent.ChildCount != static_cast<int>(children.size()))
            return {};
        Node next{};
        for (auto child : children) {
            if (!ui.IsVisible(child))
                continue;
            if (next)
                return {};
            next = child;
        }
        if (!next)
            return {};
        container = next;
    }
    ShopPage page{bounds(ui, container)};
    const auto children = ui.GetChildren(container);
    const auto root = ui.Read(container);
    if (!root.Valid || root.ChildCount != static_cast<int>(children.size()) || page.grid.w <= 0 ||
        page.grid.h <= 0 || children.size() > 144)
        return {};
    const auto viewport = bounds(ui, pages);
    if (!viewport.contains(page.grid.x + page.grid.w / 2, page.grid.y + page.grid.h / 2) ||
        std::abs(viewport.w - page.grid.w) > viewport.w * .06f ||
        std::abs(viewport.h - page.grid.h) > viewport.h * .06f)
        return {};
    const float cw = page.grid.w / 12, ch = page.grid.h / 12;
    for (auto n : children) {
        const auto rect = bounds(ui, n);
        if (!ui.IsVisible(n) || rect.w <= 0 || rect.h <= 0)
            return {};
        const float fx = (rect.x - page.grid.x) / cw, fy = (rect.y - page.grid.y) / ch;
        const float fw = rect.w / cw, fh = rect.h / ch;
        if (fx < -.12f || fy < -.12f || fx > 11.12f || fy > 11.12f || fw > 12.12f || fh > 12.12f)
            return {};
        const int x = std::lround(fx), y = std::lround(fy), w = std::lround(fw), h = std::lround(fh);
        if (w < 1 || h < 1 || x + w > 12 || y + h > 12 || std::abs(fx - x) > .12f ||
            std::abs(fy - y) > .12f || std::abs(fw - w) > .12f || std::abs(fh - h) > .12f ||
            !page.slots.emplace(y * 12 + x, std::pair{w, h}).second)
            return {};
    }
    if (!ui.IsVisible(container) || ui.Read(container).ChildCount != root.ChildCount)
        return {};
    return page;
}

static bool matchesPage(const ShopPage& page, const PluginSDK::Inventory& inv) {
    const auto& g = inv.Grid;
    if (std::abs(g.GridScreenX - page.grid.x) > page.grid.w / 60 ||
        std::abs(g.GridScreenY - page.grid.y) > page.grid.h / 60 || inv.Items.size() != page.slots.size())
        return false;
    for (const auto& item : inv.Items) {
        if (item.SlotX < 0 || item.SlotX >= 12 || item.SlotY < 0 || item.SlotY >= 12)
            return false;
        const auto pos = page.slots.find(item.SlotY * 12 + item.SlotX);
        if (pos == page.slots.end() || pos->second != std::pair{item.Width, item.Height})
            return false;
    }
    return true;
}
static ShopListing shopListing(const PluginSDK::ItemListing& listing) {
    ShopListing result;
    result.lock = listing.Secured        ? ListingLock::reservedByBuyer
                  : listing.Locked       ? ListingLock::recentlyListed
                  : listing.CannotRemove ? ListingLock::locked
                                         : ListingLock::available;
    if (listing.HasPrice && std::isfinite(listing.Amount) && listing.Amount > 0 && !listing.Currency.empty())
        result.price = {listing.Amount, canonicalCurrency(listing.Currency, &result.knownCurrency)};
    return result;
}
std::optional<Frame> Scanner::readPublished(const PluginSDK::Context& c, const Panel& panel, bool russian,
                                            std::optional<int> requestedSlot) {
    std::set<int> ids;
    if (merchantTabs) {
        for (const auto& [id, stamp] : before)
            ids.insert(id);
    } else {
        ids.insert(10003);
        for (const auto& inv : c.Inventory.GetAll())
            if (fits(inv, panel) && !PluginSDK::IsGuildStashInventory(inv))
                ids.insert(inv.InventoryId);
    }
    const bool native = merchantTabs && c.Inventory.HasItemListing();
    std::vector<PluginSDK::InventorySnapshot> candidates;
    std::set<int> freshIds;
    for (int id : ids) {
        const auto observed = std::chrono::steady_clock::now();
        auto snap = c.Inventory.ReadSnapshot(id);
        bool fresh = !before.contains(id) || before.at(id).stamp != snap.ScanStamp;
        if (merchantTabs) {
            auto& previous = before.at(id);
            fresh = fresh && std::chrono::steady_clock::now() - previous.observed < std::chrono::seconds(1);
            previous = {snap.ScanStamp, observed};
        }
        if (!snap.Ready || !snap.Supported || snap.AreaChangeCounter != area ||
            !fits(snap.Value, panel, native))
            continue;
        if (fresh)
            freshIds.insert(id);
        if (native || fresh)
            candidates.push_back(std::move(snap));
    }
    if (freshIds.empty())
        return {};
    const auto page = native ? visiblePage(c.Ui, panel.pages) : std::nullopt;
    if (page) {
        waitingForCount = page->slots.size();
        for (auto& candidate : candidates) {
            auto& inv = candidate.Value;
            if (inv.Items.size() == page->slots.size() || page->slots.empty() ||
                !freshIds.contains(inv.InventoryId))
                continue;
            inv.Items = c.Inventory.GetItems(inv.InventoryId);
            if (!inv.Items.empty()) {
                const auto check = c.Inventory.ReadSnapshot(inv.InventoryId);
                if (!check.Ready || check.AreaChangeCounter != area || check.ScanStamp != candidate.ScanStamp)
                    return {};
            }
        }
        std::erase_if(candidates,
                      [&](const auto& candidate) { return !matchesPage(*page, candidate.Value); });
    }
    if (candidates.size() != 1 || !freshIds.contains(candidates.front().Value.InventoryId)) {
        emptySource = 0;
        return {};
    }
    auto& snapshot = candidates.front();
    auto& inv = snapshot.Value;
    const int id = inv.InventoryId;
    if (native && inv.Items.empty()) {
        if ((panel.pages && !page) || emptySource != id) {
            emptySource = panel.pages && !page ? 0 : id;
            emptyStamp = snapshot.ScanStamp;
            return {};
        }
        if (emptyStamp == snapshot.ScanStamp)
            return {};
    } else {
        emptySource = 0;
    }
    Frame f;
    f.w = inv.TotalBoxesX;
    f.h = inv.TotalBoxesY;
    f.source = id;
    if (native) {
        f.listings.emplace();
        f.requestedSlot = requestedSlot;
    }
    auto& g = inv.Grid;
    f.grid = {g.GridScreenX, g.GridScreenY, g.CellSize * f.w, g.CellSize * f.h};
    if (f.listings && panel.grid.w > 0 && panel.grid.h > 0 &&
        std::abs(panel.grid.x - f.grid.x) < g.CellSize * .2f &&
        std::abs(panel.grid.y - f.grid.y) < g.CellSize * .2f)
        f.grid = panel.grid;
    if (page)
        f.grid = page->grid;
    const char* language = russian ? "Russian" : "English";
    std::array<unsigned, 144> occupants{};
    auto validArea = [&](const auto& item) {
        return item.SlotX >= 0 && item.SlotX < f.w && item.SlotY >= 0 && item.SlotY < f.h && item.Width > 0 &&
               item.Width <= f.w - item.SlotX && item.Height > 0 && item.Height <= f.h - item.SlotY;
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
    f.lots.reserve(f.requestedSlot ? 1 : inv.Items.size());
    for (auto& i : inv.Items) {
        if (!validArea(i)) {
            f.retryDetails = true;
            continue;
        }
        const int slot = i.SlotY * f.w + i.SlotX;
        if (f.requestedSlot && *f.requestedSlot != slot)
            continue;
        if (f.listings && i.Address && i.Path.empty())
            i.Path = c.Inventory.ReadItemPath(i.Address);
        if (!i.Address || i.Path.empty() ||
            (!f.listings && i.ScreenValid &&
             !f.grid.contains(i.ScreenX + i.ScreenW / 2, i.ScreenY + i.ScreenH / 2))) {
            f.retryDetails = true;
            continue;
        }
        f.addresses.emplace(i.SlotY * f.w + i.SlotX, i.Address);
        if (i.ScreenValid && i.ScreenW > 0 && i.ScreenH > 0 &&
            (!f.listings || panel.rect.contains(i.ScreenX + i.ScreenW / 2, i.ScreenY + i.ScreenH / 2)))
            f.itemRects.emplace(i.SlotY * f.w + i.SlotX, Rect{i.ScreenX, i.ScreenY, i.ScreenW, i.ScreenH});
        ItemPreview preview;
        f.lots.push_back(lot(c, i, preview, language, f.listings.has_value()));
        if (f.listings) {
            const auto listing = c.Inventory.ReadItemListing(i.Address);
            if (listing.Status == 1)
                f.listings->emplace(slot, shopListing(listing));
            const auto skills = c.Inventory.ReadItemGrantedSkills(i.Address);
            for (const auto& skill : skills.Skills)
                f.grantedSkills[slot].push_back({skill.Name.empty() ? skill.Path : skill.Name, skill.Level});
        }
        if (!preview.englishName.empty())
            f.englishNames.emplace(slot, std::move(preview.englishName));
        if (!preview.iconPath.empty())
            f.iconPaths.emplace(slot, std::move(preview.iconPath));
        f.basePaths.emplace(slot, i.Path);
        if (!preview.identified)
            f.unidentified.insert(slot);
        if (preview.rarity)
            f.rarities.emplace(slot, preview.rarity);
        if (!preview.description.empty())
            f.descriptions.emplace(slot, std::move(preview.description));
        if (!preview.magicName.empty())
            f.magicNames.emplace(slot, std::move(preview.magicName));
        f.retryDetails |= preview.retry;
    }
    f.completeContents = !f.requestedSlot && f.lots.size() == inv.Items.size() &&
                         (!native || page || (!panel.pages && !inv.Items.empty()));
    if (f.listings && !f.requestedSlot && !inv.Items.empty() && f.lots.empty())
        return {};
    waitingForCount.reset();
    return f;
}
static const char* priceTitle(bool russian) {
    return russian ? "Задать цену предмета" : "Set Item Price";
}
bool salesHistoryVisible(const PluginSDK::Context& c, const Panel& panel) {
    if (!panel.root)
        return false;
    for (const char* title : {"Sales History", "История продаж"})
        if (!c.Ui.FindElements(panel.root, title, PluginSDK::UiMatchKind::StringId, 4, true, 1).empty())
            return true;
    return false;
}
bool priceDialogVisible(const PluginSDK::Context& c) {
    for (bool ru : {false, true})
        if (!find(c.Ui, priceTitle(ru), 1).empty())
            return true;
    return false;
}
static std::optional<std::pair<RECT, bool>> locatePriceDialog(const PluginSDK::Context& c, Node& root) {
    for (bool ru : {false, true})
        for (auto title : find(c.Ui, priceTitle(ru))) {
            auto h = bounds(c.Ui, title);
            for (auto n : ancestors(c.Ui, title)) {
                auto b = bounds(c.Ui, n);
                if (!h.w || b.h < 2 * h.h || b.w < 1.25f * h.w || b.w / b.h < .70f || b.w / b.h > 2.05f ||
                    std::abs(h.x + h.w / 2 - b.x - b.w / 2) > .06 * b.w ||
                    std::abs(h.y + h.h / 2 - b.y - .06 * b.w) > .024 * b.w)
                    continue;
                root = n;
                return std::pair{RECT{LONG(std::lround(b.x)), LONG(std::lround(b.y)),
                                      LONG(std::lround(b.x + b.w)), LONG(std::lround(b.y + b.h))},
                                 ru};
            }
        }
    return {};
}
bool sameDialog(const std::optional<std::pair<RECT, bool>>& a,
                       const std::optional<std::pair<RECT, bool>>& b) {
    return a && b && a->second == b->second && EqualRect(&a->first, &b->first);
}

std::optional<std::pair<RECT, bool>> priceDialog(const PluginSDK::Context& c) {
    Node root{};
    return locatePriceDialog(c, root);
}
price_screen::Reading priceDialogText(const PluginSDK::Context& c, RECT panel, bool russian, bool menu) {
    Node root{};
    const auto dialog = locatePriceDialog(c, root);
    if (!dialog || dialog->second != russian || !EqualRect(&dialog->first, &panel))
        return {};

    price_screen::Reading result;
    const auto [heading, footer] = price_screen::dialogBands(panel);
    const float headerHeight = float(heading.bottom - heading.top);
    const float width = float(panel.right - panel.left), footerHeight = float(footer.bottom - footer.top);
    const char* button = russian ? "Выставить" : "List Item";
    int currencyLabels = 0, listButtons = 0;
    std::vector<std::pair<float, std::string>> lines;
    std::vector<Node> nodes{root};
    for (size_t i = 0; i < nodes.size(); ++i) {
        const auto node = nodes[i];
        if (!c.Ui.IsVisible(node))
            continue;
        const auto rect = bounds(c.Ui, node);
        const auto cx = rect.x + rect.w * .5f, cy = rect.y + rect.h * .5f;
        const auto x = (cx - panel.left) / width, y = (cy - footer.top) / footerHeight;
        const bool nameRegion = std::abs(x - .5f) < .12f && cy >= heading.top + .37f * headerHeight &&
                                cy <= heading.top + .515f * headerHeight;
        const bool buttonRegion = x >= .69f && x <= .92f && y >= .79f && y <= .88f;
        const bool currencyRegion = x >= .24f && x <= .61f && y >= .78f && y < .88f;
        const bool optionRegion = menu && x >= .24f && x <= .65f && y >= .88f && y <= 1.94f;
        if (rect.h > 0 && rect.h < .16f * headerHeight &&
            (nameRegion || buttonRegion || currencyRegion || optionRegion)) {
            auto text = c.Ui.GetText(node);
            if (text.empty())
                text = c.Ui.GetStringId(node);
            text = price_screen::plainText(std::move(text));
            if (!text.empty()) {
                const POINT center{LONG(std::lround(cx)), LONG(std::lround(cy))};
                if (nameRegion) {
                    lines.emplace_back(cy, std::move(text));
                    continue;
                }
                if (buttonRegion && price_screen::equalText(text, button)) {
                    ++listButtons;
                    result.button = std::move(text);
                    result.buttonCenter = center;
                    result.buttonElement = node;
                    continue;
                }
                bool known = false;
                if (currencyRegion || optionRegion)
                    canonicalCurrency(text, &known);
                if (known && currencyRegion) {
                    ++currencyLabels;
                    result.currency = std::move(text);
                    continue;
                }
                if (known && optionRegion) {
                    result.options.push_back({std::move(text), center, {}, node});
                    continue;
                }
            }
        }
        auto children = c.Ui.GetChildren(node);
        if (children.size() > 256 - nodes.size())
            return {};
        nodes.insert(nodes.end(), children.begin(), children.end());
    }
    if (lines.size() == 1)
        result.item = std::move(lines[0].second);
    else if (lines.size() == 2) {
        std::sort(lines.begin(), lines.end());
        if (lines[1].first - lines[0].first >= .012f * headerHeight)
            result.item = lines[0].second + " " + lines[1].second;
    }
    if (listButtons != 1) {
        result.button.clear();
        result.buttonElement = 0;
    }
    if (currencyLabels != 1)
        result.currency.clear();
    result.itemFromSdk = !result.item.empty();
    result.currencyFromSdk = !result.currency.empty();
    return result;
}
static bool hasCurrencyTiers(std::string_view base) {
    return base == "Chaos Orb" || base == "Exalted Orb" || base == "Regal Orb" ||
           base == "Orb of Transmutation" || base == "Orb of Augmentation";
}
std::string canonicalCurrency(std::string s, bool* known) {
    if (known)
        *known = true;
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
                                                             {"wisdom", "Scroll of Wisdom"},
                                                             {"artificers", "Artificer's Orb"},
                                                             {"fracturing-orb", "Fracturing Orb"},
                                                             {"exalted-orb", "Exalted Orb"},
                                                             {"chaos-orb", "Chaos Orb"},
                                                             {"regal-orb", "Regal Orb"},
                                                             {"orb-of-transmutation", "Orb of Transmutation"},
                                                             {"orb-of-augmentation", "Orb of Augmentation"},
                                                             {"Сфера хаоса", "Chaos Orb"},
                                                             {"Божественная сфера", "Divine Orb"},
                                                             {"Сфера возвышения", "Exalted Orb"},
                                                             {"Сфера алхимии", "Orb of Alchemy"},
                                                             {"Сфера царей", "Regal Orb"},
                                                             {"Сфера отмены", "Orb of Annulment"},
                                                             {"Сфера Ваал", "Vaal Orb"},
                                                             {"Сфера превращения", "Orb of Transmutation"},
                                                             {"Сфера усиления", "Orb of Augmentation"},
                                                             {"Сфера удачи", "Orb of Chance"},
                                                             {"Зеркало Каландры", "Mirror of Kalandra"}};
    if (auto it = names.find(s); it != names.end())
        return it->second;
    for (const std::string prefix : {"greater-", "perfect-"}) {
        if (!s.starts_with(prefix))
            continue;
        const auto it = names.find(s.substr(prefix.size()));
        if (it != names.end() && hasCurrencyTiers(it->second))
            return (prefix == "greater-" ? "Greater " : "Perfect ") + it->second;
    }
    for (const auto& [prefix, tier] : {std::pair{std::string_view{"Большая сфера "}, "Greater "},
                                      std::pair{std::string_view{"Совершенная сфера "}, "Perfect "}}) {
        if (!s.starts_with(prefix))
            continue;
        const auto it = names.find("Сфера " + s.substr(prefix.size()));
        if (it != names.end() && hasCurrencyTiers(it->second))
            return tier + it->second;
    }
    if (known) {
        constexpr std::string_view tiers[] = {"Greater ", "Perfect "};
        const auto tier =
            std::find_if(std::begin(tiers), std::end(tiers), [&](auto p) { return s.starts_with(p); });
        if (tier != std::end(tiers)) {
            const auto base = std::string_view(s).substr(tier->size());
            *known = hasCurrencyTiers(base);
        } else {
            *known =
                std::any_of(names.begin(), names.end(), [&](const auto& alias) { return alias.second == s; });
        }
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
