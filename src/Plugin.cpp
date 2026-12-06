#include "Plugin.h"
#include <imgui.h>

namespace merchant {
void Manager::OnEnable(bool) {
    std::lock_guard guard(lock);
    shop.loadSettings(DirectoryPath());
    lastError.clear();
    enabled = true;
}
void Manager::OnDisable() {
    std::lock_guard guard(lock);
    if (enabled)
        shop.stop(*ctx());
    enabled = false;
}
Manager::~Manager() {
    OnDisable();
}
void Manager::DrawUI() {
    std::lock_guard guard(lock);
    if (!enabled || !ctx()->ImGuiContext)
        return;
    ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
    try {
        shop.frame(*ctx());
    } catch (const std::exception& e) {
        lastError = e.what();
        shop.stop(*ctx());
    }
}
}
POEFIXER_PLUGIN_INFO("MerchantRestock", "Merchant Restock", "1.0.3", "i16xaNe",
                     "View your Ange shop, scan listing prices and lower selected prices by a percentage or "
                     "with unique price suggestions from Fixer's selected source.")
extern "C" PLUGIN_API PluginSDK::Plugin* CreatePlugin() {
    return new merchant::Manager;
}
extern "C" PLUGIN_API void DestroyPlugin(PluginSDK::Plugin* plugin) {
    delete plugin;
}
