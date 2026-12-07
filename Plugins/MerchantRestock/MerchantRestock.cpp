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
    const char* GetName() const override { return "MerchantRestock"; }
    bool WantsOverlay() const override { return true; }

    ~MerchantRestock() override { OnDisable(); }

    void OnEnable(bool) override {
        std::lock_guard guard(m_mutex);
        m_shop.loadSettings(DirectoryPath());
        m_lastError.clear();
        m_enabled = true;
    }

    void OnDisable() override {
        std::lock_guard guard(m_mutex);
        if (m_enabled) {
            m_shop.stop(*ctx());
            m_enabled = false;
        }
    }

    void DrawUI() override {
        std::lock_guard guard(m_mutex);
        if (!BindImGui())
            return;

        try {
            m_shop.frame(*ctx());
        } catch (const std::exception& e) {
            m_lastError = e.what();
            m_shop.stop(*ctx());
        }
    }

    void DrawSettings() override {
        std::lock_guard guard(m_mutex);
        if (!BindImGui())
            return;

        m_shop.drawLanguage(*ctx());
        if (!m_lastError.empty())
            PluginUi::Hint(m_lastError.c_str());
    }

private:
    bool BindImGui() const {
        if (!m_enabled || !ctx()->ImGuiContext)
            return false;
        ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        return true;
    }

    std::mutex m_mutex;
    bool m_enabled{};
    std::string m_lastError;
    ShopController m_shop;
};

}

extern "C" PLUGIN_API PluginSDK::Plugin* CreatePlugin() {
    return new merchant::MerchantRestock;
}

extern "C" PLUGIN_API void DestroyPlugin(PluginSDK::Plugin* plugin) {
    delete plugin;
}
