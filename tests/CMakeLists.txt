set(plugin_src "${PROJECT_SOURCE_DIR}/Plugins/MerchantRestock/src")
add_executable(merchant_tests
  manager.cpp
  shop.cpp
  "${plugin_src}/Art/ItemArt.rc"
  "${plugin_src}/Game/PriceScreen.cpp"
  "${plugin_src}/UI/ItemCard.cpp"
  "${plugin_src}/UI/ShopLayout.cpp"
)
target_include_directories(merchant_tests PRIVATE "${plugin_src}/Art")
target_link_libraries(merchant_tests PRIVATE merchant_domain merchant_imgui windowsapp)
add_test(NAME merchant_manager COMMAND merchant_tests $<TARGET_FILE:MerchantRestock>)
