#pragma once
#include <filesystem>

namespace merchant {
class MenuLanguage {
    std::filesystem::path directory;
    int selected{};

public:
    bool load(const std::filesystem::path& pluginDirectory);
    bool save(int mode);
    int mode() const { return selected; }
};
}
