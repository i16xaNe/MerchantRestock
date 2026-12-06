#include "ItemCard.h"
#include "../Art/ItemArt.h"
#include "../Shop/ShopRows.h"
#include <plugin_sdk/PluginUi.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <filesystem>
#include <string_view>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace merchant {
using Microsoft::WRL::ComPtr;

void IconRenderer::setDevice(void* current) {
    if (device == current)
        return;
    textures.clear();
    device = static_cast<ID3D11Device*>(current);
}
void IconRenderer::draw(const std::vector<uint32_t>& pixels, const std::string& key, float side) {
    const auto origin = ImGui::GetCursorScreenPos();
    ImGui::Dummy({side, side});
    if (!ImGui::IsItemVisible() || pixels.size() != inventoryIconSize * inventoryIconSize)
        return;
    auto* draw = ImGui::GetWindowDrawList();
    const ImVec2 pos{std::round(origin.x), std::round(origin.y)};
    if (device) {
        auto [it, inserted] = textures.try_emplace(key);
        if (inserted) {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = desc.Height = inventoryIconSize;
            desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.Usage = D3D11_USAGE_IMMUTABLE;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA data{pixels.data(), inventoryIconSize * 4, 0};
            ComPtr<ID3D11Texture2D> texture;
            if (SUCCEEDED(device->CreateTexture2D(&desc, &data, &texture)))
                device->CreateShaderResourceView(texture.Get(), nullptr, &it->second);
        }
        if (it->second) {
            draw->AddImage(reinterpret_cast<ImTextureID>(it->second.Get()), pos,
                           {pos.x + side, pos.y + side});
            return;
        }
    }
    const int size = std::clamp(int(std::round(side)), 1, inventoryIconSize);
    const float unit = side / size;
    for (int y = 0; y < size; ++y) {
        const int sy = (2 * y + 1) * inventoryIconSize / (2 * size);
        for (int x = 0; x < size; ++x) {
            const int sx = (2 * x + 1) * inventoryIconSize / (2 * size);
            const auto color = pixels[sy * inventoryIconSize + sx];
            if (color >> IM_COL32_A_SHIFT)
                draw->AddRectFilled({pos.x + x * unit, pos.y + y * unit},
                                    {pos.x + (x + 1) * unit, pos.y + (y + 1) * unit}, color);
        }
    }
}

static std::vector<uint32_t> readPng(const std::filesystem::path& path, int side) {
    const auto init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE)
        return {};
    struct Apartment {
        HRESULT hr;
        ~Apartment() {
            if (SUCCEEDED(hr))
                CoUninitialize();
        }
    } apartment{init};
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                  WICDecodeMetadataCacheOnLoad, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(factory->CreateBitmapScaler(&scaler)))
        return {};
    UINT w{}, h{};
    if (FAILED(frame->GetSize(&w, &h)) || !w || !h)
        return {};
    const double scale = double(side) / std::max(w, h);
    const int width = std::max(1, int(std::lround(w * scale))),
              height = std::max(1, int(std::lround(h * scale)));
    if (FAILED(scaler->Initialize(frame.Get(), width, height, WICBitmapInterpolationModeFant)) ||
        FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                                     nullptr, 0, WICBitmapPaletteTypeCustom)))
        return {};
    std::vector<uint32_t> pixels(side * side);
    const int offset = ((side - height) / 2) * side + (side - width) / 2;
    if (FAILED(converter->CopyPixels(nullptr, side * 4, UINT(pixels.size() - offset) * 4,
                                     reinterpret_cast<BYTE*>(pixels.data() + offset))))
        return {};
    return pixels;
}
std::vector<uint32_t> readItemIcon(const std::string& path, int side) {
    if (path.empty())
        return {};
    return readPng(std::filesystem::path(std::u8string(path.begin(), path.end())), side);
}
static constexpr int coinSize = inventoryIconSize;
static std::vector<uint32_t> readCoin(const std::string& currency) {
    if (currency.empty() || currency.size() > 100 || currency.find_first_of("/\\:") != currency.npos)
        return {};
    std::string alias = "currency/" + currency;
    for (char& c : alias)
        if (c >= 'A' && c <= 'Z')
            c = char(c + ('a' - 'A'));
    const auto tile = inventoryArtTile(alias, {}, {}, 1);
    if (tile >= 0)
        return inventoryArtPixels(tile);
    wchar_t exe[32768];
    const auto n = GetModuleFileNameW(nullptr, exe, 32768);
    if (!n || n >= 32768)
        return {};
    const std::u8string coinName(currency.begin(), currency.end());
    const auto path =
        std::filesystem::path(exe).parent_path() / L"Resources/currency/poe2" / (coinName + u8".png");
    return readPng(path, coinSize);
}

