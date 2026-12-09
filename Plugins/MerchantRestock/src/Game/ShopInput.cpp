#include "ShopInput.h"
#include <string>
#include <vector>

namespace merchant::shop_input {
bool pressed(int k) {
    return (GetAsyncKeyState(k) & 0x8000) != 0;
}

bool controlsBusy() {
    return pressed(VK_LBUTTON) || pressed(VK_RBUTTON) || pressed(VK_CONTROL) || pressed(VK_SHIFT) ||
           pressed(VK_MENU);
}

static INPUT keyEvent(WORD code, bool up = false) {
    INPUT event{};
    event.type = INPUT_KEYBOARD;
    event.ki.wVk = code;
    event.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    return event;
}

static bool shortcut(HWND game, WORD key) {
    if (GetForegroundWindow() != game || controlsBusy())
        return false;
    INPUT keys[]{keyEvent(VK_CONTROL), keyEvent(key), keyEvent(key, true), keyEvent(VK_CONTROL, true)};
    const UINT sent = SendInput(4, keys, sizeof(INPUT));
    if (sent == 2)
        SendInput(1, &keys[2], sizeof(INPUT));
    if (sent > 0 && sent < 4)
        SendInput(1, &keys[3], sizeof(INPUT));
    return sent == 4;
}

bool selectAmount(HWND game) {
    return shortcut(game, 'A');
}

bool copySelection(HWND game) {
    return shortcut(game, 'C');
}

bool typeAmount(HWND game, int amount) {
    if (amount <= 0 || GetForegroundWindow() != game || controlsBusy())
        return false;
    std::vector<INPUT> keys;
    for (char digit : std::to_string(amount)) {
        keys.push_back(keyEvent(digit));
        keys.push_back(keyEvent(digit, true));
    }
    const auto count = static_cast<UINT>(keys.size());
    const UINT sent = SendInput(count, keys.data(), sizeof(INPUT));
    if (sent % 2)
        SendInput(1, &keys[sent], sizeof(INPUT));
    return sent == count;
}

bool move(HWND game, POINT p) {
    if (game != GetForegroundWindow() || !ClientToScreen(game, &p))
        return false;
    return SetCursorPos(p.x, p.y) != FALSE;
}

bool click(HWND game, POINT p, bool right) {
    RECT client{}, clip{};
    if (!GetClientRect(game, &client) || !PtInRect(&client, p) || !ClientToScreen(game, &p) ||
        !GetClipCursor(&clip) || !PtInRect(&clip, p) || !MonitorFromPoint(p, MONITOR_DEFAULTTONULL))
        return false;
    const LONG x = p.x - GetSystemMetrics(SM_XVIRTUALSCREEN);
    const LONG y = p.y - GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN), height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    constexpr int coordinateRange = 65536;
    if (x < 0 || x >= width || y < 0 || y >= height || width > coordinateRange || height > coordinateRange)
        return false;

    // Round up to the first normalized coordinate that maps back to this pixel.
    const auto normalize = [](LONG pixel, int extent) {
        return static_cast<LONG>((1LL * pixel * coordinateRange + extent - 1) / extent);
    };
    INPUT events[3]{};
    events[0].type = events[1].type = events[2].type = INPUT_MOUSE;
    events[0].mi.dx = normalize(x, width);
    events[0].mi.dy = normalize(y, height);
    events[0].mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK |
                           MOUSEEVENTF_MOVE_NOCOALESCE;
    events[1].mi.dwFlags = right ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN;
    events[2].mi.dwFlags = right ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP;
    if (controlsBusy() || game != GetForegroundWindow())
        return false;
    const UINT sent = SendInput(3, events, sizeof(INPUT));
    if (sent == 2)
        SendInput(1, &events[2], sizeof(INPUT));
    return sent == 3;
}

bool dismissPriceDialog(HWND game) {
    if (controlsBusy() || game != GetForegroundWindow())
        return false;
    INPUT keys[2]{};
    keys[0].type = keys[1].type = INPUT_KEYBOARD;
    keys[0].ki.wVk = keys[1].ki.wVk = VK_ESCAPE;
    keys[1].ki.dwFlags = KEYEVENTF_KEYUP;
    const UINT sent = SendInput(2, keys, sizeof(INPUT));
    if (sent == 1)
        SendInput(1, &keys[1], sizeof(INPUT));
    return sent == 2;
}
}
