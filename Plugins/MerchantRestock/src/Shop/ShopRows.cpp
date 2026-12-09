#include "ShopRows.h"
#include "../Game/PriceScreen.h"
#include "../UI/ItemCard.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace merchant {
using market::Lot;
bool sameSlot(const Lot& a, const Lot& b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h && a.fingerprint == b.fingerprint;
}
std::string spacedName(const std::string& name) {
    std::string result;
    for (size_t i = 0; i < name.size(); ++i) {
        if (i && name[i - 1] >= 'a' && name[i - 1] <= 'z' && name[i] >= 'A' && name[i] <= 'Z')
            result += ' ';
        result += name[i];
    }
    return result;
}
std::string fullName(const Lot& lot) {
    auto name = spacedName(lot.name);
    if (!lot.base.empty() && !price_screen::equalText(name, lot.base) && lot.name != lot.base)
        name += " " + lot.base;
    return name;
}
static Rect intersect(Rect a, Rect b) {
    const float x = std::max(a.x, b.x), y = std::max(a.y, b.y);
    return {x, y, std::min(a.x + a.w, b.x + b.w) - x, std::min(a.y + a.h, b.y + b.h) - y};
}
static Rect itemBounds(const Frame& frame, const Lot& item, bool firstCell = false) {
    if (item.x < 0 || item.y < 0 || item.x >= frame.w || item.y >= frame.h || item.w < 1 || item.h < 1 ||
        item.w > frame.w - item.x || item.h > frame.h - item.y)
        return {};
    const float cw = frame.grid.w / frame.w, ch = frame.grid.h / frame.h;
    Rect slots{frame.grid.x + item.x * cw, frame.grid.y + item.y * ch, item.w * cw, item.h * ch};
    auto area = slots;
    const auto rect = frame.itemRects.find(item.y * frame.w + item.x);
    if (rect != frame.itemRects.end() &&
        slots.contains(rect->second.x + rect->second.w / 2, rect->second.y + rect->second.h / 2))
        area = intersect(slots, rect->second);
    else if (frame.listings)
        return {};
    return firstCell ? intersect(area, {slots.x, slots.y, cw, ch}) : area;
}
bool mayHaveSockets(const Lot& item) {
    return item.category == "Armours" || item.category == "Weapons";
}

