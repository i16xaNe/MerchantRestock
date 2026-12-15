#include "ShopController.h"
#include "ListingMatch.h"
#include "../Game/ShopInput.h"
#include <algorithm>
#include <cmath>

namespace merchant {
using namespace std::chrono_literals;
using market::Lot;

std::string ShopController::activeLabel(const PluginSDK::Context& c) const {
    return panel ? activeHeader(c, *panel, grid) : std::string{};
}

ShopRow* ShopController::rowFor(const Lot& item) {
    auto it = std::find_if(rows.begin(), rows.end(), [&](const auto& r) { return sameSlot(r.lot, item); });
    return it == rows.end() ? nullptr : &*it;
}

Message ShopController::listingName(const Lot& lot) {
    if (const auto* row = rowFor(lot))
        return {rowLabel(*row, false), rowLabel(*row, true)};
    return lot.name;
}

void ShopController::abort(const Message& reason) {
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

void ShopController::skip(ShopRow* row, const Message& reason) {
    if (row) {
        row->checked = false;
        row->readIssue = reason;
    }
    status = listingName(current->item) + " — " + reason;
    report.push_back(status);
    if (jobs.empty() && haveCursor) {
        shop_input::move(game, savedCursor);
        haveCursor = false;
    }
    current.reset();
    dialog.reset();
    ownsDialog = false;
    step = Step::idle;
    next = Clock::now() + 150ms;
}

void ShopController::reset(const Message& reason) {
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

void ShopController::stop(const PluginSDK::Context& c) {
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
    releaseOverlayInput(c);
}

void ShopController::request(const PluginSDK::Context& c) {
    const auto tab =
        liveListings && ownsDialog && step == Step::checkingListing ? inventorySource : std::nullopt;
    scanner.request(c, tab, current.has_value());
    pending = true;
    const auto now = Clock::now();
    readAt = current ? now : now + 25ms;
    readInterval = current ? 30ms : 75ms;
    expires = now + 2400ms;
}

void ShopController::startBatch() {
    std::sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) {
        return std::tie(a.item.x, a.item.y) < std::tie(b.item.x, b.item.y);
    });
    batchSize = int(jobs.size()) + int(report.size());
    confirmed = 0;
}

void ShopController::begin(const PluginSDK::Context& c, Job job, Task kind) {
    current = std::move(job);
    if (kind == Task::discount)
        dialogText = std::make_shared<price_screen::DialogTextCache>();
    buttonSample = {};
    listButtonElement = 0;
    listedDialogName.clear();
    verifySdkCurrency = false;
    dialogMissingSince = {};
    task = kind;
    if (kind == Task::verify)
        verifyBy = Clock::now() + 2400ms;
    retriedOriginal = retriedEdit = retriedDialog = retriedOpen = retriedSnapshot = false;
    step = Step::fresh;
    request(c);
}

void ShopController::observeTab(const Frame& frame, std::vector<ShopRow>& observedRows) {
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

void ShopController::advanceQueue(const PluginSDK::Context& c, const Panel& sellerPanel, POINT mouse) {
    auto t = Clock::now();
    if (suspended) {
        if (reading.valid() && reading.wait_for(0ms) != std::future_status::ready)
            return;
        if (reading.valid())
            reading.get();
        suspended = false;
    }
    if ((scanning || current || !jobs.empty()) && (shop_input::pressed(VK_ESCAPE) || c.Game.IsHostAutomationActive())) {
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
        readAt = t + readInterval;
        readInterval = std::min(readInterval * 2, 75ms);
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
            if (priceDialogVisible(c) || shop_input::controlsBusy()) {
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
                if (!shop_input::click(game, aim, true)) {
                    abort(Message("Could not open the item's price dialog.",
                                  "Не удалось открыть цену предмета."));
                    return;
                }
                step = Step::opening;
                next = t;
                expires = t + 2200ms;
                return;
            }
            if (!shop_input::move(game, aim)) {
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
    if (((scanning && haveCursor) || (current && step != Step::fresh)) && (shop_input::controlsBusy() || pointerMoved)) {
        abort(Message("Stopped by user input.", "Действие остановлено вводом пользователя."));
        return;
    }
    if (t < next || pending)
        return;
    if (step == Step::idle) {
        if (!scanning && jobs.empty())
            return;
        if (priceDialogVisible(c)) {
            abort(
                Message("Close the price dialog and try again.", "Закройте окно цены и повторите действие."));
            return;
        }
        if (shop_input::controlsBusy() || t - lastMove < 160ms)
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
                shop_input::move(game, savedCursor);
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
        if (!shop_input::move(game, aim)) {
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
        if (priceDialogClosed(c, open.has_value(), t)) {
            skip(markSkippedRow && row && row->address == current->address ? row : nullptr, skipReason);
            return;
        }
        if ((open && !sameDialog(dialog, open)) || t >= expires) {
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
            c.Game.GetAreaChangeCounter() != area || priceDialogVisible(c)) {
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

void ShopController::readCopiedListing(const PluginSDK::Context& c, ShopRow& row, Moment now) {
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
        if (task != Task::discount || !mayHaveSockets(row.lot)) {
            aim = {LONG(grid.x + (row.lot.x + .5f) * grid.w / 12),
                   LONG(grid.y + (row.lot.y + .5f) * grid.h / 12)};
        }
        if (!shop_input::move(game, aim)) {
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
        if (priceDialogVisible(c) || !shop_input::click(game, aim, true)) {
            abort(Message("Could not open the item's price dialog.", "Не удалось открыть цену предмета."));
            return;
        }
        step = Step::opening;
        next = now;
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

void ShopController::verifyPrice(ShopRow& row, Moment now) {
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
        shop_input::move(game, savedCursor);
        haveCursor = false;
    }
    current.reset();
    step = Step::idle;
    next = now + 30ms;
}
}
