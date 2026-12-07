#include "ShopOverlay.h"
#include "ItemCard.h"
#include "../Art/ItemArt.h"
#include <imgui.h>
#include <charconv>
#include <cmath>

namespace merchant {
using namespace std::chrono_literals;
using market::Lot;
using market::Price;
static std::string itemWords(std::string text);
static bool containsBase(const std::string& title, const std::string& base);
static std::string dialogName(std::string text) {
    text = itemWords(std::move(text));
    for (std::string_view suffix : {" ' s ", "' s ", " 's ", "'s "}) {
        for (auto pos = text.find(suffix); pos != text.npos; pos = text.find(suffix, pos + 1))
            text.replace(pos, suffix.size(), "s ");
    }
    return text;
}
static bool matchesOcrBase(const Lot& item, const std::string& title) {
    const auto name = dialogName(item.name), base = dialogName(item.base);
    if (name.empty() || base.empty() || price_screen::equalText(name, base) ||
        title.size() != name.size() + 1 + base.size() || title[name.size()] != ' ' ||
        !price_screen::equalText(title.substr(0, name.size()), name))
        return false;
    auto suffix = title.substr(name.size() + 1);
    for (size_t i = 0; i < base.size(); ++i) {
        if ((base[i] == 'f' || base[i] == 'F') && (suffix[i] == 't' || suffix[i] == 'T')) {
            suffix[i] = base[i];
            return price_screen::equalText(suffix, base);
        }
    }
    return false;
}
static std::optional<std::string> dialogCurrency(const Lot& item, const price_screen::Reading& r, bool ru,
                                                 const std::string& sdkBase = {}, bool unidentified = false,
                                                 bool sameItem = false) {
    if (!r.error.empty() || !price_screen::equalText(r.button, ru ? "Выставить" : "List Item") ||
        r.currency.empty())
        return {};
    const auto title = dialogName(r.item);
    bool matches = price_screen::equalText(title, dialogName(item.name)) ||
                   price_screen::equalText(title, dialogName(item.name + " " + item.base)) ||
                   (ru && !item.base.empty() && !item.name.empty() &&
                    price_screen::equalText(title, dialogName(item.base + " " + item.name)));
    if (!matches && sameItem && !unidentified)
        matches = matchesOcrBase(item, title);
    if (!matches && unidentified)
        matches = price_screen::equalText(title, dialogName(sdkBase));
    if (!matches && item.rarity == 1 && containsBase(itemWords(item.name), itemWords(sdkBase)))
        matches = price_screen::equalText(title, dialogName(sdkBase));
    if (!matches && sameItem && !unidentified && item.rarity == 2 && item.name == item.base &&
        !item.base.empty() && r.item.size() > item.base.size()) {
        const auto start = r.item.size() - item.base.size();
        matches = r.item[start - 1] == ' ' && price_screen::equalText(r.item.substr(start), item.base);
    }
    if (!matches)
        return {};
    return canonicalCurrency(r.currency);
}
static std::optional<double> fieldNumber(std::string text) {
    for (const std::string space : {"\xC2\xA0", "\xE2\x80\xAF"}) {
        for (auto pos = text.find(space); pos != text.npos; pos = text.find(space, pos + 1))
            text.replace(pos, space.size(), " ");
    }
    const auto decimal = text.find_first_of(".,");
    std::string fraction;
    if (decimal != text.npos) {
        fraction = text.substr(decimal + 1);
        if (fraction.empty() || fraction.find_first_not_of("0123456789") != fraction.npos)
            return {};
        text.resize(decimal);
    }
    if (text.empty() || text.find_first_not_of("0123456789 ") != text.npos)
        return {};
    const auto first = text.find(' ');
    if (first != text.npos) {
        if (first == 0 || first > 3)
            return {};
        for (auto start = first; start < text.size(); start += 4) {
            if (text[start] != ' ' || start + 4 > text.size() ||
                text.substr(start + 1, 3).find_first_not_of("0123456789") != text.npos)
                return {};
        }
        std::erase(text, ' ');
    }
    if (!fraction.empty())
        text += "." + fraction;
    double amount{};
    auto [end, ec] =
        std::from_chars(text.data(), text.data() + text.size(), amount, std::chars_format::fixed);
    if (ec != std::errc{} || end != text.data() + text.size() || amount <= 0)
        return {};
    return amount;
}
static std::optional<double> fieldAmount(const std::string& text) {
    const auto slash = text.find('/');
    const auto amount = fieldNumber(text.substr(0, slash));
    if (slash == text.npos)
        return amount;
    const auto denominator = fieldNumber(text.substr(slash + 1));
    if (!amount || !denominator || !std::isfinite(*amount / *denominator))
        return {};
    return *amount / *denominator;
}
static bool pressed(int k) {
    return (GetAsyncKeyState(k) & 0x8000) != 0;
}
static bool controlsBusy() {
    return pressed(VK_LBUTTON) || pressed(VK_RBUTTON) || pressed(VK_CONTROL) || pressed(VK_SHIFT) ||
           pressed(VK_MENU);
}
static std::string itemWords(std::string text) {
    for (const auto& [from, to] : std::initializer_list<std::pair<std::string, std::string>>{
             {"\xC2\xA0", " "}, {"\xE2\x80\xAF", " "}, {"’", "'"}, {"‘", "'"}, {"‑", "-"}}) {
        for (auto pos = text.find(from); pos != text.npos; pos = text.find(from, pos + to.size()))
            text.replace(pos, from.size(), to);
    }
    std::istringstream input(spacedName(text));
    std::string result, word;
    while (input >> word) {
        if (!result.empty())
            result += ' ';
        result += word;
    }
    return result;
}
static bool containsBase(const std::string& title, const std::string& base) {
    if (base.empty())
        return false;
    for (size_t start = 0; start < title.size();) {
        auto end = start + base.size();
        if (end <= title.size() && (end == title.size() || title[end] == ' ') &&
            price_screen::equalText(title.substr(start, base.size()), base))
            return true;
        const auto space = title.find(' ', start);
        if (space == title.npos)
            break;
        start = space + 1;
    }
    return false;
}
static bool matchesCopiedLot(const Lot& lot, const Lot& copied) {
    if (lot.level && copied.level && copied.level != lot.level)
        return false;
    if (lot.rarity && lot.rarity != copied.rarity)
        return false;
    const auto base = itemWords(lot.base), name = itemWords(lot.name);
    const auto copiedBase = itemWords(copied.base), title = itemWords(copied.name);
    const bool single = price_screen::equalText(title, copiedBase);
    bool sameBase = price_screen::equalText(base, copiedBase);
    if (!sameBase && single && copied.rarity == 1)
        sameBase = containsBase(title, base);
    const auto hasLine = [&](std::string_view word) {
        return copied.mods.starts_with(std::string(word) + "\n") ||
               copied.mods.find("\n" + std::string(word) + "\n") != copied.mods.npos;
    };
    const bool hiddenTitle = title == "Unidentified" || title == "Неопознано";
    const bool unidentified =
        hiddenTitle || hasLine("Unidentified") || hasLine("Неопознано") || hasLine("Неопознанный предмет");
    if (!sameBase && single) {
        for (const auto prefix :
             {"Superior ", "Исключительный ", "Исключительная ", "Исключительное ", "Исключительные "})
            if (title.starts_with(prefix) &&
                price_screen::equalText(title.substr(std::string_view(prefix).size()), base))
                sameBase = true;
    }
    if (!base.empty() && !sameBase)
        return false;
    if (name.empty() || price_screen::equalText(name, base))
        return sameBase;
    if (sameBase && unidentified && (single || hiddenTitle))
        return true;
    return price_screen::equalText(name, title) ||
           price_screen::equalText(name, itemWords(copied.name + " " + copied.base));
}
static bool sendAmountKeys(std::optional<int> amount) {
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
bool ShopOverlay::move(POINT p) {
    if (game != GetForegroundWindow() || !ClientToScreen(game, &p))
        return false;
    return SetCursorPos(p.x, p.y) != FALSE;
}
bool ShopOverlay::sendAt(POINT p, bool right) {
    RECT client{};
    POINT actual{};
    if (!GetClientRect(game, &client) || !PtInRect(&client, p) || controlsBusy() || !move(p) ||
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
static bool sameDialog(const std::optional<std::pair<RECT, bool>>& a,
                       const std::optional<std::pair<RECT, bool>>& b) {
    return a && b && a->second == b->second && EqualRect(&a->first, &b->first);
}
static bool labelAt(HWND game, POINT point, const price_screen::Image& sample) {
    RECT rect{sample.x, sample.y, sample.x + sample.w, sample.y + sample.h};
    return PtInRect(&rect, point) && price_screen::sameLabel(sample, price_screen::captureExact(game, rect));
}
std::string ShopOverlay::activeLabel(const PluginSDK::Context& c) const {
    return panel ? activeHeader(c, *panel, grid) : std::string{};
}
ShopRow* ShopOverlay::rowFor(const Lot& item) {
    auto it = std::find_if(rows.begin(), rows.end(), [&](const auto& r) { return sameSlot(r.lot, item); });
    return it == rows.end() ? nullptr : &*it;
}
Message ShopOverlay::listingName(const Lot& lot) {
    if (const auto* row = rowFor(lot))
        return {rowLabel(*row, false), rowLabel(*row, true)};
    return lot.name;
}
void ShopOverlay::abort(const Message& reason) {
    if (current)
        if (auto* row = rowFor(current->item))
            row->attempted = true;
    if ((!jobs.empty() || (current && task != Task::inspect)) && batchSize) {
        if (current)
            report.push_back(listingName(current->item) + " — " +
                             (!reason.empty() ? reason : Message("Interrupted", "Обработка прервана")));
        for (const auto& job : jobs)
            report.push_back(listingName(job.item) + Message(" — queue stopped before processing",
                                                             " — очередь прервана до обработки"));
    }
    jobs.clear();
    current.reset();
    dialog.reset();
    ownsDialog = false;
    haveCursor = false;
    scanning = pending = yieldingInput = false;
    step = Step::idle;
    status = reason;
    if (reading.valid())
        suspended = true;
}
void ShopOverlay::skip(ShopRow* row, const Message& reason) {
    if (row) {
        row->checked = false;
        row->readIssue = reason;
    }
    status = listingName(current->item) + " — " + reason;
    report.push_back(status);
    if (jobs.empty() && haveCursor) {
        move(savedCursor);
        haveCursor = false;
    }
    current.reset();
    dialog.reset();
    ownsDialog = false;
    step = Step::idle;
    next = Clock::now() + 150ms;
}
void ShopOverlay::reset(const Message& reason) {
    shopPopupOpen = false;
    shopPopupProbeAt = {};
    detailRetries = 0;
    retryDetailsAt = {};
    panelMissingSince = {};
    abort(current || !jobs.empty() || scanning ? reason : Message{});
    focusSnapshot.reset();
    rows.clear();
    panel.reset();
    grid = {};
    header.clear();
    inventorySource.reset();
    historyTab.clear();
    windowBox = {};
    fresh = namedFrame = false;
    liveListings = emptyTabConfirmed = false;
    next = previewAt = {};
}
void ShopOverlay::stop(const PluginSDK::Context& c) {
    layout.flush();
    history.close();
    icons.setDevice(nullptr);
    if (priceRead.valid())
        priceRead.wait();
    priceRead = {};
    marketPrices = {};
    snapshotTime = {};
    nextPriceRead = nextConfigCheck = {};
    blacklistRows.clear();
    blacklistDirty = true;
    reset();
    if (reading.valid())
        reading.wait();
    reading = {};
    suspended = false;
    report.clear();
    confirmed = batchSize = 0;
    if (overlayInput)
        c.Overlay.SetWantsOverlayInput(false);
    overlayInput = false;
}
void ShopOverlay::request(const PluginSDK::Context& c) {
    scanner.request(c, liveListings && ownsDialog && step == Step::checkingListing ? inventorySource
                                                                                   : std::nullopt);
    pending = true;
    readAt = Clock::now() + 25ms;
    expires = Clock::now() + 2400ms;
}
void ShopOverlay::begin(const PluginSDK::Context& c, Job job, Task kind) {
    current = std::move(job);
    buttonSample = {};
    task = kind;
    if (kind == Task::verify)
        verifyBy = Clock::now() + 2400ms;
    retriedEdit = retriedDialog = retriedOpen = retriedSnapshot = false;
    step = Step::fresh;
    request(c);
}
static bool dismissPriceDialog(HWND game) {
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
void ShopOverlay::cancelLot(const PluginSDK::Context& c, const Message& reason, bool markRow) {
    const auto open = priceDialog(c);
    if (!open) {
        skip(markRow ? rowFor(current->item) : nullptr, reason);
        return;
    }
    if (!ownsDialog || !sameDialog(dialog, open)) {
        abort(
            Message("The price dialog changed. Queue stopped.", "Окно цены сменилось. Очередь остановлена."));
        return;
    }
    if (!dismissPriceDialog(game)) {
        abort(Message("Could not close the price dialog.", "Не удалось закрыть окно цены."));
        return;
    }
    skipReason = reason;
    markSkippedRow = markRow;
    step = Step::cancelling;
    expires = Clock::now() + 2s;
    next = Clock::now() + 120ms;
}
void ShopOverlay::sample(const PluginSDK::Context& c, Step resultStep) {
    const auto [rect, ru] = *dialog;
    const bool menu = resultStep == Step::readingMenu;
    auto img = menu ? price_screen::capture(game, rect) : price_screen::captureExact(game, rect);
    if (img.bgra.empty()) {
        cancelLot(c, Message("Skipped: unable to read the price dialog", "Пропущен: окно цены не читается"));
        return;
    }
    const bool readAmount =
        resultStep == Step::reading || (resultStep == Step::readingAmount && current->after.amount < 10000);
    reading = std::async(std::launch::async, [img = std::move(img), rect, ru, menu, readAmount] {
        return price_screen::read(img, rect, ru, menu, readAmount);
    });
    step = resultStep;
    next = Clock::now();
    expires = next + 4s;
}
void ShopOverlay::chooseCurrencyOrAmount(const PluginSDK::Context& c) {
    if (current->after.currency != current->before.currency) {
        const auto rect = price_screen::dialogBands(dialog->first).footer;
        POINT selector{LONG(rect.left + .62 * (rect.right - rect.left)),
                       LONG(rect.top + .83 * (rect.bottom - rect.top))};
        if (!sameDialog(dialog, priceDialog(c)) || !sendAt(selector, false)) {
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
void ShopOverlay::focusAmount(const PluginSDK::Context& c, Step afterFocus) {
    const auto b = price_screen::dialogBands(dialog->first).footer;
    POINT field{LONG(b.left + .125 * (b.right - b.left)), LONG(b.top + .83 * (b.bottom - b.top))};
    if (!sameDialog(dialog, priceDialog(c)) || !sendAt(field, false)) {
        abort(Message("Could not select the price field.", "Не удалось выбрать поле суммы."));
        return;
    }
    aim = field;
    step = afterFocus;
    next = Clock::now() + 40ms;
}
void ShopOverlay::observeTab(const Frame& frame, std::vector<ShopRow>& observedRows) {
    if (PluginSDK::IsMerchantTabInventoryId(frame.source))
        historyTab = "merchant/" + std::to_string(frame.source);
    else
        historyTab = namedFrame ? "legacy/" + header : std::string{};
    std::vector<LotObservation> observations;
    observations.reserve(observedRows.size());
    for (const auto& row : observedRows) {
        const int slot = row.lot.y * frame.w + row.lot.x;
        std::optional<market::Price> price;
        if (frame.listings) {
            if (const auto it = frame.listings->find(slot); it != frame.listings->end())
                price = it->second.price;
        }
        observations.push_back({slot, row.metadataPath, row.lot.historySignature, price});
    }
    const auto ages = history.observe(historyTab, observations, frame.completeContents, historyNow());
    for (auto& row : observedRows) {
        const auto it = ages.find(row.lot.y * frame.w + row.lot.x);
        row.age = it == ages.end() ? LotAge{} : it->second;
    }
}
void ShopOverlay::advanceQueue(const PluginSDK::Context& c, const Panel& sellerPanel, POINT mouse) {
    auto t = Clock::now();
    if (suspended) {
        if (reading.valid() && reading.wait_for(0ms) != std::future_status::ready)
            return;
        if (reading.valid())
            reading.get();
        suspended = false;
    }
    if ((scanning || current || !jobs.empty()) && (pressed(VK_ESCAPE) || c.Game.IsHostAutomationActive())) {
        abort(Message("Scan or queue stopped.", "Чтение или очередь остановлены."));
        return;
    }
    if (pending && t >= readAt) {
        if (current && step == Step::checkingListing && t >= expires) {
            pending = false;
            cancelLot(c, Message("Skipped: listing verification timed out",
                                 "Пропущен: истекло время проверки лота"));
            return;
        }
        readAt = t + 75ms;
        std::optional<int> requestedSlot;
        if (liveListings && current && (task != Task::verify || !jobs.empty()))
            requestedSlot = current->item.y * 12 + current->item.x;
        auto f = scanner.read(c, sellerPanel, russian, requestedSlot);
        if (f && f->listings && !f->requestedSlot && f->lots.empty() && !f->completeContents &&
            inventorySource == f->source && !rows.empty()) {
            fresh = false;
            f.reset();
        }
        if (!f) {
            if (scanner.waitingForItems())
                fresh = false;
            if (t < expires)
                return;
            if (c.Inventory.HasItemListing() && !current && jobs.empty() && !scanning) {
                fresh = false;
                return;
            }
            if (liveListings && current && task == Task::verify) {
                pending = false;
                skip(rowFor(current->item), Message("New price not confirmed", "Новая цена не подтверждена"));
                return;
            }
            if (current && step == Step::fresh && !retriedSnapshot) {
                retriedSnapshot = true;
                request(c);
                return;
            }
            if (fresh && !scanning && !current) {
                pending = false;
                retryDetailsAt = detailRetries < 3 ? t + 2s : Moment{};
                previewAt = t + 5s;
            } else {
                fresh = false;
                rows.clear();
                previewAt = t + 2s;
                abort(Message("Waiting for the shop grid.", "Ожидание сетки лавки."));
            }
            return;
        }
        retryDetailsAt =
            f->retryDetails && detailRetries < 3 ? t + std::chrono::seconds(1 << detailRetries) : Moment{};
        auto active = f->requestedSlot ? header : activeHeader(c, sellerPanel, f->grid);
        const bool changed = (inventorySource && *inventorySource != f->source) ||
                             (!f->listings && !header.empty() && !active.empty() && active != header);
        if (changed && f->listings && !current && jobs.empty() && !scanning) {
            rows.clear();
            focusSnapshot.reset();
            header.clear();
            report.clear();
            status.clear();
            detailRetries = 0;
        } else if (changed) {
            reset(Message("The active shop tab changed.", "Сменилась вкладка лавки."));
            status = f->listings ? Message("Reading the new shop tab.", "Читаю новую вкладку лавки.")
                                 : Message("Tab changed. Click Scan tab.",
                                           "Вкладка переключена. Нажмите «Сканировать вкладку».");
            return;
        }
        if (focusSnapshot) {
            if (f->source == focusSnapshot->source &&
                (active.empty() || focusSnapshot->header.empty() || active == focusSnapshot->header))
                rows = std::move(focusSnapshot->rows);
            focusSnapshot.reset();
        }
        if (liveListings && !f->listings) {
            if (t < expires)
                return;
            pending = false;
            if (ownsDialog && current)
                cancelLot(c, Message("Listing data unavailable", "Данные лота недоступны"));
            else {
                abort(Message("Listing data unavailable", "Данные лота недоступны"));
                fresh = false;
                rows.clear();
                previewAt = t + 1s;
            }
            return;
        }
        liveListings = f->listings.has_value();
        if (liveListings)
            scanning = false;
        inventorySource = f->source;
        namedFrame = !active.empty();
        if (namedFrame)
            header = active;
        grid = f->grid;
        const bool applying = current.has_value() || !jobs.empty();
        if (f->requestedSlot) {
            const auto position = std::find_if(rows.begin(), rows.end(), [&](const auto& row) {
                return row.lot.y * f->w + row.lot.x == *f->requestedSlot;
            });
            std::vector<ShopRow> prior;
            if (position != rows.end())
                prior.push_back(std::move(*position));
            auto updated = refreshRows(std::move(prior), *f);
            observeTab(*f, updated);
            if (position != rows.end()) {
                if (updated.empty())
                    rows.erase(position);
                else
                    *position = std::move(updated.front());
            } else if (!updated.empty())
                rows.push_back(std::move(updated.front()));
            previewAt = {};
        } else {
            rows = refreshRows(std::move(rows), *f);
            emptyTabConfirmed = rows.empty() && f->completeContents;
            observeTab(*f, rows);
            loadIcons(game, *f, rows, !applying, current ? current->item.y * f->w + current->item.x : -1,
                      windowBox);
            previewAt = t + (liveListings ? 600ms : 5s);
        }
        fresh = true;
        pending = false;

        if (step == Step::checkingListing && current) {
            const auto* row = rowFor(current->item);
            if (!row || !row->canReprice() || row->current != current->before ||
                row->address != current->address) {
                cancelLot(
                    c,
                    Message("Skipped: item, price or lock changed before listing",
                            "Пропущен: перед выставлением изменился предмет, цена или статус блокировки"),
                    false);
                return;
            }
            step = Step::readyToPost;
        }
        if (step == Step::fresh && current) {
            auto* row = rowFor(current->item);
            if (task == Task::discount && row && row->address != current->address) {
                skip(nullptr, Message("Skipped: the item in this slot was replaced",
                                      "Пропущен: предмет в этой ячейке заменён"));
                return;
            }
            if (!row && task == Task::verify && !liveListings) {
                auto slot = std::find_if(rows.begin(), rows.end(), [&](const auto& candidate) {
                    const auto& a = candidate.lot;
                    const auto& b = current->item;
                    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
                });
                if (slot != rows.end()) {
                    row = &*slot;
                    current->item = row->lot;
                }
            }
            if (!row && !retriedSnapshot) {
                retriedSnapshot = true;
                request(c);
                return;
            }
            if (!row) {
                skip(row, Message("Skipped: the item moved", "Пропущен: предмет переместился"));
                return;
            }
            if (liveListings && task == Task::verify) {
                if (row->current != current->after && t < verifyBy) {
                    request(c);
                    return;
                }
                verifyPrice(*row, t);
                return;
            }
            if (task == Task::discount && current->priceSelection &&
                *current->priceSelection != marketPrices.selection) {
                skip(nullptr, Message("Skipped: price source or league changed in Fixer",
                                      "Пропущен: в Fixer изменился источник цен или лига"));
                return;
            }
            if (task == Task::discount && row->isLocked()) {
                skip(row, Message("Skipped: item is reserved", "Пропущен: лот занят"));
                return;
            }
            if (liveListings && row->current != current->before) {
                skip(row, Message("Skipped: listing price changed", "Пропущен: цена лота изменилась"));
                return;
            }
            if (priceDialog(c) || controlsBusy()) {
                abort(Message("Close the price dialog and try again.",
                              "Закройте открытое окно цены, затем повторите."));
                return;
            }

            if (!haveCursor) {
                savedCursor = mouse;
                haveCursor = true;
            }
            aim = row->hoverPoint;
            retriedCopy = false;
            if (task == Task::discount) {
                const auto point = listingClickPoint(*f, row->lot, sellerPanel.rect, retriedOpen);
                if (!point) {
                    skip(row, Message("Skipped: item is not visible", "Пропущен: предмет не виден"));
                    return;
                }
                aim = *point;
            }
            if (liveListings) {
                if (!sendAt(aim, true)) {
                    abort(Message("Could not open the item's price dialog.",
                                  "Не удалось открыть цену предмета."));
                    return;
                }
                step = Step::opening;
                next = t + 55ms;
                expires = t + 2200ms;
                return;
            }
            if (!move(aim)) {
                abort(Message("The game lost focus.", "Игра потеряла фокус."));
                return;
            }
            step = Step::hover;
            next = t + 95ms;
            expires = t + 1200ms;
            return;
        }
    }
    const bool pointerMoved = std::abs(mouse.x - aim.x) > 5 || std::abs(mouse.y - aim.y) > 5;
    if (((scanning && haveCursor) || (current && step != Step::fresh)) && (controlsBusy() || pointerMoved)) {
        abort(Message("Stopped by user input.", "Действие остановлено вводом пользователя."));
        return;
    }
    if (t < next || pending)
        return;
    if (step == Step::idle) {
        if (!scanning && jobs.empty())
            return;
        if (priceDialog(c)) {
            abort(
                Message("Close the price dialog and try again.", "Закройте окно цены и повторите действие."));
            return;
        }
        if (controlsBusy() || t - lastMove < 160ms)
            return;
        if (!jobs.empty()) {
            auto job = jobs.front();
            jobs.pop_front();
            begin(c, std::move(job), Task::discount);
            return;
        }
        if (!fresh) {
            request(c);
            return;
        }
        auto item = std::find_if(rows.begin(), rows.end(), [](const auto& r) { return !r.attempted; });
        if (item == rows.end()) {
            const auto priced =
                std::count_if(rows.begin(), rows.end(), [](const auto& r) { return r.current.amount > 0; });
            status = Message("Scan complete. Prices: ", "Сканирование завершено. Цены: ") +
                     std::to_string(priced) + Message(" of ", " из ") + std::to_string(rows.size()) + ".";
            if (haveCursor && !pointerMoved)
                move(savedCursor);
            scanning = haveCursor = false;
            return;
        }
        if (item->isLocked()) {
            item->current = {};
            item->attempted = true;
            item->readIssue = Message("Skipped: item is reserved", "Пропущен: лот занят");
            return;
        }
        if (!haveCursor) {
            savedCursor = mouse;
            haveCursor = true;
        }
        current = Job{item->lot, {}, {}, {}};
        task = Task::inspect;
        aim = item->hoverPoint;
        retriedCopy = false;
        if (!move(aim)) {
            abort(Message("The game lost focus.", "Игра потеряла фокус."));
            return;
        }
        step = Step::hover;
        next = t + 90ms;
        expires = t + 1200ms;
        return;
    }
    if (!current)
        return;
    auto* row = rowFor(current->item);
    if (step == Step::cancelling) {
        const auto open = priceDialog(c);
        if (!open) {
            skip(markSkippedRow && row && row->address == current->address ? row : nullptr, skipReason);
            return;
        }
        if (!sameDialog(dialog, open) || t >= expires) {
            abort(Message("Check the open price dialog. Queue stopped.",
                          "Проверьте оставшееся окно цены. Очередь остановлена."));
            return;
        }
        next = t + 65ms;
        return;
    }
    if (!row) {
        abort(Message("The item disappeared from the active tab.", "Предмет исчез из активной вкладки."));
        return;
    }
    if (step == Step::hover) {
        auto livePanel = seller(c);
        if (!livePanel && t < expires) {
            next = t + 100ms;
            return;
        }
        if (!livePanel || !livePanel->rect.contains(float(aim.x), float(aim.y)) ||
            c.Game.GetAreaChangeCounter() != area || priceDialog(c)) {
            abort(Message("The active shop window changed.", "Активное окно лавки изменилось."));
            return;
        }
        if (namedFrame) {
            auto active = activeLabel(c);
            if (!active.empty() && active != header) {
                reset(Message("The active shop tab changed.", "Сменилась вкладка лавки."));
                return;
            }
        }
        clipboardBefore = GetClipboardSequenceNumber();
        if (!copyHoveredItem(game)) {
            abort(Message("The game did not receive Ctrl+C.", "Игра не получила Ctrl+C."));
            return;
        }
        step = Step::copying;
        next = t + 35ms;
        expires = t + 850ms;
        return;
    }
    if (step == Step::copying) {
        readCopiedListing(c, *row, t);
        return;
    }
    advancePriceDialog(c, *row, t);
}

void ShopOverlay::readCopiedListing(const PluginSDK::Context& c, ShopRow& row, Moment now) {
    std::optional<Lot> copied;
    if (GetClipboardSequenceNumber() != clipboardBefore)
        copied = copiedItem(clipboard(game));
    if (!copied && now < expires) {
        next = now + 35ms;
        return;
    }
    const bool different = copied && (task == Task::inspect ? !matchesCopiedLot(row.lot, *copied)
                                                            : copied->fingerprint != current->copiedKey);
    const bool waitForUpdate =
        task == Task::verify && !listingDismissed && (!copied || copied->price != current->after);
    if ((!copied || different || waitForUpdate) && !retriedCopy) {
        aim = {LONG(grid.x + (row.lot.x + .5f) * grid.w / 12),
               LONG(grid.y + (row.lot.y + .5f) * grid.h / 12)};
        if (!move(aim)) {
            abort(Message("The game lost focus.", "Игра потеряла фокус."));
            return;
        }
        retriedCopy = true;
        step = Step::hover;
        expires = now + 1500ms;
        next = now + (waitForUpdate ? 500ms : 280ms);
        return;
    }
    row.readIssue.clear();
    row.current = {};
    if (!copied)
        row.readIssue = Message("Description unavailable", "Нет описания");
    else if (different) {
        row.readIssue =
            task != Task::inspect && copied->fingerprint != current->copiedKey
                ? Message("Item description changed since scan", "Описание изменилось после сканирования")
                : Message("Found in slot: ", "В ячейке прочитано: ") + fullName(*copied);
    } else {
        row.copiedKey = copied->fingerprint;
        row.copiedName = copied->name;
        row.copiedBase = copied->base;
        row.cardClass = copied->category;
        row.cardRarity = copied->rarity;
        row.unidentified = copied->mods.find("Unidentified") != std::string::npos ||
                           copied->mods.find("Неопозн") != std::string::npos ||
                           (row.unidentified && copied->name == copied->base);
        row.artName.clear();
        if (row.unidentified && row.cardRarity == 3) {
            if (row.lot.name != row.lot.base)
                row.artName = spacedName(row.lot.name);
            else if (row.englishName != row.lot.base)
                row.artName = row.englishName;
        }
        row.displayName = row.artName.empty() ? fullName(*copied) : row.artName + " " + row.lot.base;
        if (!copied->price.amount)
            row.readIssue = Message("Price not recognized", "Цена не распознана");
        else {
            row.current = copied->price;
            const int slot = row.lot.y * 12 + row.lot.x;
            const auto ages =
                history.observe(historyTab, {{slot, row.metadataPath, row.lot.historySignature, row.current}},
                                false, historyNow());
            if (auto it = ages.find(slot); it != ages.end())
                row.age = it->second;
        }
    }
    row.attempted = true;
    if (task == Task::inspect && !row.current.amount)
        row.checked = false;
    if (task == Task::discount) {
        if (row.isLocked()) {
            skip(&row, Message("Skipped: item is reserved", "Пропущен: лот занят"));
            return;
        }
        if (!copied) {
            skip(&row, Message("Skipped: description unavailable", "Пропущен: описание недоступно"));
            return;
        }
        if (!row.current.amount) {
            skip(&row, Message("Skipped: could not verify the current price",
                               "Пропущен: не удалось перепроверить цену лота"));
            return;
        }
        if (row.current != current->before) {
            const auto message = Message("Listing price changed from ", "Цена лота изменилась с ") +
                                 priceMessage(current->before) + Message(" to ", " на ") +
                                 priceMessage(row.current) +
                                 Message(". Review the discount.", ". Проверьте скидку.");
            skip(&row, message);
            return;
        }
        if (priceDialogVisible(c) || !sendAt(aim, true)) {
            abort(Message("Could not open the item's price dialog.", "Не удалось открыть цену предмета."));
            return;
        }
        step = Step::opening;
        next = now + 55ms;
        expires = now + 2200ms;
        return;
    }
    if (task == Task::verify) {
        if (!copied) {
            skip(&row,
                 Message("Skipped: could not read the result", "Пропущен: результат не удалось прочитать"));
            return;
        }
        verifyPrice(row, now);
        return;
    }
    current.reset();
    step = Step::idle;
    next = now + 30ms;
}

void ShopOverlay::verifyPrice(ShopRow& row, Moment now) {
    if (row.current == current->before) {
        skip(&row, Message("Skipped: price was unchanged", "Пропущен: цена не изменилась"));
        return;
    }
    if (!row.current.amount || row.current != current->after) {
        skip(&row, Message("New price not confirmed", "Новая цена не подтверждена"));
        return;
    }
    status = Message("New listing price verified.", "Новая цена лота проверена.");
    row.checked = false;
    ++confirmed;
    report.push_back(listingName(row.lot) + " — " + priceMessage(current->before) + " → " +
                     priceMessage(row.current));
    if (jobs.empty() && haveCursor) {
        move(savedCursor);
        haveCursor = false;
    }
    current.reset();
    step = Step::idle;
    next = now + 30ms;
}

void ShopOverlay::advancePriceDialog(const PluginSDK::Context& c, ShopRow& row, Moment now) {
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
            sample(c, Step::readingAmount);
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
            if (reading.wait_for(0ms) != std::future_status::ready) {
                next = now + 20ms;
                return;
            }
        }
        if (!sameDialog(dialog, priceDialog(c))) {
            abort(Message("The price dialog changed.", "Окно цены изменилось."));
            return;
        }
        if (step == Step::enteringAmount) {
            const double target = current->after.amount;
            if (row.isLocked() || !std::isfinite(target) || target <= 0 ||
                target > std::numeric_limits<int>::max() || target != std::floor(target) ||
                !sendAmountKeys(static_cast<int>(target))) {
                abort(Message("Could not enter the amount for the selected item.",
                              "Не удалось ввести сумму для выбранного лота."));
                return;
            }
            step = Step::settlingAmount;
            next = now + 45ms;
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
                !labelAt(game, target->center, target->sample) || !sendAt(target->center, false)) {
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
            const auto full = market::amountText(current->before.amount);
            const bool baseOnly =
                price_screen::equalText(dialogName(result.item), dialogName(row.lot.base)) &&
                (unidentified || (expected.rarity == 1 && !price_screen::equalText(dialogName(expected.name),
                                                                                   dialogName(result.item))));
            const bool correctedBase = sameItem && matchesOcrBase(expected, dialogName(result.item));
            const bool unnamedRare = expected.rarity == 2 && expected.name == expected.base;
            if (usedSdkTitle || baseOnly || correctedBase || unnamedRare || result.amount.empty() ||
                (fieldAmount(result.amount) != current->before.amount &&
                 (std::floor(current->before.amount) != current->before.amount || full.size() <= 4 ||
                  result.amount.size() < 3 || !full.ends_with(result.amount)))) {
                focusAmount(c, Step::copyingOriginal);
                return;
            }
            chooseCurrencyOrAmount(c);
            return;
        }
        if (fieldAmount(result.amount) != current->after.amount || current->after.amount >= 10000) {
            clipboardBefore = GetClipboardSequenceNumber();
            if (!sendAmountKeys(std::nullopt)) {
                abort(
                    Message("Could not copy the amount entered.", "Не удалось скопировать введённую сумму."));
                return;
            }
            step = Step::checkingField;
            next = now + 35ms;
            expires = now + 850ms;
            return;
        }
        step = Step::confirming;
    }
    if (step == Step::copyingOriginal) {
        if (!sameDialog(dialog, priceDialog(c))) {
            abort(Message("The price dialog changed.", "Окно цены изменилось."));
            return;
        }
        clipboardBefore = GetClipboardSequenceNumber();
        if (!sendAmountKeys(std::nullopt)) {
            cancelLot(c,
                      Message("Could not read the original amount.", "Не удалось прочитать исходную сумму."));
            return;
        }
        step = Step::checkingOriginal;
        next = now + 35ms;
        expires = now + 850ms;
        return;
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
        if (!sendAt(listButton, false)) {
            abort(Message("Could not click List Item. Queue stopped.",
                          "Не удалось нажать List Item. Очередь остановлена."));
            return;
        }
        aim = listButton;
        step = Step::awaitingClose;
        expires = now + 3s;
        next = now + 30ms;
        status = Message("Confirming price ", "Подтверждаю цену ") + priceMessage(current->after) + ".";
        return;
    }
    if (step == Step::awaitingClose || step == Step::dismissing) {
        const auto open = priceDialog(c);
        if (open) {
            if (!sameDialog(dialog, open)) {
                abort(Message("The price dialog changed. Queue stopped.",
                              "Окно цены сменилось. Очередь остановлена."));
                return;
            }
            if (now >= expires) {
                if (step == Step::dismissing) {
                    abort(Message("Close the remaining price dialog.", "Закройте оставшееся окно цены."));
                    return;
                }
                if (!ownsDialog || !dismissPriceDialog(game)) {
                    abort(Message("Could not close the price dialog.", "Не удалось закрыть окно цены."));
                    return;
                }
                step = Step::dismissing;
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
