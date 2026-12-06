#include "ShopSettings.h"
#include "JsonFile.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace merchant {
using namespace winrt::Windows::Data::Json;

namespace {
std::filesystem::path settingsFile(const std::filesystem::path& directory) {
    return directory / "config" / "settings.json";
}

bool removeLegacy(const std::filesystem::path& file) {
    return DeleteFileW(file.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
}

bool readSettings(const std::filesystem::path& file, JsonObject& result) {
    const auto text = readJsonText(file);
    return !text.empty() && winrt::get_activation_factory<IJsonObjectStatics>(L"Windows.Data.Json.JsonObject")
                                .TryParse(winrt::to_hstring(text), result);
}
}

bool ShopSettings::load(const std::filesystem::path& pluginDirectory) {
    directory = pluginDirectory;
    selected = 0;
    limit = defaultExaltedLimit;
    if (directory.empty())
        return false;
    const auto file = settingsFile(directory);
    const auto legacy = directory / "ui-language.txt";
    std::error_code error;
    if (std::filesystem::exists(file, error)) {
        JsonApartment apartment;
        if (!apartment.ready())
            return false;
        try {
            JsonObject settings{nullptr};
            if (!readSettings(file, settings))
                return false;
            const double cap = settings.GetNamedNumber(L"maxExaltedPerListing", defaultExaltedLimit);
            if (cap >= 0 && cap <= std::numeric_limits<int>::max() && cap == std::floor(cap))
                limit = static_cast<int>(cap);
            if (settings.HasKey(L"language")) {
                const double value = settings.GetNamedNumber(L"language");
                if (value != 0 && value != 1 && value != 2)
                    return false;
                selected = static_cast<int>(value);
                return removeLegacy(legacy);
            }
        } catch (const winrt::hresult_error&) {
            return false;
        }
    }
    if (error)
        return false;

    std::string previous;
    {
        std::ifstream input(legacy);
        if (!input)
            return !std::filesystem::exists(legacy, error) && !error;
        if (!std::getline(input, previous))
            return false;
    }
    selected = previous == "ru" ? 2 : previous == "en" ? 1 : 0;
    return save(selected, limit);
}

bool ShopSettings::save(int mode, int exaltedLimit) {
    if (directory.empty() || mode < 0 || mode > 2 || exaltedLimit < 0)
        return false;
    JsonApartment apartment;
    if (!apartment.ready())
        return false;

    const auto file = settingsFile(directory);
    auto temporary = file;
    temporary += L".tmp";
    try {
        std::error_code error;
        std::filesystem::create_directories(file.parent_path(), error);
        if (error)
            return false;
        JsonObject settings{nullptr};
        const bool exists = std::filesystem::exists(file, error);
        if (error)
            return false;
        if (exists) {
            if (!readSettings(file, settings))
                return false;
        } else {
            settings = winrt::get_activation_factory<IJsonObjectStatics>(L"Windows.Data.Json.JsonObject")
                           .Parse(L"{}");
        }
        const auto values = winrt::get_activation_factory<IJsonValueStatics>(L"Windows.Data.Json.JsonValue");
        settings.SetNamedValue(L"language", values.CreateNumberValue(mode));
        settings.SetNamedValue(L"maxExaltedPerListing", values.CreateNumberValue(exaltedLimit));
        const auto text = winrt::to_string(settings.Stringify());
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << text << '\n';
        out.close();
        if (!out ||
            !MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return false;
        selected = mode;
        limit = exaltedLimit;
        return removeLegacy(directory / "ui-language.txt");
    } catch (const winrt::hresult_error&) {
        return false;
    }
}
}
