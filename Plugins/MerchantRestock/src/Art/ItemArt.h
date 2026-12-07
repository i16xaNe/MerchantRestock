#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace merchant {
inline constexpr int inventoryIconSize = 64;
int inventoryArtTile(const std::string& path, const std::string& name, const std::string& english,
                     int rarity);
std::vector<uint32_t> inventoryArtPixels(int tile);
struct CardText {
    std::string name, base, stats, lore;
};
struct UniqueArt {
    std::string displayName, category;
    int tile;
    CardText en, ru;
    const CardText& text(bool russian) const {
        return russian ? ru : en;
    }
};
const UniqueArt* findUniqueArt(std::string name);
const std::map<std::string, UniqueArt>& inventoryUniques();
}
