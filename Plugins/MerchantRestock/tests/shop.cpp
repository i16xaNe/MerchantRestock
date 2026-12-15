#include "Shop/ShopController.h"
#include "Shop/ListingMatch.h"
#include "Core/JsonFile.h"
#include <winrt/Windows.Data.Json.h>
#include <imgui_internal.h>
#include <plugin_sdk/PluginUi.h>
#include <thread>
#pragma comment(lib, "d3d11.lib")
#include <fstream>
#include <filesystem>
#include <stdexcept>
namespace fixture {
HWND game = reinterpret_cast<HWND>(43), overlayWindow = reinterpret_cast<HWND>(44), foreground = game;
bool capturesInput = false;
std::string uiCode = "ru", salesHistoryTitle;
std::filesystem::path pricesOverride;
int focusAttempts = 0, formattedItems = 0;
bool descriptionsReady = false, crossbow = false, missNextOpen = false, readGroupedPrice = false;
bool overlapItems = false, emptyAmountOcr = false;
bool nativeAmulet = false;
struct RareGear {
    const char* name;
    const char* base;
    const char* title;
    const char* path;
};
constexpr RareGear reportedGear[]{{"Havoc Mitts", "Runeforged Gleaming Cuffs",
                                   "Havoc Mitts Runetorged Gleaming Cuffs",
                                   "Metadata/Items/Armours/Gloves/RuneforgedCuffs"},
                                  {"Loath Span", "Daggerfoot Shoes", "Loath Span Daggertoot Shoes",
                                   "Metadata/Items/Armours/Boots/DaggerfootShoes"}};
const RareGear* rareGear{};
std::vector<std::string> sdkDialogLines;
bool sdkDialogControls = false, missingOcr = false, missingOcrControls = false;
int unrelatedListingReads = 0, idleAmuletReads = 0;
bool staleAmuletAmount = false;
std::string amuletDialogTitle, beltCurrency = "Orb of Alchemy";
POINT missedOpenPoint{}, openedCrossbowAt{};
uintptr_t beltAddress = 1;
bool ignoreNextEdit = false, magicTablet = false;
bool missNextFieldCopy = false;
int lostTabletSelections = 0, selectedFrame = -1;
bool recreateAfterListing = false, badAmountOcr = false, tabletBoundsReady = true;
int staleVerifyNotes = 0, notesAfterListing = 1;
BOOL focusGame(HWND h) {
    if (capturesInput || foreground != overlayWindow || h != game)
        throw std::runtime_error("invalid game focus request");
    if (++focusAttempts >= 2)
        foreground = game;
    return foreground == game;
}
POINT pointer{10, 500};
bool shop = true, popup = false, wrong = false, secondSlot = false;
int listed = 323232, field = 0, opens = 0, edits = 0, copies = 0, fieldCopies = 0;
int listClicks = 0, closePolls = 0, tabletPrice = 300;
bool closingWithoutBounds = false;
bool ignoreListing = false, allowTablet = false, menu = false, lockedFirst = false;
bool hideListButton{};
constexpr POINT listButton{751, 678};
constexpr RECT desktop{-1600, -900, 2000, 1300};
static int desktopMetric(int metric) {
    switch (metric) {
    case SM_XVIRTUALSCREEN:
        return desktop.left;
    case SM_YVIRTUALSCREEN:
        return desktop.top;
    case SM_CXVIRTUALSCREEN:
        return desktop.right - desktop.left;
    case SM_CYVIRTUALSCREEN:
        return desktop.bottom - desktop.top;
    default:
        throw std::runtime_error("unexpected screen metric");
    }
}
std::string tabletCurrency = "Chaos Orb", fieldCurrency;
DWORD sequence = 8;
bool staleCopy = false, omitPrice = false, wrongFirstCopy = false, unidentifiedFirst = false;
std::string copiedText;
uint64_t stamp = 1;
int keys(UINT count, INPUT* events, int) {
    auto first = events[0];
    if (first.type == INPUT_MOUSE) {
        constexpr DWORD moveFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK |
                                    MOUSEEVENTF_MOVE_NOCOALESCE;
        if (count != 3 || first.mi.dwFlags != moveFlags ||
            events[1].type != INPUT_MOUSE || events[2].type != INPUT_MOUSE ||
            !((events[1].mi.dwFlags == MOUSEEVENTF_LEFTDOWN && events[2].mi.dwFlags == MOUSEEVENTF_LEFTUP) ||
              (events[1].mi.dwFlags == MOUSEEVENTF_RIGHTDOWN && events[2].mi.dwFlags == MOUSEEVENTF_RIGHTUP)))
            throw std::runtime_error("mouse move and button events must be sent in order in one call");
        pointer = {desktop.left + first.mi.dx * (desktop.right - desktop.left) / 65536,
                   desktop.top + first.mi.dy * (desktop.bottom - desktop.top) / 65536};
        first = events[1];
    }
    if (first.type == INPUT_MOUSE && first.mi.dwFlags == MOUSEEVENTF_RIGHTDOWN) {
        if (popup || pointer.x < 15 || pointer.x >= (crossbow ? 165 : 115) || pointer.y < 160 ||
            pointer.y >= (crossbow ? 310 : 210))
            throw std::runtime_error("unexpected right click");
        if (missNextOpen) {
            missNextOpen = false;
            missedOpenPoint = pointer;
            return count;
        }
        if (crossbow)
            openedCrossbowAt = pointer;
        secondSlot = pointer.x >= 65;
        popup = true;
        selectedFrame = -1;
        menu = false;
        fieldCurrency = secondSlot ? tabletCurrency : beltCurrency;
        field = secondSlot ? tabletPrice : (staleAmuletAmount ? listed - 1 : listed);
        ++opens;
    } else if (first.type == INPUT_MOUSE && first.mi.dwFlags == MOUSEEVENTF_LEFTDOWN) {
        if (!popup)
            throw std::runtime_error("unexpected click outside dialog");
        if (pointer.x > 850 && pointer.y < 410) {
            popup = false;
            return count;
        }
        if (pointer.x >= 600 && pointer.x < 700 && pointer.y < 720) {
            menu = true;
            return count;
        }
        if (menu && pointer.x == 480 && (pointer.y == 745 || pointer.y == 815 || pointer.y == 850)) {
            fieldCurrency = pointer.y == 850 ? "Divine Orb" : pointer.y == 745 ? "Exalted Orb" : "Chaos Orb";
            menu = false;
            return count;
        }
        selectedFrame = -1;
        if (pointer.x > 362) {
            if (pointer.x != listButton.x || pointer.y != listButton.y || hideListButton ||
                (secondSlot && !allowTablet))
                throw std::runtime_error("unexpected listing button position or item");
            if (closePolls)
                throw std::runtime_error("duplicate listing click");
            ++listClicks;
            if (!ignoreListing || secondSlot)
                closePolls = closingWithoutBounds ? 7 : 3;
        }
    } else if (first.type == INPUT_KEYBOARD && first.ki.wVk == VK_ESCAPE) {
        popup = false;
    } else if (first.type == INPUT_KEYBOARD) {
        if (!popup || (secondSlot && !allowTablet))
            throw std::runtime_error("incorrect item edited");
        if (first.ki.wVk == VK_CONTROL) {
            if (count != 4)
                throw std::runtime_error("field shortcut and text must be delivered separately");
            if (events[1].ki.wVk == 'A') {
                selectedFrame = ImGui::GetFrameCount();
                return count;
            }
            if (events[1].ki.wVk != 'C' || selectedFrame < 0 || selectedFrame >= ImGui::GetFrameCount())
                throw std::runtime_error("copied the field before it processed the selection");
            if (missNextFieldCopy) {
                missNextFieldCopy = false;
                return count;
            }
            copiedText = std::to_string(field);
            if (crossbow && field == 10800) {
                copiedText = "10 800";
                readGroupedPrice = true;
            }
            ++sequence;
            ++fieldCopies;
            return count;
        }
        if (selectedFrame < 0 || selectedFrame >= ImGui::GetFrameCount())
            throw std::runtime_error("typed into the field before it processed the selection");
        selectedFrame = -1;
        if (ignoreNextEdit) {
            ignoreNextEdit = false;
            return count;
        }
        std::string digits;
        for (UINT i = 0; i < count; ++i)
            if (!events[i].ki.dwFlags && events[i].ki.wVk >= '0' && events[i].ki.wVk <= '9')
                digits += char(events[i].ki.wVk);
        if (secondSlot && lostTabletSelections > 0) {
            --lostTabletSelections;
            digits = std::to_string(field).insert(1, digits);
        }
        field = std::stoi(digits);
        ++edits;
    }
    return count;
}
using price_screen::dialogBands;
using price_screen::DialogTextCache;
using price_screen::Image;
using price_screen::Line;
using price_screen::Reading;
using price_screen::sameLabel;
static Image textPatch(POINT center) {
    Image image{center.x - 12, center.y - 5, 24, 10, std::vector<unsigned char>(24 * 10 * 4)};
    for (size_t i = 0; i < image.bgra.size(); ++i)
        image.bgra[i] = i / 4 % 3 == 0 ? 210 : 45;
    return image;
}
Image screenshot;
Image capture(HWND, RECT r) {
    Image image;
    if (screenshot.bgra.empty()) {
        if (r.left == 240)
            image.bgra.resize(4);
        return image;
    }
    image.x = r.left;
    image.y = r.top;
    image.w = r.right - r.left;
    image.h = r.bottom - r.top;
    if (image.x < 0 || image.y < 0 || image.x + image.w > screenshot.w || image.y + image.h > screenshot.h)
        return {};
    image.bgra.resize(4ull * image.w * image.h);
    for (int y = 0; y < image.h; ++y)
        memcpy(image.bgra.data() + 4ull * y * image.w,
               screenshot.bgra.data() + 4ull * ((image.y + y) * screenshot.w + image.x), 4ull * image.w);
    return image;
}
static void stampLockCapture(Image& image, int left, int top, float scale, bool showLock) {
    static const auto capture = [] {
        std::vector<unsigned char> data(34 * 38);
        auto path = std::filesystem::path(__FILE__).parent_path() / "merchant-lock-34x38.gray";
        std::ifstream input(path, std::ios::binary);
        if (!input.read(reinterpret_cast<char*>(data.data()), data.size()))
            throw std::runtime_error("missing lock capture");
        return data;
    }();
    for (int y = 0; y < int(38 * scale); ++y)
        for (int x = 0; x < int(34 * scale); ++x) {
            const int sx = int(x / scale), sy = int(y / scale);
            if (!showLock && sx >= 14 && sx <= 27 && sy >= 11 && sy <= 30)
                continue;
            auto* pixel = image.bgra.data() + 4 * (size_t(top + y) * image.w + left + x);
            pixel[0] = pixel[1] = pixel[2] = capture[sy * 34 + sx];
        }
}
Image captureExact(HWND hwnd, RECT rect) {
    if (!screenshot.bgra.empty())
        return capture(hwnd, rect);
    Image img;
    img.x = rect.left;
    img.y = rect.top;
    img.w = rect.right - rect.left;
    img.h = rect.bottom - rect.top;
    img.bgra.resize(4ull * img.w * img.h);
    if (popup && img.w == 24 && img.h == 10) {
        if (hideListButton && PtInRect(&rect, listButton))
            popup = false;
        else
            return textPatch({rect.left + 12, rect.top + 5});
    }
    if (img.w >= 50 && img.h >= 50) {
        for (int y = 0; y < 50; ++y)
            for (int x = 0; x < 50; ++x)
                img.bgra[4 * (y * img.w + x) + 2] = 42;
        stampLockCapture(img, 10, 9, 1.f, lockedFirst);
    }
    return img;
}
Reading read(const Image&, RECT, bool, bool readMenu, bool readAmount, DialogTextCache*) {
    if (missingOcr) {
        Reading result;
        result.error = "No Windows OCR engine for the game language.";
        result.ocrUnavailable = true;
        return result;
    }
    const char* item =
        secondSlot     ? (crossbow ? "Miracle Core Makeshift Crossbow" : "Legendary Rite Irradiated Tablet")
        : rareGear     ? rareGear->title
        : nativeAmulet ? amuletDialogTitle.c_str()
                       : "Headhunter Heavy Belt";
    Reading result{wrong && !secondSlot ? "Wrong name" : (secondSlot && magicTablet ? "Ritual Tablet" : item),
                   (!readAmount || emptyAmountOcr) ? ""
                   : badAmountOcr                  ? "91"
                                                   : std::to_string(field % 10000),
                   fieldCurrency,
                   "List Item",
                   {},
                   {}};
    if (readMenu && menu)
        result.options = {{"Exalted Orb", {480, 745}},
                          {"Greater Exalted Orb", {480, 780}},
                          {"Chaos Orb", {480, 815}},
                          {"Divine Orb", {480, 850}}};
    result.buttonCenter = listButton;
    result.buttonSample = textPatch(listButton);
    if (missingOcrControls) {
        result.button.clear();
        result.currency.clear();
        result.buttonSample = {};
    }
    for (auto& option : result.options)
        option.sample = textPatch(option.center);
    return result;
}
using price_screen::equalText;
}
namespace merchant {
static std::filesystem::path fixturePricesDirectory() {
    return fixture::pricesOverride.empty() ? std::filesystem::path(__FILE__).parent_path() / "prices"
                                           : fixture::pricesOverride;
}
static std::string fixtureClipboard(HWND) {
    return fixture::copiedText;
}
static bool fixtureCopy(HWND) {
    using namespace fixture;
    if (popup || pointer.x < 15 || pointer.x >= (crossbow ? 165 : 115) || pointer.y < 160 ||
        pointer.y >= (crossbow ? 310 : 210))
        throw std::runtime_error("unexpected copy position");
    ++copies;
    if (!staleCopy) {
        ++sequence;
        copiedText =
            "Item Class: Belts\r\nRarity: Unique\r\nHeadhunter\r\nHeavy Belt\r\n--------\r\nRequires: Level "
            "50 (unmet)\r\n--------\r\nItem Level: 81\r\n--------\r\n+39(20-40) to Strength\r\n";
        if (unidentifiedFirst && pointer.x < 65)
            copiedText = "Item Class: Belts\nRarity: Unique\nHeavy Belt\n--------\nUnidentified\n";
        if (wrongFirstCopy && pointer.x < 65)
            copiedText = "Item Class: Belts\nRarity: Unique\nAnother Unique\nHeavy Belt\n--------\n";
        if (pointer.x >= 65)
            copiedText = "Item Class: Tablet\r\nRarity: Rare\r\nLegendary Rite\r\nIrradiated "
                         "Tablet\r\n--------\r\nItem Level: 80\r\n";
        if (pointer.x >= 65 && magicTablet)
            copiedText =
                "Item Class: Tablet\nRarity: Magic\nCollector's Ritual Tablet\n--------\nItem Level: 80\n";
        if (pointer.x >= 65 && crossbow)
            copiedText =
                "Item Class: Crossbows\nRarity: Rare\nMiracle Core\nMakeshift Crossbow\n--------\nPhysical "
                "Damage: 10-17 (augmented)\n--------\nItem Level: 2\n--------\n7% increased Attack Speed\n";
        const char* token = tabletCurrency == "Orb of Alchemy" ? "alch"
                            : tabletCurrency == "Divine Orb"   ? "divine"
                            : tabletCurrency == "Exalted Orb"  ? "exalted"
                                                               : "chaos";
        const bool delayed = pointer.x < 65 && staleVerifyNotes > 0;
        if (delayed)
            --staleVerifyNotes;
        if (!omitPrice)
            copiedText += "--------\r\nNote: ~b/o " +
                          (pointer.x < 65 ? std::to_string(delayed ? listed + 1 : listed) + " alch"
                                          : std::to_string(tabletPrice) + " " + token) +
                          "\r\n";
    }
    return true;
}
static std::optional<Panel> fixtureSeller(const PluginSDK::Context&) {
    if (!fixture::shop)
        return {};
    return Panel{{0, 0, 640, 900}, 125, {}, {15, 160, 600, 600}, 0, 401};
}
static bool useListingSnapshots{}, lockInDialog{}, emptyNativeTab{}, fullNativeTab{};
static int nativeTab = PSDK_INVENTORY_ID_MERCHANT_TAB_FIRST + 3;
static std::optional<std::pair<RECT, bool>> fixtureDialog(const PluginSDK::Context& c) {
    if (fixture::closePolls && --fixture::closePolls == 0) {
        if (fixture::secondSlot) {
            fixture::tabletPrice = fixture::field;
            fixture::tabletCurrency = fixture::fieldCurrency;
        } else {
            fixture::listed = fixture::field;
            fixture::beltCurrency = fixture::fieldCurrency;
            if (fixture::recreateAfterListing) {
                fixture::beltAddress += 100;
                fixture::staleVerifyNotes = fixture::notesAfterListing;
            }
        }
        fixture::popup = false;
    }
    if (!fixture::popup)
        return {};
    if (fixture::closingWithoutBounds && fixture::closePolls)
        return {};
    if (fixture::crossbow)
        return priceDialog(c);
    return std::pair{RECT{240, 350, 920, 750}, false};
}
}
#define fixerPricesDirectory fixturePricesDirectory
#define price_screen fixture
#define priceDialog fixtureDialog
#define seller fixtureSeller
#define GetClipboardSequenceNumber() fixture::sequence
#define copyHoveredItem fixtureCopy
#define clipboard fixtureClipboard
#define GetForegroundWindow() fixture::foreground
#define SetForegroundWindow(h) fixture::focusGame(h)
#define GetAsyncKeyState(x) (static_cast<void>(x), 0)
#define ClientToScreen(h, p) TRUE
#define ScreenToClient(h, p) TRUE
#define GetCursorPos(p) (*(p) = fixture::pointer, TRUE)
#define SetCursorPos(a, b) (fixture::pointer = POINT{a, b}, TRUE)
#define GetClientRect(h, p) SetRect((p), 0, 0, 1800, 1200)
#define SendInput fixture::keys
#include "Shop/ShopRows.cpp"
#define GetClipCursor(p) (*(p) = fixture::desktop, TRUE)
#define GetSystemMetrics fixture::desktopMetric
#define MonitorFromPoint(p, flags) PtInRect(&fixture::desktop, (p))
#include "Game/ShopInput.cpp"
#undef MonitorFromPoint
#undef GetSystemMetrics
#undef GetClipCursor
#include "Shop/ShopController.cpp"
#include "Shop/RepricingQueue.cpp"
#include "Shop/PriceDialog.cpp"
#include "UI/ShopCatalog.cpp"
#include "UI/ShopWindow.cpp"
#undef price_screen
#undef fixerPricesDirectory
#undef scanner
static void checkCatalogDialogNames() {
    size_t namesChecked = 0;
    for (const auto& [key, art] : merchant::inventoryUniques()) {
        for (bool ru : {false, true}) {
            const auto& card = art.text(ru);
            market::Lot unique;
            unique.rarity = 3;
            unique.name = card.name.empty() ? art.displayName : card.name;
            unique.base = card.base;
            price_screen::Reading title{unique.name, "1", ru ? "Сфера хаоса" : "Chaos Orb",
                                        ru ? "Выставить" : "List Item"};
            const auto recognized = [&](const std::string& value, bool hidden = false) {
                title.item = value;
                return merchant::dialogCurrency(unique, title, ru, unique.base, hidden, true) == "Chaos Orb";
            };
            if (!recognized(unique.name) ||
                (!unique.base.empty() &&
                 (!recognized(unique.name + "\n" + unique.base) || !recognized(unique.base, true) ||
                  (ru && !recognized(unique.base + " " + unique.name)))))
                throw std::runtime_error("catalog listing title failed: " + unique.name);
            ++namesChecked;
        }
    }
    if (namesChecked < 200)
        throw std::runtime_error("unique catalog coverage missing");
}
static void checkListingOrder() {
    merchant::MarketPrices ranks;
    ranks.currencies = {{"chaos orb", 1}, {"divine orb", 100}, {"exalted orb", .1}};
    ranks.items = {{"crown", {"crown", 10}}, {"ring", {"ring", 400}}};
    merchant::ShopRow expensive, cheap, locked, unsuggested, crown, ring, reservedUnique, unknown, unpriced;
    expensive.current = {2, "Divine Orb"};
    cheap.current = {900, "Exalted Orb"};
    locked = expensive;
    locked.lock = merchant::ListingLock::reservedByBuyer;
    crown.cardRarity = ring.cardRarity = unsuggested.cardRarity = 3;
    crown.lot.name = "Crown";
    ring.lot.name = "Ring";
    crown.current = {1000, "Chaos Orb"};
    ring.current = {450, "Chaos Orb"};
    reservedUnique = ring;
    reservedUnique.lock = merchant::ListingLock::locked;
    unknown.current = {5000, "Unquoted currency"};
    auto unknownCheap = unknown;
    unknownCheap.current.amount = 2;
    auto tie = cheap;
    tie.lot.x = 1;
    auto order = [&] {
        std::vector<merchant::ListingView> views;
        for (auto* r : {&locked, &unknownCheap, &cheap, &unsuggested, &tie, &crown, &expensive, &ring,
                        &unknown, &reservedUnique, &unpriced})
            views.push_back(merchant::listingView(*r, ranks, 1, {}));
        std::sort(views.begin(), views.end(), merchant::listOrder);
        std::vector<const merchant::ShopRow*> result;
        for (const auto& v : views)
            result.push_back(v.row);
        return result;
    };
    if (order() != std::vector<const merchant::ShopRow*>{&ring, &crown, &unsuggested, &reservedUnique,
                                                         &expensive, &cheap, &tie, &unknown, &unknownCheap,
                                                         &unpriced, &locked})
        throw std::runtime_error("descending suggested and listing prices, lock groups and missing rates");
    ranks.currencies["divine orb"] = 20;
    if (order().at(4) != &cheap)
        throw std::runtime_error("sort did not follow changed rates");
    if (merchant::elapsedLabel(1, 3601, false) != "1 hour" ||
        merchant::elapsedLabel(1, 7201, false) != "2 hours" ||
        merchant::elapsedLabel(1, 86401, false) != "1 day" ||
        merchant::elapsedLabel(1, 172801, false) != "2 days" ||
        merchant::elapsedLabel(1, 10801, true) != "3 часа" ||
        merchant::elapsedLabel(1, 21 * 86400 + 1, true) != "21 день" ||
        merchant::elapsedLabel(1, 12 * 86400 + 1, true) != "12 дней")
        throw std::runtime_error("price age units");
}
void shotChecks() {
    const char* path = std::getenv("MR_TEST_PRICE_IMAGE");
    if (!path)
        return;
    std::ifstream in(path, std::ios::binary);
    auto& img = fixture::screenshot;
    img.w = 2559;
    img.h = 1439;
    img.bgra.resize(4ull * img.w * img.h);
    if (!in.read(reinterpret_cast<char*>(img.bgra.data()), img.bgra.size()))
        throw std::runtime_error("missing full game image");
    PluginSDK::Context c;
    merchant::Panel panel{{0, 0, 887, 1200}, 166};
    auto tab = merchant::activeHeader(c, panel, {20, 213, 846, 846});
    if (tab != "1")
        throw std::runtime_error("active tab from game screenshot: " + tab);
    merchant::Frame shop;
    shop.grid = {20, 213, 846, 846};
    shop.w = shop.h = 12;
    market::Lot jewel;
    jewel.x = 5;
    jewel.y = 3;
    shop.lots.push_back(jewel);
    shop.basePaths[3 * 12 + 5] = "Metadata/Items/TowerAugment/RitualAugment";
    auto icons = merchant::refreshRows({}, shop);
    merchant::loadIcons(fixture::game, shop, icons);
    if (icons[0].isLocked() ||
        icons[0].icon.size() != merchant::ShopRow::iconSize * merchant::ShopRow::iconSize ||
        std::all_of(icons[0].icon.begin(), icons[0].icon.end(),
                    [&](auto pixel) { return pixel == icons[0].icon.front(); }))
        throw std::runtime_error("missing merchant cell image");
    const RECT dialog{920, 504, 1640, 936};
    price_screen::DialogTextCache cache;
    auto reading = price_screen::read(img, dialog, false, false, true, &cache);
    RECT visibleButton{1402, 840, 1581, 885};
    const auto& label = reading.buttonSample;
    RECT sampleRect{label.x, label.y, label.x + label.w, label.y + label.h};
    if (!PtInRect(&visibleButton, reading.buttonCenter) ||
        !price_screen::sameLabel(label, fixture::captureExact(fixture::game, sampleRect)))
        throw std::runtime_error("List Item could not be located and verified in the game screenshot");
    market::Lot lot;
    lot.name = "Split Personality";
    lot.base = "Ruby";
    auto currency = merchant::dialogCurrency(lot, reading, false);
    if (currency != "Divine Orb" || merchant::fieldAmount(reading.amount) != 3333)
        throw std::runtime_error("price screenshot: " + reading.item + "/" + reading.amount + "/" +
                                 reading.currency + "/" + reading.button + "/" + reading.error);
    if (std::getenv("MR_BENCHMARK")) {
        for (auto* reuse : {static_cast<price_screen::DialogTextCache*>(nullptr), &cache}) {
            const auto start = std::chrono::steady_clock::now();
            for (int i = 0; i < 8; ++i) {
                const auto check = price_screen::read(img, dialog, false, false, true, reuse);
                if (check.item != reading.item || check.currency != reading.currency ||
                    check.button != reading.button || check.amount != reading.amount ||
                    !price_screen::sameLabel(reading.buttonSample, check.buttonSample))
                    throw std::runtime_error("repeated price dialog read changed");
            }
            std::printf("8 repeated dialog reads (%s): %lld ms\n", reuse ? "cached" : "uncached",
                        std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - start)
                            .count());
        }
    }
    auto menuReading = price_screen::read(img, dialog, false, true, false, &cache);
    for (const char* currencyName : {"Exalted Orb", "Chaos Orb"}) {
        if (std::none_of(menuReading.options.begin(), menuReading.options.end(),
                         [&](const auto& opt) { return price_screen::equalText(opt.text, currencyName); }))
            throw std::runtime_error(std::string("missing currency in screenshot: ") + currencyName);
    }
    reading.item = "Other Unique Ruby";
    if (merchant::dialogCurrency(lot, reading, false))
        throw std::runtime_error("accepted a different unique on the same base");
    lot.name = lot.base;
    lot.rarity = 2;
    if (!merchant::dialogCurrency(lot, reading, false, lot.base, false, true) ||
        merchant::dialogCurrency(lot, reading, false))
        throw std::runtime_error("an unnamed rare on a shared base requires a verified slot");
    if (const char* discountPath = std::getenv("MR_TEST_DISCOUNT_IMAGE")) {
        std::ifstream discount(discountPath, std::ios::binary);
        if (!discount.read(reinterpret_cast<char*>(img.bgra.data()), img.bgra.size()))
            throw std::runtime_error("missing discount screenshot");
        reading = price_screen::read(img, dialog, false, false, true, &cache);
        lot.name = "Split Personality";
        lot.base = "Ruby";
        if (merchant::dialogCurrency(lot, reading, false) != "Orb of Alchemy" || reading.amount != "3232")
            throw std::runtime_error("discount screenshot: " + reading.item + "/" + reading.currency + "/" +
                                     reading.amount);
    }
    for (long y = dialog.top; y < dialog.bottom; ++y)
        std::fill_n(img.bgra.begin() + 4ull * (y * img.w + dialog.left), 4 * (dialog.right - dialog.left),
                    static_cast<unsigned char>(0));
    const auto blank = price_screen::read(img, dialog, false, false, true, &cache);
    if (!blank.error.empty() || !blank.button.empty() || !blank.currency.empty() || !blank.item.empty() ||
        !blank.amount.empty() || !blank.buttonSample.bgra.empty())
        throw std::runtime_error("OCR reused a label after the dialog disappeared");
    img = {};
}
void shopChecks() {
    shotChecks();
    const auto quotes = merchant::MarketPrices::load(merchant::fixturePricesDirectory());
    if (quotes.displayPrice(100) != "1 Divine" || quotes.displayPrice(350) != "3.5 Divine" ||
        quotes.displayPrice(99.9) != "99.9 Chaos" || quotes.displayPrice(1) != "1 Chaos" ||
        quotes.displayPrice(.5) != "0.25 Exalted" || quotes.displayPrice(20, 100) != "20 Chaos – 1 Divine" ||
        quotes.displayPrice(50, 80) != "50 – 80 Chaos" ||
        merchant::MarketPrices{}.displayPrice(.5) != "0.5 Chaos")
        throw std::runtime_error("Ninja price display thresholds, variant ranges or missing rates");
    market::Lot unique;
    unique.name = "Headhunter";
    unique.base = "Heavy Belt";
    const auto offer = merchant::priceAdvice(quotes, 3, "", unique, "", {2, "Divine Orb"}, 1);
    if (!offer || offer->chaos != 41.25 || offer->target != market::Price{41, "Chaos Orb"} ||
        merchant::priceAdvice(quotes, 2, "", unique, "", {2, "Divine Orb"}, 1) ||
        merchant::priceAdvice(quotes, 3, "", unique, "", {165, "Orb of Alchemy"}, 1) ||
        merchant::priceAdvice(quotes, 3, "", unique, "", {1, "Unknown currency"}, 1) ||
        merchant::priceAdvice(quotes, 3, "Headhunter", unique, "Heavy Belt", {300, "Chaos Orb"}, 1, true,
                              {"headhunter"}) ||
        quotes.selection.league != "Test League" || quotes.selection.source != "ninja")
        throw std::runtime_error("Ninja recommendation, rarity, league or currency");
    auto recommendationPrices = quotes;
    recommendationPrices.currencies["exalted orb"] = .031548;
    auto recommended = [&](double value, const market::Price& current) {
        recommendationPrices.items.at("headhunter heavy belt").chaos = value;
        const auto advice = merchant::priceAdvice(recommendationPrices, 3, "", unique, "", current, 1);
        return advice && advice->canLower ? advice->target : std::nullopt;
    };
    if (recommended(270, {300, "Chaos Orb"}) != market::Price{2, "Divine Orb"} ||
        recommended(200, {1200, "Orb of Alchemy"}) != market::Price{2, "Divine Orb"} ||
        recommended(2.4, {3, "Chaos Orb"}) != market::Price{2, "Chaos Orb"} ||
        recommended(.8, {1, "Chaos Orb"}) != market::Price{25, "Exalted Orb"} ||
        recommended(137.7, {4852, "Exalted Orb"}) != market::Price{1, "Divine Orb"})
        throw std::runtime_error("market suggestions did not follow currency tiers");
    recommendationPrices.currencies["divine orb"] = 12.33;
    const market::Price asking{700, "Divine Orb"};
    if (recommended(106, asking) != market::Price{8, "Divine Orb"} ||
        recommended(383, asking) != market::Price{31, "Divine Orb"} ||
        recommended(10.9 * 12.33, asking) != market::Price{10, "Divine Orb"} ||
        recommended(106, {8, "Divine Orb"}) ||
        recommended(2.5 * 12.33, asking) != market::Price{2, "Divine Orb"})
        throw std::runtime_error("whole Divine recommendations at current league rates");
    if (const char* root = std::getenv("MR_TEST_NINJA_PRICES")) {
        const auto live = merchant::MarketPrices::load(root);
        auto price = merchant::priceAdvice(live, 3, "", unique, "", {1000000, "Chaos Orb"}, 1);
        if (live.selection != merchant::MarketPrices::configured(root) || !price || !price->target)
            throw std::runtime_error("installed Fixer price snapshot");
        std::printf("Fixer prices: %s / %s, Headhunter %.2f Chaos\n", live.selection.sourceName(),
                    live.selection.league.c_str(), price->chaos);
    }
    merchant::Frame iconFrame;
    iconFrame.w = iconFrame.h = 1;
    iconFrame.grid = {0, 0, 50, 50};
    iconFrame.lots.emplace_back();
    auto thumb = merchant::refreshRows({}, iconFrame);
    merchant::loadIcons(fixture::game, iconFrame, thumb);
    if (!thumb[0].icon.empty())
        throw std::runtime_error("unknown art copied game pixels");
    iconFrame.basePaths[0] = "Metadata/Items/TowerAugment/RitualAugment";
    merchant::loadIcons(fixture::game, iconFrame, thumb);
    const auto ritual = thumb[0].icon;
    iconFrame.basePaths[0] = "Metadata/Items/TowerAugment/GenericAugment";
    merchant::loadIcons(fixture::game, iconFrame, thumb);
    if (ritual.size() != 64 * 64 || thumb[0].icon.size() != 64 * 64 || ritual == thumb[0].icon)
        throw std::runtime_error("two tablet bases did not use distinct embedded art");
    if (merchant::inventoryArtTile("", "Headhunter", "", 3) < 0 ||
        !merchant::inventoryUniques().contains("headhunter"))
        throw std::runtime_error("embedded unique art missing");
    const int ruby = merchant::inventoryArtTile("Metadata/Items/Jewels/JewelStr", "Grand Spectrum", "", 3);
    const int emerald = merchant::inventoryArtTile("Metadata/Items/Jewels/JewelDex", "Grand Spectrum", "", 3);
    const int sapphire =
        merchant::inventoryArtTile("Metadata/Items/Jewels/JewelInt", "Grand Spectrum", "", 3);
    if (ruby < 0 || emerald < 0 || sapphire < 0 || ruby == emerald || ruby == sapphire || emerald == sapphire)
        throw std::runtime_error("Grand Spectrum variants did not use distinct embedded art");
    iconFrame.basePaths.clear();
    iconFrame.iconPaths[0] = (std::filesystem::path(__FILE__).parent_path() / "item-icon.png").string();
    merchant::loadIcons(fixture::game, iconFrame, thumb);
    if (thumb[0].iconPath.empty() || thumb[0].icon[0] != 0 ||
        thumb[0].icon[(merchant::ShopRow::iconSize + 1) * (merchant::ShopRow::iconSize / 2)] !=
            IM_COL32(40, 70, 230, 255))
        throw std::runtime_error("cached PNG did not replace window thumbnail at its original aspect ratio");
    for (float scale : {.75f, 1.f, 1.35f, 2.f}) {
        price_screen::Image img;
        img.w = 160;
        img.h = 150;
        img.bgra.resize(4ull * img.w * img.h);
        for (size_t i = 2; i < img.bgra.size(); i += 4)
            img.bgra[i] = 42;
        fixture::stampLockCapture(img, 25, 17, scale, false);
        if (merchant::reservationLock(img, 0, 0, float(img.w), float(img.h), 55 * scale))
            throw std::runtime_error("red unlocked item marked reserved");
        fixture::stampLockCapture(img, 25, 17, scale, true);
        if (!merchant::reservationLock(img, 0, 0, float(img.w), float(img.h), 55 * scale))
            throw std::runtime_error("missed padlock from screenshot");
        if (merchant::reservationLock(img, 100, 0, 60, 150, 55 * scale))
            throw std::runtime_error("adjacent item inherited padlock");
        for (size_t i = 2; i < img.bgra.size(); i += 4)
            if (img.bgra[i] == 42 && img.bgra[i - 1] == 0)
                img.bgra[i] = 0;
        if (!merchant::reservationLock(img, 0, 0, float(img.w), float(img.h), 55 * scale))
            throw std::runtime_error("padlock requires a red background");
    }
    merchant::ShopRow divine;
    divine.current = {3, "Divine Orb"};
    if (merchant::TradeRates{}.discountedListing(divine.current, 0, 1) ||
        merchant::TradeRates{}.discountedListing(divine.current, 100, 1) != market::Price{1, "Divine Orb"})
        throw std::runtime_error("discount slider endpoints");
    if (merchant::TradeRates{}.discountedListing(divine.current, 10, 1) != market::Price{2, "Divine Orb"} ||
        merchant::TradeRates{125, .025}.discountedListing(divine.current, 80, 1) != market::Price{75, "Chaos Orb"} ||
        merchant::TradeRates{}.discountedListing(divine.current, 80, 1))
        throw std::runtime_error("Divine discounts only need rates when converting");
    const merchant::TradeRates rates{100, .025};
    merchant::ShopRow chaos;
    chaos.current = {300, "Chaos Orb"};
    if (rates.discountedListing(chaos.current, 10, 1) != market::Price{2, "Divine Orb"} ||
        merchant::TradeRates{90, .025}.discountedListing(chaos.current, 10, 1) != market::Price{3, "Divine Orb"})
        throw std::runtime_error("discount did not follow the league's Divine rate");
    chaos.current = {3, "Chaos Orb"};
    if (rates.discountedListing(chaos.current, 20, 1) != market::Price{2, "Chaos Orb"} ||
        rates.discountedListing(chaos.current, 5, 1) != market::Price{2, "Chaos Orb"})
        throw std::runtime_error("whole Chaos must be below the asking price");
    chaos.current.amount = 1;
    if (rates.discountedListing(chaos.current, 20, 1) != market::Price{32, "Exalted Orb"})
        throw std::runtime_error("sub-Chaos discount in Exalted");
    merchant::ShopRow exalted;
    exalted.current = {4852, "Exalted Orb"};
    if (merchant::TradeRates{11.9f, .031548f}.discountedListing(exalted.current, 10, 1) != market::Price{11, "Divine Orb"} ||
        merchant::TradeRates{200, .031548f}.discountedListing(exalted.current, 10, 1) != market::Price{137, "Chaos Orb"} ||
        merchant::TradeRates{}.discountedListing(exalted.current, 10, 1))
        throw std::runtime_error("Exalted listing did not move to the appropriate tier");
    exalted.current = {1, "Exalted Orb"};
    if (rates.discountedListing(exalted.current, 50, 1))
        throw std::runtime_error("a discount must not raise a minimum listing");
    const merchant::TradeRates boundary{12.7, .26};
    if (boundary.roundedListing(12.7, 15, 1) != market::Price{1, "Divine Orb"} ||
        boundary.roundedListing(12.69, 15, 1) != market::Price{12, "Chaos Orb"} ||
        boundary.roundedListing(1, 2, 1) != market::Price{1, "Chaos Orb"} ||
        boundary.roundedListing(.999, 2, 1) != market::Price{3, "Exalted Orb"} ||
        boundary.roundedListing(.65, 2, 1) != market::Price{2, "Exalted Orb"} ||
        boundary.roundedListing(8.5, 10, 1) != market::Price{8, "Chaos Orb"} ||
        boundary.roundedListing(8.7, 10, 1) != market::Price{8, "Chaos Orb"} ||
        boundary.roundedListing(8.7, 9, 1) != market::Price{8, "Chaos Orb"} ||
        merchant::TradeRates{11.9f, .1}.roundedListing(119, 130, 1) != market::Price{10, "Divine Orb"} ||
        merchant::TradeRates{11.9001f, .1}.roundedListing(119, 130, 1) != market::Price{9, "Divine Orb"})
        throw std::runtime_error("currency threshold, safe rounding or float precision");
    bool missingRate = false;
    if (merchant::TradeRates{0, .025}.roundedListing(270, 300, 1, &missingRate) || !missingRate ||
        merchant::TradeRates{100, 0}.roundedListing(.8, 1, 1, &missingRate) || !missingRate ||
        merchant::TradeRates{100, 2}.roundedListing(.8, 1, 1, &missingRate) || missingRate)
        throw std::runtime_error("unavailable exchange rate or no affordable whole Exalted");
    merchant::ShopRow expensive;
    expensive.current = {32323232, "Orb of Alchemy"};
    if (merchant::TradeRates{}.discountedListing(expensive.current, 10, 1) != market::Price{29090909, "Orb of Alchemy"})
        throw std::runtime_error("large price discount overflow");
    expensive.current.amount = 2147483647;
    if (merchant::TradeRates{}.discountedListing(expensive.current, 1, 1)->amount != 2126008811)
        throw std::runtime_error("maximum price discount");
    if (merchant::fieldAmount("290 909") != 290909 || merchant::fieldAmount("290 90") ||
        merchant::fieldAmount("290 909 alch") || merchant::fieldAmount("1/4") != .25 ||
        merchant::fieldAmount("2,5") != 2.5 || merchant::fieldAmount("1 200.5") != 1200.5 ||
        merchant::fieldAmount("1/0") || merchant::fieldAmount("2.3.4"))
        throw std::runtime_error("full price field parsing");
    market::Lot snapshot;
    snapshot.name = "Legendary Rite";
    snapshot.base = "Irradiated Tablet";
    snapshot.rarity = 0;
    const auto tablet =
        merchant::copiedItem("Item Class: Tablet\\\r\nRarity: Rare\\\r\nLegendary Rite\\\r\nIrradiated "
                             "Tablet\\\r\n\\--------\\\r\n"
                             "Item Level: 80\\\r\n\\--------\\\r\n{ Implicit Modifier }\\\r\nAdds Irradiated "
                             "to a Map\\\r\n1 use remaining\\\r\n"
                             "\\--------\\\r\n{ Prefix Modifier \"Summoner's\" (Tier: 1) }\\\r\nMap contains "
                             "an additional Summoning Circle\\\r\n"
                             "\\--------\\\r\nCan be used in a personal Map Device to add modifiers to a "
                             "Map.\\\r\n\\--------\\\r\nNote: \\~b/o 300 chaos\\");
    if (!tablet || tablet->level != 80 || tablet->rarity != 2 ||
        tablet->price != market::Price{300, "Chaos Orb"} || !merchant::matchesCopiedLot(snapshot, *tablet))
        throw std::runtime_error("Legendary Rite with missing SDK rarity");
    snapshot.name = snapshot.base;
    if (!merchant::matchesCopiedLot(snapshot, *tablet))
        throw std::runtime_error("rare with only base in snapshot");
    auto magic = *tablet;
    magic.name = magic.base = "Bountiful Irradiated Tablet of Shrines";
    magic.rarity = 1;
    if (!merchant::matchesCopiedLot(snapshot, magic))
        throw std::runtime_error("magic affixes around base");
    magic.name = magic.base = "Bountiful Greater Irradiated Tablets";
    if (merchant::matchesCopiedLot(snapshot, magic))
        throw std::runtime_error("partial base match");
    snapshot.name = "LegendaryRite";
    if (!merchant::matchesCopiedLot(snapshot, *tablet) ||
        merchant::fullName(snapshot) != "Legendary Rite Irradiated Tablet")
        throw std::runtime_error("joined rare item name");
    snapshot.name = "Different Rite";
    if (merchant::matchesCopiedLot(snapshot, *tablet))
        throw std::runtime_error("different rare on the same base");
    snapshot.name = "Prism of Belief";
    snapshot.base = "Diamond";
    snapshot.rarity = 0;
    auto copied = snapshot;
    copied.rarity = 3;
    if (!merchant::matchesCopiedLot(snapshot, copied))
        throw std::runtime_error("unique with missing SDK rarity");
    copied.name = "From Nothing";
    if (merchant::matchesCopiedLot(snapshot, copied))
        throw std::runtime_error("different unique on the same base");
    copied.name = snapshot.name;
    copied.base = "Ruby";
    if (merchant::matchesCopiedLot(snapshot, copied))
        throw std::runtime_error("different base");
    copied.base = snapshot.base;
    snapshot.level = 80;
    copied.level = 81;
    if (merchant::matchesCopiedLot(snapshot, copied))
        throw std::runtime_error("different known item levels");
    const auto unknown = merchant::copiedItem("Item Class: Belts\nRarity: Unique\nHeavy "
                                              "Belt\n--------\nUnidentified\n--------\nNote: ~b/o 5 divine");
    market::Lot art;
    art.name = "Waistgate";
    art.base = "Heavy Belt";
    if (!unknown || !merchant::matchesCopiedLot(art, *unknown))
        throw std::runtime_error("unidentified unique named by art");
    auto identified = *unknown;
    identified.mods.clear();
    if (merchant::matchesCopiedLot(art, identified))
        throw std::runtime_error("identified unique accepted without a matching name");
    art.base = "Stellar Amulet";
    if (merchant::matchesCopiedLot(art, *unknown))
        throw std::runtime_error("unidentified incorrect base");
    auto apostrophe = *tablet;
    apostrophe.name = "The King's Law";
    auto variant = apostrophe;
    variant.name = "The King’s\xC2\xA0Law";
    if (!merchant::matchesCopiedLot(variant, apostrophe))
        throw std::runtime_error("typographic variant");
    merchant::Frame geometry;
    geometry.w = geometry.h = 12;
    geometry.grid = {20, 20, 600, 600};
    geometry.lots.push_back(art);
    geometry.itemRects.emplace(0, merchant::Rect{21, 22, 44, 41});
    geometry.addresses[0] = 10;
    auto edge = geometry;
    edge.lots[0].x = 10;
    edge.lots[0].y = 9;
    edge.lots[0].w = 2;
    edge.lots[0].h = 3;
    edge.listings.emplace();
    edge.itemRects[118] = {520, 470, 110, 150};
    const merchant::Rect panelClip{10, 10, 590, 590};
    std::set<std::pair<LONG, LONG>> points;
    for (int i = 0; i < 128; ++i) {
        const auto p = merchant::listingClickPoint(edge, edge.lots[0], panelClip, false);
        if (!p || p->x <= 520 || p->x >= 600 || p->y <= 470 || p->y >= 600)
            throw std::runtime_error("click outside clipped item at edge of tab");
        points.emplace(p->x, p->y);
    }
    edge.itemRects[118] = {470, 470, 50, 50};
    if (points.size() < 2 || merchant::listingClickPoint(edge, edge.lots[0], panelClip, false))
        throw std::runtime_error("clicks did not vary or accepted a neighbour");
    edge.itemRects[118] = {520, 470, 110, 150};
    auto& armour = edge.lots.front();
    armour.category = "Armours";
    const merchant::Rect topStrip{520, 470, 50, 17.5f};
    const auto first = merchant::listingClickPoint(edge, armour, panelClip, false);
    const auto retry = merchant::listingClickPoint(edge, armour, panelClip, true);
    if (!first || !retry || !topStrip.contains(float(first->x), float(first->y)) ||
        !topStrip.contains(float(retry->x), float(retry->y)) || first->x >= retry->x ||
        merchant::listingClickPoint(edge, armour, {520, 490, 50, 50}, false))
        throw std::runtime_error("armour click entered the socket area or did not change corners on retry");
    auto located = merchant::refreshRows({}, geometry);
    if (located.front().hoverPoint.x != 43 || located.front().hoverPoint.y != 42)
        throw std::runtime_error("SDK item bounds ignored");
    located.front().current = {21, "Exalted Orb"};
    located.front().checked = true;
    geometry.itemRects[0] = {220, 220, 48, 48};
    auto misplaced = merchant::refreshRows(located, geometry);
    if (misplaced.front().hoverPoint.x >= 220)
        throw std::runtime_error("SDK rectangle over a neighbour changed hover target");
    geometry.addresses[0] = 11;
    auto replaced = merchant::refreshRows(located, geometry);
    if (replaced.front().current.amount || replaced.front().checked)
        throw std::runtime_error("new entity inherited scanned row");
    geometry.listings.emplace();
    auto& listing = (*geometry.listings)[0];
    listing = {{300, "Chaos Orb"}, merchant::ListingLock::available};
    auto listedRows = merchant::refreshRows({}, geometry);
    if (listedRows.front().isLocked() || listedRows.front().current != listing.price)
        throw std::runtime_error("asking price missing on first snapshot");
    listedRows.front().checked = true;
    geometry.addresses[0] += 100;
    if (!merchant::refreshRows(listedRows, geometry).front().checked)
        throw std::runtime_error("SDK address change lost the selection");
    for (auto lock : {merchant::ListingLock::recentlyListed, merchant::ListingLock::reservedByBuyer,
                      merchant::ListingLock::locked}) {
        listing.lock = lock;
        auto locked = merchant::refreshRows(listedRows, geometry);
        merchant::loadIcons(nullptr, geometry, locked, false);
        if (locked.front().lock != lock || locked.front().checked || locked.front().current != listing.price)
            throw std::runtime_error("lock reason or asking price lost");
    }
    listing.lock = merchant::ListingLock::available;
    listing.price = {2, "Divine Orb"};
    auto changed = merchant::refreshRows(listedRows, geometry);
    if (changed.front().checked || changed.front().current != listing.price)
        throw std::runtime_error("changed listing kept the old selection");
    geometry.listings->clear();
    auto missingListing = merchant::refreshRows(listedRows, geometry);
    if (!missingListing.front().isLocked() || missingListing.front().checked ||
        missingListing.front().current.amount)
        throw std::runtime_error("missing listing reused a cached price or lock state");
    using namespace std::chrono_literals;
    HostAbi host{};
    host.size_bytes = sizeof host;
    host.get_ui_language = [](char* out, int32_t capacity, uint64_t* revision) {
        strcpy_s(out, capacity, fixture::uiCode.c_str());
        *revision = 1;
        return int32_t(fixture::uiCode.size());
    };
    host.overlay.set_wants_overlay_input = [](void*, int enable) { fixture::capturesInput = enable != 0; };
    host.game.get_game_window = []() { return fixture::game; };
    host.game.is_in_game = []() { return 1; };
    host.game.get_snapshot = [](SnapshotAbi* s) { s->area_change_counter = 1; };
    host.inventory.scan = [](int) { ++fixture::stamp; };
    host.read_inventory_snapshot = [](int id, InventoryAbi* inv, uint64_t* stamp, uint64_t* area,
                                      PsdkInventoryItemVisitorFn visitor, void* data) {
        if (id != (merchant::useListingSnapshots ? merchant::nativeTab : 10003))
            return 0;
        inv->inventory_id = id;
        inv->grid_valid = 1;
        inv->cell_size = 50;
        inv->total_boxes_x = inv->total_boxes_y = 12;
        inv->grid_screen_x = 15;
        inv->grid_screen_y = 160;
        *stamp = fixture::stamp;
        *area = 1;
        if (merchant::useListingSnapshots && merchant::emptyNativeTab)
            return 1;
        InventoryItemAbi i{};
        i.address = fixture::beltAddress;
        i.rarity = fixture::rareGear ? 2 : fixture::nativeAmulet ? 3 : 0;
        i.width = i.height = 1;
        i.path_addr = 1;
        i.base_type_name_addr = 2;
        i.unique_name_addr = 3;
        if (fixture::overlapItems)
            i.width = 2;
        i.screen_valid = 1;
        i.screen_x = 15;
        i.screen_y = 160;
        i.screen_w = i.screen_h = 50;
        visitor(&i, data);
        i.address = 2;
        i.rarity = 0;
        i.slot_x = 1;
        i.screen_x = 65;
        i.screen_valid = fixture::tabletBoundsReady;
        i.path_addr = 4;
        i.base_type_name_addr = 5;
        i.unique_name_addr = 6;
        if (fixture::crossbow) {
            i.width = 2;
            i.height = 3;
            i.item_level = 2;
            i.screen_w = 100;
            i.screen_h = 150;
        }
        visitor(&i, data);
        if (merchant::fullNativeTab) {
            for (int slot = 2; slot < 130; ++slot) {
                i.address = 1000 + slot;
                i.slot_x = slot % 12;
                i.slot_y = slot / 12;
                i.screen_x = 15.f + i.slot_x * 50.f;
                i.screen_y = 160.f + i.slot_y * 50.f;
                visitor(&i, data);
            }
        }
        return 1;
    };
    host.lookup_price_by_item = [](uintptr_t, PriceResultAbi* value, char* name, int32_t capacity) {
        strcpy_s(name, capacity, "Shared tablet price entry");
        value->found = 1;
        return 1;
    };
    host.lookup_price_icon = [](const char*, char* out, int32_t capacity) {
        strcpy_s(out, capacity, "wrong-shared.png");
        return 1;
    };
    host.memory.read_string = [](uintptr_t a, char* out, size_t cap) {
        static constexpr const char* names[] = {"",
                                                "Metadata/Items/Belts/HeavyBelt",
                                                "Heavy Belt",
                                                "Headhunter",
                                                "Metadata/Items/TowerAugment/GenericAugment",
                                                "Irradiated Tablet",
                                                "LegendaryRite",
                                                "additional_strength",
                                                "map_summoning_circle"};
        const char* text = fixture::rareGear && a == 1       ? fixture::rareGear->path
                           : fixture::rareGear && a == 2     ? fixture::rareGear->base
                           : fixture::rareGear && a == 3     ? fixture::rareGear->name
                           : fixture::nativeAmulet && a == 1 ? "Metadata/Items/Amulets/StellarAmulet"
                           : fixture::nativeAmulet && a == 2 ? "Stellar Amulet"
                           : fixture::nativeAmulet && a == 3 ? "Astramentis"
                           : fixture::crossbow && a == 4
                               ? "Metadata/Items/Weapons/TwoHandWeapons/Crossbows/Crossbow1"
                           : fixture::crossbow && a == 5    ? "Makeshift Crossbow"
                           : fixture::crossbow && a == 6    ? "Miracle Core"
                           : fixture::magicTablet && a == 5 ? "Ritual Tablet"
                           : fixture::magicTablet && a == 6 ? ""
                                                            : names[a];
        if (out)
            strcpy_s(out, cap, text);
        return strlen(text) + 1;
    };
    host.inventory.read_item_mods_summary = [](uintptr_t address, ItemModsSummaryAbi* out) {
        out->valid = 1;
        if (fixture::rareGear && address == fixture::beltAddress) {
            out->rarity = 2;
            out->is_identified = 1;
        }
        out->item_level = 80;
        return 1;
    };
    host.inventory.enumerate_item_mods_by_entity = [](uintptr_t address, PsdkModVisitorFn cb, void* data) {
        ModAbi mod{};
        mod.name_addr = address == 2 ? 8 : 7;
        mod.value0 = address == 2 ? 1.f : 39.f;
        cb(&mod, PSDK_MOD_KIND_EXPLICIT, data);
    };
    host.format_stat_description_lang = [](const char* key, float value, float, const char*, char* out,
                                           int32_t size) {
        if (!fixture::descriptionsReady)
            return -1;
        const bool strength = std::string_view(key) == "additional_strength";
        fixture::formattedItems |= strength ? 1 : 2;
        return snprintf(out, size,
                        strength ? "+%.0f to Strength" : "Map contains %.0f additional Summoning Circle",
                        value);
    };
    host.read_item_base_stats = [](uintptr_t, int32_t* values) {
        values[1] = 27;
        return 1;
    };
    PluginSDK::Context c{};
    c.Lang.Init(&host);
    c.Game.Init(&host.game, &host);
    c.Inventory.Init(&host.inventory, &host);
    host.ui_find_elements = [](uintptr_t root, const char* text, int kind, int depth, int visible,
                               uintptr_t* output, int limit) {
        if (visible && limit > 0 && root == 401 && kind == PSDK_UI_MATCH_STRING_ID && depth >= 2 &&
            !fixture::salesHistoryTitle.empty() && text == fixture::salesHistoryTitle) {
            output[0] = 404;
            return 1;
        }
        if (!fixture::popup || !visible || limit < 1 || std::string_view(text) != "Set Item Price" ||
            (fixture::closingWithoutBounds && fixture::closePolls == 6))
            return 0;
        output[0] = 42;
        return 1;
    };
    host.ui.read = [](uintptr_t n, UiElementAbi* out) {
        if ((!fixture::crossbow && !fixture::sdkDialogControls && fixture::sdkDialogLines.empty()) || !fixture::popup ||
            (n != 42 && n != 43))
            return 0;
        out->valid = out->is_visible = 1;
        out->parent_addr = n == 42 ? 43 : 0;
        return 1;
    };
    host.ui.compute_screen_rect = [](uintptr_t n, float* x, float* y, float* w, float* h) {
        if (fixture::sdkDialogControls && (n == 201 || n == 202 || n == 203 || n == 204)) {
            *x = n == 202 ? 700.f : 420.f;
            *y = n == 202 ? 669.f : n == 203 ? 806.f : n == 204 ? 841.f : 670.f;
            *w = n == 202 ? 102.f : 120.f;
            *h = 18.f;
            return 1;
        }
        if (fixture::sdkDialogControls || !fixture::sdkDialogLines.empty()) {
            if (n != 42 && n != 43 && (n < 101 || n >= 101 + fixture::sdkDialogLines.size()))
                return 0;
            *x = n == 43 ? 240.f : 480.f;
            *y = n == 43 ? 350.f : n == 42 ? 375.f : 507.f + 20.f * float(n - 101);
            *w = n == 43 ? 680.f : 200.f;
            *h = n == 43 ? 400.f : n == 42 ? 28.f : 18.f;
            return 1;
        }
        if (!fixture::crossbow || (n != 42 && n != 43))
            return 0;
        if (n == 42) {
            *x = 480;
            *y = 235;
            *w = 200;
            *h = 28;
        } else {
            *x = 240;
            *y = 210;
            *w = 680;
            *h = 540;
        }
        return 1;
    };
    host.ui.is_visible = [](uintptr_t n) {
        const bool control = fixture::sdkDialogControls &&
                             (n == 201 || (n == 202 && !fixture::hideListButton) ||
                              (fixture::menu && (n == 203 || n == 204)));
        return int(fixture::popup && (control || n == 43 ||
                                     (n >= 101 && n < 101 + fixture::sdkDialogLines.size())));
    };
    host.ui.enumerate_children = [](uintptr_t n, PsdkUiChildVisitorFn visit, void* data) {
        if (n == 43) {
            for (size_t i = fixture::sdkDialogLines.size(); i > 0; --i)
                visit(100 + i, int(i - 1), data);
            if (fixture::sdkDialogControls)
                for (uintptr_t control = 201; control <= 204; ++control)
                    visit(control, int(fixture::sdkDialogLines.size() + control - 201), data);
        }
    };
    host.ui.get_text = [](uintptr_t n, char* buffer, size_t capacity) -> size_t {
        std::string_view line;
        if (n >= 101 && n < 101 + fixture::sdkDialogLines.size())
            line = fixture::sdkDialogLines[n - 101];
        else if (fixture::sdkDialogControls && n >= 201 && n <= 204)
            line = n == 201 ? fixture::fieldCurrency.c_str()
                           : n == 202 ? "List Item" : n == 203 ? "Chaos Orb" : "Divine Orb";
        else
            return 0;
        if (buffer && capacity > line.size()) {
            memcpy(buffer, line.data(), line.size());
            buffer[line.size()] = '\0';
        }
        return line.size() + 1;
    };
    c.Ui.Init(&host.ui, &host);
    c.Prices.Init(&host.prices, &host);
    c.Overlay.Init(&host.overlay, &host, nullptr);
    merchant::Scanner iconScanner;
    iconScanner.request(c);
    auto merchantPanel = merchant::fixtureSeller(c);
    iconScanner.read(c, *merchantPanel);
    fixture::tabletBoundsReady = false;
    auto inventory = iconScanner.read(c, *merchantPanel);
    if (!inventory || inventory->lots.size() != 2 || inventory->iconPaths.contains(1))
        throw std::runtime_error("non-unique tablet used shared price art");
    fixture::tabletBoundsReady = true;
    fixture::overlapItems = true;
    const auto overlap = iconScanner.read(c, *merchantPanel);
    if (overlap)
        throw std::runtime_error("overlapping lots were accepted");
    fixture::overlapItems = false;
    const auto clearedOverlap = iconScanner.read(c, *merchantPanel);
    if (!clearedOverlap || clearedOverlap->lots.size() != 2)
        throw std::runtime_error("scanner did not recover after an overlap");
    ImGuiContext* g = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1800, 1200};
    ImGui::GetMainViewport()->PlatformHandleRaw = fixture::overlayWindow;
    unsigned char* pixels{};
    int w{}, h{};
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    Microsoft::WRL::ComPtr<ID3D11Device> graphics;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                                 &graphics, nullptr, nullptr)))
        throw std::runtime_error("D3D11 WARP device unavailable");
    c.D3DDevice = graphics.Get();
    merchant::IconRenderer gpuIcons;
    gpuIcons.setDevice(c.D3DDevice);
    auto renderArt = [&] {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({160, 180});
        ImGui::Begin("Art");
        gpuIcons.draw(ritual, "ritual", 44);
        ImGui::End();
        ImGui::Render();
        for (const auto& cmd : ImGui::FindWindowByName("Art")->DrawList->CmdBuffer) {
            if (cmd.ElemCount != 6 || cmd.TexRef._TexData || !cmd.TexRef._TexID)
                continue;
            return reinterpret_cast<ID3D11ShaderResourceView*>(cmd.GetTexID());
        }
        return static_cast<ID3D11ShaderResourceView*>(nullptr);
    };
    auto* view = renderArt();
    if (!view || view != renderArt())
        throw std::runtime_error("item art texture was missing or re-uploaded");
    Microsoft::WRL::ComPtr<ID3D11Resource> artResource;
    view->GetResource(&artResource);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    D3D11_TEXTURE2D_DESC desc{};
    if (FAILED(artResource.As(&texture)))
        throw std::runtime_error("item art is not a D3D texture");
    texture->GetDesc(&desc);
    if (desc.Width != 64 || desc.Height != 64 || desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM)
        throw std::runtime_error("incorrect item art resolution or channel format");
    const std::string example =
        "Item Class: Tablet\nRarity: Rare\nInterdimensional Salvation\nRitual Tablet\n--------\n"
        "{ Implicit Modifier }\nAdds Ritual Altars to a Map\n4 uses remaining\n--------\n{ Prefix Modifier "
        "}\n"
        "Map contains an additional Shrine\n--------\nCan be used in a personal Map Device.\n--------\nNote: "
        "~b/o 300 chaos";
    merchant::ShopRow card;
    const auto sample = merchant::copiedItem(example);
    if (!sample)
        throw std::runtime_error("tablet identity");
    card.description = "Adds Ritual Altars to a Map\n4 uses remaining\n\nMap contains an additional Shrine";
    card.lot = *sample;
    card.cardRarity = sample->rarity;
    card.cardClass = sample->category;
    card.copiedBase = sample->base;
    card.copiedName = sample->name;
    merchant::IconRenderer cardIcons;
    card.age = {42, 2, 1700000000, 1700086400};
    const std::vector<merchant::PriceEvent> cardPrices = {{1700086400, {270, "Chaos Orb"}},
                                                          {1700000000, {300, "Chaos Orb"}}};
    auto cardText = [&] {
        ImGui::NewFrame();
        ImGui::LogToBuffer();
        merchant::drawItemCard(card, cardIcons, true, cardPrices, 0, 1700172800);
        std::string result = g->LogBuffer.c_str();
        ImGui::LogFinish();
        ImGui::Render();
        return result;
    };
    if (cardText().find("Цена продажи") != std::string::npos)
        throw std::runtime_error("price before scanning");
    card.current = sample->price;
    card.grantedSkills = {{"Fireball", 17}};
    const auto rendered = cardText();
    for (const char* label :
         {"Interdimensional Salvation", "Ritual Tablet", "4 uses remaining", "an additional Shrine",
          "Цена продажи", "300×", "Сфера хаоса", "Даруемые умения", "Fireball · Ур. 17",
          "Наблюдается в лавке 2 д", "История цен", "270 Сфера хаоса"})
        if (rendered.find(label) == std::string::npos)
            throw std::runtime_error(std::string("missing item card section: ") + label);
    const auto priceFixture = merchant::fixturePricesDirectory();
    const auto livePrices =
        std::filesystem::temp_directory_path() /
        ("mr-league-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
    const auto snapshots = livePrices / "snapshots" / "ninja";
    std::filesystem::create_directories(snapshots);
    std::filesystem::copy_file(priceFixture / "config.json", livePrices / "config.json");
    std::filesystem::copy_file(priceFixture / "snapshots" / "ninja" / "test.json", snapshots / "test.json");
    auto writeRates = [&](double divine, double exalted) {
        using namespace winrt::Windows::Data::Json;
        merchant::JsonApartment apartment;
        const auto objects =
            winrt::get_activation_factory<IJsonObjectStatics>(L"Windows.Data.Json.JsonObject");
        const auto values = winrt::get_activation_factory<IJsonValueStatics>(L"Windows.Data.Json.JsonValue");
        auto json = objects.Parse(
            winrt::to_hstring(merchant::readJsonText(priceFixture / "snapshots" / "ninja" / "test.json")));
        json.SetNamedValue(L"divineInChaos", values.CreateNumberValue(divine));
        json.SetNamedValue(L"exaltedInChaos", values.CreateNumberValue(exalted));
        std::ofstream(snapshots / "test.json") << winrt::to_string(json.Stringify());
    };
    fixture::pricesOverride = livePrices;
    merchant::ShopController overlay;
    auto frame = [&] {
        ImGui::NewFrame();
        overlay.frame(c);
        ImGui::Render();
        std::this_thread::sleep_for(40ms);
    };
    auto overlayText = [&] {
        ImGui::NewFrame();
        ImGui::LogToBuffer();
        overlay.frame(c);
        std::string result = g->LogBuffer.c_str();
        ImGui::LogFinish();
        ImGui::Render();
        return result;
    };
    auto until = [&](auto predicate, const char* err) {
        for (int i = 0; i < 200; ++i) {
            frame();
            if (predicate())
                return;
        }
        const auto text = overlayText();
        throw std::runtime_error(std::string(err) + "\n" + text.substr(0, 1000) + "\n" +
                                 (text.size() > 1000 ? text.substr(text.size() - 600) : ""));
    };
    frame();
    auto* window = ImGui::FindWindowByName("Лавка Ange###MerchantLiveShop");
    if (!window || !window->Active)
        throw std::runtime_error("merchant opening did not show overlay");
    for (int i = 0; i < 30; ++i)
        frame();
    checkListingOrder();
    const auto anchor = window->Pos;
    if (anchor.x < 640 || anchor.y > 20 || window->Size.x != 630 ||
        anchor.y + window->Size.y > io.DisplaySize.y)
        throw std::runtime_error("merchant overlay is not anchored right of the tab");
    const auto onOpen = overlayText();
    if (onOpen.find("Legendary Rite Irradiated Tablet") == std::string::npos ||
        onOpen.find("300 Сфера хаоса") != std::string::npos || fixture::stamp <= 1 || fixture::copies ||
        fixture::opens || fixture::pointer.x != 10)
        throw std::runtime_error("opening must show full names without reading prices: " + onOpen);

    if (onOpen.find("Рекомендация:") == std::string::npos)
        throw std::runtime_error("no passive recommendation for unique named by Fixer");
    market::Lot collector;
    collector.rarity = 1;
    collector.name = collector.base = "Collector's Ritual Tablet";
    price_screen::Reading magicDialog{"Collector’s Ritual Tablet", "9", "Chaos Orb", "List Item", {}, {}};
    for (const char* title : {"Collectors Ritual Tablet", "Ritual Tablet", "Collector’ s Ritual Tablet"}) {
        magicDialog.item = title;
        if (!merchant::dialogCurrency(collector, magicDialog, false, "Ritual Tablet"))
            throw std::runtime_error("Collector's tablet dialog variants");
    }
    magicDialog.item = "Another Ritual Tablet";
    if (merchant::dialogCurrency(collector, magicDialog, false, "Ritual Tablet"))
        throw std::runtime_error("wrong affix was accepted");
    for (const auto& [name, base, title, path] : fixture::reportedGear) {
        market::Lot rare;
        rare.rarity = 2;
        rare.name = name;
        rare.base = base;
        price_screen::Reading text{title, "2", "Divine Orb", "List Item"};
        if (!merchant::dialogCurrency(rare, text, false, base, false, true) ||
            merchant::dialogCurrency(rare, text, false, base, false, false))
            throw std::runtime_error("OCR error in a rare item's base must require the same item");
        text.itemFromSdk = true;
        if (merchant::dialogCurrency(rare, text, false, base, false, true))
            throw std::runtime_error("OCR typo recovery accepted a different SDK title");
        text.item = std::string("Other Name ") + base;
        if (merchant::dialogCurrency(rare, text, false, base, false, true))
            throw std::runtime_error("different rare name on the same base was accepted");
    }
    checkCatalogDialogNames();
    {
        market::Lot rare;
        rare.rarity = 2;
        rare.name = rare.base = "Woven Cap";
        price_screen::Reading title{"Maelström Crown Woven Cap", {}, "Божественная сфера", "Выставить"};
        title.itemFromSdk = true;
        if (merchant::dialogCurrency(rare, title, true) ||
            merchant::dialogCurrency(rare, title, true, rare.base, false, true) != "Divine Orb")
            throw std::runtime_error("an SDK rare title without a snapshot name requires a verified slot");
        market::Lot clipboardLot = rare;
        rare.name = "Maelstrom Crown";
        clipboardLot.name = "<rgb(255,225,87)>{Maelström Crown}";
        if (!merchant::matchesCopiedLot(rare, clipboardLot))
            throw std::runtime_error("a clipboard title with markup and accents did not match");
        clipboardLot.name = "Another Crown";
        if (merchant::matchesCopiedLot(rare, clipboardLot))
            throw std::runtime_error("a different clipboard title matched the same base");
        bool known = false;
        if (merchant::canonicalCurrency("Совершенная сфера возвышения", &known) != "Perfect Exalted Orb" ||
            !known)
            throw std::runtime_error("the SDK declined a known localized currency tier");
    }
    for (int rarity : {0, 1, 2, 3}) {
        market::Lot hidden;
        hidden.rarity = rarity;
        hidden.name = "Astramentis";
        hidden.base = "Stellar Amulet";
        price_screen::Reading title{"Stellar Amulet", "700", "Divine Orb", "List Item", {}, {}};
        if (!merchant::dialogCurrency(hidden, title, false, hidden.base, true) ||
            merchant::dialogCurrency(hidden, title, false, hidden.base))
            throw std::runtime_error("a hidden name requires the verified unidentified base");
        for (const char* wrong : {"Solar Amulet", "Another Stellar Amulet"}) {
            title.item = wrong;
            if (merchant::dialogCurrency(hidden, title, false, hidden.base, true))
                throw std::runtime_error("accepted a different unidentified listing");
        }
    }
    const auto oldSize = window->Size;
    ImVec2 corner{window->Pos.x + oldSize.x - 3, window->Pos.y + oldSize.y - 3};
    io.AddMousePosEvent(corner.x, corner.y);
    frame();
    io.AddMouseButtonEvent(0, true);
    frame();
    io.AddMousePosEvent(corner.x + 75, corner.y + 55);
    frame();
    io.AddMouseButtonEvent(0, false);
    frame();
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    frame();
    if (window->Size.x < oldSize.x + 50 || window->Size.y < oldSize.y + 30)
        throw std::runtime_error("resize grip did not retain both dimensions");
    const auto beforeDrag = window->Pos;
    const ImVec2 title{beforeDrag.x + 45, beforeDrag.y + 7};
    io.AddMousePosEvent(title.x, title.y);
    frame();
    io.AddMouseButtonEvent(0, true);
    frame();
    io.AddMousePosEvent(title.x + 70, title.y + 82);
    frame();
    io.AddMouseButtonEvent(0, false);
    frame();
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    frame();
    const auto moved = window->Pos;
    if (moved.x < beforeDrag.x + 50 || moved.y < beforeDrag.y + 60)
        throw std::runtime_error("title bar did not move shop window");
    const auto shopTabId = ImHashStr("##merchantViews", 0, window->ID);
    const auto tableId = ImHashStr("LiveLots", 0, shopTabId);
    auto groupCheck = [&](bool unique) {
        return ImHashStr("###selectGroup", 0, ImHashStr(unique ? "uniques" : "otherItems", 0, tableId));
    };
    ImGuiWindow* controls{};
    for (auto* child : g->Windows)
        if (child->ParentWindow == window && child->ChildId == ImHashStr("repricing", 0, shopTabId))
            controls = child;
    if (!controls)
        throw std::runtime_error("missing repricing card");
    auto* table = ImGui::TableFindByID(tableId);
    if (!table)
        throw std::runtime_error("missing item table");
    const auto hoverPos = ImVec2(table->Columns[1].WorkMinX + 10,
                                 table->InnerRect.Min.y + ImGui::GetTextLineHeightWithSpacing() +
                                     ImGui::GetFrameHeight() + 2 * ImGui::GetStyle().CellPadding.y + 6);
    io.AddMousePosEvent(hoverPos.x, hoverPos.y);
    for (int i = 0; i < 40; ++i)
        frame();
    const auto fallbackCard = overlayText();
    if (fallbackCard.find("additional strength: 39") == std::string::npos ||
        fallbackCard.find("Базовое уклонение: 27") == std::string::npos)
        throw std::runtime_error("initial snapshot omitted properties while formatter was loading");
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    fixture::descriptionsReady = true;
    until([] { return fixture::formattedItems == 3; },
          "did not format both items independently of hover or scan");
    io.AddMousePosEvent(hoverPos.x, hoverPos.y);
    for (int i = 0; i < 40; ++i)
        frame();
    const auto readyCard = overlayText();
    if (readyCard.find("+39 to Strength") == std::string::npos ||
        readyCard.find("Цена продажи") != std::string::npos || fixture::copies || fixture::opens ||
        fixture::pointer.x != 10)
        throw std::runtime_error("pre-scan item details or price");
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    frame();
    auto scan = [&] {
        ImGui::ActivateItemByID(ImHashStr("Сканировать вкладку", 0, shopTabId));
        frame();
    };
    const auto start = window->DC.CursorStartPos;
    fixture::pointer = {LONG(start.x + 24), LONG(start.y + 2 * ImGui::GetFrameHeightWithSpacing() + 8)};
    io.AddMousePosEvent(float(fixture::pointer.x), float(fixture::pointer.y));
    frame();
    if (!fixture::capturesInput)
        throw std::runtime_error("hover did not request overlay input");
    fixture::foreground = fixture::overlayWindow;
    io.AddMouseButtonEvent(0, true);
    frame();
    fixture::foreground = nullptr;
    frame();
    fixture::foreground = fixture::overlayWindow;
    io.AddMouseButtonEvent(0, false);
    frame();
    if (fixture::capturesInput)
        throw std::runtime_error("scan button retained overlay input");
    until([] { return fixture::copies == 2; }, "single scan click did not copy both occupied slots");
    if (fixture::focusAttempts != 2)
        throw std::runtime_error("scan did not survive delayed game focus");
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    if (fixture::opens)
        throw std::runtime_error("scanning opened a listing");
    for (int i = 0; i < 8; ++i)
        frame();
    if (window->Pos.x != moved.x || window->Pos.y != moved.y)
        throw std::runtime_error("shop window lost drag position");
    if (overlayText().find("300 Сфера хаоса") == std::string::npos)
        throw std::runtime_error("rare tablet price missing after scan");
    if (overlayText().find("poe.ninja: 41.25") == std::string::npos ||
        overlayText().find("165 Сфера алхимии") == std::string::npos)
        throw std::runtime_error("missing Ninja offer in overlay");
    fixture::pointer = {LONG(window->Pos.x + 30), LONG(window->Pos.y + 30)};
    frame();
    if (!fixture::capturesInput)
        throw std::runtime_error("manual listing setup did not capture input");
    fixture::popup = true;
    fixture::foreground = fixture::overlayWindow;
    until([&] { return !window->Active && !fixture::capturesInput; },
          "manual Set Item Price covered by shop overlay");
    if (fixture::foreground != fixture::game)
        throw std::runtime_error("manual price field did not get focus back");
    for (int i = 0; i < 5; ++i)
        frame();
    if (!fixture::popup || fixture::copies != 2 || fixture::listClicks || fixture::edits)
        throw std::runtime_error("plugin interacted with a manual listing");
    fixture::popup = false;
    fixture::pointer = {10, 500};
    until([&] { return window->Active && overlayText().find("300 Сфера хаоса") != std::string::npos; },
          "manual dialog close lost overlay or prices");
    auto switchAway = [&] {
        fixture::foreground = reinterpret_cast<HWND>(45);
        frame();
        frame();
        if (window->Active || fixture::capturesInput)
            throw std::runtime_error("inactive shop captured input");
        fixture::foreground = fixture::game;
    };
    switchAway();
    until([&] { return overlayText().find("300 Сфера хаоса") != std::string::npos; },
          "Alt+Tab lost the known tablet price");
    if (fixture::copies != 2 || fixture::opens)
        throw std::runtime_error("returning focus initiated a listing action");
    io.AddMousePosEvent(hoverPos.x, hoverPos.y);
    for (int i = 0; i < 40; ++i)
        frame();
    if (overlayText().find("+39 to Strength") == std::string::npos)
        throw std::runtime_error("price scan displaced SDK item stats");
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    frame();
    int slot = 0;
    auto firstRow = ImHashData(&slot, sizeof slot, tableId);
    ImGui::ActivateItemByID(ImHashStr("##lot", 0, firstRow));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    until([] { return fixture::edits == 1; }, "selected price not edited");
    if (fixture::field != 290909 || fixture::listed != 323232)
        throw std::runtime_error("incorrect Headhunter discount or automatic posting");
    until([] { return fixture::listClicks == 1; }, "verified item was not posted automatically");
    auto* activity = ImGui::FindWindowByName("###MerchantActivity");
    if (window->Active || !activity || !activity->Active || fixture::capturesInput)
        throw std::runtime_error("listing overlay intercepted the price dialog");
    if (fixture::fieldCopies != 2 || !fixture::popup)
        throw std::runtime_error("full amount or delayed listing not checked");
    until([] { return fixture::copies == 4 && !fixture::popup; },
          "posted price was not copied for verification");
    for (int i = 0; i < 32; ++i)
        frame();
    if (fixture::edits != 1 || fixture::opens != 1 || fixture::listClicks != 1 || fixture::listed != 290909)
        throw std::runtime_error("unexpected listing or unchecked item queued");
    fixture::staleCopy = true;
    scan();
    until([] { return fixture::copies == 8; }, "scan continues after stale clipboard");
    for (int i = 0; i < 32; ++i)
        frame();
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    ImGui::ActivateItemByID(groupCheck(true));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    for (int i = 0; i < 28; ++i)
        frame();
    if (fixture::edits != 1 || fixture::opens != 1)
        throw std::runtime_error("stale clipboard enabled repricing");
    fixture::staleCopy = false;
    fixture::omitPrice = true;
    scan();
    until([] { return fixture::copies == 10; }, "items without buyout note");
    for (int i = 0; i < 20; ++i)
        frame();
    if (fixture::opens != 1)
        throw std::runtime_error("missing note triggered a listing click");
    fixture::omitPrice = false;
    fixture::wrongFirstCopy = true;
    const POINT beforeScan = fixture::pointer;
    scan();
    until([] { return fixture::copies == 13; }, "different item in the first slot interrupted scanning");
    until([&] { return fixture::pointer.x == beforeScan.x && fixture::pointer.y == beforeScan.y; },
          "scan did not finish and restore the cursor");
    if (fixture::opens != 1 || fixture::edits != 1)
        throw std::runtime_error("mismatch triggered a listing edit");
    fixture::wrongFirstCopy = false;
    fixture::tabletPrice = 300;
    fixture::tabletCurrency = "Chaos Orb";
    writeRates(90, 2);
    scan();
    until([] { return fixture::copies == 15; }, "rescan before price change");
    for (int i = 0; i < 8; ++i)
        frame();
    ImGui::ActivateItemByID(ImHashStr("##lot", 0, firstRow));
    frame();
    fixture::listed = 353232;
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    until([] { return fixture::copies == 16; }, "selected price not rechecked before editing");
    for (int i = 0; i < 20; ++i)
        frame();
    if (fixture::opens != 1 || fixture::edits != 1 || fixture::copies != 16)
        throw std::runtime_error("changed listing was edited");
    fixture::ignoreListing = true;
    fixture::allowTablet = true;
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    ImGui::ActivateItemByID(groupCheck(true));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    until([] { return fixture::listClicks == 2; }, "second listing attempt was not submitted");
    until([] { return fixture::listClicks == 3 && fixture::copies == 20 && !fixture::popup; },
          "blocked listing did not advance to whole Divine listing");
    for (int i = 0; i < 8; ++i)
        frame();
    if (fixture::listed != 353232 || fixture::tabletCurrency != "Divine Orb" || fixture::tabletPrice != 3)
        throw std::runtime_error("incorrect posted whole Divine price");
    fixture::ignoreListing = false;
    fixture::tabletPrice = 4852;
    fixture::tabletCurrency = "Exalted Orb";
    writeRates(200, .031548);
    scan();
    until([] { return fixture::copies == 22; }, "rescan for Chaos listing");
    for (int i = 0; i < 8; ++i)
        frame();
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    ImGui::ActivateItemByID(groupCheck(true));
    frame();
    fixture::lockedFirst = true;
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    until([] { return fixture::listClicks == 4 && fixture::copies == 24 && !fixture::popup; },
          "reserved listing did not advance to Chaos listing");
    for (int i = 0; i < 8; ++i)
        frame();
    if (fixture::listed != 353232 || fixture::tabletCurrency != "Chaos Orb" || fixture::tabletPrice != 137 ||
        fixture::opens != 4)
        throw std::runtime_error("reserved listing was opened or wrong Chaos price posted");
    const auto reservedTint = ImGui::GetColorU32(ImVec4(.85f, .20f, .22f, .16f));
    const auto& vertices = table->InnerWindow->DrawList->VtxBuffer;
    if (std::none_of(vertices.begin(), vertices.end(),
                     [&](const ImDrawVert& v) { return v.col == reservedTint; }))
        throw std::runtime_error("reserved lot missing row tint");
    fixture::lockedFirst = false;
    switchAway();
    fixture::beltAddress += 100;
    until([&] { return overlayText().find("137 Сфера хаоса") != std::string::npos; },
          "another unchanged lot lost its price");
    if (fixture::copies != 24)
        throw std::runtime_error("replacement in same slot inherited a price");
    fixture::shop = false;
    until([&] { return !window->Active; }, "merchant close left overlay visible");
    fixture::shop = true;
    until([&] { return window->Active; }, "merchant reopened");
    for (int i = 0; i < 25; ++i)
        frame();
    const auto reopened = overlayText();
    if (fixture::copies != 24 || reopened.find("Legendary Rite Irradiated Tablet") == std::string::npos ||
        reopened.find("270 Сфера хаоса") != std::string::npos)
        throw std::runtime_error("reopening must preview only the current inventory");
    fixture::pointer = {LONG(start.x + 24), LONG(start.y + 5)};
    frame();
    if (!fixture::capturesInput)
        throw std::runtime_error("reopened overlay did not take mouse input");
    fixture::foreground = fixture::overlayWindow;
    fixture::pointer = {10, 500};
    frame();
    if (fixture::capturesInput || fixture::foreground != fixture::game)
        throw std::runtime_error("leaving the overlay retained focus");
    fixture::tabletPrice = 303;
    writeRates(100, .03083);
    fixture::unidentifiedFirst = true;
    fixture::wrongFirstCopy = true;
    const int beforeRetry = fixture::copies;
    scan();
    until([&] { return fixture::copies == beforeRetry + 1; }, "first copy before retry");
    fixture::wrongFirstCopy = false;
    until([&] { return fixture::copies == beforeRetry + 3; }, "recover delayed clipboard mismatch");
    for (int i = 0; i < 8; ++i)
        frame();
    if (overlayText().find("Цены: 2 из 2") == std::string::npos)
        throw std::runtime_error("valid retry lost");
    const auto oldListed = fixture::listed;
    ImGui::ActivateItemByID(ImHashStr("##lot", 0, firstRow));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    until([&] { return fixture::listed == (int64_t(oldListed) * 9 + 5) / 10 && !fixture::popup; },
          "verify unidentified lot with art name in price dialog");
    until([&] { return overlayText().find("Новая цена лота проверена.") != std::string::npos; },
          "last single-lot verification");
    fixture::recreateAfterListing = true;
    fixture::closingWithoutBounds = true;
    const int batchClicks = fixture::listClicks;
    const auto batchStart = std::chrono::steady_clock::now();
    auto setSlider = [&](const char* label, ImGuiID parent, const char* value) {
        ImGui::ActivateItemByID(ImHashStr(label, 0, parent));
        g->NavNextActivateFlags = ImGuiActivateFlags_PreferInput;
        frame();
        io.AddInputCharactersUTF8(value);
        frame();
        io.AddKeyEvent(ImGuiKey_Enter, true);
        frame();
        io.AddKeyEvent(ImGuiKey_Enter, false);
        frame();
    };
    auto setDiscount = [&](const char* value) { setSlider("##discount", controls->ID, value); };
    setDiscount("0");
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    const auto opensBeforeZero = fixture::opens;
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    if (fixture::opens != opensBeforeZero || !window->Active)
        throw std::runtime_error("zero discount started repricing");
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    setDiscount("20");
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    ImGui::ActivateItemByID(groupCheck(true));
    frame();
    if (overlayText().find("2 Божественная сфера") == std::string::npos)
        throw std::runtime_error("303 Chaos with a 20 percent discount did not preview 2 Divine");
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    until(
        [&] {
            return fixture::listClicks == batchClicks + 2 && fixture::tabletPrice == 2 &&
                   fixture::tabletCurrency == "Divine Orb" &&
                   overlayText().find("Новая цена лота проверена.") != std::string::npos;
        },
        "second selected lot after missing dialog bounds, delayed verification and new address");
    fixture::closingWithoutBounds = false;
    setDiscount("10");
    std::printf("Two verified lots: %lld ms\n",
                (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - batchStart)
                    .count());
    fixture::recreateAfterListing = false;
    ImGui::ActivateItemByID(ImHashStr("###suggested", 0, firstRow));
    frame();
    until(
        [&] {
            return fixture::listed == 165 && fixture::listClicks == batchClicks + 3 &&
                   overlayText().find("Новая цена лота проверена.") != std::string::npos;
        },
        "explicit Ninja recommendation was not applied");
    fixture::notesAfterListing = 2;
    fixture::recreateAfterListing = true;
    const auto clicksBeforeUnconfirmed = fixture::listClicks;
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    ImGui::ActivateItemByID(groupCheck(true));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    until(
        [&] {
            return fixture::listClicks == clicksBeforeUnconfirmed + 2 && fixture::tabletPrice == 1 &&
                   fixture::tabletCurrency == "Divine Orb" &&
                   overlayText().find("Новая цена лота проверена.") != std::string::npos;
        },
        "unconfirmed first lot blocked next selected lot");
    if (overlayText().find("Новая цена не подтверждена") == std::string::npos)
        throw std::runtime_error("unconfirmed lot was reported as verified");
    fixture::wrong = true;
    fixture::recreateAfterListing = false;
    const auto priorCopies = fixture::copies;
    const auto priorClicks = fixture::listClicks;
    const auto priorOpens = fixture::opens;
    const auto originalBelt = fixture::listed;
    scan();
    until(
        [&] {
            return fixture::copies == priorCopies + 2 &&
                   overlayText().find("Цены: 2 из 2") != std::string::npos;
        },
        "prepare unreadable price dialog");
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    ImGui::ActivateItemByID(groupCheck(true));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    until(
        [&] {
            return fixture::listClicks == priorClicks + 1 &&
                   overlayText().find("Новая цена лота проверена.") != std::string::npos;
        },
        "unreadable price dialog blocked next selected lot");
    if (fixture::opens != priorOpens + 2 || fixture::popup || fixture::listed != originalBelt ||
        fixture::tabletPrice != 90 || fixture::tabletCurrency != "Chaos Orb" ||
        overlayText().find("Wrong name") == std::string::npos)
        throw std::runtime_error("unverified lot was posted or skip reason lost");
    fixture::wrong = false;
    fixture::badAmountOcr = true;
    fixture::listed = 300;
    const auto afterBatch = fixture::copies;
    scan();
    until(
        [&] {
            return fixture::copies == afterBatch + 2 &&
                   overlayText().find("Цены: 2 из 2") != std::string::npos;
        },
        "prepare unique group");
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    if (overlayText().find("По рекомендации") != std::string::npos)
        throw std::runtime_error("select all included a unique");
    ImGui::ActivateItemByID(groupCheck(true));
    frame();
    if (overlayText().find("Уники: снизить на %") != std::string::npos)
        throw std::runtime_error("duplicate unique discount action");
    const int onlyUniqueClicks = fixture::listClicks, unchangedTablet = fixture::tabletPrice;
    ImGui::ActivateItemByID(ImHashStr("По рекомендации", 0, controls->ID));
    frame();
    until(
        [&] {
            return fixture::listed == 165 && fixture::listClicks == onlyUniqueClicks + 1 &&
                   overlayText().find("Подтверждено 1 из 1") != std::string::npos;
        },
        "bulk unique recommendation and fallback verification");
    if (fixture::tabletPrice != unchangedTablet ||
        overlayText().find("300 Сфера алхимии → 165 Сфера алхимии") == std::string::npos)
        throw std::runtime_error("unique recommendation changed an ordinary item or lost its report");
    if (overlayText().find("Остальные предметы (1/1)") != std::string::npos) {
        ImGui::ActivateItemByID(groupCheck(false));
        frame();
    }
    ImGui::ActivateItemByID(groupCheck(true));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    until(
        [&] {
            return fixture::listed == 149 && fixture::listClicks == onlyUniqueClicks + 2 &&
                   overlayText().find("Подтверждено 1 из 1") != std::string::npos;
        },
        "bulk unique discount");
    if (fixture::tabletPrice != unchangedTablet)
        throw std::runtime_error("unique discount changed an ordinary item");
    const auto opensBeforeReplacement = fixture::opens;
    ImGui::ActivateItemByID(groupCheck(true));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    ++fixture::beltAddress;
    until([&] { return overlayText().find("предмет в этой ячейке заменён") != std::string::npos; },
          "replaced item was kept in the repricing queue");
    if (fixture::opens != opensBeforeReplacement || fixture::listed != 149)
        throw std::runtime_error("opened or repriced an identical replacement");
    fixture::magicTablet = true;
    fixture::badAmountOcr = false;
    const auto oldCopies = fixture::copies, oldClicks = fixture::listClicks;
    scan();
    until(
        [&] {
            return fixture::copies >= oldCopies + 2 &&
                   overlayText().find("Collector's Ritual Tablet") != std::string::npos &&
                   overlayText().find("Цены: 2 из 2") != std::string::npos;
        },
        "recognize magic tablet in stash");
    if (overlayText().find("Остальные предметы (1/1)") == std::string::npos) {
        ImGui::ActivateItemByID(groupCheck(false));
        frame();
    }
    fixture::ignoreNextEdit = true;
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    until(
        [&] {
            return fixture::listClicks == oldClicks + 1 && fixture::tabletPrice == 81 &&
                   fixture::tabletCurrency == "Chaos Orb" &&
                   overlayText().find("Подтверждено 1 из 1") != std::string::npos;
        },
        "magic tablet with base-only price dialog and missed first edit");
    fixture::crossbow = true;
    fixture::magicTablet = false;
    fixture::badAmountOcr = true;
    fixture::tabletPrice = 10800;
    fixture::tabletCurrency = "Orb of Alchemy";
    const auto oldClickCount = fixture::listClicks;
    scan();
    until(
        [&] {
            return overlayText().find("10800 Сфера алхимии") != std::string::npos &&
                   overlayText().find("Цены: 2 из 2") != std::string::npos;
        },
        "read Miracle Core price");
    if (overlayText().find("Остальные предметы (1/1)") == std::string::npos) {
        ImGui::ActivateItemByID(groupCheck(false));
        frame();
    }
    fixture::missNextOpen = true;
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    until(
        [&] {
            return fixture::listClicks == oldClickCount + 1 && fixture::tabletPrice == 9720 &&
                   overlayText().find("Подтверждено 1 из 1") != std::string::npos;
        },
        "Miracle Core: retry missed click and list 10800 to 9720");
    const merchant::Rect bowTopStrip{65, 160, 50, 17.5f};
    if (!fixture::readGroupedPrice ||
        !bowTopStrip.contains(float(fixture::missedOpenPoint.x), float(fixture::missedOpenPoint.y)) ||
        !bowTopStrip.contains(float(fixture::openedCrossbowAt.x), float(fixture::openedCrossbowAt.y)) ||
        fixture::missedOpenPoint.x >= fixture::openedCrossbowAt.x)
        throw std::runtime_error("did not verify grouped price and retry on the opposite side of the top strip");
    fixture::uiCode = "en";
    const auto englishReport = overlayText();
    if (englishReport.find("9720 Orb of Alchemy") == englishReport.npos ||
        englishReport.find("Confirmed 1 of 1") == englishReport.npos ||
        englishReport.find("Сфера алхимии") != englishReport.npos)
        throw std::runtime_error("language switch lost or mixed the existing price report");
    fixture::uiCode = "ru";
    overlayText();
    fixture::crossbow = false;
    ImGui::ActivateItemByID(ImHashStr("###shopExclusions", 0, shopTabId));
    frame();
    frame();
    if (overlayText().find("Только исключённые") == std::string::npos ||
        overlayText().find("Снизить цену выбранных") != std::string::npos)
        throw std::runtime_error("blacklist did not occupy its own overlay tab");
    ImGui::ActivateItemByID(ImHashStr("###shopLots", 0, shopTabId));
    frame();
    frame();
    if (overlayText().find("9720 Сфера алхимии") == std::string::npos)
        throw std::runtime_error("switching tabs lost posted price");
    const auto settingsDir =
        std::filesystem::temp_directory_path() / ("mr-exclusions-" + std::to_string(GetCurrentProcessId()));
    std::filesystem::create_directories(settingsDir);
    overlay.loadSettings(settingsDir);
    if (overlayText().find("Максимум Exalted за лот") != std::string::npos ||
        overlayText().find("Настройки") != std::string::npos)
        throw std::runtime_error("retired currency limit controls in the overlay");
    ImVec2 settingsSize{900, 730};
    auto settingsFrame = [&] {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize(settingsSize);
        ImGui::Begin("Blacklist test");
        ImGui::LogToBuffer();
        overlay.drawBlacklist(c);
        std::string result = g->LogBuffer.c_str();
        ImGui::LogFinish();
        ImGui::End();
        ImGui::Render();
        return result;
    };
    settingsFrame();
    auto* settings = ImGui::FindWindowByName("Blacklist test");
    const auto ranked = settingsFrame();
    const auto choiceTable = ImHashStr("##uniqueNames", 0, settings->ID);
    auto* layout = ImGui::TableFindByID(choiceTable);
    if (!layout || layout->ColumnsCount != 4 || layout->InnerRect.GetHeight() < 450)
        throw std::runtime_error("wide catalog layout");
    auto usableWidth = [&](int column) {
        return layout->Columns[column].WorkMaxX - layout->Columns[column].WorkMinX;
    };
    if (usableWidth(2) < ImGui::CalcTextSize("Украшения и пояса").x ||
        usableWidth(3) < ImGui::CalcTextSize("20 хаос – 1 бож.").x ||
        layout->Columns[3].WorkMinX - layout->Columns[2].WorkMaxX < ImGui::GetStyle().CellPadding.x)
        throw std::runtime_error("category or price does not fit its column");
    settingsSize = {350, 400};
    settingsFrame();
    settingsFrame();
    layout = ImGui::TableFindByID(choiceTable);
    if (!layout || layout->ColumnsCount != 3 || layout->InnerRect.GetWidth() > 350)
        throw std::runtime_error("narrow catalog layout");
    settingsSize = {540, 380};
    settingsFrame();
    if (ranked.find("Великий образ") >= ranked.find("Охотник за головами") ||
        ranked.find("Охотник за головами") >= ranked.find("Красный клюв") ||
        ranked.find("Красный клюв") == ranked.npos || ranked.find("20 хаос – 1 бож.") == ranked.npos ||
        ranked.find("41.25") == ranked.npos || merchant::inventoryUniques().at("redbeak").tile < 0)
        throw std::runtime_error("missing price, variant range, item art or descending order in blacklist");
    auto chooseCategory = [&](const char* label) {
        ImGui::ActivateItemByID(ImHashStr("##uniqueCategory", 0, settings->ID));
        settingsFrame();
        auto* combo = ImGui::FindWindowByName("##Combo_00");
        if (!combo || !combo->Active)
            throw std::runtime_error("missing category menu");
        ImGui::ActivateItemByID(ImHashStr(label, 0, combo->ID));
        settingsFrame();
    };
    settingsSize = {900, 730};
    chooseCategory("Плитки и карты");
    const auto maps = settingsFrame();
    const auto firstMap = maps.find("Плитки и карты");
    if (firstMap == maps.npos || maps.find("Плитки и карты", firstMap + 1) == maps.npos)
        throw std::runtime_error("missing tile category in filter or catalog rows");
    chooseCategory("Самоцветы");
    const auto jewels = settingsFrame();
    if (jewels.find("Великий образ") == jewels.npos || jewels.find("Охотник за головами") != jewels.npos)
        throw std::runtime_error("blacklist category did not filter the results");
    chooseCategory("Все категории");
    ImGui::ActivateItemByID(ImHashStr("##uniqueSearch", 0, settings->ID));
    settingsFrame();
    io.AddInputCharactersUTF8("оХоТнИк за ГоЛоВаМи");
    settingsFrame();
    const auto headhunter = ImHashStr("##exclude", 0, ImHashStr("headhunter", 0, choiceTable));
    auto* choices = ImGui::TableFindByID(choiceTable);
    if (!choices || settingsFrame().find("Охотник за головами") == std::string::npos ||
        settingsFrame().find("Красный клюв") != std::string::npos)
        throw std::runtime_error("Russian case insensitive search did not return Headhunter");
    io.AddMousePosEvent(choices->Columns[1].WorkMinX + 10,
                        choices->InnerRect.Min.y + ImGui::GetFrameHeight() + 12);
    std::string tooltip;
    for (int i = 0; i < 60; ++i)
        tooltip = settingsFrame();
    if (tooltip.find("Справочные характеристики") == tooltip.npos ||
        tooltip.find("к максимуму здоровья") == tooltip.npos || tooltip.find("Дух человека") == tooltip.npos)
        throw std::runtime_error("catalog hover omitted stats or lore");
    fixture::uiCode = "en";
    overlay.syncLanguage(c);
    for (int i = 0; i < 60; ++i)
        tooltip = settingsFrame();
    if (tooltip.find("Headhunter") == tooltip.npos || tooltip.find("maximum Life") == tooltip.npos ||
        tooltip.find("A man's soul") == tooltip.npos || tooltip.find("Охотник за головами") != tooltip.npos)
        throw std::runtime_error("English tooltip or bilingual search failed");
    fixture::uiCode = "ru";
    overlay.syncLanguage(c);
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    settingsFrame();
    ImGui::ActivateItemByID(headhunter);
    settingsFrame();
    std::ifstream saved(settingsDir / "recommendation-blacklist.txt");
    std::string stored;
    std::getline(saved, stored);
    saved.close();
    if (stored != "headhunter")
        throw std::runtime_error("checkbox did not persist canonical unique name");
    overlay.loadSettings(settingsDir);
    if (overlayText().find("poe.ninja: 41.25") != std::string::npos)
        throw std::runtime_error("blocked unique still has advice");
    ImGui::ActivateItemByID(headhunter);
    settingsFrame();
    std::ifstream cleared(settingsDir / "recommendation-blacklist.txt");
    if (std::getline(cleared, stored))
        throw std::runtime_error("could not remove saved exception");
    cleared.close();
    std::filesystem::remove(settingsDir / "recommendation-blacklist.txt");
    writeRates(100, .025);
    fixture::tabletCurrency = "Chaos Orb";
    fixture::tabletPrice = 6;
    scan();
    until(
        [&] {
            return overlayText().find("6 Сфера хаоса") != std::string::npos &&
                   overlayText().find("Цены: 2 из 2") != std::string::npos;
        },
        "prepare fractional Chaos lot");
    setDiscount("45");
    if (overlayText().find("Остальные предметы (1/1)") == std::string::npos) {
        ImGui::ActivateItemByID(groupCheck(false));
        frame();
    }
    if (overlayText().find("3 Сфера хаоса") == std::string::npos)
        throw std::runtime_error("3.3 Chaos did not preview 3 Chaos");
    const auto clicksBeforeChaos = fixture::listClicks;
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    until(
        [&] {
            return fixture::listClicks == clicksBeforeChaos + 1 && fixture::tabletPrice == 3 &&
                   fixture::tabletCurrency == "Chaos Orb" &&
                   overlayText().find("Подтверждено 1 из 1") != std::string::npos;
        },
        "submitted price must match the Chaos preview");
    setDiscount("80");
    if (overlayText().find("Остальные предметы (1/1)") == std::string::npos) {
        ImGui::ActivateItemByID(groupCheck(false));
        frame();
    }
    if (overlayText().find("24 Сфера возвышения") == std::string::npos)
        throw std::runtime_error("0.6 Chaos did not preview 24 Exalted");
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    until(
        [&] {
            return fixture::listClicks == clicksBeforeChaos + 2 && fixture::tabletPrice == 24 &&
                   fixture::tabletCurrency == "Exalted Orb" &&
                   overlayText().find("Подтверждено 1 из 1") != std::string::npos;
        },
        "submitted price must match the Exalted preview");
    setDiscount("10");
    fixture::listed = 300;
    fixture::emptyAmountOcr = true;
    fixture::missNextFieldCopy = true;
    scan();
    until(
        [&] {
            return overlayText().find("300 Сфера алхимии") != std::string::npos &&
                   overlayText().find("Цены: 2 из 2") != std::string::npos;
        },
        "prepare pending recommendation for league change");
    const auto originalClicks = fixture::listClicks, originalEdits = fixture::edits,
               oldFieldCopies = fixture::fieldCopies;
    ImGui::ActivateItemByID(ImHashStr("###suggested", 0, firstRow));
    until([&] { return fixture::edits > originalEdits; }, "prepare recommendation before List Item");
    if (fixture::fieldCopies <= oldFieldCopies)
        throw std::runtime_error("empty OCR allowed an edit without checking the original amount");
    const auto scoutDir = livePrices / "snapshots" / "scout";
    std::filesystem::create_directories(scoutDir);
    std::ofstream(livePrices / "config.json")
        << R"({"source":"scout","league":"test","leagueValue":"Test League"})";
    until(
        [&] {
            return !fixture::popup &&
                   overlayText().find("изменился источник цен или лига") != std::string::npos;
        },
        "old source recommendation submitted");
    if (fixture::listClicks != originalClicks || fixture::listed != 300 ||
        overlayText().find("poe.ninja:") != std::string::npos ||
        !merchant::MarketPrices::load(livePrices).items.empty())
        throw std::runtime_error("missing Scout snapshot used Ninja prices");
    std::filesystem::copy_file(snapshots / "test.json", scoutDir / "test.json");
    if (!merchant::MarketPrices::load(livePrices).items.empty())
        throw std::runtime_error("accepted a snapshot from another source");
    std::ofstream(scoutDir / "test.json")
        << R"({"source":"poe2scout","league":"Test League","divineInChaos":80,"exaltedInChaos":0.05,"items":{"headhunter heavy belt":{"basetype":"heavy belt","category":"accessory","chaos":24.5},"orb of alchemy":{"category":"currency","chaos":0.25}}})";
    until(
        [&] {
            auto text = overlayText();
            return text.find("poe2scout: 24.5") != text.npos && text.find("98 Сфера алхимии") != text.npos;
        },
        "shop did not use Scout prices after a source-only change");
    if (overlayText().find("Test League · poe2scout") == std::string::npos)
        throw std::runtime_error("selected source missing from listings");
    settingsFrame();
    const auto scoutCatalog = settingsFrame();
    const auto scoutRates = merchant::MarketPrices::load(livePrices).tradeRates();
    if (scoutCatalog.find("24.5 хаос") == scoutCatalog.npos ||
        scoutCatalog.find("41.25") != scoutCatalog.npos || scoutRates.divine != 80 ||
        scoutRates.exalted != .05)
        throw std::runtime_error("Scout catalog or exchange rates did not follow Fixer");
    std::filesystem::copy_file(priceFixture / "config.json", livePrices / "config.json",
                               std::filesystem::copy_options::overwrite_existing);
    until([&] { return overlayText().find("poe.ninja: 41.25") != std::string::npos; },
          "switching back did not restore Ninja");
    const auto beforeLeagueChange = fixture::edits;
    ImGui::ActivateItemByID(ImHashStr("###suggested", 0, firstRow));
    until([&] { return fixture::edits > beforeLeagueChange; },
          "prepare pending recommendation for league-only change");
    std::ofstream(livePrices / "config.json") << R"({"league":"second","leagueValue":"Second League"})";
    until(
        [&] {
            return !fixture::popup &&
                   overlayText().find("изменился источник цен или лига") != std::string::npos;
        },
        "old league recommendation submitted");
    if (fixture::listClicks != originalClicks || fixture::listed != 300)
        throw std::runtime_error("previous league price was posted");
    if (overlayText().find("Second League") == std::string::npos)
        throw std::runtime_error("new league missing from listings");
    settingsFrame();
    auto missing = settingsFrame();
    if (merchant::MarketPrices::configured(livePrices).league != "Second League" ||
        missing.find("Охотник за головами") == missing.npos || missing.find("Нет оценки") == missing.npos ||
        missing.find("41.25") != missing.npos)
        throw std::runtime_error("old price survived before the new league snapshot arrived");
    std::filesystem::copy_file(snapshots / "test.json", snapshots / "second.json");
    if (!merchant::MarketPrices::load(livePrices).items.empty())
        throw std::runtime_error("accepted a snapshot from another league");
    std::ofstream(snapshots / "second.json")
        << R"({"source":"poe.ninja","league":"Second League","divineInChaos":100,"items":{"headhunter heavy belt":{"basetype":"heavy belt","category":"accessory","chaos":67}}})";
    until([&] { return settingsFrame().find("67 хаос") != std::string::npos; },
          "new league snapshot did not load");
    std::filesystem::copy_file(priceFixture / "config.json", livePrices / "config.json",
                               std::filesystem::copy_options::overwrite_existing);
    until(
        [&] {
            auto text = settingsFrame();
            return text.find("41.25") != text.npos && text.find("67 хаос") == text.npos;
        },
        "switching back did not restore the league prices");
    fixture::shop = false;
    until([&] { return !window->Active; }, "close before testing listing snapshots");
    fixture::shop = true;
    fixture::tabletBoundsReady = true;
    merchant::useListingSnapshots = true;
    host.read_item_listing = [](uintptr_t address, ItemListingAbi* out, char*, int32_t) -> int32_t {
        if (address != fixture::beltAddress && address != 2 &&
            !(merchant::fullNativeTab && address >= 1002 && address < 1130))
            return -1;
        const bool belt = address == fixture::beltAddress;
        out->flags = PSDK_LISTING_HAS_NOTE | PSDK_LISTING_HAS_PRICE;
        if (belt &&
            (fixture::lockedFirst || (merchant::lockInDialog && fixture::popup && !fixture::secondSlot)))
            out->flags |= PSDK_LISTING_SECURED | PSDK_LISTING_LOCKED;
        out->amount = belt ? fixture::listed : fixture::tabletPrice;
        out->price_kind = PSDK_LISTING_PRICE_BO;
        if (fixture::nativeAmulet && !belt) {
            if (fixture::popup)
                ++fixture::unrelatedListingReads;
            else
                ++fixture::idleAmuletReads;
        }
        strcpy_s(out->currency, belt ? fixture::beltCurrency.c_str() : fixture::tabletCurrency.c_str());
        return 1;
    };
    fixture::listed = 300;
    fixture::tabletPrice = 200;
    fixture::tabletCurrency = "Orb of Alchemy";
    fixture::lockedFirst = true;
    fixture::badAmountOcr = fixture::emptyAmountOcr = false;
    const auto copiesBeforeListings = fixture::copies;
    const auto clicksBeforeListings = fixture::listClicks;
    until(
        [&] {
            const auto text = overlayText();
            return text.find("Зарезервирован покупателем") != text.npos &&
                   text.find("200 Сфера алхимии") != text.npos &&
                   text.find("300 Сфера алхимии") != text.npos &&
                   text.find("Сканировать вкладку") == text.npos;
        },
        "prices and buyer lock were not shown on opening");
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    const auto clicksBeforeHistory = fixture::listClicks;
    const auto pointerBeforeHistory = fixture::pointer;
    for (const char* historyTitle : {"Sales History", "История продаж"}) {
        if (std::string_view(historyTitle) == "История продаж") {
            fixture::pointer = {LONG(window->Pos.x + 30), LONG(window->Pos.y + 30)};
            frame();
            if (!fixture::capturesInput)
                throw std::runtime_error("history test did not acquire overlay input");
            fixture::foreground = fixture::overlayWindow;
        }
        fixture::salesHistoryTitle = historyTitle;
        until([&] { return !window->Active && !fixture::capturesInput; },
              "sales history did not hide the overlay and release input");
        if (fixture::foreground != fixture::game)
            throw std::runtime_error("sales history did not return focus to the game");
        fixture::pointer = pointerBeforeHistory;
        fixture::salesHistoryTitle.clear();
        until(
            [&] {
                const auto text = overlayText();
                return window->Active && text.find("Остальные предметы (1/1)") != text.npos &&
                       text.find("200 Сфера алхимии") != text.npos;
            },
            "closing sales history lost the selected listing or its asking price");
    }
    if (fixture::listClicks != clicksBeforeHistory)
        throw std::runtime_error("opening sales history triggered a listing");
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    const auto uniqueHeader = ImHashStr("##category", 0, ImHashStr("uniques", 0, tableId));
    ImGui::ActivateItemByID(uniqueHeader);
    frame();
    const auto collapsed = overlayText();
    if (collapsed.find("300 Сфера алхимии") != collapsed.npos ||
        collapsed.find("200 Сфера алхимии") == collapsed.npos)
        throw std::runtime_error("collapsed unique category hid the wrong listings");
    ImGui::ActivateItemByID(uniqueHeader);
    frame();
    if (overlayText().find("300 Сфера алхимии") == std::string::npos)
        throw std::runtime_error("expanding the unique category did not restore its listings");
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    setSlider("##ageHours", shopTabId, "24");
    setSlider("##ageDays", shopTabId, "2");
    const auto filtered = overlayText();
    if (filtered.find("2 д") == filtered.npos || filtered.find("Подходящих лотов нет.") == filtered.npos ||
        filtered.find("200 Сфера алхимии") != filtered.npos)
        throw std::runtime_error("days filter left newly observed listings visible");
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    setSlider("##ageDays", shopTabId, "0");
    setSlider("##ageHours", shopTabId, "1");
    if (overlayText().find("Подходящих лотов нет.") == std::string::npos)
        throw std::runtime_error("returning from days did not restore the hours slider");
    setSlider("##ageHours", shopTabId, "0");
    if (overlayText().find("Переоценка · выбрано 0") == std::string::npos)
        throw std::runtime_error("hidden listings stayed selected");
    fixture::shop = false;
    until([&] { return !window->Active; }, "native shop did not close");
    for (int i = 0; i < 16; ++i)
        frame();
    fixture::tabletPrice = 285;
    fixture::foreground = fixture::overlayWindow;
    fixture::shop = true;
    until([&] { return overlayText().find("285 Сфера алхимии") != std::string::npos; },
          "reopening the shop while the overlay had focus left the listings empty");
    merchant::emptyNativeTab = true;
    until(
        [&] {
            const auto text = overlayText();
            return text.find("Читаю вкладку лавки") != text.npos &&
                   text.find("285 Сфера алхимии") != text.npos;
        },
        "an unconfirmed empty response erased the previously displayed prices");
    ++merchant::nativeTab;
    until(
        [&] {
            const auto text = overlayText();
            return text.find("Fixer пока не вернул лоты.") != text.npos &&
                   text.find("285 Сфера алхимии") == text.npos;
        },
        "empty native tab still showed the previous tab's listings");
    --merchant::nativeTab;
    merchant::emptyNativeTab = false;
    fixture::tabletPrice = 200;
    until([&] { return overlayText().find("200 Сфера алхимии") != std::string::npos; },
          "returning from an empty native tab did not reload the populated tab");
    fixture::foreground = fixture::game;
    fixture::lockedFirst = false;
    until(
        [&] {
            return overlayText().find("Уникальные (1)") != std::string::npos &&
                   overlayText().find("Зарезервирован покупателем") == std::string::npos;
        },
        "buyer lock did not clear");
    setDiscount("10");
    ImGui::ActivateItemByID(groupCheck(true));
    frame();
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    merchant::lockInDialog = true;
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    until(
        [&] {
            return fixture::tabletPrice == 180 &&
                   overlayText().find("Подтверждено 1 из 2") != std::string::npos;
        },
        "buyer lock during editing blocked the next listing");
    if (fixture::listed != 300 || fixture::listClicks != clicksBeforeListings + 1 ||
        fixture::copies != copiesBeforeListings)
        throw std::runtime_error("repriced the locked item or copied a description in live mode");
    merchant::lockInDialog = false;
    fixture::recreateAfterListing = true;
    const auto nativeStart = std::chrono::steady_clock::now();
    const auto oldAddress = fixture::beltAddress;
    ImGui::ActivateItemByID(groupCheck(true));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    frame();
    until(
        [&] {
            return fixture::beltAddress != oldAddress && fixture::listed == 270 &&
                   overlayText().find("Подтверждено 1 из 1") != std::string::npos;
        },
        "recreated native listing did not confirm from its new address");
    std::printf("Native listing: %lld ms\n", std::chrono::duration_cast<std::chrono::milliseconds>(
                                                 std::chrono::steady_clock::now() - nativeStart)
                                                 .count());
    if (fixture::copies != copiesBeforeListings)
        throw std::runtime_error("native verification copied a hovered item");
    fixture::tabletPrice = 200;
    fixture::tabletCurrency = "Divine Orb";
    until([&] { return overlayText().find("200 Божественная сфера") != std::string::npos; },
          "missing 200 Divine tablet before editing");
    const auto clicksBeforeCaret = fixture::listClicks;
    fixture::lostTabletSelections = 1;
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    until([&] { return fixture::tabletPrice == 180 && !fixture::popup &&
                       overlayText().find("Подтверждено 1 из 1") != std::string::npos; },
          "200 Divine tablet stalled with the caret inside the amount");
    if (fixture::lostTabletSelections || fixture::tabletCurrency != "Divine Orb" ||
        fixture::listClicks != clicksBeforeCaret + 1)
        throw std::runtime_error("the 200 Divine caret retry did not confirm exactly once");
    const auto clicksBeforeFailedEdit = fixture::listClicks;
    fixture::lostTabletSelections = 2;
    ImGui::ActivateItemByID(groupCheck(false));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    until(
        [&] {
            return !fixture::popup &&
                   overlayText().find("введённая сумма не подтверждена") != std::string::npos;
        },
        "persistent field selection failure did not finish");
    if (fixture::lostTabletSelections || fixture::tabletPrice != 180 ||
        fixture::listClicks != clicksBeforeFailedEdit)
        throw std::runtime_error("posted an amount inserted at the caret");
    fixture::shop = false;
    until([&] { return !window->Active; }, "close before reopening a full page");
    merchant::fullNativeTab = true;
    fixture::tabletCurrency = "Orb of Alchemy";
    fixture::crossbow = false;
    fixture::shop = true;
    until(
        [&] {
            const auto text = overlayText();
            const auto* lots = ImGui::TableFindByID(tableId);
            return lots && lots->CurrentRow == 132 && text.find("180 Сфера алхимии") != text.npos;
        },
        "reopening a full shop did not render all 130 priced rows");
    if (std::getenv("MR_BENCHMARK")) {
        const auto framesStart = std::chrono::steady_clock::now();
        for (int i = 0; i < 120; ++i) {
            ImGui::NewFrame();
            overlay.frame(c);
            ImGui::Render();
        }
        std::printf("130 listings, 120 frames: %lld us\n",
                    std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() -
                                                                          framesStart)
                        .count());
    }
    fixture::nativeAmulet = true;
    fixture::amuletDialogTitle = "Solar Amulet";
    fixture::beltCurrency = "Divine Orb";
    fixture::listed = 700;
    std::ofstream(snapshots / "test.json")
        << R"({"source":"poe.ninja","league":"Test League","divineInChaos":100,"exaltedInChaos":0.05,"items":{"astramentis stellar amulet":{"basetype":"stellar amulet","category":"accessory","chaos":6.86}}})";
    until(
        [&] {
            const auto text = overlayText();
            return text.find("Астраментис") != text.npos &&
                   text.find("Рекомендация: 6 Сфера хаоса") != text.npos;
        },
        "missing unidentified Astramentis suggestion");
    const auto clicksBeforeAmulet = fixture::listClicks;
    ImGui::ActivateItemByID(ImHashStr("###suggested", 0, firstRow));
    until([&] { return overlayText().find("Solar Amulet") != std::string::npos && !fixture::popup; },
          "a different amulet base was not rejected");
    if (fixture::listClicks != clicksBeforeAmulet || fixture::listed != 700)
        throw std::runtime_error("a different amulet was repriced");
    fixture::amuletDialogTitle = "Stellar Amulet";
    auto waitForRefresh = [&] {
        const auto previous = fixture::idleAmuletReads;
        until([&] { return fixture::idleAmuletReads > previous; },
              "refresh incomplete after a rejected listing");
    };
    waitForRefresh();
    fixture::staleAmuletAmount = true;
    const auto editsBeforeAmulet = fixture::edits;
    ImGui::ActivateItemByID(ImHashStr("###suggested", 0, firstRow));
    until(
        [&] {
            return !fixture::popup &&
                   overlayText().find("исходная сумма в поле не совпала") != std::string::npos;
        },
        "wrong original price on a base-only amulet was not rejected");
    if (fixture::edits != editsBeforeAmulet || fixture::listClicks != clicksBeforeAmulet)
        throw std::runtime_error("a stale unidentified price started a listing edit");
    fixture::staleAmuletAmount = false;
    waitForRefresh();
    fixture::hideListButton = true;
    ImGui::ActivateItemByID(ImHashStr("###suggested", 0, firstRow));
    until(
        [&] {
            return fixture::edits > editsBeforeAmulet && !fixture::popup &&
                   overlayText().find("Кнопка выставления исчезла") != std::string::npos;
        },
        "stale dialog button did not stop the queue");
    if (fixture::listClicks != clicksBeforeAmulet || fixture::listed != 700)
        throw std::runtime_error("clicked after the listing button disappeared");
    fixture::hideListButton = false;
    waitForRefresh();
    const int copiesBeforeAmulet = fixture::fieldCopies;
    ImGui::ActivateItemByID(ImHashStr("###suggested", 0, firstRow));
    until(
        [&] {
            return fixture::listClicks == clicksBeforeAmulet + 1 && fixture::listed == 6 &&
                   fixture::beltCurrency == "Chaos Orb" &&
                   overlayText().find("Подтверждено 1 из 1") != std::string::npos;
        },
        "unidentified Astramentis suggestion did not post 6 Chaos over 700 Divine");
    const auto repricedAmulet = overlayText();
    if (repricedAmulet.find("poe.ninja: 6.86 хаос") == repricedAmulet.npos ||
        repricedAmulet.find("Рекомендация:") != repricedAmulet.npos ||
        repricedAmulet.find("Выставить") != repricedAmulet.npos)
        throw std::runtime_error(
            "an unidentified amulet already at 6 Chaos should only show its market estimate");
    if (fixture::fieldCopies <= copiesBeforeAmulet || fixture::unrelatedListingReads)
        throw std::runtime_error("unidentified base price check or single-slot SDK reads");
    const auto wideSize = window->Size;
    ImGui::SetWindowSize(window->Name, {350, wideSize.y});
    frame();
    frame();
    const auto narrowText = overlayText();
    const auto* narrowTable = ImGui::TableFindByID(tableId);
    if (!narrowTable || narrowTable->ColumnsCount != 3 || narrowTable->InnerWindow->ScrollbarX ||
        narrowText.find("Срок цены · ") == narrowText.npos || narrowText.find("6.86 хаос") == narrowText.npos)
        throw std::runtime_error("compact listings lost the price, age or column layout");
    ImGui::SetWindowSize(window->Name, wideSize);
    frame();
    frame();
    if (ImGui::TableFindByID(tableId)->ColumnsCount != 5)
        throw std::runtime_error("wide listings did not restore their columns");
    fixture::nativeAmulet = false;
    merchant::fullNativeTab = false;
    for (const auto& gear : fixture::reportedGear) {
        fixture::rareGear = &gear;
        fixture::listed = 2;
        fixture::beltCurrency = "Divine Orb";
        const int clicks = fixture::listClicks;
        until([&] { return overlayText().find(gear.name) != std::string::npos; }, "missing rare listing");
        ImGui::ActivateItemByID(ImHashStr("##lot", 0, firstRow));
        frame();
        ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
        until(
            [&] {
                return fixture::listClicks == clicks + 1 && fixture::listed == 1 &&
                       overlayText().find("Подтверждено 1 из 1") != std::string::npos;
            },
            gear.title);
    }
    const fixture::RareGear nativeTitle{"Carrion Skewer", "Visceral Quiver", "Camon Skevver VisceraI Quiver",
                                        "Metadata/Items/Quivers/Quiver"};
    fixture::rareGear = &nativeTitle;
    fixture::sdkDialogLines = {"Different item", nativeTitle.base};
    fixture::listed = 2;
    const int nativeTitleClicks = fixture::listClicks;
    until([&] { return overlayText().find(nativeTitle.name) != std::string::npos; }, "missing quiver");
    ImGui::ActivateItemByID(ImHashStr("##lot", 0, firstRow));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    until([&] { return overlayText().find("Different item") != std::string::npos; },
          "wrong SDK title accepted");
    if (fixture::listClicks != nativeTitleClicks || fixture::listed != 2)
        throw std::runtime_error("edited a different item on the same base");
    fixture::sdkDialogLines = {nativeTitle.name, nativeTitle.base};
    ImGui::ActivateItemByID(ImHashStr("##lot", 0, firstRow));
    frame();
    ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    until(
        [&] {
            return fixture::listClicks == nativeTitleClicks + 1 && fixture::listed == 1 &&
                   overlayText().find("Подтверждено 1 из 1") != std::string::npos;
        },
        "unreadable quiver title was not recovered from the dialog's SDK text");
    fixture::sdkDialogLines.clear();
    const fixture::RareGear markedTitle{"Maelstrom Crown", "Woven Cap", "Unreadable item title",
                                      "Metadata/Items/Armours/Helmets/WovenCap"};
    fixture::rareGear = &markedTitle;
    fixture::sdkDialogLines = {"<rgb(255,225,87)>{Maelström Crown Woven Cap}"};
    fixture::missingOcr = true;
    fixture::listed = 2;
    const int sdkClicks = fixture::listClicks, sdkEdits = fixture::edits, sdkCopies = fixture::fieldCopies;
    until([&] { return overlayText().find(markedTitle.name) != std::string::npos; }, "missing accented rare");
    const auto discountRare = [&] {
        ImGui::ActivateItemByID(ImHashStr("##lot", 0, firstRow));
        frame();
        ImGui::ActivateItemByID(ImHashStr("Снизить цену выбранных", 0, controls->ID));
    };
    discountRare();
    until([&] { return overlayText().find("английский компонент OCR") != std::string::npos; },
          "missing Windows OCR did not explain how to restore the language pack");
    if (fixture::edits != sdkEdits || fixture::listClicks != sdkClicks)
        throw std::runtime_error("edited a listing without either SDK controls or OCR");
    fixture::sdkDialogControls = true;
    discountRare();
    until([&] {
        return fixture::listClicks == sdkClicks + 1 && fixture::listed == 1 &&
               overlayText().find("Подтверждено 1 из 1") != std::string::npos;
    }, "colored and accented SDK title could not be repriced with Windows OCR disabled");
    if (fixture::fieldCopies < sdkCopies + 2)
        throw std::runtime_error("SDK repricing did not verify both the original and the entered amount");
    discountRare();
    until([&] {
        return fixture::listClicks == sdkClicks + 2 && fixture::beltCurrency == "Chaos Orb" &&
               overlayText().find("Подтверждено 1 из 1") != std::string::npos;
    }, "currency could not be changed with Windows OCR disabled");
    fixture::missingOcr = false;
    fixture::sdkDialogLines.clear();
    fixture::missingOcrControls = true;
    const fixture::RareGear mixedDialog{"Storm Eye", "Woven Cap", "Storm Eye Woven Cap",
                                       "Metadata/Items/Armours/Helmets/WovenCap"};
    fixture::rareGear = &mixedDialog;
    fixture::listed = 2;
    fixture::beltCurrency = "Divine Orb";
    until([&] { return overlayText().find(mixedDialog.name) != std::string::npos; }, "missing mixed-source rare");
    discountRare();
    until([&] {
        return fixture::listClicks == sdkClicks + 3 && fixture::listed == 1 &&
               overlayText().find("Подтверждено 1 из 1") != std::string::npos;
    }, "missing OCR currency/button could not be recovered from Fixer");
    fixture::sdkDialogControls = fixture::missingOcrControls = false;
    fixture::rareGear = nullptr;
    fixture::beltCurrency = "Orb of Alchemy";
    host.read_item_listing = nullptr;
    merchant::useListingSnapshots = merchant::lockInDialog = false;
    overlay.stop(c);
    ImGui::DestroyContext(g);
    fixture::emptyAmountOcr = false;
    auto restart = [&](ImVec2 display, bool resize) {
        auto* context = ImGui::CreateContext();
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = display;
        unsigned char* atlas{};
        int w{}, h{};
        io.Fonts->GetTexDataAsRGBA32(&atlas, &w, &h);
        merchant::ShopController restarted;
        restarted.loadSettings(settingsDir);
        auto draw = [&] {
            ImGui::NewFrame();
            restarted.frame(c);
            ImGui::Render();
        };
        draw();
        if (resize) {
            ImGui::SetWindowPos("###MerchantLiveShop", {412, 186});
            ImGui::SetWindowSize("###MerchantLiveShop", {710, 480});
            draw();
        }
        const auto* shop = ImGui::FindWindowByName("###MerchantLiveShop");
        if (!shop || !shop->Active)
            throw std::runtime_error("missing window after restart");
        const auto bounds = ImVec4(shop->Pos.x, shop->Pos.y, shop->Size.x, shop->Size.y);
        restarted.stop(c);
        ImGui::DestroyContext(context);
        return bounds;
    };
    restart({1800, 1200}, true);
    auto restored = restart({1800, 1200}, false);
    if (restored.x != 412 || restored.y != 186 || restored.z != 710 || restored.w != 480)
        throw std::runtime_error("fresh Fixer session lost shop window position or size");
    auto smaller = restart({900, 600}, false);
    if (smaller.x != 206 || smaller.y != 93 || smaller.z != 355 || smaller.w != 240)
        throw std::runtime_error("window did not adapt to the smaller viewport");
    std::ofstream(settingsDir / "ange-window.txt") << "corrupt";
    auto fallback = restart({1800, 1200}, false);
    if (fallback.x < 640 || fallback.z != 630 || fallback.w != 560)
        throw std::runtime_error("invalid layout prevented normal shop opening");
    std::filesystem::remove(settingsDir / "config" / "listing-history.sqlite");
    std::filesystem::remove(settingsDir / "config" / "settings.json");
    std::filesystem::remove(settingsDir / "config");
    std::filesystem::remove(settingsDir / "ange-window.txt");
    std::filesystem::remove(settingsDir);
    fixture::pricesOverride.clear();
    std::filesystem::remove(snapshots / "test.json");
    std::filesystem::remove(snapshots / "second.json");
    std::filesystem::remove(scoutDir / "test.json");
    std::filesystem::remove(scoutDir);
    std::filesystem::remove(snapshots);
    std::filesystem::remove(livePrices / "snapshots");
    std::filesystem::remove(livePrices / "config.json");
    std::filesystem::remove(livePrices);
}