std::optional<POINT> listingClickPoint(const Frame& frame, const Lot& item, Rect panel, bool retry) {
    auto box = intersect(itemBounds(frame, item, retry), panel);
    if (!(box.w >= 4 && box.h >= 4))
        return {};
    if (mayHaveSockets(item)) {
        const float cellWidth = frame.grid.w / frame.w, cellHeight = frame.grid.h / frame.h;
        const float itemTop = frame.grid.y + item.y * cellHeight;
        // Keep clear of the socket overlay even when the top of the item is clipped.
        box = intersect(box, {box.x, itemTop, box.w, cellHeight * .35f});
        if (box.h < 4)
            return {};
        const float inset = std::max(1.f, std::min(cellWidth, box.w) * .18f);
        const float x = retry ? box.x + box.w - inset : box.x + inset;
        return POINT{LONG(std::lround(x)), LONG(std::lround(box.y + box.h * .5f))};
    }
    static thread_local std::mt19937 random(static_cast<unsigned>(GetTickCount64()));
    auto coordinate = [](float start, float size) {
        const auto margin = std::max(1.f, size * .18f);
        return std::uniform_int_distribution<LONG>(LONG(std::ceil(start + margin)),
                                                   LONG(std::floor(start + size - margin)))(random);
    };
    return POINT{coordinate(box.x, box.w), coordinate(box.y, box.h)};
}
std::vector<ShopRow> refreshRows(std::vector<ShopRow> old, const Frame& frame) {
    std::vector<ShopRow> result;
    result.reserve(frame.lots.size());
    std::array<ShopRow*, 144> previous{};
    for (auto& row : old) {
        const int slot = row.lot.y * frame.w + row.lot.x;
        if (row.source == frame.source && slot >= 0 && slot < int(previous.size()))
            previous[slot] = &row;
    }
    for (const auto& item : frame.lots) {
        const int slot = item.y * frame.w + item.x;
        const auto address = frame.addresses.find(slot);
        auto* prior = slot >= 0 && slot < int(previous.size()) ? previous[slot] : nullptr;
        ShopRow row;
        if (prior && sameSlot(prior->lot, item) &&
            (frame.listings || (address != frame.addresses.end() && prior->address == address->second)))
            row = std::move(*prior);
        row.lot = item;
        if (auto path = frame.basePaths.find(slot); path != frame.basePaths.end())
            row.metadataPath = path->second;
        row.source = frame.source;
        if (auto name = frame.englishNames.find(slot); name != frame.englishNames.end())
            row.englishName = name->second;
        if (row.copiedKey.empty())
            row.unidentified = frame.unidentified.contains(slot);
        row.address = address == frame.addresses.end() ? 0 : address->second;
        if (auto skills = frame.grantedSkills.find(slot); skills != frame.grantedSkills.end())
            row.grantedSkills = skills->second;
        else
            row.grantedSkills.clear();
        if (frame.listings) {
            const auto entry = frame.listings->find(slot);
            const auto listing = entry == frame.listings->end() ? ShopListing{} : entry->second;
            const auto price =
                listing.price.amount > 0 && !listing.price.currency.empty() ? listing.price : market::Price{};
            if (row.current != price || listing.lock != ListingLock::available || !listing.knownCurrency ||
                !price.amount)
                row.checked = false;
            row.current = price;
            row.lock = listing.lock;
            row.knownCurrency = listing.knownCurrency;
            row.attempted = true;
            row.readIssue.clear();
            if (!listing.knownCurrency)
                row.readIssue = Message("Unknown currency", "Неизвестная валюта");
            else if (!price.amount && listing.lock != ListingLock::unknown)
                row.readIssue = Message("No asking price", "Цена не задана");
        }
        const Rect bounds = itemBounds(frame, item);
        row.hoverPoint = {LONG(bounds.x + bounds.w * .5f), LONG(bounds.y + bounds.h * .5f)};
        const auto details = frame.descriptions.find(slot);
        if (details != frame.descriptions.end())
            row.description = details->second;
        if (row.copiedKey.empty()) {
            row.cardClass = item.category == "TowerAugment" ? "Tablet" : item.category;
            const auto rarity = frame.rarities.find(slot);
            row.cardRarity = rarity == frame.rarities.end() ? item.rarity : rarity->second;
            if (row.cardRarity == 0 && item.name != item.base &&
                inventoryArtTile({}, item.name, row.englishName, 3) >= 0)
                row.cardRarity = 3;
            const auto affixed = frame.magicNames.find(slot);
            row.displayName = affixed == frame.magicNames.end() ? fullName(item) : affixed->second;
        }
        result.push_back(std::move(row));
    }
    std::sort(result.begin(), result.end(),
              [](auto& a, auto& b) { return std::tie(a.lot.y, a.lot.x) < std::tie(b.lot.y, b.lot.x); });
    return result;
}
static bool reservationLock(const price_screen::Image& image, float left, float top, float width,
                            float height, float cell) {
    static constexpr std::string_view glyph[]{
        "....145662....", "...266678452..", "..25962025940.", "..49400002731.", "..462000013a7.",
        "..341022001a6.", "..24102201274.", "..353100026354", ".448766668a897", ".659aabcceeda6",
        ".3467777888973", ".45546aba8ad93", ".57677889ddea5", ".676a7318efea6", ".567a8528deda6",
        ".4669b839eada5", "..616a839d2b7.", "..458b838c864.", "...358998863..", "....3478642..."};
    const int x0 = std::max(0, int(std::ceil(left))), y0 = std::max(0, int(std::ceil(top)));
    const int x1 = std::min(image.w, int(std::floor(left + width))),
              y1 = std::min(image.h, int(std::floor(top + height)));
    const int maxHeight = std::min({y1 - y0, int((x1 - x0) * 20 / 14), int(std::ceil(cell * .85f))});
    auto luma = [](const unsigned char* pixel) { return (3 * pixel[2] + 6 * pixel[1] + pixel[0]) / 10; };
    struct Sample {
        int offset, value;
    };
    for (int h = std::max(9, int(cell * .1f)); h <= maxHeight; h += std::max(1, h / 16)) {
        const int w = std::max(1, int(std::lround(h * .7f)));
        auto offset = [&](int x, int y) { return 4 * ((y * h / 20) * image.w + x * w / 14); };
        const int highlight = offset(10, 13), hole = offset(7, 14), arch = offset(7, 1),
                  inside = offset(7, 4);
        Sample samples[140];
        int count = 0;
        double sum = 0, squares = 0;
        for (int y = 0; y < 20; ++y)
            for (int x = y % 2; x < 14; x += 2) {
                const char ch = glyph[y][x];
                if (ch == '.')
                    continue;
                const int v = ch <= '9' ? ch - '0' : 10 + ch - 'a';
                samples[count++] = {offset(x, y), v};
                sum += v;
                squares += v * v;
            }
        const double referenceVariance = count * squares - sum * sum;
        const int stride = std::max(1, h / 24);
        for (int y = y0; y + h <= y1; y += stride)
            for (int x = x0; x + w <= x1; x += stride) {
                const auto* origin = image.bgra.data() + 4 * (size_t(y) * image.w + x);
                const int bright = luma(origin + highlight);
                if (bright < 100 || bright - luma(origin + hole) < 35 ||
                    luma(origin + arch) - luma(origin + inside) < 16)
                    continue;
                double total = 0, totalSquares = 0, product = 0;
                for (int i = 0; i < count; ++i) {
                    const int v = luma(origin + samples[i].offset);
                    total += v;
                    totalSquares += v * v;
                    product += v * samples[i].value;
                }
                const double covariance = count * product - total * sum;
                const double variance = count * totalSquares - total * total;
                if (covariance > 0 && covariance * covariance > .83 * .83 * variance * referenceVariance)
                    return true;
            }
    }
    return false;
}
void loadIcons(HWND game, const Frame& frame, std::vector<ShopRow>& rows, bool updateArt, int lockSlot,
               Rect menu) {
    if (rows.empty() || (frame.listings && !updateArt))
        return;
    const auto& g = frame.grid;
    RECT rect{LONG(std::floor(g.x)), LONG(std::floor(g.y)), LONG(std::ceil(g.x + g.w)),
              LONG(std::ceil(g.y + g.h))};
    if (frame.w <= 0 || frame.h <= 0)
        return;
    const auto screen = frame.listings ? price_screen::Image{} : price_screen::captureExact(game, rect);
    std::map<std::string, std::vector<uint32_t>> decoded;
    constexpr int size = ShopRow::iconSize;
    for (auto& row : rows) {
        const auto& lot = row.lot;
        const float x = g.x + lot.x * g.w / frame.w, y = g.y + lot.y * g.h / frame.h;
        const float width = lot.w * g.w / frame.w, height = lot.h * g.h / frame.h;
        if (width <= 2 || height <= 2)
            continue;
        const bool covered = menu.w > 0 && menu.h > 0 && x < menu.x + menu.w && menu.x < x + width &&
                             y < menu.y + menu.h && menu.y < y + height;
        if (!covered && !screen.bgra.empty() && (lockSlot == -1 || lockSlot == lot.y * frame.w + lot.x)) {
            row.lock = reservationLock(screen, x - screen.x, y - screen.y, width, height, g.w / frame.w)
                           ? ListingLock::locked
                           : ListingLock::available;
            if (row.isLocked())
                row.checked = false;
        }
        if (!updateArt)
            continue;
        const int slot = lot.y * frame.w + lot.x;
        const auto path = frame.basePaths.find(slot);
        const auto& unique =
            row.artName.empty() ? (row.copiedName.empty() ? lot.name : row.copiedName) : row.artName;
        const int tile = inventoryArtTile(path == frame.basePaths.end() ? "" : path->second, unique,
                                          row.englishName, row.cardRarity);
        if (tile >= 0) {
            if (row.artTile != tile || row.icon.empty())
                row.icon = inventoryArtPixels(tile);
            row.artTile = tile;
            row.iconPath.clear();
            continue;
        }
        if (row.artTile >= 0) {
            row.artTile = -1;
            row.icon.clear();
        }
        const auto asset = frame.iconPaths.find(slot);
        if (asset == frame.iconPaths.end()) {
            row.iconPath.clear();
            row.icon.clear();
            continue;
        }
        if (row.iconPath == asset->second && !row.icon.empty())
            continue;
        auto [entry, first] = decoded.try_emplace(asset->second);
        if (first)
            entry->second = readItemIcon(asset->second, size);
        row.icon = entry->second;
        row.iconPath = asset->second;
    }
}

