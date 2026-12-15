#include "PriceScreen.h"
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace price_screen {
using namespace winrt::Windows::Media::Ocr;
using namespace winrt::Windows::Graphics::Imaging;

Image capture(HWND game, RECT dialog) {
    RECT region = dialog;
    region.bottom += dialog.bottom - dialog.top;
    return captureExact(game, region);
}
Image captureExact(HWND game, RECT region) {
    RECT client{};
    Image out;
    if (!GetClientRect(game, &client) || !IntersectRect(&region, &client, &region))
        return out;
    out.x = region.left;
    out.y = region.top;
    out.w = region.right - region.left;
    out.h = region.bottom - region.top;
    if (out.w <= 0 || out.h <= 0 || out.w > 4096 || out.h > 4096)
        return {};
    POINT origin{out.x, out.y};
    if (!ClientToScreen(game, &origin) || GetForegroundWindow() != game)
        return {};
    out.bgra.resize(size_t(out.w) * out.h * 4);
    HDC screen = GetDC(nullptr);
    if (!screen)
        return {};
    HDC dc = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), out.w, -out.h, 1, 32, BI_RGB};
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ previous = dc && bmp ? SelectObject(dc, bmp) : nullptr;
    const bool ok = previous && previous != HGDI_ERROR &&
                    BitBlt(dc, 0, 0, out.w, out.h, screen, origin.x, origin.y, SRCCOPY) && GdiFlush();
    if (ok)
        memcpy(out.bgra.data(), bits, out.bgra.size());
    if (previous && previous != HGDI_ERROR)
        SelectObject(dc, previous);
    if (bmp)
        DeleteObject(bmp);
    if (dc)
        DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return ok ? std::move(out) : Image{};
}

bool equalText(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty())
        return false;
    const auto left = winrt::to_hstring(a), right = winrt::to_hstring(b);
    return CompareStringOrdinal(left.c_str(), left.size(), right.c_str(), right.size(), TRUE) == CSTR_EQUAL;
}

std::string plainText(std::string text) {
    for (size_t start = 0; (start = text.find("<rgb(", start)) != text.npos;) {
        const auto open = text.find_first_not_of("0123456789, ", start + 5);
        if (open == text.npos || text.compare(open, 3, ")>{") != 0) {
            start += 5;
            continue;
        }
        const auto close = text.find_first_of("{}", open + 3);
        if (close == text.npos || text[close] != '}') {
            start = open + 3;
            continue;
        }
        text.erase(close, 1);
        text.erase(start, open + 3 - start);
    }
    return text;
}

bool sameLabel(const Image& expected, const Image& current) {
    if (expected.w <= 0 || expected.h <= 0 || expected.x != current.x || expected.y != current.y ||
        expected.w != current.w || expected.h != current.h ||
        expected.bgra.size() != size_t(expected.w) * expected.h * 4 ||
        expected.bgra.size() != current.bgra.size())
        return false;
    size_t ink = 0, matchedInk = 0, background = 0, matchedBackground = 0;
    for (size_t i = 0; i < expected.bgra.size(); i += 4) {
        const auto* a = &expected.bgra[i];
        const auto* b = &current.bgra[i];
        const auto brightness = std::max({a[0], a[1], a[2]});
        const bool similar =
            std::max({std::abs(a[0] - b[0]), std::abs(a[1] - b[1]), std::abs(a[2] - b[2])}) <= 32;
        if (brightness >= 150) {
            ++ink;
            matchedInk += similar;
        } else if (brightness <= 110) {
            ++background;
            matchedBackground += similar;
        }
    }
    return ink >= 8 && matchedInk * 10 >= ink * 9 && background >= 8 &&
           matchedBackground * 4 >= background * 3;
}

static Image labelSample(const Image& image, POINT center, RECT footer) {
    const LONG radiusX = std::max(4L, (footer.right - footer.left) / 22);
    const LONG radiusY = std::max(3L, (footer.bottom - footer.top) / 50);
    RECT patch{center.x - radiusX, center.y - radiusY, center.x + radiusX, center.y + radiusY};
    RECT bounds{image.x, image.y, image.x + image.w, image.y + image.h};
    if (!IntersectRect(&patch, &patch, &bounds) || !PtInRect(&patch, center))
        return {};
    Image out{patch.left, patch.top, patch.right - patch.left, patch.bottom - patch.top};
    out.bgra.resize(size_t(out.w) * out.h * 4);
    for (int y = 0; y < out.h; ++y)
        memcpy(out.bgra.data() + size_t(y) * out.w * 4,
               image.bgra.data() + (size_t(out.y - image.y + y) * image.w + out.x - image.x) * 4,
               size_t(out.w) * 4);
    return out;
}

