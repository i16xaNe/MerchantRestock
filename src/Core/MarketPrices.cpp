#include "MarketPrices.h"
#include "JsonFile.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <format>
#include <limits>
#include <cmath>
#include <algorithm>

namespace merchant {
using namespace winrt::Windows::Data::Json;
static std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = char(c + ('a' - 'A'));
    return s;
}
static std::string field(const JsonObject& item, const wchar_t* name) {
    return winrt::to_string(item.GetNamedString(name, L""));
}
std::filesystem::path fixerPricesDirectory() {
    wchar_t exe[32768];
    const auto length = GetModuleFileNameW(nullptr, exe, 32768);
    if (!length || length >= 32768)
        return {};
    return std::filesystem::path(exe).parent_path() / L"Configs/prices";
}
const char* PriceSelection::sourceName() const {
    if (source == "scout")
        return "poe2scout";
    if (source == "ninja")
        return "poe.ninja";
    return "";
}
std::filesystem::path PriceSelection::snapshotPath(const std::filesystem::path& directory) const {
    return directory / "snapshots" / source / (slug + ".json");
}
PriceSelection MarketPrices::configured(const std::filesystem::path& directory) {
    JsonApartment apartment;
    if (!apartment.ready() || directory.empty())
        return {};
    try {
        const auto objects =
            winrt::get_activation_factory<IJsonObjectStatics>(L"Windows.Data.Json.JsonObject");
        const auto config = objects.Parse(winrt::to_hstring(readJsonText(directory / "config.json")));
        PriceSelection selected{lower(winrt::to_string(config.GetNamedString(L"source", L"ninja"))),
                                field(config, L"league"), field(config, L"leagueValue")};
        if (selected.source == "poe.ninja")
            selected.source = "ninja";
        if (selected.source == "poe2scout")
            selected.source = "scout";
        if (!*selected.sourceName() || selected.league.empty() || selected.slug.empty() ||
            selected.slug.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
            return {};
        return selected;
    } catch (const winrt::hresult_error&) {
        return {};
    }
}
MarketPrices MarketPrices::load(const std::filesystem::path& directory, const PriceSelection& selection) {
    if (directory.empty() || selection.source.empty())
        return {};
    JsonApartment apartment;
    if (!apartment.ready())
        return {};
    try {
        const auto objects =
            winrt::get_activation_factory<IJsonObjectStatics>(L"Windows.Data.Json.JsonObject");
        const auto snapshot =
            objects.Parse(winrt::to_hstring(readJsonText(selection.snapshotPath(directory))));
        if (lower(field(snapshot, L"source")) != selection.sourceName() ||
            lower(field(snapshot, L"league")) != lower(selection.league))
            return {};
        MarketPrices prices;
        prices.selection = selection;
        prices.generatedAt = field(snapshot, L"generatedAt");
        for (const auto& entry : snapshot.GetNamedObject(L"items")) {
            const auto item = entry.Value().GetObject();
            const auto value = item.GetNamedNumber(L"chaos", 0);
            if (!std::isfinite(value) || value <= 0)
                continue;
            const auto key = lower(winrt::to_string(entry.Key()));
            if (field(item, L"category") == "currency")
                prices.currencies[key] = value;
            else if (auto base = lower(field(item, L"basetype")); !base.empty()) {
                const auto uniqueName =
                    key.ends_with(" " + base) ? key.substr(0, key.size() - base.size() - 1) : key;
                if (uniqueName.empty() || uniqueName == base)
                    continue;
                auto [summary, first] = prices.uniquePrices.try_emplace(
                    uniqueName, UniquePriceRange{field(item, L"category"), value, value});
                if (!first) {
                    summary->second.low = std::min(summary->second.low, value);
                    summary->second.high = std::max(summary->second.high, value);
                }
                UniqueQuote quote{uniqueName, value};
                prices.items.insert_or_assign(key, quote);
                prices.items.try_emplace(uniqueName + " " + base, quote);
            }
        }
        prices.currencies["chaos orb"] = 1;
        for (auto [key, label] :
             {std::pair{L"divineInChaos", "divine orb"}, std::pair{L"exaltedInChaos", "exalted orb"}}) {
            const auto rate = snapshot.GetNamedNumber(key, 0);
            if (std::isfinite(rate) && rate > 0)
                prices.currencies[label] = rate;
        }
        return prices;
    } catch (const winrt::hresult_error&) {
        return {};
    }
}
TradeRates MarketPrices::tradeRates() const {
    auto rate = [&](const char* name) {
        const auto it = currencies.find(name);
        return it == currencies.end() ? 0.0 : it->second;
    };
    return {rate("divine orb"), rate("exalted orb")};
}
double MarketPrices::valueInChaos(const market::Price& price) const {
    if (!validCurrencyRate(price.amount))
        return 0;
    if (price.currency == "Chaos Orb")
        return price.amount;
    const auto unit = currencies.find(lower(price.currency));
    const auto value = unit == currencies.end() ? 0 : price.amount * unit->second;
    return validCurrencyRate(value) ? value : 0;
}
std::string MarketPrices::displayPrice(double lowChaos, double highChaos) const {
    if (!std::isfinite(lowChaos) || lowChaos <= 0)
        return "—";
    auto amount = [&](double chaos) {
        const char* unit = "Chaos";
        const auto divine = currencies.find("divine orb");
        const auto exalt = currencies.find("exalted orb");
        if (divine != currencies.end() && divine->second > 0 && chaos >= divine->second) {
            chaos /= divine->second;
            unit = "Divine";
        } else if (chaos < 1 && exalt != currencies.end() && exalt->second > 0) {
            chaos /= exalt->second;
            unit = "Exalted";
        }
        std::string digits;
        if (chaos < 0.01)
            digits = std::format("{:.3g}", chaos);
        else {
            digits = std::format("{:.2f}", chaos);
            while (digits.ends_with('0'))
                digits.pop_back();
            if (digits.ends_with('.'))
                digits.pop_back();
        }
        return std::pair{digits, std::string(unit)};
    };
    auto [first, unit] = amount(lowChaos);
    if (std::isfinite(highChaos) && highChaos > lowChaos) {
        const auto [last, lastUnit] = amount(highChaos);
        if (lastUnit != unit)
            return first + " " + unit + " – " + last + " " + lastUnit;
        if (first != last)
            return first + " – " + last + " " + unit;
    }
    return first + " " + unit;
}
bool MarketPrices::matchesUniqueBase(const market::Lot& item, const std::string& englishName) const {
    const auto base = lower(item.base);
    if (base.empty() || items.empty())
        return false;
    for (const auto* name : {&item.name, &englishName}) {
        const auto key = lower(*name);
        if (!key.empty() && key != base && items.contains(key + " " + base))
            return true;
    }
    return false;
}
const UniqueQuote* MarketPrices::findUnique(const market::Lot& item, const std::string& copiedName,
                                            const std::string& englishName) const {
    const auto base = lower(item.base);
    for (const auto* name : {&copiedName, &item.name, &englishName}) {
        const auto key = lower(*name);
        if (key.empty() || key == base)
            continue;
        auto found = items.find(key + " " + base);
        if (found == items.end())
            found = items.find(key);
        if (found != items.end())
            return &found->second;
    }
    return nullptr;
}
std::optional<PriceAdvice> priceAdvice(const MarketPrices& prices, int rarity, const std::string& englishName,
                                       const market::Lot& item, const std::string& copiedName,
                                       const market::Price& listed, int floor, bool unidentified,
                                       const std::set<std::string>& excluded) {
    if (rarity != 3 || prices.items.empty())
        return {};
    const auto unit = prices.currencies.find(lower(listed.currency));

    const auto* entry = prices.findUnique(item, copiedName, englishName);
    if (!entry || excluded.contains(entry->name))
        return {};
    const double quote = entry->chaos;
    const double current = unit == prices.currencies.end() ? 0.0 : listed.amount * unit->second;
    const bool aboveMarket = current > quote * (1 + 1e-6);
    if (quote <= 0 || (!unidentified && !aboveMarket))
        return {};
    const auto trade = prices.tradeRates();
    const double limit = aboveMarket ? current * (1 - 1e-6) : std::numeric_limits<double>::infinity();
    bool missingRate = false;
    auto target = trade.roundedListing(quote, limit, floor, &missingRate);
    if ((!target || target->currency != "Divine Orb") && !isTradeCurrency(listed.currency) &&
        unit != prices.currencies.end() && validCurrencyRate(unit->second)) {
        const double count = std::max(double(std::max(1, floor)), std::round(quote / unit->second));
        const double value = count * unit->second;
        if (count <= std::numeric_limits<int>::max() && value < limit &&
            (!target || std::abs(value - quote) + quote * 1e-6 <
                            std::abs(target->amount * trade.inChaos(target->currency) - quote)))
            target = market::Price{static_cast<int>(count), listed.currency};
    }
    PriceAdvice advice{quote, aboveMarket && target.has_value(), target, missingRate && !target};
    return advice;
}
}
