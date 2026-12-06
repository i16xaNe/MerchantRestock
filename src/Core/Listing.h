#pragma once
#include <string>

namespace market {
struct Price {
    int amount{};
    std::string currency;
    bool operator==(const Price&) const = default;
};

inline std::string show(const Price& price) {
    return price.amount ? std::to_string(price.amount) + " " + price.currency : "—";
}

struct Lot {
    int x{}, y{}, w{1}, h{1}, rarity{}, level{};
    std::string name, base, category, fingerprint, mods;
    Price price;
};
}

