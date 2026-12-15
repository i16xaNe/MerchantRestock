#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

namespace price_screen {
struct Image {
    int x{}, y{}, w{}, h{};
    std::vector<unsigned char> bgra;
};
struct Line {
    std::string text;
    POINT center{};
    Image sample;
    std::uintptr_t element{};
};
struct Reading {
    std::string item, amount, currency, button, error;
    std::vector<Line> options;
    POINT buttonCenter{};
    Image buttonSample;
    std::uintptr_t buttonElement{};
    bool ocrUnavailable{};
    bool itemFromSdk{}, currencyFromSdk{};
};
struct OcrField {
    int x{}, y{}, width{}, height{};
    std::vector<unsigned char> pixels;
    std::vector<Line> lines;
};
struct DialogTextCache {
    RECT dialog{};
    bool russian{};
    OcrField item, currency, button;
};
struct DialogBands {
    RECT heading, footer;
};
inline DialogBands dialogBands(RECT panel) {
    const LONG w = panel.right - panel.left, h = panel.bottom - panel.top;
    const LONG band = w >= 1.53 * h && w <= 1.8 * h ? h : LONG(w * .60 + .5);
    return {{panel.left, panel.top, panel.right, panel.top + band},
            {panel.left, panel.bottom - band, panel.right, panel.bottom}};
}
Image capture(HWND game, RECT dialog);
Image captureExact(HWND game, RECT region);
bool sameLabel(const Image& expected, const Image& current);

Reading read(const Image& image, RECT dialog, bool russian, bool menu, bool readAmount = true,
             DialogTextCache* cache = nullptr);
bool equalText(const std::string& left, const std::string& right);
std::string plainText(std::string text);
}
