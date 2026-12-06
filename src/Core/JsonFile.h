#pragma once
#include <windows.h>
#include <roapi.h>
#include <filesystem>
#include <fstream>
#include <string>

namespace merchant {
struct JsonApartment {
    HRESULT init = RoInitialize(RO_INIT_MULTITHREADED);
    bool ready() const {
        return SUCCEEDED(init) || init == RPC_E_CHANGED_MODE;
    }
    ~JsonApartment() {
        if (SUCCEEDED(init))
            RoUninitialize();
    }
};

inline std::string readJsonText(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    const auto size = in.tellg();
    if (size <= 0 || size > 64 * 1024 * 1024)
        return {};
    std::string data(static_cast<size_t>(size), '\0');
    in.seekg(0);
    return in.read(data.data(), size) ? data : std::string{};
}
}
