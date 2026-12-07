#pragma once
#include <charconv>
#include <string>
#include <utility>

namespace market {
struct Price {
    double amount{};
    std::string currency;
    Price() = default;
    Price(double value, std::string unit) : amount(value), currency(std::move(unit)) {}
    Price(int value, std::string unit) : Price(static_cast<double>(value), std::move(unit)) {}
    bool operator==(const Price&) const = default;
};

inline std::string amountText(double value) {
    char buffer[384];
    auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed);
    return error == std::errc{} ? std::string(buffer, end) : std::string{};
}

inline std::string show(const Price& price) {
    return price.amount ? amountText(price.amount) + " " + price.currency : "—";
}

struct Lot {
    int x{}, y{}, w{1}, h{1}, rarity{}, level{};
    std::string name, base, category, fingerprint, mods;
    Price price;
    std::string historySignature;
};
}
