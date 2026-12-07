#pragma once
#include "../Core/Listing.h"
#include "../Game/PriceScreen.h"
#include <optional>

namespace merchant {
bool matchesCopiedLot(const market::Lot& item, const market::Lot& copied);
std::string dialogName(std::string text);
bool matchesOcrBase(const market::Lot& item, const std::string& title);
std::optional<std::string> dialogCurrency(const market::Lot& item, const price_screen::Reading& reading,
                                          bool russian, const std::string& sdkBase = {},
                                          bool unidentified = false, bool sameItem = false);
std::optional<double> fieldAmount(const std::string& text);
}
