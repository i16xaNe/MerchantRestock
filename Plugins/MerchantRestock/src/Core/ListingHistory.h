#pragma once
#include "Listing.h"
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

struct sqlite3;

namespace merchant {
using HistoryTime = std::int64_t;
struct PriceEvent {
    HistoryTime when{};
    market::Price price;
};
struct LotAge {
    std::int64_t id{}, lastEvent{};
    HistoryTime firstSeen{}, priceSince{};
    bool matchesHours(HistoryTime hours, HistoryTime now) const;
};
struct LotObservation {
    int slot{};
    std::string_view path, signature;
    std::optional<market::Price> price;
};
HistoryTime historyNow();
const char* ageUnit(HistoryTime count, bool days, bool russian);
std::string elapsedLabel(HistoryTime since, HistoryTime now, bool russian);
std::string localHistoryDate(HistoryTime when);

class ListingHistory {
    std::filesystem::path file;
    sqlite3* db{};
    bool failed{};
    LotAge cachedAge;
    std::vector<PriceEvent> cachedEvents;
    void open();

  public:
    ListingHistory() = default;
    ListingHistory(const ListingHistory&) = delete;
    ListingHistory& operator=(const ListingHistory&) = delete;
    ~ListingHistory();
    void configure(const std::filesystem::path& directory);
    void close();
    bool unavailable() const {
        return failed;
    }
    std::map<int, LotAge> observe(const std::string& tab, const std::vector<LotObservation>& lots,
                                  bool complete, HistoryTime now);
    const std::vector<PriceEvent>& prices(const LotAge& age);
};
}
