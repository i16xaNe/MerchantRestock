#pragma once
#include "Listing.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string_view>

namespace merchant {
inline constexpr int defaultExaltedLimit = 200;

inline bool isTradeCurrency(std::string_view currency) {
    return currency == "Chaos Orb" || currency == "Divine Orb" || currency == "Exalted Orb";
}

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

    std::optional<market::Price> listing(double targetChaos, double upperBoundChaos, int minimum,
                                         std::string_view originalCurrency) const {
        if (!std::isfinite(targetChaos) || targetChaos <= 0)
            return {};
        const int minimumCount = std::max(1, minimum);
        auto offer = [&](double count, const char* currency, double rate) -> std::optional<market::Price> {
            if (count < minimumCount || count > std::numeric_limits<int>::max() ||
                count * rate >= upperBoundChaos)
                return {};
            return market::Price{static_cast<int>(count), currency};
        };

        const double divines = validCurrencyRate(divine) ? snapCurrencyInteger(targetChaos / divine) : 0;
        if (divines >= 1 && divines == std::floor(divines)) {
            if (auto listed = offer(divines, "Divine Orb", divine))
                return listed;
        }

        const double normalizedChaos = snapCurrencyInteger(targetChaos);
        const double wholeChaos = std::floor(normalizedChaos);
        const bool preferExalted = originalCurrency == "Exalted Orb" || normalizedChaos != wholeChaos;
        if (divines < 1 && preferExalted && exaltedLimit >= minimumCount && validCurrencyRate(exalted)) {
            const double equivalent = snapCurrencyInteger(targetChaos / exalted);
            if (equivalent <= exaltedLimit) {
                const double count = std::max(double(minimumCount), std::round(equivalent));
                if (auto listed = offer(count, "Exalted Orb", exalted))
                    return listed;
                if (auto listed = offer(std::floor(equivalent), "Exalted Orb", exalted))
                    return listed;
            }
        }
        return offer(wholeChaos, "Chaos Orb", 1.0);
    }
};
}