static void centered(std::string_view text, ImVec4 color, float width) {
    const float start = ImGui::GetStyle().WindowPadding.x;
    const char* p = text.data();
    const char* end = p + text.size();
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    while (p < end) {
        auto* next = ImGui::GetFont()->CalcWordWrapPosition(ImGui::GetFontSize(), p, end, width);
        if (next <= p)
            next = end;
        auto* visible = next;
        while (visible > p && visible[-1] == ' ')
            --visible;
        const float space = width - ImGui::CalcTextSize(p, visible, false).x;
        ImGui::SetCursorPosX(start + std::max(0.f, space * .5f));
        ImGui::TextUnformatted(p, visible);
        p = next;
        while (p < end && *p == ' ')
            ++p;
    }
    ImGui::PopStyleColor();
}

static ImVec4 sectionColor(std::string_view line, const PluginUi::Palette& theme) {
    if (line.starts_with("Can be ") || line.starts_with("Можно ") || line.starts_with("Может ") ||
        line.starts_with('"') || line.starts_with("«"))
        return theme.TextSecondary;
    return theme.Text;
}

const UniqueArt* rowUniqueArt(const ShopRow& row) {
    if (row.cardRarity != 3)
        return nullptr;
    for (const auto* name : {&row.artName, &row.copiedName, &row.lot.name, &row.englishName})
        if (!name->empty())
            if (auto* art = findUniqueArt(*name))
                return art;
    return nullptr;
}
static std::string uniqueBase(const UniqueArt& art, const ShopRow& row, bool russian) {
    if (art.displayName == "Grand Spectrum") {
        const auto& base = row.copiedBase.empty() ? row.lot.base : row.copiedBase;
        for (auto [en, ru] :
             {std::pair{"Ruby", "Рубин"}, std::pair{"Emerald", "Изумруд"}, std::pair{"Sapphire", "Сапфир"}})
            if (base == en || base == ru)
                return tr(russian, en, ru);
        return base;
    }
    return art.text(russian).base;
}
std::string rowLabel(const ShopRow& row, bool russian) {
    if (auto* art = rowUniqueArt(row)) {
        const auto& title = art->text(russian).name;
        const auto base = uniqueBase(*art, row, russian);
        return base.empty() || title == base ? title : title + " " + base;
    }
    return row.displayName;
}
void drawUniqueCard(const UniqueArt& art, const std::string& price, const char* source, bool russian) {
    const auto& item = art.text(russian);
    const auto theme = PluginUi::Colors();
    const float outer = std::min(ImGui::GetFontSize() * 35, ImGui::GetMainViewport()->WorkSize.x - 12);
    if (outer < 100)
        return;
    const float width = outer - 2 * ImGui::GetStyle().WindowPadding.x;
    ImGui::SetNextWindowSize({outer, 0});
    if (ImGui::BeginTooltip()) {
        centered(item.name, theme.Accent, width);
        centered(item.base, theme.TextSecondary, width);
        PluginUi::Heading(nullptr, tr(russian, "Reference stats", "Справочные характеристики"));
        std::istringstream lines(item.stats);
        for (std::string line; std::getline(lines, line);)
            centered(line, theme.Text, width);
        if (!item.lore.empty()) {
            ImGui::Separator();
            centered(item.lore, theme.TextSecondary, width);
        }
        if (!price.empty()) {
            ImGui::Separator();
            centered(std::string(source) + " · " + price, theme.Accent, width);
        }
        ImGui::EndTooltip();
    }
}
void drawItemCard(const ShopRow& row, IconRenderer& icons, bool russian,
                  const std::vector<PriceEvent>& prices, int offset, HistoryTime now) {
    const float font = ImGui::GetFontSize();
    const float outer = std::min(font * 35, ImGui::GetMainViewport()->WorkSize.x - 12);
    if (outer < font * 5)
        return;
    const auto theme = PluginUi::Colors();
    const float pad = ImGui::GetStyle().WindowPadding.x, width = outer - 2 * pad;
    ImGui::SetNextWindowSize({outer, 0});
    if (ImGui::BeginTooltip()) {
        std::string_view name = row.copiedName.empty() ? row.displayName : row.copiedName;
        std::string_view base = row.copiedBase.empty() ? row.lot.base : row.copiedBase;
        bool separate =
            !base.empty() && name != base && row.copiedName.empty() && row.lot.name != row.lot.base;
        if (separate && name.ends_with(base) && name.size() > base.size() &&
            name[name.size() - base.size() - 1] == ' ')
            name.remove_suffix(base.size() + 1);
        if (!row.copiedName.empty())
            separate = row.cardRarity >= 2 && name != base && !base.empty();
        if (!row.artName.empty()) {
            name = row.artName;
            separate = name != base && !base.empty();
        }
        const auto* art = rowUniqueArt(row);
        const auto* reference = art ? &art->text(russian) : nullptr;
        const auto localizedBase = art ? uniqueBase(*art, row, russian) : std::string{};
        if (reference) {
            name = reference->name;
            base = localizedBase;
            separate = !base.empty();
        }
        centered(name, theme.Accent, width);
        if (separate)
            centered(base, theme.Text, width);
        ImGui::Separator();
        if (row.age.firstSeen) {
            const auto first = elapsedLabel(row.age.firstSeen, now, russian);
            centered(tr(russian, "Observed in shop for ", "Наблюдается в лавке ") + first + " · " +
                         localHistoryDate(row.age.firstSeen),
                     theme.TextSecondary, width);
            if (!prices.empty()) {
                centered(tr(russian, "Price history", "История цен"), theme.Accent, width);
                const int end = std::min(int(prices.size()), offset + historyPageSize);
                for (int i = offset; i < end; ++i) {
                    const auto& entry = prices[i];
                    const auto value = entry.price.amount ? priceMessage(entry.price).get(russian)
                                                          : tr(russian, "Price removed", "Цена снята");
                    centered(localHistoryDate(entry.when) + "   " + value, theme.Text, width);
                }
                if (int(prices.size()) > historyPageSize)
                    centered(std::to_string(offset + 1) + "–" + std::to_string(end) + "/" +
                                 std::to_string(prices.size()) +
                                 tr(russian, " · Shift + wheel", " · Shift + колесо"),
                             theme.TextSecondary, width);
            }
            ImGui::Separator();
        }
        if (!reference && !row.cardClass.empty()) {
            centered(row.cardClass, theme.TextSecondary, width);
            ImGui::Separator();
        }
        bool sectionStart = true, hasBody = false;
        ImVec4 color = theme.Text;
        std::istringstream input(row.description);
        for (std::string line; std::getline(input, line);) {
            if (line.empty()) {
                sectionStart = true;
                continue;
            }
            if (sectionStart) {
                if (hasBody)
                    ImGui::Separator();
                color = sectionColor(line, theme);
                sectionStart = false;
            }
            centered(line, color, width);
            hasBody = true;
        }
        if (!hasBody && reference) {
            PluginUi::Heading(nullptr, tr(russian, "Reference stats", "Справочные характеристики"));
            std::istringstream stats(reference->stats);
            for (std::string line; std::getline(stats, line);)
                centered(line, theme.Text, width);
        } else if (!hasBody)
            centered(tr(russian, "Item stats unavailable.", "Нет данных о характеристиках."),
                     theme.TextSecondary, width);
        if (!row.grantedSkills.empty()) {
            ImGui::Separator();
            centered(tr(russian, "Granted skills", "Даруемые умения"), theme.TextSecondary, width);
            for (const auto& skill : row.grantedSkills) {
                std::string text = skill.name;
                if (skill.level > 0)
                    text += tr(russian, " · Level ", " · Ур. ") + std::to_string(skill.level);
                centered(text, theme.Text, width);
            }
        }
        if (reference && !reference->lore.empty() &&
            row.description.find(reference->lore) == std::string::npos) {
            ImGui::Separator();
            centered(reference->lore, theme.TextSecondary, width);
        }
        if (row.current.amount > 0) {
            ImGui::Separator();
            centered(tr(russian, "Asking price", "Цена продажи"), theme.TextSecondary, width);
            static std::map<std::string, std::vector<uint32_t>> coins;
            auto [it, inserted] = coins.try_emplace(row.current.currency);
            if (inserted)
                it->second = readCoin(row.current.currency);
            const auto currency = currencyName(row.current.currency, russian);
            const auto amount = market::amountText(row.current.amount) + "×";
            const float icon = it->second.empty() ? 0.f : font * 1.35f;
            const float priceWidth = ImGui::CalcTextSize(amount.c_str()).x +
                                     ImGui::CalcTextSize(currency.c_str()).x + 5 + (icon ? icon + 5 : 0);
            if (priceWidth > width)
                centered(priceMessage(row.current).get(russian), theme.Accent, width);
            else {
                ImGui::SetCursorPosX(pad + (width - priceWidth) * .5f);
                ImGui::TextColored(theme.Accent, "%s", amount.c_str());
                ImGui::SameLine(0, 5);
                if (icon) {
                    icons.draw(it->second, "currency/" + row.current.currency, icon);
                    ImGui::SameLine(0, 5);
                }
                ImGui::TextColored(theme.Accent, "%s", currency.c_str());
            }
        }
        ImGui::EndTooltip();
    }
}
}
