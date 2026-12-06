#include "../Plugin.h"
#include <imgui.h>
#include <plugin_sdk/PluginUi.h>

namespace merchant {
void Manager::DrawSettings() {
    std::lock_guard guard(lock);
    if (!enabled || !ctx()->ImGuiContext)
        return;
    ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
    shop.syncLanguage(*ctx());
    const bool ru = shop.usesRussian();
    if (ImGui::BeginTabBar("##merchantSettings")) {
        if (ImGui::BeginTabItem(tr(ru, "Exclusions###exclusions", "Исключения###exclusions"))) {
            PluginUi::Heading(
                nullptr, tr(ru, "Recommendation exclusions", "Исключения для рекомендаций"),
                tr(ru,
                   "Exclude selected uniques from suggested prices. Percentage discounts are still "
                   "available.",
                   "Отмеченные уники исключаются из рекомендаций. Процентная скидка остаётся доступной."));
            shop.drawBlacklist(*ctx());
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr(ru, "Display###display", "Отображение###display"))) {
            shop.drawLanguage(*ctx());
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr(ru, "Pricing###pricing", "Цены###pricing"))) {
            shop.drawPricingSettings();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (!lastError.empty())
        PluginUi::Hint(lastError.c_str());
}
}
