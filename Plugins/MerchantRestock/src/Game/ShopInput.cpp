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

bool sendAmountKeys(std::optional<int> amount) {
    std::vector<INPUT> keys;
    auto key = [&](WORD vk, bool up) {
        INPUT i{};
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = vk;
        i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
        keys.push_back(i);
    };
    key(VK_CONTROL, false);
    key('A', false);
    key('A', true);
    key(VK_CONTROL, true);
    if (amount) {
        for (char ch : std::to_string(*amount)) {
            key(ch, false);
            key(ch, true);
        }
    } else {
        key(VK_CONTROL, false);
        key('C', false);
        key('C', true);
        key(VK_CONTROL, true);
    }
    UINT count = UINT(keys.size());
    UINT sent = SendInput(count, keys.data(), sizeof(INPUT));
    if (sent != count && sent > 0) {
        INPUT release = keys[sent - 1];
        release.ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(1, &release, sizeof(INPUT));
        SendInput(1, &keys[3], sizeof(INPUT));
    }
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
