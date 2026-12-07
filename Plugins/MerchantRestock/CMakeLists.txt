add_library(merchant_domain STATIC
  src/Art/ItemArt.cpp
  src/Core/ListingHistory.cpp
  src/Core/MarketPrices.cpp
  src/Core/ShopSettings.cpp
  src/Game/MerchantScanner.cpp
  src/Shop/ListingMatch.cpp
)
target_include_directories(merchant_domain PUBLIC src "${FIXER_SDK}" "${FIXER_SDK}/imgui")
target_link_libraries(merchant_domain PUBLIC user32 winsqlite3)

add_library(MerchantRestock SHARED
  MerchantRestock.cpp
  src/Art/ItemArt.rc
  src/Game/PriceScreen.cpp
  src/Game/ShopInput.cpp
  src/Shop/PriceDialog.cpp
  src/Shop/RepricingQueue.cpp
  src/Shop/ShopController.cpp
  src/Shop/ShopRows.cpp
  src/UI/ItemCard.cpp
  src/UI/ShopCatalog.cpp
  src/UI/ShopLayout.cpp
  src/UI/ShopWindow.cpp
)
target_include_directories(MerchantRestock PRIVATE src/Art)
target_compile_definitions(MerchantRestock PRIVATE PLUGIN_EXPORTS)
target_link_libraries(MerchantRestock PRIVATE merchant_domain merchant_imgui windowsapp)
install(TARGETS MerchantRestock RUNTIME DESTINATION Plugins/MerchantRestock)
