#include "ListingMatch.h"
#include "ShopRows.h"
#include <charconv>
#include <cmath>
#include <sstream>
#include <winrt/base.h>

namespace merchant {
using market::Lot;

static std::string itemWords(std::string text) {
    text = price_screen::plainText(std::move(text));
    for (const auto& [from, to] : std::initializer_list<std::pair<std::string, std::string>>{
             {"\xC2\xA0", " "}, {"\xE2\x80\xAF", " "}, {"’", "'"}, {"‘", "'"}, {"‑", "-"}}) {
        for (auto pos = text.find(from); pos != text.npos; pos = text.find(from, pos + to.size()))
            text.replace(pos, from.size(), to);
    }
    std::istringstream input(spacedName(text));
    std::string result, word;
    while (input >> word) {
        if (!result.empty())
            result += ' ';
        result += word;
    }
    return result;
}

static bool containsBase(const std::string& title, const std::string& base) {
    if (base.empty())
        return false;
    for (size_t start = 0; start < title.size();) {
        auto end = start + base.size();
        if (end <= title.size() && (end == title.size() || title[end] == ' ') &&
            price_screen::equalText(title.substr(start, base.size()), base))
            return true;
        const auto space = title.find(' ', start);
        if (space == title.npos)
            break;
        start = space + 1;
    }
    return false;
}

static std::string foldLatinAccents(std::string text) {
    if (text.empty())
        return text;
    const auto title = winrt::to_hstring(text);
    const int size = FoldStringW(MAP_COMPOSITE, title.c_str(), title.size(), nullptr, 0);
    if (size <= 0)
        return text;
    std::wstring decomposed(size, L'\0'), normalized;
    if (!FoldStringW(MAP_COMPOSITE, title.c_str(), title.size(), decomposed.data(), size))
        return text;
    bool latin = false;
    for (wchar_t ch : decomposed) {
        if (ch >= L'\u0300' && ch <= L'\u036f') {
            if (latin)
                continue;
        } else {
            latin = (ch >= L'A' && ch <= L'Z') || (ch >= L'a' && ch <= L'z');
        }
        normalized += ch;
    }
    const int composedSize = FoldStringW(MAP_PRECOMPOSED, normalized.data(), int(normalized.size()), nullptr, 0);
    if (composedSize <= 0)
        return text;
    std::wstring composed(composedSize, L'\0');
    if (!FoldStringW(MAP_PRECOMPOSED, normalized.data(), int(normalized.size()), composed.data(), composedSize))
        return text;
    return winrt::to_string(composed);
}

std::string dialogName(std::string text) {
    text = itemWords(std::move(text));
    for (std::string_view suffix : {" ' s ", "' s ", " 's ", "'s "}) {
        for (auto pos = text.find(suffix); pos != text.npos; pos = text.find(suffix, pos + 1))
            text.replace(pos, suffix.size(), "s ");
    }
    return foldLatinAccents(std::move(text));
}

bool matchesOcrBase(const Lot& item, const std::string& title) {
    const auto name = dialogName(item.name), base = dialogName(item.base);
    if (name.empty() || base.empty() || price_screen::equalText(name, base) ||
        title.size() != name.size() + 1 + base.size() || title[name.size()] != ' ' ||
        !price_screen::equalText(title.substr(0, name.size()), name))
        return false;
    auto suffix = title.substr(name.size() + 1);
    for (size_t i = 0; i < base.size(); ++i) {
        if ((base[i] == 'f' || base[i] == 'F') && (suffix[i] == 't' || suffix[i] == 'T')) {
            suffix[i] = base[i];
            return price_screen::equalText(suffix, base);
        }
    }
    return false;
}

std::optional<std::string> dialogCurrency(const Lot& item, const price_screen::Reading& r, bool ru,
                                         const std::string& sdkBase, bool unidentified, bool sameItem) {
    if (!r.error.empty() || !price_screen::equalText(r.button, ru ? "Выставить" : "List Item") ||
        r.currency.empty())
        return {};
    const auto title = dialogName(r.item);
    bool matches = price_screen::equalText(title, dialogName(item.name)) ||
                   price_screen::equalText(title, dialogName(item.name + " " + item.base)) ||
                   (ru && !item.base.empty() && !item.name.empty() &&
                    price_screen::equalText(title, dialogName(item.base + " " + item.name)));
    if (!matches && sameItem && !unidentified && !r.itemFromSdk)
        matches = matchesOcrBase(item, title);
    if (!matches && unidentified)
        matches = price_screen::equalText(title, dialogName(sdkBase));
    if (!matches && item.rarity == 1 && containsBase(dialogName(item.name), dialogName(sdkBase)))
        matches = price_screen::equalText(title, dialogName(sdkBase));
    if (!matches && sameItem && !unidentified && item.rarity == 2 && item.name == item.base) {
        const auto base = dialogName(item.base);
        if (!base.empty() && title.size() > base.size()) {
            const auto start = title.size() - base.size();
            matches = title[start - 1] == ' ' && price_screen::equalText(title.substr(start), base);
        }
    }
    if (!matches)
        return {};
    return canonicalCurrency(r.currency);
}

static std::optional<double> fieldNumber(std::string text) {
    for (const std::string space : {"\xC2\xA0", "\xE2\x80\xAF"}) {
        for (auto pos = text.find(space); pos != text.npos; pos = text.find(space, pos + 1))
            text.replace(pos, space.size(), " ");
    }
    const auto decimal = text.find_first_of(".,");
    std::string fraction;
    if (decimal != text.npos) {
        fraction = text.substr(decimal + 1);
        if (fraction.empty() || fraction.find_first_not_of("0123456789") != fraction.npos)
            return {};
        text.resize(decimal);
    }
    if (text.empty() || text.find_first_not_of("0123456789 ") != text.npos)
        return {};
    const auto first = text.find(' ');
    if (first != text.npos) {
        if (first == 0 || first > 3)
            return {};
        for (auto start = first; start < text.size(); start += 4) {
            if (text[start] != ' ' || start + 4 > text.size() ||
                text.substr(start + 1, 3).find_first_not_of("0123456789") != text.npos)
                return {};
        }
        std::erase(text, ' ');
    }
    if (!fraction.empty())
        text += "." + fraction;
    double amount{};
    auto [end, ec] =
        std::from_chars(text.data(), text.data() + text.size(), amount, std::chars_format::fixed);
    if (ec != std::errc{} || end != text.data() + text.size() || amount <= 0)
        return {};
    return amount;
}

std::optional<double> fieldAmount(const std::string& text) {
    const auto slash = text.find('/');
    const auto amount = fieldNumber(text.substr(0, slash));
    if (slash == text.npos)
        return amount;
    const auto denominator = fieldNumber(text.substr(slash + 1));
    if (!amount || !denominator || !std::isfinite(*amount / *denominator))
        return {};
    return *amount / *denominator;
}

bool matchesCopiedLot(const Lot& lot, const Lot& copied) {
    if (lot.level && copied.level && copied.level != lot.level)
        return false;
    if (lot.rarity && lot.rarity != copied.rarity)
        return false;
    const auto base = foldLatinAccents(itemWords(lot.base)), name = foldLatinAccents(itemWords(lot.name));
    const auto copiedBase = foldLatinAccents(itemWords(copied.base)), title = foldLatinAccents(itemWords(copied.name));
    const bool single = price_screen::equalText(title, copiedBase);
    bool sameBase = price_screen::equalText(base, copiedBase);
    if (!sameBase && single && copied.rarity == 1)
        sameBase = containsBase(title, base);
    const auto hasLine = [&](std::string_view word) {
        return copied.mods.starts_with(std::string(word) + "\n") ||
               copied.mods.find("\n" + std::string(word) + "\n") != copied.mods.npos;
    };
    const bool hiddenTitle = title == "Unidentified" || title == "Неопознано";
    const bool unidentified =
        hiddenTitle || hasLine("Unidentified") || hasLine("Неопознано") || hasLine("Неопознанный предмет");
    if (!sameBase && single) {
        for (const auto prefix :
             {"Superior ", "Исключительный ", "Исключительная ", "Исключительное ", "Исключительные "})
            if (title.starts_with(prefix) &&
                price_screen::equalText(title.substr(std::string_view(prefix).size()), base))
                sameBase = true;
    }
    if (!base.empty() && !sameBase)
        return false;
    if (name.empty() || price_screen::equalText(name, base))
        return sameBase;
    if (sameBase && unidentified && (single || hiddenTitle))
        return true;
    return price_screen::equalText(name, title) ||
           price_screen::equalText(name, foldLatinAccents(itemWords(copied.name + " " + copied.base)));
}
}