std::string activeHeader(const PluginSDK::Context& c, const Panel& p, Rect grid) {
    auto list = c.Game.EnumerateStashTabs(PluginSDK::StashDomain::Own);
    for (const auto& t : list.Tabs)
        if (t.IsActive == 1 && t.OnScreen && t.CenterY() >= p.headerEnd &&
            t.CenterY() < p.headerEnd + p.rect.w * .085f && p.rect.contains(t.CenterX(), t.CenterY()))
            return t.Name;
    if (grid.w <= 0)
        return {};
    const int height = std::max(12, int(grid.w * .058f));
    RECT r{LONG(std::lround(grid.x)), LONG(std::lround(grid.y)) - height, LONG(std::lround(grid.x + grid.w)),
           LONG(std::lround(grid.y)) + 4};
    auto im = price_screen::capture(c.Game.GetGameWindow(), r);
    if (im.bgra.empty() || im.w < 100 || im.h < height + 3)
        return {};
    auto green = [&](int x, int y) {
        auto off = 4 * (size_t(y) * im.w + x);
        return int(im.bgra[off + 1]) - int(im.bgra[off]);
    };
    int border = -1, best = 0;
    for (int y = height - 6; y <= height + 3 && y < im.h; ++y) {
        int score = 0;
        for (int x = im.w / 10; x < im.w * 9 / 10; x += 4)
            score += green(x, y) > 28;
        if (score > best) {
            best = score;
            border = y;
        }
    }
    if (border < 6 || best < im.w / 8)
        return {};
    int start = -1;
    std::vector<std::pair<int, int>> runs;
    const int y = border - std::max(6, int(grid.w * .023f));
    if (y < 0)
        return {};
    for (int x = 0; x <= im.w; ++x) {
        bool on = x < im.w && green(x, y) > 21;
        if (on && start < 0)
            start = x;
        if (!on && start >= 0) {
            if (!runs.empty() && start - runs.back().second < im.w * .014f)
                runs.back().second = x;
            else
                runs.emplace_back(start, x);
            start = -1;
        }
    }
    int index = 0, chosen = 0, high = 0, second = 0;
    float center = 0;
    for (auto [lo, hi] : runs) {
        if (hi - lo < grid.w * .035f || hi - lo > grid.w * .35f)
            continue;
        ++index;
        std::vector<int> scores;
        for (int x = lo + (hi - lo) / 5; x < hi - (hi - lo) / 5; x += 2)
            scores.push_back(green(x, border - 3));
        if (scores.empty())
            continue;
        std::sort(scores.begin(), scores.end());
        int value = scores[scores.size() / 2];
        if (value > high) {
            second = high;
            high = value;
            chosen = index;
            center = im.x + (lo + hi) / 2.f;
        } else
            second = std::max(second, value);
    }
    if (!chosen || high < 32 || high - second < 12)
        return {};
    for (const auto& [name, b] : p.headers)
        if (std::abs(b.x + b.w / 2 - center) < grid.w * .025f)
            return name;
    return std::to_string(chosen);
}

}
