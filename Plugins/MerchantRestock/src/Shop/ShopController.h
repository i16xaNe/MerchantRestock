#pragma once
#include "ShopRows.h"
#include "../Core/MarketPrices.h"
#include "../Core/ShopSettings.h"
#include "../Game/PriceScreen.h"
#include "../UI/Language.h"
#include "../UI/ItemCard.h"
#include "../UI/ShopLayout.h"
#include "../Art/ItemArt.h"
#include <chrono>
#include <deque>
#include <future>
#include <memory>

struct ImGuiViewport;

namespace merchant {

class ShopController {
public:
    void loadSettings(const std::filesystem::path& directory);
    void frame(const PluginSDK::Context&);
    void stop(const PluginSDK::Context&);

    void syncLanguage(const PluginSDK::Context&);
    void drawLanguage(const PluginSDK::Context&);
    void drawBlacklist(const PluginSDK::Context&);

private:
    using Clock = std::chrono::steady_clock;
    using Moment = Clock::time_point;

    enum class Step {
        idle,
        fresh,
        hover,
        copying,
        opening,
        settlingRead,
        reading,
        settlingMenu,
        readingMenu,
        settlingCurrency,
        checkingCurrency,
        selectingAmount,
        selectingOriginal,
        enteringAmount,
        settlingAmount,
        readingAmount,
        copyingOriginal,
        copyingField,
        checkingOriginal,
        checkingField,
        confirming,
        checkingListing,
        readyToPost,
        awaitingClose,
        dismissing,
        cancelling
    };
    enum class Task { inspect, discount, verify };

    struct Job {
        market::Lot item;
        market::Price before, after;
        std::string copiedKey;
        std::optional<PriceSelection> priceSelection{};
        uintptr_t address{};
    };

    struct FocusSnapshot {
        int source;
        std::string header;
        std::vector<ShopRow> rows;
    };

    struct BlacklistRow {
        std::string name, display, category;
        Message priceLabel;
        const UniqueArt* reference{};
        std::wstring searchKey;
        double high{};
        int tile{-1};
        bool iconLoaded{};
        std::vector<uint32_t> icon;
    };

    void releaseOverlayInput(const PluginSDK::Context&);
    bool isOverlayWindow(HWND foreground) const;
    void rememberTabOnFocusLoss();
    bool hideForShopPopup(const PluginSDK::Context&, HWND foreground, Moment now);
    bool refreshPanel(const PluginSDK::Context&, HWND foreground, Moment now);
    std::string activeLabel(const PluginSDK::Context&) const;
    void observeTab(const Frame& frame, std::vector<ShopRow>& observedRows);
    void request(const PluginSDK::Context&);
    void reset(const Message& reason = {});

    void startBatch();
    void begin(const PluginSDK::Context&, Job, Task);
    void advanceQueue(const PluginSDK::Context&, const Panel&, POINT);
    void readCopiedListing(const PluginSDK::Context&, ShopRow&, Moment);
    void verifyPrice(ShopRow&, Moment);
    void abort(const Message& reason);
    void skip(ShopRow* row, const Message& reason);
    Message listingName(const market::Lot&);
    ShopRow* rowFor(const market::Lot&);

    void advancePriceDialog(const PluginSDK::Context&, ShopRow&, Moment);
    void focusAmount(const PluginSDK::Context&, Step afterFocus = Step::selectingAmount);
    void chooseCurrencyOrAmount(const PluginSDK::Context&);
    void cancelLot(const PluginSDK::Context&, const Message& reason, bool markRow = true);
    void sample(const PluginSDK::Context&, Step resultStep);
    bool priceDialogClosed(const PluginSDK::Context&, bool boundsVisible, Moment);

    void draw(const PluginSDK::Context&, int floor);
    bool drawLots(int floor, const Rect&, const ImGuiViewport*, float sx, float sy);
    void drawMarketLine(const std::string& count = {}) const;
    void progress(const ImGuiViewport*, float, float);
    void updatePrices(bool checkConfigNow = false);
    void rebuildBlacklist();
    bool saveBlacklist(const std::set<std::string>& names);

    std::optional<FocusSnapshot> focusSnapshot;
    Scanner scanner;
    ListingHistory history;
    std::string historyTab;
    int minimumAge{}, dayRange{30}, historyOffset{};
    bool ageInDays{};
    std::int64_t hoveredHistoryId{};

    MarketPrices marketPrices;
    std::set<std::string> excludedUniques;
    std::filesystem::path blacklistFile;
    Message blacklistError;
    bool russian{}, settingsSaveFailed{};
    ShopSettings settings;
    IconRenderer icons;
    ShopLayout layout;
    std::vector<BlacklistRow> blacklistRows;
    bool blacklistDirty{true};
    int blacklistCategory{};
    bool onlyExcluded{};
    char uniqueSearch[128]{};
    std::future<MarketPrices> priceRead;
    Moment nextPriceRead{}, nextConfigCheck{};
    std::filesystem::file_time_type snapshotTime{};
    uint64_t priceRevision{}, loadingRevision{};

    HWND game{};
    uint64_t area{};
    std::optional<Panel> panel;
    Rect grid, windowBox;
    std::string header;
    Message status, skipReason;
    bool markSkippedRow{true};
    std::vector<ShopRow> rows;

    std::deque<Job> jobs;
    std::optional<Job> current;
    std::shared_ptr<price_screen::DialogTextCache> dialogText;
    std::future<price_screen::Reading> reading;
    price_screen::Image buttonSample;
    POINT listButton{};
    std::uintptr_t listButtonElement{};
    std::string listedDialogName;
    bool verifySdkCurrency{};
    std::optional<std::pair<RECT, bool>> dialog;
    Step step{Step::idle};
    Task task{Task::inspect};
    bool pending{}, fresh{}, scanning{};
    bool ownsDialog{}, haveCursor{}, suspended{};
    bool overlayInput{}, mouseDown{}, keyDown{};
    bool liveListings{}, emptyTabConfirmed{};
    Moment verifyBy{}, dialogMissingSince{};
    bool hideDuringScan{}, yieldingInput{}, listingDismissed{};
    bool retriedCopy{}, retriedDialog{}, retriedOpen{}, retriedOriginal{}, retriedEdit{}, retriedSnapshot{};
    Moment focusDeadline{}, nextFocusAttempt{};
    DWORD clipboardBefore{};
    int detailRetries{};
    Moment retryDetailsAt{};
    int percent{10}, batchSize{}, confirmed{};
    std::vector<Message> report;
    POINT savedCursor{}, aim{};
    Moment panelMissingSince{}, probeAt{}, previewAt{}, readAt{}, expires{}, next{}, lastMove{};
    std::chrono::milliseconds readInterval{75};
    Moment shopPopupProbeAt{};
    bool shopPopupOpen{};
    POINT lastMouse{};
    bool namedFrame{};
    std::optional<int> inventorySource;
};
}
