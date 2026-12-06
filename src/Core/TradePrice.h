#pragma once
#include "Listing.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string_view>

namespace merchant {
inline constexpr int defaultExaltedLimit = 200;

inline bool validCurrencyRate(double rate) {
    return std::isfinite(rate) && rate > 0;
}

inline double snapCurrencyInteger(double value) {
    const double nearest = std::round(value);
    const double tolerance = std::min(1e-5, std::abs(value) * std::numeric_limits<float>::epsilon());
    return std::abs(value - nearest) <= tolerance ? nearest : value;
}

struct TradeRates {
    double divine{}, exalted{};
    int exaltedLimit = defaultExaltedLimit;

    double inChaos(std::string_view currency) const {
        if (currency == "Divine Orb")
            return divine;
        if (currency == "Exalted Orb")
            return exalted;
        return currency == "Chaos Orb" ? 1.0 : 0.0;
    }

    std::optional<market::Price> listing(double target, double below, int minimum,
                                         std::string_view originalCurrency) const {
        if (!std::isfinite(target) || target <= 0)
            return {};
        auto offer = [&](double count, const char* currency, double rate) -> std::optional<market::Price> {
            if (count < std::max(1, minimum) || count > std::numeric_limits<int>::max() ||
                count * rate >= below)
                return {};
            return market::Price{static_cast<int>(count), currency};
        };

        const double divines = validCurrencyRate(divine) ? snapCurrencyInteger(target / divine) : 0;
        if (divines >= 1 && divines == std::floor(divines)) {
            if (auto listed = offer(divines, "Divine Orb", divine))
                return listed;
        }

        const double normalized = snapCurrencyInteger(target);
        const double chaos = std::floor(normalized);
        const bool allowExalted = originalCurrency == "Exalted Orb" || normalized != chaos;
        if (divines < 1 && allowExalted && validCurrencyRate(exalted)) {
            const double equivalent = snapCurrencyInteger(target / exalted);
            if (equivalent <= exaltedLimit && minimum <= exaltedLimit && exaltedLimit > 0) {
                const double count = std::max(double(std::max(1, minimum)), std::round(equivalent));
                if (auto listed = offer(count, "Exalted Orb", exalted))
                    return listed;
                if (auto listed = offer(std::floor(equivalent), "Exalted Orb", exalted))
                    return listed;
            }
        }
        return offer(chaos, "Chaos Orb", 1.0);
    }
};
}
