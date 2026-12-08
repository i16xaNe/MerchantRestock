#pragma once
#include <windows.h>

namespace merchant::shop_input {
bool pressed(int key);
bool controlsBusy();
bool move(HWND game, POINT position);
bool click(HWND game, POINT position, bool right);
bool selectAmount(HWND game);
bool copySelection(HWND game);
bool typeAmount(HWND game, int amount);
bool dismissPriceDialog(HWND game);
}
