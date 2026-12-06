#pragma once
#include "../Game/MerchantScanner.h"
#include "../Art/ItemArt.h"
#include "../UI/Language.h"

namespace merchant {
struct ShopRow {
    market::Lot lot;
    market::Price current;
    bool checked{}, attempted{}, reserved{};
    Message readIssue;
    std::string displayName, copiedName, copiedKey, description, cardClass;
    int cardRarity{};
    int artTile{-1};
    bool unidentified{};
    std::string artName;
    std::string copiedBase, iconPath, englishName;
    POINT hoverPoint{};
    uintptr_t address{};
    static constexpr int iconSize = inventoryIconSize;
    std::vector<uint32_t> icon;
    const std::string& marketName() const {
        return artName.empty() ? copiedName : artName;
    }
};
bool sameSlot(const market::Lot&, const market::Lot&);
std::vector<ShopRow> refreshRows(const std::vector<ShopRow>&, const Frame&);
std::string spacedName(const std::string& name);
std::string fullName(const market::Lot& lot);
void loadIcons(HWND, const Frame&, std::vector<ShopRow>&, bool updateArt = true, int lockSlot = -1,
               Rect menu = {});
std::string activeHeader(const PluginSDK::Context&, const Panel&, Rect grid);
}
