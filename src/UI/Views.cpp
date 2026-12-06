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
    shop.drawLanguage(*ctx());
    if (!lastError.empty())
        PluginUi::Hint(lastError.c_str());
}
}
