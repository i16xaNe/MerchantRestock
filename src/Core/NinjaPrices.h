#pragma once
#include "TradePrice.h"
#include <map>
#include <set>
#include <filesystem>
#include <optional>

namespace merchant {
struct UniqueQuote {std::string name;double chaos;};
struct UniquePriceRange {std::string category;double low{},high{};};
struct NinjaPrices {
    std::string league,generatedAt;
    std::map<std::string,UniqueQuote> items;
    std::map<std::string,double> currencies;
    std::map<std::string,UniquePriceRange> uniquePrices;
    std::string displayPrice(double lowChaos,double highChaos=0) const;
    const UniqueQuote* findUnique(const market::Lot&,const std::string& copiedName,const std::string& englishName) const;
    bool matchesUniqueBase(const market::Lot&,const std::string& englishName) const;
    static std::string configuredLeague(const std::filesystem::path& directory);
    static NinjaPrices load(const std::filesystem::path& directory);
};
struct NinjaAdvice {
    double chaos;
    bool canLower;
    std::optional<market::Price> target;
};
std::optional<NinjaAdvice> ninjaAdvice(const NinjaPrices&,int rarity,const std::string& englishName,
    const market::Lot&,const std::string& copiedName,const market::Price&,int floor,bool unidentified=false,const std::set<std::string>& excluded={},int exaltedLimit=defaultExaltedLimit);
std::filesystem::path fixerPricesDirectory();
}
