#pragma once
#include "Listing.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string_view>

namespace merchant {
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

inline double nearestListingAmount(double amount) {
    return std::ceil(snapCurrencyInteger(2 * amount) / 2 - .5);
}

struct TradeRates {
    double divine{}, exalted{};

    double inChaos(std::string_view currency) const {
        if (currency == "Divine Orb")
            return divine;
        if (currency == "Exalted Orb")
            return exalted;
        return currency == "Chaos Orb" ? 1.0 : 0.0;
    }

    std::optional<market::Price> discountedListing(const market::Price& price, int percent, int minimum,
                                                  bool* missingRate = nullptr) const {
        if (missingRate)
            *missingRate = false;
        if (price.amount <= 0 || percent < 1 || percent > 100)
            return {};

        const double discounted = percent == 100 ? double(minimum) : price.amount * (100 - percent) / 100.0;
        if (!isTradeCurrency(price.currency) || (price.currency == "Divine Orb" && discounted >= 1)) {
            const double count = price.currency == "Divine Orb"
                                     ? std::floor(snapCurrencyInteger(discounted))
                                     : std::max(double(minimum), std::round(discounted));
            if (count < minimum || count >= price.amount || count > std::numeric_limits<int>::max())
                return {};
            return market::Price{count, price.currency};
        }

        const double unit = inChaos(price.currency);
        if (!validCurrencyRate(unit)) {
            if (missingRate)
                *missingRate = true;
            return {};
        }
        return roundedListing(discounted * unit, price.amount * unit, minimum, missingRate);
    }

    std::optional<market::Price> roundedListing(double targetChaos, double upperBoundChaos, int minimum,
                                                bool* missingRate = nullptr) const {
        if (missingRate)
            *missingRate = false;
        if (!validCurrencyRate(targetChaos) || !(upperBoundChaos > 0))
            return {};

        const int minimumCount = std::max(1, minimum);
        double unit = 1;
        double count;
        const char* currency;
        const double chaos = snapCurrencyInteger(targetChaos);
        const double divines = validCurrencyRate(divine) ? snapCurrencyInteger(targetChaos / divine) : 0;
        if (divines >= 1) {
            currency = "Divine Orb";
            unit = divine;
            count = std::floor(divines);
        } else if (chaos >= 1 && validCurrencyRate(divine)) {
            currency = "Chaos Orb";
            count = std::floor(chaos);
        } else if (chaos < 1 && validCurrencyRate(exalted)) {
            currency = "Exalted Orb";
            unit = exalted;
            const double amount = snapCurrencyInteger(targetChaos / exalted);
            const double chaosCap = std::floor(snapCurrencyInteger(1 / exalted));
            count = std::min(chaosCap, std::max(double(minimumCount), nearestListingAmount(amount)));
            if (count >= snapCurrencyInteger(upperBoundChaos / exalted))
                count = std::floor(amount);
        } else {
            if (missingRate)
                *missingRate = true;
            return {};
        }
        if (count < minimumCount || count > std::numeric_limits<int>::max() ||
            count >= snapCurrencyInteger(upperBoundChaos / unit))
            return {};
        return market::Price{static_cast<int>(count), currency};
    }
};
}
