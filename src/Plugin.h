#pragma once
#include "UI/ShopOverlay.h"
#include <mutex>

namespace merchant {
class Manager final : public PluginSDK::Plugin {
    std::mutex lock;
    bool enabled{};
    std::string lastError;
    ShopOverlay shop;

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
    ~Manager() override;
};
}
