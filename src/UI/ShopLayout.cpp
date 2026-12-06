#include "ShopLayout.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <locale>

namespace merchant {
void ShopLayout::load(const std::filesystem::path& directory) {
    file = directory / "ange-window.txt";
    applyOnOpen = true;
    retryAt = {};
    placement.reset();
    std::ifstream input(file);
    input.imbue(std::locale::classic());
    Placement p;
    if (input >> p.x >> p.y >> p.width >> p.height >> p.viewWidth >> p.viewHeight) {
        input >> std::ws;
        if (input.eof() && p.width > 0 && p.height > 0 && p.viewWidth > 0 && p.viewHeight > 0)
            placement = p;
    }
    written = placement;
}

void ShopLayout::apply(const ImGuiViewport& view, ImVec2 pos, ImVec2 size) {
    const auto origin = view.WorkPos, area = view.WorkSize;
    if (area.x <= 0 || area.y <= 0)
        return;
    const ImVec2 minimum{std::min(320.f, area.x), std::min(240.f, area.y)};
    ImGui::SetNextWindowSizeConstraints(minimum, area);
    if (!applyOnOpen && lastOrigin.x == origin.x && lastOrigin.y == origin.y && lastSize.x == area.x &&
        lastSize.y == area.y)
        return;

    if (placement) {
        const auto& p = *placement;
        const float sx = area.x / p.viewWidth, sy = area.y / p.viewHeight;
        pos = {origin.x + std::round(p.x * sx), origin.y + std::round(p.y * sy)};
        size = {std::round(p.width * sx), std::round(p.height * sy)};
    }
    size.x = std::clamp(size.x, minimum.x, area.x);
    size.y = std::clamp(size.y, minimum.y, area.y);
    pos.x = std::clamp(pos.x, origin.x, origin.x + (area.x - size.x));
    pos.y = std::clamp(pos.y, origin.y, origin.y + (area.y - size.y));
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    lastOrigin = origin;
    lastSize = area;
    applyOnOpen = false;
}

void ShopLayout::observe(const ImGuiViewport& view, ImVec2 pos, ImVec2 size) {
    if (view.WorkSize.x < 1 || view.WorkSize.y < 1 || size.x < 1 || size.y < 1)
        return;
    placement = Placement{int(std::lround(pos.x - view.WorkPos.x)),
                          int(std::lround(pos.y - view.WorkPos.y)),
                          int(std::lround(size.x)),
                          int(std::lround(size.y)),
                          int(std::lround(view.WorkSize.x)),
                          int(std::lround(view.WorkSize.y))};
}

void ShopLayout::flush() {
    if (file.empty() || !placement || placement == written)
        return;
    const auto now = std::chrono::steady_clock::now();
    if (now < retryAt)
        return;
    auto temporary = file;
    temporary += L".tmp";
    const auto& p = *placement;
    std::ofstream out(temporary, std::ios::trunc);
    out.imbue(std::locale::classic());
    out << p.x << ' ' << p.y << ' ' << p.width << ' ' << p.height << ' ' << p.viewWidth << ' ' << p.viewHeight
        << '\n';
    out.close();
    if (out && MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING))
        written = p;
    else
        retryAt = now + std::chrono::seconds(2);
}
}
