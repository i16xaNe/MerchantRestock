#pragma once
#include <imgui.h>
#include <chrono>
#include <filesystem>
#include <optional>

namespace merchant {
class ShopLayout {
    struct Placement {
        int x{}, y{}, width{}, height{}, viewWidth{}, viewHeight{};
        bool operator==(const Placement&) const = default;
    };

    std::filesystem::path file;
    std::optional<Placement> placement, written;
    ImVec2 lastOrigin{}, lastSize{};
    bool applyOnOpen{true};
    std::chrono::steady_clock::time_point retryAt{};

  public:
    void load(const std::filesystem::path& directory);
    void apply(const ImGuiViewport& view, ImVec2 defaultPos, ImVec2 defaultSize);
    void observe(const ImGuiViewport& view, ImVec2 pos, ImVec2 size);
    void flush();
};
}
