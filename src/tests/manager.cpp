#include "../Game/MerchantScanner.h"
#include "../Core/ShopSettings.h"
#include "../Core/ListingHistory.h"
#include <imgui_internal.h>
#include <array>
#include <iostream>
#include <thread>
#include <stdexcept>
#include <filesystem>
#include <fstream>
using namespace market;
void shopChecks();
static int checks;
static void check(bool result, const char* msg) {
    if (!result)
        throw std::runtime_error(msg);
    ++checks;
}
namespace {
int snapshots = 0;
uint64_t publication = 1, worldArea = 1, snapshotArea = 1;
bool geometry = true, second = false;
int openShopTab{};
std::map<int, uint64_t> shopStamps;
std::vector<int> shopScans;
void fill(InventoryAbi* inv, int id) {
    inv->inventory_id = id;
    inv->grid_valid = 1;
    inv->cell_size = 50;
    inv->total_boxes_x = 12;
    inv->total_boxes_y = 12;
    inv->grid_screen_x = geometry ? 15.f : 1200.f;
    inv->grid_screen_y = 160;
}
constexpr std::array<std::string_view, 12> reportedPage{
    "11111111112.", "11111111112.", ".1111111112.", "1111111111..", "1111111111..", "1111111111..",
    "111111111111", "111111111111", "111111111111", "1111111.111.", "11111111111.", "11111111111."};

void pageChecks() {
    constexpr int shopId = PSDK_INVENTORY_ID_MERCHANT_TAB_FIRST;
    static bool emptyUi, emptySnapshot, enumerateFallback, otherTab, vanishDuringFallback;
    static uint64_t stamp, otherStamp;
    static std::vector<int> slots;
    for (int n = 0; n < 144; ++n)
        if (reportedPage[n / 12][n % 12] != '.')
            slots.push_back(n);
    auto items = +[](int id, PsdkInventoryItemVisitorFn visit, void* data) {
        if (id != shopId)
            return;
        for (auto slot : slots) {
            InventoryItemAbi i{};
            i.address = slot + 1000;
            i.slot_x = slot % 12;
            i.slot_y = slot / 12;
            i.width = reportedPage[i.slot_y][i.slot_x] - '0';
            i.height = 1;
            i.path_addr = 1;
            visit(&i, data);
        }
    };
    static const auto publishItems = items;
    HostAbi host{};
    host.size_bytes = sizeof host;
    host.game.get_snapshot = [](SnapshotAbi* s) { s->area_change_counter = 1; };
    host.memory.read_string = [](uintptr_t, char* out, size_t cap) -> size_t {
        constexpr char path[] = "Metadata/Items/Test";
        if (cap >= sizeof(path))
            memcpy(out, path, sizeof(path));
        return sizeof(path);
    };
    host.read_inventory_snapshot = [](int id, InventoryAbi* inv, uint64_t* s, uint64_t* a,
                                      PsdkInventoryItemVisitorFn visit, void* data) {
        if (id != shopId && !(id == shopId + 2 && otherTab))
            return 0;
        fill(inv, id);
        inv->grid_screen_x = 23.4f;
        inv->grid_screen_y = 216;
        inv->cell_size = 70.002f;
        *s = id == shopId ? stamp : otherStamp;
        *a = 1;
        if (!emptySnapshot)
            publishItems(id, visit, data);
        return 1;
    };
    host.inventory.enumerate_items = [](int id, PsdkInventoryItemVisitorFn visit, void* data) {
        if (enumerateFallback)
            publishItems(id, visit, data);
        if (vanishDuringFallback)
            ++stamp;
    };
    host.read_item_listing = [](uintptr_t, ItemListingAbi* v, char*, int32_t) {
        v->flags = PSDK_LISTING_HAS_PRICE;
        v->amount = 285;
        strcpy_s(v->currency, "chaos");
        return 1;
    };
    host.ui_get_control_name = [](uintptr_t n, char* out, size_t cap) -> size_t {
        constexpr char name[] = "pages_container";
        if (n != 1)
            return 0;
        if (cap >= sizeof(name))
            memcpy(out, name, sizeof(name));
        return sizeof(name) - 1;
    };
    host.ui.is_visible = [](uintptr_t n) { return int(n != 5); };
    host.ui.read = [](uintptr_t n, UiElementAbi* v) {
        v->valid = v->is_visible = 1;
        v->child_count = n == 1 ? 2 : n == 4 ? (emptyUi ? 0 : int(slots.size())) : 1;
        return 1;
    };
    host.ui.enumerate_children = [](uintptr_t n, PsdkUiChildVisitorFn visit, void* data) {
        if (n < 4)
            visit(n + 1, 0, data);
        if (n == 1)
            visit(5, 1, data);
        if (n == 4 && !emptyUi)
            for (auto slot : slots)
                visit(100 + slot, slot, data);
    };
    host.ui.compute_screen_rect = [](uintptr_t n, float* x, float* y, float* w, float* h) {
        *x = 23.4f;
        *y = 216;
        *w = *h = 840.024f;
        if (n >= 100) {
            const auto s = n - 100;
            *x += float(s % 12) * 70.002f;
            *y += float(s / 12) * 70.002f;
            *w = float(reportedPage[s / 12][s % 12] - '0') * 70.002f;
            *h = 70.002f;
        }
        return 1;
    };
    PluginSDK::Context c{};
    c.Game.Init(&host.game, &host);
    c.Inventory.Init(&host.inventory, &host);
    c.Ui.Init(&host.ui, &host);
    merchant::Panel panel{{0, 0, 887.4f, 1440}, 162, {}, {18.9f, 211.5f, 849.024f, 849.024f}, 1};
    merchant::Scanner scan;
    otherTab = true;
    scan.request(c);
    ++stamp;
    ++otherStamp;
    auto f = scan.read(c, panel);
    check(f && f->source == shopId && f->lots.size() == 130 && f->listings->size() == 130 &&
              f->completeContents,
          "populated page lost against a second empty SDK grid");
    ++otherStamp;
    check(!scan.read(c, panel), "changed empty background tab overrode unchanged populated tab");
    otherTab = false;
    emptySnapshot = true;
    for (int n = 0; n < 3; ++n) {
        ++stamp;
        check(!scan.read(c, panel), "an empty publication cleared an occupied page");
    }
    enumerateFallback = true;
    ++stamp;
    f = scan.read(c, panel);
    check(f && f->lots.size() == 130 && f->listings->at(10).price == Price{285, "Chaos Orb"},
          "per-tab enumeration did not recover the occupied page");
    vanishDuringFallback = true;
    ++stamp;
    check(!scan.read(c, panel), "items from different publications were combined");
    vanishDuringFallback = enumerateFallback = false;
    emptyUi = true;
    ++stamp;
    check(!scan.read(c, panel), "single empty publication removed the tab");
    ++stamp;
    f = scan.read(c, panel);
    check(f && f->lots.empty() && f->completeContents, "confirmed empty tab never cleared");
    emptyUi = emptySnapshot = false;
    ++stamp;
    f = scan.read(c, panel);
    check(f && f->lots.size() == 130, "returning to the populated page failed");
}
void scannerChecks() {
    HostAbi host{};
    host.size_bytes = sizeof host;
    host.game.get_snapshot = [](SnapshotAbi* s) { s->area_change_counter = worldArea; };
    host.inventory.scan = [](int id) {
        if (id == -1 || id == 10003)
            ++snapshots;
    };
    host.inventory.enumerate = [](PsdkInventoryVisitorFn visit, void* data) {
        if (second) {
            InventoryAbi inv{};
            fill(&inv, 42);
            visit(&inv, data);
        }
    };
    host.read_inventory_snapshot = [](int id, InventoryAbi* inv, uint64_t* stamp, uint64_t* area,
                                      PsdkInventoryItemVisitorFn, void*) {
        if (id != 10003 && !(second && id == 42))
            return 0;
        fill(inv, id);
        *stamp = publication;
        *area = snapshotArea;
        return 1;
    };
    PluginSDK::Context context{};
    context.Game.Init(&host.game, &host);
    context.Inventory.Init(&host.inventory, &host);
    merchant::Panel panel{{0, 0, 640, 900}, 125};
    merchant::Scanner scan;
    scan.request(context);
    check(snapshots == 1 && !scan.read(context, panel) && snapshots == 2,
          "stagger individual and full scans");
    check(!scan.read(context, panel), "reject cached snapshot");
    ++publication;
    auto f = scan.read(context, panel);
    check(f && f->source == 10003 && f->lots.empty() && f->w == 12, "fresh authoritative empty");
    geometry = false;
    check(!scan.read(context, panel), "wrong panel geometry");
    geometry = true;
    snapshotArea = 2;
    check(!scan.read(context, panel), "foreign area snapshot");
    snapshotArea = 1;
    second = true;
    check(!scan.read(context, panel), "ambiguous merchant grids");
    second = false;
    ++worldArea;
    check(!scan.read(context, panel), "area changed while awaiting");
    host.read_inventory_snapshot = nullptr;
    scan.request(context);
    check(!scan.read(context, panel), "unsupported optional ABI");
    host.inventory.get_name = [](int id) { return id >= 10100 && id <= 10102 ? "MerchantTab" : ""; };
    host.inventory.scan = [](int id) {
        shopScans.push_back(id);
        if (id == -1)
            ++shopStamps[openShopTab];
    };
    host.read_inventory_snapshot = [](int id, InventoryAbi* inv, uint64_t* stamp, uint64_t* area,
                                      PsdkInventoryItemVisitorFn, void*) {
        if (!shopStamps.contains(id) && id != 10003)
            return 0;
        fill(inv, id);
        inv->grid_valid = id == openShopTab || id == 10003;
        *stamp = id == 10003 ? publication : shopStamps.at(id);
        *area = worldArea;
        return 1;
    };
    openShopTab = 10163;
    shopStamps[10100] = 8;
    scan.request(context);
    for (int i = 0; i < 6; ++i) {
        f = scan.read(context, panel);
        if (f)
            break;
    }
    check(f && f->source == 10163 && !f->listings, "discover open merchant tab outside GetAll");
    check(shopScans == std::vector<int>{10100, -1}, "request all merchant tabs together");
    shopScans.clear();
    openShopTab = 10100;
    scan.request(context);
    check(!scan.read(context, panel), "wait for merchant tab refresh");
    ++shopStamps[openShopTab];
    f = scan.read(context, panel);
    check(f && f->source == openShopTab && shopScans.empty(),
          "switch to active cached tab without taking NPC inventory");
    host.inventory.scan = [](int id) { shopScans.push_back(id); };
    scan.request(context);
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    check(!scan.read(context, panel), "cached shop tab reused before the next publication");
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    ++shopStamps[openShopTab];
    f = scan.read(context, panel);
    check(f && f->source == openShopTab, "late publication on reopening the shop was discarded");
    scan.request(context);
    std::this_thread::sleep_for(std::chrono::milliseconds(1050));
    ++shopStamps[openShopTab];
    check(!scan.read(context, panel), "publication accepted after a gap of unknown age");
    ++shopStamps[openShopTab];
    check(scan.read(context, panel).has_value(), "fresh publication after a pause was not accepted");
    host.inventory.scan = [](int id) {
        if (id == -1)
            ++shopStamps[openShopTab];
    };
    auto active = openShopTab;
    openShopTab = 0;
    check(!scan.read(context, panel), "ignore cached tabs when merchant grid is closed");
    openShopTab = active;
    ++worldArea;
    check(!scan.read(context, panel), "reject merchant snapshot after area change");
    static int nativeItems = 1;
    static uint32_t flags;
    static int listingStatus;
    static const char* currency;
    host.read_inventory_snapshot = [](int id, InventoryAbi* inv, uint64_t* stamp, uint64_t* area,
                                      PsdkInventoryItemVisitorFn visit, void* data) {
        if (id != openShopTab)
            return 0;
        fill(inv, id);
        *stamp = shopStamps[id];
        *area = worldArea;
        InventoryItemAbi item{};
        item.path_addr = 1;
        item.width = item.height = 1;
        for (int n = 0; n < nativeItems; ++n) {
            item.address = 123 + n;
            item.slot_x = nativeItems == 1 ? 3 : n % 12;
            item.slot_y = n / 12;
            visit(&item, data);
        }
        return 1;
    };
    host.memory.read_string = [](uintptr_t, char* out, size_t cap) -> size_t {
        constexpr char path[] = "Metadata/Items/Test";
        if (out && cap >= sizeof(path))
            memcpy(out, path, sizeof(path));
        return sizeof(path);
    };
    host.read_item_listing = [](uintptr_t address, ItemListingAbi* out, char*, int32_t) {
        if (address < 123 || address >= uintptr_t(123 + nativeItems))
            return -1;
        out->flags = flags;
        out->amount = 2.5;
        strcpy_s(out->currency, currency);
        return listingStatus;
    };
    host.enumerate_item_granted_skills = [](uintptr_t, PsdkGrantedSkillVisitorFn visit, void* data) {
        GrantedSkillAbi skill{3, 0, 17, "Metadata/Items/Gems/TestSkill", "Test Skill"};
        visit(&skill, data);
        return 1;
    };
    auto native = [&](uint32_t listingFlags, int status = 1, const char* code = "greater-chaos-orb") {
        flags = listingFlags;
        listingStatus = status;
        currency = code;
        merchant::Scanner reader;
        reader.request(context);
        const auto frame = reader.read(context, panel);
        check(frame && frame->listings && frame->grantedSkills.contains(3) &&
                  frame->grantedSkills.at(3).front().level == 17,
              "native snapshot/skill");
        return *frame->listings;
    };
    using Lock = merchant::ListingLock;
    for (const auto& [state, expected] : std::initializer_list<std::pair<uint32_t, Lock>>{
             {PSDK_LISTING_LOCKED, Lock::recentlyListed},
             {PSDK_LISTING_LOCKED | PSDK_LISTING_SECURED, Lock::reservedByBuyer},
             {PSDK_LISTING_SECURED | PSDK_LISTING_CANNOT_REMOVE, Lock::reservedByBuyer},
             {PSDK_LISTING_CANNOT_REMOVE, Lock::locked},
             {PSDK_LISTING_EDIT_GRACE, Lock::available}}) {
        auto slot = native(state | PSDK_LISTING_HAS_PRICE).at(3);
        check(slot.lock == expected && slot.knownCurrency && slot.price == Price{2.5, "Greater Chaos Orb"},
              "asking price or lock priority");
    }
    check(!native(0).at(3).price.amount, "empty note became a price");
    auto unknown = native(PSDK_LISTING_HAS_PRICE, 1, "custom").at(3);
    check(!unknown.knownCurrency && unknown.price.currency == "custom", "unrecognised currency lost");
    check(native(0, -1).empty() && native(0, -2).empty(), "unreadable listing treated as available");
    host.memory.read_string = nullptr;
    merchant::Scanner incomplete;
    incomplete.request(context);
    check(!incomplete.read(context, panel), "unresolved items reported as an empty tab");
    host.inventory.read_item_path = [](uintptr_t, char* out, size_t cap) -> size_t {
        constexpr char path[] = "Metadata/Items/Test";
        if (out && cap >= sizeof(path))
            memcpy(out, path, sizeof(path));
        return sizeof(path);
    };
    nativeItems = 130;
    auto full = native(PSDK_LISTING_HAS_PRICE, 1, "chaos");
    check(full.size() == 130 && full.at(129).price == Price{2.5, "Chaos Orb"},
          "populated shop lost listings");
    full = native(PSDK_LISTING_HAS_PRICE | PSDK_LISTING_SECURED, 1, "divine");
    check(full.size() == 130 && full.at(129).price.currency == "Divine Orb" &&
              full.at(129).lock == Lock::reservedByBuyer,
          "reopened populated shop reused stale listings");
}
}
static void historyChecks() {
    using namespace merchant;
    const auto directory = std::filesystem::temp_directory_path() /
                           ("merchant-history-" + std::to_string(GetCurrentProcessId()) + "-" +
                            std::to_string(GetTickCount64()));
    constexpr HistoryTime start = 1700000000, day = 86400;
    LotObservation item{0, "Metadata/Items/Tablet", "rare A", Price{300, "Chaos Orb"}};
    LotObservation other{1, item.path, item.signature, item.price};
    ListingHistory history;
    history.configure(directory);
    const auto first = history.observe("a", {item, other}, true, start).at(0);
    check(first.firstSeen == start && first.priceSince == start &&
              !first.matchesHours(72, start + 3 * day - 1) && first.matchesHours(72, start + 3 * day),
          "day filter must use full 24-hour periods");
    check(!first.matchesHours(1, start + 3599) && first.matchesHours(1, start + 3600) &&
              !first.matchesHours(24, start + day - 1) && first.matchesHours(24, start + day),
          "hour filter boundaries");
    const auto unchanged = history.observe("a", {item}, false, start + day).at(0);
    check(unchanged.lastEvent == first.lastEvent && history.prices(unchanged).size() == 1,
          "duplicate price change");
    item.price = Price{270, "Chaos Orb"};
    auto lowered = history.observe("a", {item}, false, start + 2 * day).at(0);
    check(lowered.firstSeen == start && lowered.priceSince == start + 2 * day &&
              !lowered.matchesHours(72, start + 3 * day),
          "discount reset item age or kept price age");
    item.price.reset();
    history.observe("a", {item}, false, start + 3 * day);
    history.close();
    ListingHistory restarted;
    restarted.configure(directory);
    item.price = Price{270, "Chaos Orb"};
    const auto restored = restarted.observe("a", {item, other}, true, start + 4 * day);
    const auto& events = restarted.prices(restored.at(0));
    check(restored.at(0).id == first.id && restored.at(1).firstSeen == start && events.size() == 2 &&
              events[0].when == start + 2 * day && events.back().price.amount == 300,
          "restart, unreadable price or partial snapshot lost history");
    item.price = Price{270, "Exalted Orb"};
    auto converted = restarted.observe("a", {item, other}, true, start + 5 * day).at(0);
    check(converted.firstSeen == start && converted.priceSince == start + 5 * day,
          "currency-only change lost");
    item.price = Price{};
    auto unpriced = restarted.observe("a", {item}, false, start + 6 * day).at(0);
    check(!unpriced.matchesHours(24, start + 10 * day) && !restarted.prices(unpriced).front().price.amount,
          "unpriced listing retained a price age");
    item.price = Price{270, "Chaos Orb"};
    item.signature = "rare B";
    auto replaced = restarted.observe("a", {item}, false, start + 7 * day).at(0);
    check(replaced.id != first.id && replaced.firstSeen == start + 7 * day &&
              restarted.prices(replaced).size() == 1,
          "replacement inherited previous occupant history");
    check(restarted.observe("b", {item}, true, start + 8 * day).at(0).id != replaced.id, "cross-tab history");
    restarted.observe("a", {}, true, start + 9 * day);
    auto relisted = restarted.observe("a", {item}, true, start + 10 * day).at(0);
    check(relisted.id != replaced.id && relisted.firstSeen == start + 10 * day,
          "relisted item kept an old stay");
    restarted.close();
    std::filesystem::remove(directory / "config" / "listing-history.sqlite");
    std::filesystem::remove(directory / "config");
    std::filesystem::remove(directory);
}
static void offlineUi(HMODULE module, PluginSDK::Plugin* plugin) {
    auto dir = std::filesystem::temp_directory_path() /
               ("mr-ui-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
    std::filesystem::create_directory(dir);
    auto utf8 = dir.u8string();
    HostAbi host{};
    host.size_bytes = sizeof host;
    host.version = PLUGIN_SDK_VERSION;
    static std::string hostLanguage = "en";
    host.get_ui_language = [](char* out, int32_t capacity, uint64_t* revision) {
        strcpy_s(out, capacity, hostLanguage.c_str());
        *revision = 1;
        return int32_t(hostLanguage.size());
    };
    auto attach = reinterpret_cast<void (*)(PluginSDK::Plugin*, const HostAbi*, const char*)>(
        GetProcAddress(module, "PluginSDK_AttachHost"));
    auto bind =
        reinterpret_cast<void (*)(PluginSDK::Plugin*, void*)>(GetProcAddress(module, "PluginSDK_BindImGui"));
    auto g = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1200, 900};
    unsigned char* pixels{};
    int w{}, h{};
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    attach(plugin, &host, reinterpret_cast<const char*>(utf8.c_str()));
    bind(plugin, g);
    plugin->OnEnable(false);
    auto frame = [&] {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({1150, 850});
        ImGui::Begin("Offline Fixer");
        ImGui::LogToBuffer();
        plugin->DrawSettings();
        std::string log = g->LogBuffer.c_str();
        ImGui::LogFinish();
        ImGui::End();
        plugin->DrawUI();
        ImGui::Render();
        return log;
    };
    frame();
    frame();
    check(g->TabBars.GetAliveCount() == 0 && frame().find("Exclusions") == std::string::npos &&
              frame().find("Maximum Exalted") == std::string::npos,
          "manager contains only the language card");
    check(frame().find("Follow Fixer") != std::string::npos, "default follows English Fixer");
    hostLanguage = "ru";
    check(frame().find("Как в Fixer") != std::string::npos, "follow changes with Fixer language");
    auto choose = [&](int index) {
        auto* parent = ImGui::FindWindowByName("Offline Fixer");
        ImGuiWindow* card = nullptr;
        for (auto* window : g->Windows)
            if (window->Active && window->ParentWindow == parent)
                card = window;
        check(card != nullptr, "language card");
        ImGui::ActivateItemByID(ImHashStr("##language", 0, card->ID));
        frame();
        auto* combo = ImGui::FindWindowByName("##Combo_00");
        check(combo && combo->Active, "language combo");
        ImGui::ActivateItemByID(ImHashStr(("###item" + std::to_string(index)).c_str(), 0, combo->ID));
        frame();
    };
    choose(1);
    const auto english = frame();
    check(english.find("Menu language") != english.npos && english.find("Язык меню") == english.npos,
          "English override");
    plugin->OnDisable();
    plugin->OnEnable(false);
    check(frame().find("Menu language") != std::string::npos, "language survives reload");
    hostLanguage = "en";
    choose(2);
    check(frame().find("Язык меню") != std::string::npos, "Russian override");
    choose(0);
    check(frame().find("Follow Fixer") != std::string::npos, "restore follow mode");
    plugin->OnDisable();
    merchant::ShopSettings saved;
    std::ofstream(dir / "config" / "settings.json")
        << R"({"language":0,"maxExaltedPerListing":120,"maxChaosPerListing":250})";
    plugin->OnEnable(false);
    frame();
    choose(2);
    check(saved.load(dir) && saved.mode() == 2, "language change with legacy pricing settings");
    check(!ImGui::FindWindowByName("Merchant Restock"), "legacy manager removed");
    check(ImGui::GetDrawData()->TotalVtxCount > 0, "offline UI rendered");
    plugin->OnDisable();
    bind(plugin, nullptr);
    ImGui::DestroyContext(g);
    const auto legacy = dir / "ui-language.txt";
    const auto config = dir / "config" / "settings.json";
    check(std::filesystem::exists(config) && !std::filesystem::exists(legacy),
          "new settings use config/settings.json");
    std::filesystem::remove(config);
    std::ofstream(legacy) << "en\n";
    std::ofstream(config.parent_path() / "unrelated.json") << "{}";
    std::filesystem::create_directory(dir / "config" / "settings.json.tmp");
    merchant::ShopSettings preference;
    check(!preference.load(dir) && preference.mode() == 1 && std::filesystem::exists(legacy),
          "failed migration preserves the English preference and legacy file");
    std::filesystem::remove(dir / "config" / "settings.json.tmp");
    check(preference.load(dir) && preference.mode() == 1 && !std::filesystem::exists(legacy) &&
              std::filesystem::exists(config),
          "successful migration preserves English and removes legacy file");
    std::ofstream(config)
        << R"({"language":2,"maxExaltedPerListing":0,"maxChaosPerListing":1,"futureOption":"keep"})";
    std::ofstream(legacy) << "en\n";
    check(preference.load(dir) && preference.mode() == 2 && !std::filesystem::exists(legacy),
          "JSON wins over stale legacy preference");
    check(preference.save(0), "save Follow Fixer to existing config");
    std::ifstream input(config);
    std::string json{std::istreambuf_iterator<char>(input), {}};
    input.close();
    check(json.find("futureOption") != json.npos && json.find("keep") != json.npos && preference.load(dir) &&
              preference.mode() == 0 && json.find("maxChaosPerListing") == json.npos &&
              json.find("maxExaltedPerListing") == json.npos,
          "save removes retired limits and preserves unrelated JSON settings");
    std::filesystem::remove(config);
    std::filesystem::remove(dir / "config" / "unrelated.json");
    std::filesystem::remove(dir / "config");
    std::filesystem::remove(dir / "ange-window.txt");
    std::filesystem::remove(dir);
}
int wmain(int argc, wchar_t** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    try {
        check(argc == 2, "DLL argument");
        HMODULE module = LoadLibraryW(argv[1]);
        check(module != nullptr, "Load DLL");
        for (auto name : {"PluginSDK_AttachHost", "PluginSDK_BindImGui", "CreatePlugin", "DestroyPlugin",
                          "PluginSDK_GetInfo"})
            check(GetProcAddress(module, name) != nullptr, name);
        auto plugin = reinterpret_cast<PluginSDK::Plugin* (*)()>(GetProcAddress(module, "CreatePlugin"))();
        check(plugin && plugin->GetSDKVersion() == PLUGIN_SDK_VERSION &&
                  std::string(plugin->GetName()) == "MerchantRestock",
              "ABI");
        offlineUi(module, plugin);
        reinterpret_cast<void (*)(PluginSDK::Plugin*)>(GetProcAddress(module, "DestroyPlugin"))(plugin);
        FreeLibrary(module);
        scannerChecks();
        pageChecks();
        historyChecks();
        shopChecks();
        check(true, "live overlay workflow");
        auto copy = merchant::copiedItem(
            "Item Class: Jewels\r\nRarity: Unique\r\nSplit Personality\r\nRuby\r\n--------\r\nItem Level: "
            "80\r\n--------\r\nNote: ~b/o 5 divine\r\n");
        check(copy && copy->name == "Split Personality" && copy->base == "Ruby" && copy->level == 80 &&
                  copy->price == Price{5, "Divine Orb"},
              "copy price+identity");
        check(!merchant::copiedItem("nothing") &&
                  merchant::canonicalCurrency("Сфера алхимии") == "Orb of Alchemy",
              "locale");
        const std::string pasted =
            "Item Class: Belts\\\nRarity: Unique\\\nHeadhunter\\\nHeavy Belt\\\n\\--------\\\nItem Level: "
            "81\\\n\\--------\\\nNote: \\~b/o 300 chaos\\\n";
        auto hh = merchant::copiedItem(pasted);
        check(hh && hh->name == "Headhunter" && hh->base == "Heavy Belt" && hh->level == 81 &&
                  hh->price == Price{300, "Chaos Orb"},
              "pasted Headhunter buyout");
        auto fractional = merchant::copiedItem(
            "Rarity: Unique\nHeadhunter\nHeavy Belt\n--------\nNote: ~price 1.5 divine\n");
        check(fractional && fractional->price.amount == 0, "fractional buyout remains unknown");
        check(merchant::canonicalCurrency("regal") == "Regal Orb" &&
                  merchant::canonicalCurrency("perfect-exalted") == "Perfect Exalted Orb",
              "clipboard currency matches selector");
        std::cout << "PASS " << checks << " manager checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << "\n";
        return 1;
    }
}
