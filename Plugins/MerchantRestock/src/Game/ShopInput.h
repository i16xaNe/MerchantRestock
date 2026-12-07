#pragma once
#include <windows.h>
#include <optional>

namespace merchant::shop_input {
bool pressed(int key);
bool controlsBusy();
bool move(HWND game, POINT position);
bool click(HWND game, POINT position, bool right);
bool sendAmountKeys(std::optional<int> amount);
bool dismissPriceDialog(HWND game);
}
