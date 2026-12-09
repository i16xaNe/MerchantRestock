#include "ShopController.h"
#include "ListingMatch.h"
#include "../Game/ShopInput.h"
#include <cmath>
#include <limits>

namespace merchant {
using namespace std::chrono_literals;
using market::Lot;

static bool labelAt(HWND game, POINT point, const price_screen::Image& sample) {
    RECT rect{sample.x, sample.y, sample.x + sample.w, sample.y + sample.h};
    return PtInRect(&rect, point) && price_screen::sameLabel(sample, price_screen::captureExact(game, rect));
}

bool ShopController::priceDialogClosed(const PluginSDK::Context& c, bool boundsVisible, Moment now) {
    if (boundsVisible || priceDialogVisible(c)) {
        dialogMissingSince = {};
        return false;
    }
    if (dialogMissingSince == Moment{})
        dialogMissingSince = now;
    return now - dialogMissingSince >= 100ms;
}

void ShopController::cancelLot(const PluginSDK::Context& c, const Message& reason, bool markRow) {
    const auto open = priceDialog(c);
    if (!ownsDialog || (open && !sameDialog(dialog, open))) {
        abort(
            Message("The price dialog changed. Queue stopped.", "Окно цены сменилось. Очередь остановлена."));
        return;
    }
    if (open && !shop_input::dismissPriceDialog(game)) {
        abort(Message("Could not close the price dialog.", "Не удалось закрыть окно цены."));
        return;
    }
    skipReason = reason;
    markSkippedRow = markRow;
    dialogMissingSince = {};
    step = Step::cancelling;
    expires = Clock::now() + 2s;
    next = Clock::now() + (open ? 120ms : 30ms);
}

void ShopController::sample(const PluginSDK::Context& c, Step nextStep) {
    const auto [rect, ru] = *dialog;
    const bool menu = nextStep == Step::readingMenu;
    auto img = menu ? price_screen::capture(game, rect) : price_screen::captureExact(game, rect);
    if (img.bgra.empty()) {
        cancelLot(c, Message("Skipped: unable to read the price dialog", "Пропущен: окно цены не читается"));
        return;
    }
    const bool readAmount = nextStep == Step::reading;
    reading = std::async(std::launch::async,
                         [img = std::move(img), rect, ru, menu, readAmount, cache = dialogText] {
                             return price_screen::read(img, rect, ru, menu, readAmount, cache.get());
                         });
    step = nextStep;
    next = Clock::now();
    expires = next + 4s;
}

void ShopController::chooseCurrencyOrAmount(const PluginSDK::Context& c) {
    if (current->after.currency != current->before.currency) {
        const auto rect = price_screen::dialogBands(dialog->first).footer;
        POINT selector{LONG(rect.left + .62 * (rect.right - rect.left)),
                       LONG(rect.top + .83 * (rect.bottom - rect.top))};
        if (!sameDialog(dialog, priceDialog(c)) || !shop_input::click(game, selector, false)) {
            abort(Message("Could not open the currency list.", "Не удалось открыть список валют."));
            return;
        }
        aim = selector;
        step = Step::settlingMenu;
        next = Clock::now() + 80ms;
        return;
    }
    focusAmount(c);
}

void ShopController::focusAmount(const PluginSDK::Context& c, Step afterFocus) {
    const auto b = price_screen::dialogBands(dialog->first).footer;
    POINT field{LONG(b.left + .163 * (b.right - b.left)), LONG(b.top + .83 * (b.bottom - b.top))};
    if (!sameDialog(dialog, priceDialog(c)) || !shop_input::click(game, field, false)) {
        abort(Message("Could not select the price field.", "Не удалось выбрать поле суммы."));
        return;
    }
    aim = field;
    step = afterFocus;
    next = Clock::now() + 25ms;
}

void ShopController::advancePriceDialog(const PluginSDK::Context& c, ShopRow& row, Moment now) {
    if (step == Step::opening) {
        dialog = priceDialog(c);
        if (!dialog) {
            if (now < expires) {
                next = now + 35ms;
                return;
            }
            if (priceDialogVisible(c)) {
                abort(Message("The price dialog is open, but Fixer could not locate its bounds.",
                              "Окно цены открыто, но Fixer не определил его границы."));
                return;
            }
            if (!retriedOpen) {
                retriedOpen = true;
                step = Step::fresh;
                request(c);
                return;
            }
            skip(&row, Message("Skipped: price dialog did not open after checking the lot again",
                               "Пропущен: окно цены не открылось после повторной проверки лота"));
            return;
        }
        ownsDialog = true;
        sample(c, Step::reading);
        return;
    }
    if (step == Step::selectingAmount || step == Step::selectingOriginal) {
        if (!sameDialog(dialog, priceDialog(c)) || !shop_input::selectAmount(game)) {
            abort(Message("Could not select the amount.", "Не удалось выделить сумму."));
            return;
        }
        step = step == Step::selectingOriginal ? Step::copyingOriginal : Step::enteringAmount;
        next = now;
        return;
    }
    if (step == Step::copyingOriginal || step == Step::copyingField) {
        if (!sameDialog(dialog, priceDialog(c))) {
            abort(Message("The price dialog changed.", "Окно цены изменилось."));
            return;
        }
        clipboardBefore = GetClipboardSequenceNumber();
        if (!shop_input::copySelection(game)) {
            abort(Message("Could not copy the selected amount.", "Не удалось скопировать выделенную сумму."));
            return;
        }
        if (step == Step::copyingOriginal) {
            step = Step::checkingOriginal;
            next = now;
            expires = now + 850ms;
            return;
        }
        step = Step::readingAmount;
    }
    if (step == Step::settlingRead || step == Step::settlingAmount || step == Step::settlingMenu ||
        step == Step::settlingCurrency) {
        if (!sameDialog(dialog, priceDialog(c))) {
            abort(Message("The price dialog changed.", "Окно цены изменилось."));
            return;
        }
        switch (step) {
        case Step::settlingRead:
            sample(c, Step::reading);
            break;
        case Step::settlingMenu:
            sample(c, Step::readingMenu);
            break;
        case Step::settlingCurrency:
            sample(c, Step::checkingCurrency);
            break;
        default:
            if (!shop_input::selectAmount(game)) {
                abort(
                    Message("Could not select the entered amount.", "Не удалось выделить введённую сумму."));
                return;
            }
            sample(c, Step::copyingField);
            break;
        }
        return;
    }
    if (step == Step::reading || step == Step::readingAmount || step == Step::enteringAmount ||
        step == Step::checkingCurrency || step == Step::readingMenu) {
        if (step != Step::enteringAmount) {
            if (now >= expires) {
                abort(Message("Price dialog recognition timed out. Check the open dialog.",
                              "Истекло время чтения окна цены. Проверьте открытый диалог."));
                return;
            }
            if (reading.wait_for(0ms) != std::future_status::ready)
                return;
        }
        if (!sameDialog(dialog, priceDialog(c))) {
            abort(Message("The price dialog changed.", "Окно цены изменилось."));
            return;
        }
        if (step == Step::enteringAmount) {
            const double target = current->after.amount;
            if (row.isLocked() || !std::isfinite(target) || target <= 0 ||
                target > std::numeric_limits<int>::max() || target != std::floor(target) ||
                !shop_input::typeAmount(game, static_cast<int>(target))) {
                abort(Message("Could not enter the amount for the selected item.",
                              "Не удалось ввести сумму для выбранного лота."));
                return;
            }
            step = Step::settlingAmount;
            next = now + 25ms;
            return;
        }
        auto result = reading.get();
        Lot expected;
        expected.name =
            liveListings ? (row.cardRarity == 1 ? row.displayName : row.lot.name) : row.copiedName;
        expected.base = liveListings ? row.lot.base : row.copiedBase;
        expected.rarity = row.cardRarity;
        const bool sameItem = row.address && row.address == current->address;
        const bool unidentified = row.unidentified && sameItem;
        auto readCurrency = [&](bool allowOcrMatch) {
            auto currency = dialogCurrency(expected, result, dialog->second, row.lot.base, unidentified,
                                           allowOcrMatch && sameItem);
            if (currency || (expected.name != expected.base && expected.name != "Unidentified" &&
                             expected.name != "Неопознано"))
                return currency;
            Lot named = expected;
            named.name = row.artName.empty() ? spacedName(row.lot.name) : row.artName;
            if (!named.name.empty() && named.name != expected.name)
                currency = dialogCurrency(named, result, dialog->second);
            if (currency)
                expected = std::move(named);
            return currency;
        };
        auto currency = readCurrency(true);
        bool usedSdkTitle = false;
        if (!currency && sameItem && ownsDialog && result.error.empty() && !result.currency.empty() &&
            price_screen::equalText(result.button, dialog->second ? "Выставить" : "List Item")) {
            const auto sdkTitle = priceDialogItemName(c, dialog->first, dialog->second);
            if (!sdkTitle.empty()) {
                result.item = sdkTitle;
                currency = readCurrency(false);
                usedSdkTitle = currency.has_value();
            }
        }
        const bool beforeSelection = step == Step::reading || step == Step::readingMenu;
        const auto& expectedCurrency = beforeSelection ? current->before.currency : current->after.currency;
        const auto matchesCurrency = [&](const std::string& actual, const std::string& expected) {
            return price_screen::equalText(canonicalCurrency(actual), expected) ||
                   (dialog->second && price_screen::equalText(actual, currencyName(expected, true)));
        };
        const bool currencyMatches = currency && matchesCurrency(*currency, expectedCurrency);
        if (!currencyMatches && !retriedDialog && !row.isLocked()) {
            retriedDialog = true;
            switch (step) {
            case Step::reading:
                step = Step::settlingRead;
                break;
            case Step::readingMenu:
                step = Step::settlingMenu;
                break;
            case Step::checkingCurrency:
                step = Step::settlingCurrency;
                break;
            default:
                step = Step::settlingAmount;
                break;
            }
            next = now + 180ms;
            return;
        }
        if (!currencyMatches || row.isLocked()) {
            Message reason;
            if (row.isLocked())
                reason = Message("item is reserved", "лот занят");
            else if (!result.error.empty()) {
                if (result.error == "Недоступен компонент распознавания текста Windows.")
                    reason = Message("Windows text recognition is unavailable.", result.error);
                else if (result.error == "Не удалось прочитать изображение окна игры.")
                    reason = Message("Could not read the game window image.", result.error);
                else
                    reason = result.error;
            } else if (!price_screen::equalText(result.button, dialog->second ? "Выставить" : "List Item"))
                reason = Message("unrecognized listing button («", "не распознана кнопка выставления («") +
                         result.button + "»)";
            else if (result.currency.empty())
                reason = Message("could not read the currency in the price dialog",
                                 "не прочитана валюта в окне цены");
            else if (!currency)
                reason = Message("expected «", "ожидалось «") + expected.name +
                         Message("», read «", "», в окне прочитано «") + result.item + "»";
            else
                reason = Message("expected currency «", "ожидалась валюта «") + expectedCurrency +
                         Message("», found «", "», в окне «") + *currency + "»";
            cancelLot(c, Message("Skipped: ", "Пропущен: ") + reason);
            return;
        }
        if (step == Step::readingMenu) {
            const price_screen::Line* target = nullptr;
            for (const auto& option : result.options) {
                if (!matchesCurrency(option.text, current->after.currency))
                    continue;
                if (target) {
                    cancelLot(c, Message("Skipped: ambiguous currency", "Пропущен: неоднозначная валюта"));
                    return;
                }
                target = &option;
            }
            if (!target && !retriedDialog) {
                retriedDialog = true;
                step = Step::settlingMenu;
                next = now + 160ms;
                return;
            }
            RECT client{};
            if (!target || !GetClientRect(game, &client) || !PtInRect(&client, target->center) ||
                !labelAt(game, target->center, target->sample) || !shop_input::click(game, target->center, false)) {
                cancelLot(c, Message("Skipped: could not select the currency",
                                     "Пропущен: не удалось выбрать валюту"));
                return;
            }
            retriedDialog = false;
            aim = target->center;
            step = Step::settlingCurrency;
            next = now + 45ms;
            return;
        }
        retriedDialog = false;
        listButton = result.buttonCenter;
        buttonSample = std::move(result.buttonSample);
        if (step == Step::checkingCurrency) {
            focusAmount(c);
            return;
        }
        if (step == Step::reading) {
            const bool baseOnly =
                price_screen::equalText(dialogName(result.item), dialogName(row.lot.base)) &&
                (unidentified || (expected.rarity == 1 && !price_screen::equalText(dialogName(expected.name),
                                                                                   dialogName(result.item))));
            const bool correctedBase = sameItem && matchesOcrBase(expected, dialogName(result.item));
            const bool unnamedRare = expected.rarity == 2 && expected.name == expected.base;
            if (usedSdkTitle || baseOnly || correctedBase || unnamedRare ||
                fieldAmount(result.amount) != current->before.amount) {
                focusAmount(c, Step::selectingOriginal);
                return;
            }
            chooseCurrencyOrAmount(c);
            return;
        }
        step = Step::checkingField;
        expires = now + 850ms;
    }
    if (step == Step::checkingOriginal || step == Step::checkingField) {
        if (!sameDialog(dialog, priceDialog(c))) {
            abort(Message("The price dialog changed.", "Окно цены изменилось."));
            return;
        }
        std::optional<double> amount;
        if (GetClipboardSequenceNumber() != clipboardBefore)
            amount = fieldAmount(clipboard(game));
        if (!amount && now < expires) {
            next = now + 35ms;
            return;
        }
        if (step == Step::checkingOriginal) {
            if (!amount && !retriedOriginal) {
                retriedOriginal = true;
                focusAmount(c, Step::selectingOriginal);
                return;
            }
            if (!amount) {
                cancelLot(c, Message("Skipped: the price field did not respond",
                                     "Пропущен: поле цены не ответило"));
                return;
            }
            if (amount != current->before.amount)
                cancelLot(c, Message("Skipped: original field amount differed from the listing",
                                     "Пропущен: исходная сумма в поле не совпала с ценой лота"));
            else if (current->after.currency != current->before.currency)
                chooseCurrencyOrAmount(c);
            else
                step = Step::enteringAmount;
            return;
        }
        if (amount != current->after.amount) {
            if (!retriedEdit) {
                retriedEdit = true;
                focusAmount(c);
                return;
            }
            cancelLot(c, Message("Skipped: amount entered could not be verified",
                                 "Пропущен: введённая сумма не подтверждена"));
            return;
        }
        step = Step::confirming;
    }
    if (step == Step::confirming && (liveListings || row.unidentified || row.cardRarity == 2)) {
        step = Step::checkingListing;
        request(c);
        return;
    }
    if (step == Step::confirming || step == Step::readyToPost) {
        if (current->priceSelection) {
            updatePrices(true);
            if (*current->priceSelection != marketPrices.selection) {
                cancelLot(c,
                          Message("Skipped: price source or league changed in Fixer",
                                  "Пропущен: в Fixer изменился источник цен или лига"),
                          false);
                return;
            }
        }
        if (row.isLocked()) {
            cancelLot(c, Message("Skipped: item is reserved", "Пропущен: лот занят"));
            return;
        }
        if (!sameDialog(dialog, priceDialog(c))) {
            abort(Message("The price dialog changed before confirmation.",
                          "Окно цены изменилось до подтверждения."));
            return;
        }
        if (!PtInRect(&dialog->first, listButton) || !labelAt(game, listButton, buttonSample)) {
            abort(Message("List Item is no longer visible at the verified position. Queue stopped.",
                          "Кнопка выставления исчезла или сдвинулась. Очередь остановлена."));
            return;
        }
        if (!shop_input::click(game, listButton, false)) {
            abort(Message("Could not click List Item. Queue stopped.",
                          "Не удалось нажать List Item. Очередь остановлена."));
            return;
        }
        aim = listButton;
        step = Step::awaitingClose;
        dialogMissingSince = {};
        expires = now + 3s;
        next = now + 30ms;
        status = Message("Confirming price ", "Подтверждаю цену ") + priceMessage(current->after) + ".";
        return;
    }
    if (step == Step::awaitingClose || step == Step::dismissing) {
        const auto open = priceDialog(c);
        if (!priceDialogClosed(c, open.has_value(), now)) {
            if (open && !sameDialog(dialog, open)) {
                abort(Message("The price dialog changed. Queue stopped.",
                              "Окно цены сменилось. Очередь остановлена."));
                return;
            }
            if (now >= expires) {
                if (step == Step::dismissing || !open) {
                    abort(Message("Close the remaining price dialog.", "Закройте оставшееся окно цены."));
                    return;
                }
                if (!ownsDialog || !shop_input::dismissPriceDialog(game)) {
                    abort(Message("Could not close the price dialog.", "Не удалось закрыть окно цены."));
                    return;
                }
                step = Step::dismissing;
                dialogMissingSince = {};
                expires = now + 2s;
            }
            next = now + 30ms;
            return;
        }
        dialog.reset();
        ownsDialog = false;
        listingDismissed = step == Step::dismissing;
        auto job = *current;
        begin(c, std::move(job), Task::verify);
    }
}
}
