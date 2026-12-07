#include "ListingHistory.h"
#include <windows.h>
#include <winsqlite/winsqlite3.h>
#include <algorithm>
#include <chrono>
#include <ctime>

namespace merchant {
namespace {
struct DatabaseError {};
void check(int result) {
    if (result != SQLITE_OK)
        throw DatabaseError{};
}
void execute(sqlite3* db, const char* sql) {
    check(sqlite3_exec(db, sql, nullptr, nullptr, nullptr));
}
class Statement {
    sqlite3_stmt* statement{};

  public:
    Statement(sqlite3* db, const char* sql) {
        check(sqlite3_prepare_v2(db, sql, -1, &statement, nullptr));
    }
    Statement(const Statement&) = delete;
    ~Statement() {
        sqlite3_finalize(statement);
    }
    void text(int index, std::string_view value) {
        check(sqlite3_bind_text(statement, index, value.empty() ? "" : value.data(),
                                static_cast<int>(value.size()), SQLITE_TRANSIENT));
    }
    void integer(int index, std::int64_t value) {
        check(sqlite3_bind_int64(statement, index, value));
    }
    void real(int index, double value) {
        check(sqlite3_bind_double(statement, index, value));
    }
    bool next() {
        const int result = sqlite3_step(statement);
        if (result == SQLITE_ROW)
            return true;
        if (result == SQLITE_DONE)
            return false;
        throw DatabaseError{};
    }
    void run() {
        if (next())
            throw DatabaseError{};
        check(sqlite3_reset(statement));
    }
    std::int64_t number(int col) const {
        return sqlite3_column_int64(statement, col);
    }
    double amount(int col) const {
        return sqlite3_column_double(statement, col);
    }
    std::string string(int col) const {
        const auto* text = sqlite3_column_text(statement, col);
        return text ? reinterpret_cast<const char*>(text) : "";
    }
};
}
HistoryTime historyNow() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
bool LotAge::matchesHours(HistoryTime hours, HistoryTime now) const {
    return hours <= 0 || (priceSince > 0 && now >= priceSince && (now - priceSince) / 3600 >= hours);
}
const char* ageUnit(HistoryTime count, bool days, bool russian) {
    if (!russian)
        return days ? (count == 1 ? "day" : "days") : (count == 1 ? "hour" : "hours");
    const auto last = count % 10, lastTwo = count % 100;
    if (lastTwo < 11 || lastTwo > 14) {
        if (last == 1)
            return days ? "день" : "час";
        if (last >= 2 && last <= 4)
            return days ? "дня" : "часа";
    }
    return days ? "дней" : "часов";
}
std::string elapsedLabel(HistoryTime since, HistoryTime now, bool ru) {
    if (since <= 0)
        return "—";
    const auto minutes = std::max<HistoryTime>(0, now - since) / 60;
    if (minutes < 1)
        return ru ? "< 1 мин" : "< 1 min";
    if (minutes < 60)
        return std::to_string(minutes) + (ru ? " мин" : " min");
    const auto hours = minutes / 60;
    const bool days = hours >= 24;
    const auto count = days ? hours / 24 : hours;
    return std::to_string(count) + " " + ageUnit(count, days, ru);
}
std::string localHistoryDate(HistoryTime when) {
    const std::time_t value = static_cast<std::time_t>(when);
    std::tm local{};
    char date[32]{};
    if (localtime_s(&local, &value) || !std::strftime(date, sizeof date, "%Y-%m-%d %H:%M", &local))
        return "—";
    return date;
}
ListingHistory::~ListingHistory() {
    close();
}
void ListingHistory::close() {
    if (db)
        sqlite3_close(db);
    db = nullptr;
    cachedAge = {};
    cachedEvents.clear();
}
void ListingHistory::configure(const std::filesystem::path& directory) {
    close();
    file = directory.empty() ? std::filesystem::path{} : directory / "config" / "listing-history.sqlite";
    failed = false;
}
void ListingHistory::open() {
    if (db)
        return;
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error)
        throw DatabaseError{};
    try {
        check(sqlite3_open16(file.c_str(), &db));
        execute(db, "PRAGMA foreign_keys=ON");
        execute(db,
                "CREATE TABLE IF NOT EXISTS lots("
                "id INTEGER PRIMARY KEY AUTOINCREMENT, tab TEXT NOT NULL, slot INTEGER NOT NULL,"
                "path TEXT NOT NULL, signature TEXT NOT NULL, first_seen INTEGER NOT NULL, UNIQUE(tab,slot));"
                "CREATE TABLE IF NOT EXISTS prices("
                "seq INTEGER PRIMARY KEY, lot INTEGER NOT NULL REFERENCES lots(id) ON DELETE CASCADE,"
                "observed INTEGER NOT NULL, amount REAL NOT NULL, currency TEXT NOT NULL);"
                "CREATE INDEX IF NOT EXISTS prices_by_lot ON prices(lot,seq);");
    } catch (const DatabaseError&) {
        close();
        throw;
    }
}
std::map<int, LotAge> ListingHistory::observe(const std::string& tab, const std::vector<LotObservation>& lots,
                                              bool complete, HistoryTime now) {
    std::map<int, LotAge> ages;
    if (file.empty() || tab.empty() || now <= 0 || (!complete && lots.empty()))
        return ages;
    struct Stored {
        LotAge age;
        std::string path, signature;
        market::Price price;
    };
    try {
        open();
        execute(db, "BEGIN");
        std::map<int, Stored> previous;
        std::string query =
            "SELECT l.slot,l.id,l.first_seen,l.path,l.signature,p.seq,p.observed,p.amount,p.currency "
            "FROM lots l LEFT JOIN prices p ON p.seq=(SELECT max(seq) FROM prices WHERE lot=l.id) "
            "WHERE l.tab=?";
        const bool singleSlot = !complete && lots.size() == 1;
        if (singleSlot)
            query += " AND l.slot=?";
        Statement load(db, query.c_str());
        load.text(1, tab);
        if (singleSlot)
            load.integer(2, lots.front().slot);
        while (load.next()) {
            Stored s;
            s.age = {load.number(1), load.number(5), load.number(2), load.number(6)};
            s.path = load.string(3);
            s.signature = load.string(4);
            s.price = {load.amount(7), load.string(8)};
            previous.emplace(static_cast<int>(load.number(0)), std::move(s));
        }
        Statement add(db, "INSERT INTO lots(tab,slot,path,signature,first_seen) VALUES(?,?,?,?,?)");
        Statement identify(db, "UPDATE lots SET signature=? WHERE id=?");
        Statement remove(db, "DELETE FROM lots WHERE id=?");
        Statement event(db, "INSERT INTO prices(lot,observed,amount,currency) VALUES(?,?,?,?)");
        for (const auto& lot : lots) {
            auto node = previous.extract(lot.slot);
            Stored stored = node.empty() ? Stored{} : std::move(node.mapped());
            auto& age = stored.age;
            const bool replaced =
                stored.path != lot.path ||
                (!stored.signature.empty() && !lot.signature.empty() && stored.signature != lot.signature);
            if (age.id && replaced) {
                remove.integer(1, age.id);
                remove.run();
                stored = {};
            }
            if (!age.id) {
                add.text(1, tab);
                add.integer(2, lot.slot);
                add.text(3, lot.path);
                add.text(4, lot.signature);
                add.integer(5, now);
                add.run();
                age.id = sqlite3_last_insert_rowid(db);
                age.firstSeen = now;
            } else if (stored.signature.empty() && !lot.signature.empty()) {
                identify.text(1, lot.signature);
                identify.integer(2, age.id);
                identify.run();
            } else if (!stored.signature.empty() && lot.signature.empty()) {
                continue;
            }
            if (lot.price && *lot.price != stored.price) {
                const auto when = std::max({now, age.firstSeen, age.priceSince});
                event.integer(1, age.id);
                event.integer(2, when);
                event.real(3, lot.price->amount);
                event.text(4, lot.price->currency);
                event.run();
                age.lastEvent = sqlite3_last_insert_rowid(db);
                age.priceSince = when;
                stored.price = *lot.price;
            }
            if (!stored.price.amount)
                age.priceSince = 0;
            ages.emplace(lot.slot, age);
        }
        if (complete) {
            for (const auto& [slot, missing] : previous) {
                remove.integer(1, missing.age.id);
                remove.run();
            }
        }
        execute(db, "COMMIT");
        failed = false;
    } catch (const DatabaseError&) {
        if (db && !sqlite3_get_autocommit(db))
            sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
        failed = true;
        ages.clear();
    }
    return ages;
}
const std::vector<PriceEvent>& ListingHistory::prices(const LotAge& age) {
    if (cachedAge.id == age.id && cachedAge.lastEvent == age.lastEvent)
        return cachedEvents;
    cachedEvents.clear();
    cachedAge = {};
    if (!db || !age.lastEvent)
        return cachedEvents;
    try {
        Statement query(db, "SELECT observed,amount,currency FROM prices WHERE lot=? ORDER BY seq DESC");
        query.integer(1, age.id);
        while (query.next())
            cachedEvents.push_back({query.number(0), {query.amount(1), query.string(2)}});
        cachedAge = age;
    } catch (const DatabaseError&) {
        cachedEvents.clear();
        failed = true;
    }
    return cachedEvents;
}
}
