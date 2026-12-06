#pragma once
#include "TradePrice.h"
#include <map>
#include <set>
#include <filesystem>
#include <optional>

namespace merchant {
struct UniqueQuote {
    std::string name;
    double chaos;
};
struct UniquePriceRange {
    std::string category;
    double low{}, high{};
};
struct PriceSelection {
    std::string source, slug, league;
    bool operator==(const PriceSelection&) const = default;
    const char* sourceName() const;
    std::filesystem::path snapshotPath(const std::filesystem::path& directory) const;
};
struct MarketPrices {
    PriceSelection selection;
    std::string generatedAt;
    std::map<std::string, UniqueQuote> items;
    std::map<std::string, double> currencies;
    std::map<std::string, UniquePriceRange> uniquePrices;
    std::string displayPrice(double lowChaos, double highChaos = 0) const;
    const UniqueQuote* findUnique(const market::Lot&, const std::string& copiedName,
                                  const std::string& englishName) const;
    bool matchesUniqueBase(const market::Lot&, const std::string& englishName) const;
    TradeRates tradeRates(int exaltedLimit = defaultExaltedLimit) const;
    static PriceSelection configured(const std::filesystem::path& directory);
    static MarketPrices load(const std::filesystem::path& directory, const PriceSelection& selection);
    static MarketPrices load(const std::filesystem::path& directory) {
        return load(directory, configured(directory));
    }
};
struct PriceAdvice {
    double chaos;
    bool canLower;
    std::optional<market::Price> target;
};
std::optional<PriceAdvice> priceAdvice(const MarketPrices&, int rarity, const std::string& englishName,
                                       const market::Lot&, const std::string& copiedName,
                                       const market::Price&, int floor, bool unidentified = false,
                                       const std::set<std::string>& excluded = {},
                                       int exaltedLimit = defaultExaltedLimit);
std::filesystem::path fixerPricesDirectory();
}
