#pragma once
#include "../Core/Listing.h"
#include <map>
#include <set>
#include <cmath>
#include <chrono>
#include <plugin_sdk/PluginSDK.h>
#include <optional>
#include <sstream>
namespace price_screen {
struct Reading;
}
namespace merchant {
struct Rect {
    float x{}, y{}, w{}, h{};
    bool contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};
struct Panel {
    Rect rect;
    float headerEnd{};
    std::vector<std::pair<std::string, Rect>> headers;
    Rect grid;
    uintptr_t pages{}, root{};
};
std::optional<Panel> seller(const PluginSDK::Context&);
enum class ListingLock { available, locked, recentlyListed, reservedByBuyer, unknown };
struct ShopListing {
    market::Price price;
    ListingLock lock{ListingLock::unknown};
    bool knownCurrency{true};
};
struct GrantedSkill {
    std::string name;
    int level{};
};
struct Frame {
    std::vector<market::Lot> lots;
    Rect grid;
    int w{}, h{};
    int source{};
    std::map<int, std::string> magicNames, descriptions, iconPaths, englishNames, basePaths;
    std::map<int, Rect> itemRects;
    std::map<int, uintptr_t> addresses;
    std::optional<std::map<int, ShopListing>> listings;
    std::map<int, std::vector<GrantedSkill>> grantedSkills;
    std::map<int, int> rarities;
    std::set<int> unidentified;
    std::optional<int> requestedSlot;
    bool retryDetails{}, completeContents{};
};
class Scanner {
    struct Publication {
        uint64_t stamp{};
        std::chrono::steady_clock::time_point observed{};
    };
    std::map<int, Publication> before;
    bool merchantTabs{};
    int emptySource{};
    uint64_t emptyStamp{};
    std::optional<size_t> waitingForCount;
    std::chrono::steady_clock::time_point lastMerchantScan{};
    std::chrono::milliseconds merchantScanInterval{350};
    void scanMerchantTabs(const PluginSDK::Context&);
    std::optional<Frame> readPublished(const PluginSDK::Context&, const Panel&, bool russian,
                                       std::optional<int> slot);
    uint64_t area{};
    bool fullRequested{};

  public:
    std::optional<size_t> waitingForItems() const {
        return waitingForCount;
    }
    void request(const PluginSDK::Context&, std::optional<int> listingTab = {}, bool repricing = false);
    std::optional<Frame> read(const PluginSDK::Context&, const Panel&, bool russian = false,
                              std::optional<int> slot = {});
};
bool sameDialog(const std::optional<std::pair<RECT, bool>>& a,
                       const std::optional<std::pair<RECT, bool>>& b);
std::optional<std::pair<RECT, bool>> priceDialog(const PluginSDK::Context&);
price_screen::Reading priceDialogText(const PluginSDK::Context&, RECT panel, bool russian, bool menu = false);
bool priceDialogVisible(const PluginSDK::Context&);
bool salesHistoryVisible(const PluginSDK::Context&, const Panel&);
std::string canonicalCurrency(std::string, bool* known = nullptr);
bool copyHoveredItem(HWND game);
std::string clipboard(HWND game);
std::optional<market::Lot> copiedItem(std::string);
}
