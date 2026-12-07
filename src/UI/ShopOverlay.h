#pragma once
#include "../Shop/ShopRows.h"
#include "../Core/MarketPrices.h"
#include "../Core/ShopSettings.h"
#include "../Game/PriceScreen.h"
#include "Language.h"
#include "ItemCard.h"
#include "ShopLayout.h"
#include "../Art/ItemArt.h"
#include <chrono>
#include <deque>
#include <future>
struct ImGuiViewport;
namespace merchant {
struct UniqueArt;
class ShopOverlay {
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
        enteringAmount,
        settlingAmount,
        readingAmount,
        copyingOriginal,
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
    std::optional<FocusSnapshot> focusSnapshot;
    Scanner scanner;
    ListingHistory history;
    std::string historyTab;
    int minimumAge{}, dayRange{30}, historyOffset{};
    bool ageInDays{};
    std::int64_t hoveredHistoryId{};
    void observeTab(const Frame& frame, std::vector<ShopRow>& observedRows);
    MarketPrices marketPrices;
    std::set<std::string> excludedUniques;
    std::filesystem::path blacklistFile;
    Message blacklistError;
    bool russian{}, settingsSaveFailed{};
    ShopSettings settings;
    IconRenderer icons;
    ShopLayout layout;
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
    std::vector<BlacklistRow> blacklistRows;
    bool blacklistDirty{true};
    int blacklistCategory{};
    bool onlyExcluded{};
    void rebuildBlacklist();
    char uniqueSearch[128]{};
    bool saveBlacklist(const std::set<std::string>& names);
    std::future<MarketPrices> priceRead;

    Moment nextPriceRead{}, nextConfigCheck{};
    std::filesystem::file_time_type snapshotTime{};
    uint64_t priceRevision{}, loadingRevision{};
    void updatePrices(bool checkConfigNow = false);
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
    std::future<price_screen::Reading> reading;
    price_screen::Image buttonSample;
    POINT listButton{};
    std::optional<std::pair<RECT, bool>> dialog;
    Step step{Step::idle};
    Task task{Task::inspect};
    bool pending{}, fresh{}, ownsDialog{}, haveCursor{}, scanning{}, overlayInput{}, mouseDown{}, keyDown{},
        suspended{};
    bool liveListings{}, emptyTabConfirmed{};
    Moment verifyBy{};
    bool hideDuringScan{}, yieldingInput{}, retriedCopy{}, retriedDialog{}, retriedOpen{}, retriedEdit{},
        retriedSnapshot{}, listingDismissed{};
    Moment focusDeadline{}, nextFocusAttempt{};
    DWORD clipboardBefore{};
    int detailRetries{};
    Moment retryDetailsAt{};
    int percent{10}, batchSize{}, confirmed{};
    std::vector<Message> report;
    void startBatch();
    void progress(const ImGuiViewport*, float, float);
    POINT savedCursor{}, aim{};
    Moment panelMissingSince{}, probeAt{}, previewAt{}, readAt{}, expires{}, next{}, lastMove{};
    Moment shopPopupProbeAt{};
    bool shopPopupOpen{};
    POINT lastMouse{};
    bool namedFrame{};
    std::optional<int> inventorySource;
    void abort(const Message& reason);
    void skip(ShopRow* row, const Message& reason);
    void reset(const Message& reason = {});
    void request(const PluginSDK::Context&);
    void advanceQueue(const PluginSDK::Context&, const Panel&, POINT);
    void readCopiedListing(const PluginSDK::Context&, ShopRow&, Moment);
    void verifyPrice(ShopRow&, Moment);
    void advancePriceDialog(const PluginSDK::Context&, ShopRow&, Moment);
    void begin(const PluginSDK::Context&, Job, Task);
    void focusAmount(const PluginSDK::Context&, Step afterFocus = Step::enteringAmount);
    void chooseCurrencyOrAmount(const PluginSDK::Context&);
    void cancelLot(const PluginSDK::Context&, const Message& reason, bool markRow = true);
    void sample(const PluginSDK::Context&, Step resultStep);
    std::string activeLabel(const PluginSDK::Context&) const;
    void draw(const PluginSDK::Context&, int floor);
    void drawMarketLine(const std::string& count = {}) const;
    bool drawLots(int floor, const Rect&, const ImGuiViewport*, float sx, float sy);
    bool isOverlayWindow(HWND foreground) const;
    bool sendAt(POINT, bool right);
    bool move(POINT);
    Message listingName(const market::Lot&);
    ShopRow* rowFor(const market::Lot&);

  public:
    void syncLanguage(const PluginSDK::Context&);
    void drawLanguage(const PluginSDK::Context&);
    void loadSettings(const std::filesystem::path& directory);
    void drawBlacklist(const PluginSDK::Context&);
    void frame(const PluginSDK::Context&);
    void stop(const PluginSDK::Context&);
};
}
