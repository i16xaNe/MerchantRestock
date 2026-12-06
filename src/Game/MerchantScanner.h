#pragma once
#include "../Core/Listing.h"
#include <map>
#include <set>
#include <cmath>
#include <plugin_sdk/PluginSDK.h>
#include <optional>
#include <sstream>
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
};
std::optional<Panel> seller(const PluginSDK::Context&);
struct Frame {
    std::vector<market::Lot> lots;
    Rect grid;
    int w{}, h{};
    int source{};
    std::map<int, std::string> magicNames, descriptions, iconPaths, englishNames, basePaths;
    std::map<int, Rect> itemRects;
    std::map<int, uintptr_t> addresses;
    std::map<int, int> rarities;
    std::set<int> unidentified;
    bool retryDetails{};
};
class Scanner {
    std::map<int, uint64_t> before;
    uint64_t area{};
    bool fullRequested{};

  public:
    void request(const PluginSDK::Context&);
    std::optional<Frame> read(const PluginSDK::Context&, const Panel&, bool russian = false);
};
std::optional<std::pair<RECT, bool>> priceDialog(const PluginSDK::Context&);
bool priceDialogVisible(const PluginSDK::Context&);
std::string canonicalCurrency(std::string);
bool copyHoveredItem(HWND game);
std::string clipboard(HWND game);
std::optional<market::Lot> copiedItem(std::string);
}
