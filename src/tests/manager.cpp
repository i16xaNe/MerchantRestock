#include "../Game/MerchantScanner.h"
#include "../Core/ShopSettings.h"
#include <imgui_internal.h>
#include <iostream>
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
void fill(InventoryAbi* inv, int id) {
    inv->inventory_id = id;
    inv->grid_valid = 1;
    inv->cell_size = 50;
    inv->total_boxes_x = 12;
    inv->total_boxes_y = 12;
    inv->grid_screen_x = geometry ? 15.f : 1200.f;
    inv->grid_screen_y = 160;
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
}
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
    check(g->TabBars.GetAliveCount() == 1, "settings tab bar");
    auto* tabs = g->TabBars.GetByIndex(0);
    check(tabs->Tabs.Size == 3, "exclusions, display and pricing tabs");
    ImGui::ActivateItemByID(tabs->Tabs[1].ID);
    frame();
    frame();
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
    ImGui::ActivateItemByID(tabs->Tabs[2].ID);
    frame();
    frame();
    check(frame().find("Maximum Exalted per listing") != std::string::npos, "pricing settings card");
    auto* parent = ImGui::FindWindowByName("Offline Fixer");
    ImGuiWindow* pricingCard = nullptr;
    for (auto* window : g->Windows)
        if (window->Active && window->ParentWindow == parent)
            pricingCard = window;
    check(pricingCard != nullptr, "Exalted limit input card");
    ImGui::ActivateItemByID(ImHashStr("##exaltedLimit", 0, pricingCard->ID));
    frame();
    io.AddInputCharactersUTF8("120");
    frame();
    io.AddKeyEvent(ImGuiKey_Enter, true);
    frame();
    io.AddKeyEvent(ImGuiKey_Enter, false);
    frame();
    plugin->OnDisable();
    plugin->OnEnable(false);
    frame();
    merchant::ShopSettings saved;
    check(saved.load(dir) && saved.exaltedLimit() == 120 && saved.mode() == 0,
          "menu saves the Exalted limit across reloads");
    ImGui::ActivateItemByID(tabs->Tabs[1].ID);
    frame();
    frame();
    choose(2);
    check(saved.load(dir) && saved.exaltedLimit() == 120 && saved.mode() == 2,
          "language change preserves Exalted limit");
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
    std::ofstream(config) << R"({"language":2,"futureOption":"keep"})";
    std::ofstream(legacy) << "en\n";
    check(preference.load(dir) && preference.mode() == 2 && preference.exaltedLimit() == 200 &&
              !std::filesystem::exists(legacy),
          "JSON wins over stale legacy preference");
    check(preference.save(0, 0), "save Follow Fixer to existing config");
    std::ifstream input(config);
    std::string json{std::istreambuf_iterator<char>(input), {}};
    input.close();
    check(json.find("futureOption") != json.npos && json.find("keep") != json.npos && preference.load(dir) &&
              preference.mode() == 0 && preference.exaltedLimit() == 0,
          "save preserves zero cap and unrelated JSON settings");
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
