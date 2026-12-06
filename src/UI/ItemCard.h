#pragma once
#include <cstdint>
#include <vector>
#include <string>
#include <map>
#include <d3d11.h>
#include <wrl/client.h>

namespace merchant {
struct ShopRow;
struct UniqueArt;
class IconRenderer {
    ID3D11Device* device{};
    std::map<std::string, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> textures;

  public:
    void setDevice(void*);
    void draw(const std::vector<uint32_t>&, const std::string& key, float side);
};
void drawUniqueCard(const UniqueArt&, const std::string& price, const char* source, bool russian);
std::vector<uint32_t> readItemIcon(const std::string& path, int side);
const UniqueArt* rowUniqueArt(const ShopRow&);
std::string rowLabel(const ShopRow&, bool russian);
void drawItemCard(const ShopRow& row, IconRenderer&, bool russian);
}