static std::vector<Line> lines(const auto& getEngine, const Image& img, RECT d, double l, double t, double r,
                               double b, bool digits = false, OcrField* cache = nullptr) {
    const int dw = d.right - d.left, dh = d.bottom - d.top;
    const int x = std::max<int>(img.x, d.left + std::lround(l * dw)),
              y = std::max<int>(img.y, d.top + std::lround(t * dh));
    const int right = std::min<int>(img.x + img.w, d.left + std::lround(r * dw)),
              bottom = std::min<int>(img.y + img.h, d.top + std::lround(b * dh));
    if (x >= right || y >= bottom || dh <= 0)
        return {};
    const double scale = 864.0 / dh;
    constexpr int pad = 12;
    int w = int((right - x) * scale) + 2 * pad, h = int((bottom - y) * scale) + 2 * pad;
    std::vector<uint8_t> pixels(size_t(w) * h, 255);
    for (int j = pad; j < h - pad; ++j)
        for (int i = pad; i < w - pad; ++i) {
            const auto src = &img.bgra[4 * (size_t(y - img.y + int((j - pad) / scale)) * img.w + x - img.x +
                                            int((i - pad) / scale))];
            const int lum = digits ? std::min({src[0], src[1], src[2]}) : std::max({src[0], src[1], src[2]});
            pixels[size_t(j) * w + i] =
                static_cast<uint8_t>(255 - std::clamp((lum - (digits ? 100 : 85)) * 3, 0, 255));
        }
    if (digits) {
        for (int i = pad; i < w - pad; ++i) {
            int dark = 0;
            for (int j = pad; j < h - pad; ++j)
                if (pixels[size_t(j) * w + i] < 100)
                    ++dark;
            if (dark > .83 * (h - 2 * pad))
                for (int j = pad; j < h - pad; ++j)
                    pixels[size_t(j) * w + i] = 255;
        }
        int left = w, top = h, last = -1, base = -1;
        for (int j = pad; j < h - pad; ++j)
            for (int i = pad; i < w - pad; ++i)
                if (pixels[size_t(j) * w + i] < 150) {
                    left = std::min(left, i);
                    top = std::min(top, j);
                    last = std::max(last, i);
                    base = std::max(base, j);
                }
        if (last < left || base <= top)
            return {};
        const int glyphH = base - top + 1, glyphW = std::max(5, int(glyphH * .59)),
                  gap = std::max(2, glyphH / 9);
        const int inkW = last - left + 1, fieldX = pad + 2 * (glyphW + gap);
        const int newW = fieldX + inkW + 2 * (gap + glyphW) + pad;
        std::vector<uint8_t> numeric(size_t(newW) * (2 * pad + glyphH), 255);
        static constexpr const char* three[] = {"011110", "110011", "000011", "001110",
                                                "000011", "110011", "011110"};
        for (int j = 0; j < glyphH; ++j) {
            auto* row = numeric.data() + size_t(j + pad) * newW;
            memcpy(row + fieldX, pixels.data() + size_t(j + top) * w + left, inkW);
            for (int i = 0; i < glyphW; ++i)
                if (three[j * 7 / glyphH][i * 6 / glyphW] == '1') {
                    for (int offset :
                         {pad, pad + glyphW + gap, fieldX + inkW + gap, fieldX + inkW + glyphW + 2 * gap})
                        row[offset + i] = 0;
                }
        }
        pixels = std::move(numeric);
        w = newW;
        h = 2 * pad + glyphH;
    }
    if (cache && cache->x == x && cache->y == y && cache->width == w && cache->height == h &&
        cache->pixels == pixels)
        return cache->lines;
    const auto buf = winrt::Windows::Security::Cryptography::CryptographicBuffer::CreateFromByteArray(pixels);
    auto bitmap = SoftwareBitmap::CreateCopyFromBuffer(buf, BitmapPixelFormat::Gray8, w, h);
    const auto result = getEngine().RecognizeAsync(bitmap).get();
    if (digits) {
        std::wstring digitsText(result.Text());
        std::erase_if(digitsText,
                      [](wchar_t ch) { return ch == L' ' || ch == L'\u00a0' || ch == L'\u202f'; });
        std::string number = winrt::to_string(digitsText);
        if (number.size() <= 4 || !number.starts_with("33") || !number.ends_with("33") ||
            number.find_first_not_of("0123456789") != std::string::npos)
            return {};
        return {{number.substr(2, number.size() - 4), {x, y}}};
    }
    std::vector<Line> out;
    for (const auto& line : result.Lines()) {
        const auto words = line.Words();
        if (!words.Size())
            continue;
        const auto first = words.GetAt(0).BoundingRect(), last = words.GetAt(words.Size() - 1).BoundingRect();
        out.push_back({winrt::to_string(line.Text()),
                       {LONG(x + ((first.X + last.X + last.Width) / 2 - pad) / scale),
                        LONG(y + (first.Y + first.Height / 2 - pad) / scale)}});
    }
    if (cache && !out.empty())
        *cache = {x, y, w, h, std::move(pixels), out};
    return out;
}
Reading read(const Image& image, RECT dialog, bool russian, bool menu, bool readAmount,
             DialogTextCache* cache) {
    Reading out;
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        struct Apartment {
            ~Apartment() {
                winrt::uninit_apartment();
            }
        } apartment;
        OcrEngine engine{nullptr};
        const auto getEngine = [&]() -> const OcrEngine& {
            if (!engine) {
                out.ocrUnavailable = true;
                const winrt::Windows::Globalization::Language lang(russian ? L"ru-RU" : L"en-US");
                engine = OcrEngine::TryCreateFromLanguage(lang);
                if (!engine) {
                    const std::wstring_view language = russian ? L"ru" : L"en";
                    for (const auto& installed : OcrEngine::AvailableRecognizerLanguages()) {
                        const auto tag = installed.LanguageTag();
                        const std::wstring_view code(tag.c_str(), tag.size());
                        if (code.substr(0, code.find(L'-')) == language &&
                            (engine = OcrEngine::TryCreateFromLanguage(installed)))
                            break;
                    }
                }
                if (!engine)
                    throw std::runtime_error("No Windows OCR engine for the game language.");
                out.ocrUnavailable = false;
            }
            return engine;
        };
        if (image.bgra.empty())
            throw std::runtime_error("Не удалось прочитать изображение окна игры.");
        if (cache && (!EqualRect(&dialog, &cache->dialog) || cache->russian != russian))
            *cache = {dialog, russian};
        const auto bands = dialogBands(dialog);
        auto field = [&](RECT region, double l, double t, double r, double b, bool digits,
                         OcrField* cachedField) {
            std::string s;
            for (const auto& line : lines(getEngine, image, region, l, t, r, b, digits, cachedField)) {
                if (!s.empty())
                    s += ' ';
                s += line.text;
            }
            return s;
        };
        out.item = field(bands.heading, .075, .37, .925, .515, false, cache ? &cache->item : nullptr);
        if (readAmount)
            out.amount = field(bands.footer, .086, .796, .167, .862, true, nullptr);
        out.currency = field(bands.footer, .242, .783, .596, .872, false, cache ? &cache->currency : nullptr);
        const auto button = lines(getEngine, image, bands.footer, .699, .795, .905, .866, false,
                                  cache ? &cache->button : nullptr);
        for (const auto& line : button) {
            if (!out.button.empty())
                out.button += ' ';
            out.button += line.text;
        }
        if (!button.empty()) {
            out.buttonCenter = button.front().center;
            out.buttonSample = labelSample(image, out.buttonCenter, bands.footer);
        }
        if (menu) {
            out.options = lines(getEngine, image, bands.footer, .242, .881, .642, 1.94);
            for (auto& option : out.options)
                option.sample = labelSample(image, option.center, bands.footer);
        }
    } catch (const winrt::hresult_error& e) {
        out.error = winrt::to_string(e.message());
    } catch (const std::exception& e) {
        out.error = e.what();
    }
    return out;
}
}
