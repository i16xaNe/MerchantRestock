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
    RECT client{};
    POINT actual{};
    if (!GetClientRect(game, &client) || !PtInRect(&client, p) || controlsBusy() || !move(game, p) ||
        !GetCursorPos(&actual) || !ScreenToClient(game, &actual) || actual.x != p.x || actual.y != p.y ||
        game != GetForegroundWindow())
        return false;
    INPUT m[2]{};
    m[0].type = m[1].type = INPUT_MOUSE;
    m[0].mi.dwFlags = right ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN;
    m[1].mi.dwFlags = right ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP;
    UINT sent = SendInput(2, m, sizeof(INPUT));
    if (sent == 1)
        SendInput(1, &m[1], sizeof(INPUT));
    return sent == 2;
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
