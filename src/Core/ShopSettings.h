#pragma once
#include "TradePrice.h"
#include <filesystem>

namespace merchant {
class ShopSettings {
    std::filesystem::path directory;
    int selected{};
    int limit{defaultExaltedLimit};

  public:
    bool load(const std::filesystem::path& pluginDirectory);
    bool save(int mode, int exaltedLimit);
    int mode() const {
        return selected;
    }
    int exaltedLimit() const {
        return limit;
    }
};
}
