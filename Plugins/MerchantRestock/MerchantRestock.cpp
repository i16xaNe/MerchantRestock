#include "src/Shop/ShopController.h"
#include <imgui.h>
#include <plugin_sdk/PluginUi.h>
#include <mutex>

POEFIXER_PLUGIN_INFO(
    "MerchantRestock",
    "Merchant Restock",
    "1.0.5",
    "i16xaNe",
    "View asking prices and locks in your Ange shop and lower selected prices by a percentage or "
    "with unique price suggestions from Fixer's selected source.")

namespace merchant {
class MerchantRestock final : public PluginSDK::Plugin {
  public:
    const char* GetName() const override {
        return "MerchantRestock";
    }
    bool WantsOverlay() const override {
        return true;
    }
    void OnEnable(bool) override;
    void OnDisable() override;
    void DrawUI() override;
    void DrawSettings() override;
    ~MerchantRestock() override;

  private:
    std::mutex lock;
    bool enabled{};
    std::string lastError;
    ShopController shop;
};

void MerchantRestock::OnEnable(bool) {
    std::lock_guard guard(lock);
    shop.loadSettings(DirectoryPath());
    lastError.clear();
    enabled = true;
}

void MerchantRestock::OnDisable() {
    std::lock_guard guard(lock);
    if (enabled)
        shop.stop(*ctx());
    enabled = false;
}

MerchantRestock::~MerchantRestock() {
    OnDisable();
}

void MerchantRestock::DrawUI() {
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

void MerchantRestock::DrawSettings() {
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

extern "C" PLUGIN_API PluginSDK::Plugin* CreatePlugin() {
    return new merchant::MerchantRestock;
}

extern "C" PLUGIN_API void DestroyPlugin(PluginSDK::Plugin* plugin) {
    delete plugin;
}
