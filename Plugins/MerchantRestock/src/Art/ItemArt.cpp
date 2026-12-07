#include "ItemArt.h"
#include <windows.h>
#include <charconv>
#include <cstring>
#include <string_view>
#include <unordered_map>

extern "C" IMAGE_DOS_HEADER __ImageBase;
namespace merchant {
namespace {
constexpr size_t pixelsPerTile = inventoryIconSize * inventoryIconSize;
std::string_view resource(int id) {
    const auto module = reinterpret_cast<HMODULE>(&__ImageBase);
    const auto entry = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    if (!entry)
        return {};
    const auto data = LockResource(LoadResource(module, entry));
    return data ? std::string_view(static_cast<const char*>(data), SizeofResource(module, entry))
                : std::string_view{};
}
struct ArtCatalog {
    std::string_view pixels = resource(101);
    std::unordered_map<std::string_view, int> index;
    std::map<std::string, UniqueArt> uniques;
    std::map<std::string, const UniqueArt*> localized;
    ArtCatalog() {
        auto tsv = resource(102);
        while (!tsv.empty()) {
            const auto nl = tsv.find('\n');
            auto line = tsv.substr(0, nl);
            tsv.remove_prefix(nl == tsv.npos ? tsv.size() : nl + 1);
            if (line.ends_with('\r'))
                line.remove_suffix(1);
            const auto tab = line.find('\t');
            if (tab == line.npos)
                continue;
            int tile = -1;
            const auto end = line.data() + line.size();
            const auto result = std::from_chars(line.data() + tab + 1, end, tile);
            if (result.ec != std::errc{} || result.ptr != end || tile < 0 ||
                size_t(tile) >= pixels.size() / (4 * pixelsPerTile))
                continue;
            const auto key = line.substr(0, tab);
            index.emplace(key, tile);
            if (key.starts_with("catalog/")) {
                const auto slash = key.find('/', 8);
                if (slash == key.npos)
                    continue;
                std::string display(key.substr(slash + 1)), name = display;
                for (char& c : name)
                    if (c >= 'A' && c <= 'Z')
                        c = char(c + ('a' - 'A'));
                uniques.emplace(name, UniqueArt{display, std::string(key.substr(8, slash - 8)), tile});
            }
        }
        auto cards = resource(103);
        UniqueArt* item = nullptr;
        CardText* language = nullptr;
        while (!cards.empty()) {
            const auto nl = cards.find('\n');
            auto line = cards.substr(0, nl);
            cards.remove_prefix(nl == cards.npos ? cards.size() : nl + 1);
            if (line.ends_with('\r'))
                line.remove_suffix(1);
            if (line.empty())
                continue;
            const auto value = line.substr(1);
            if (line.front() == '@') {
                const auto it = uniques.find(std::string(value));
                item = it == uniques.end() ? nullptr : &it->second;
                language = nullptr;
            } else if (line.front() == '%' && item) {
                language = value == "en" ? &item->en : &item->ru;
            } else if (language)
                switch (line.front()) {
                case '=':
                    language->name = value;
                    break;
                case ':':
                    language->base = value;
                    break;
                case '+':
                    if (!language->stats.empty())
                        language->stats += '\n';
                    language->stats += value;
                    break;
                case '~':
                    language->lore = value;
                    break;
                }
        }
        for (const auto& [key, art] : uniques)
            if (!art.ru.name.empty())
                localized.emplace(art.ru.name, &art);
    }
};
const ArtCatalog& catalog() {
    static const ArtCatalog value;
    return value;
}
}
int inventoryArtTile(const std::string& path, const std::string& name, const std::string& english,
                     int rarity) {
    const auto& index = catalog().index;
    if (rarity == 3 || rarity == 0) {
        for (const auto* alias : {&name, &english}) {
            if (alias->empty())
                continue;
            std::string key = "unique/" + *alias;
            for (char& c : key)
                if (c >= 'A' && c <= 'Z')
                    c = char(c + ('a' - 'A'));
            if (!path.empty())
                if (auto variant = index.find(key + "/" + path); variant != index.end())
                    return variant->second;
            if (auto it = index.find(key); it != index.end())
                return it->second;
        }
    }
    if (rarity == 3)
        return -1;
    auto it = index.find(path);
    return it == index.end() ? -1 : it->second;
}
std::vector<uint32_t> inventoryArtPixels(int tile) {
    const auto bytes = catalog().pixels;
    if (tile < 0 || size_t(tile) >= bytes.size() / (4 * pixelsPerTile))
        return {};
    std::vector<uint32_t> result(pixelsPerTile);
    std::memcpy(result.data(), bytes.data() + size_t(tile) * 4 * pixelsPerTile, 4 * pixelsPerTile);
    return result;
}
const std::map<std::string, UniqueArt>& inventoryUniques() {
    return catalog().uniques;
}
const UniqueArt* findUniqueArt(std::string name) {
    const auto& data = catalog();
    if (auto it = data.localized.find(name); it != data.localized.end())
        return it->second;
    for (char& c : name)
        if (c >= 'A' && c <= 'Z')
            c = char(c + ('a' - 'A'));
    auto it = data.uniques.find(name);
    return it == data.uniques.end() ? nullptr : &it->second;
}
}
