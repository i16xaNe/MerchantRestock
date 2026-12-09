cmake_minimum_required(VERSION 3.24)
project(MerchantRestock VERSION 1.0.7 LANGUAGES CXX RC)
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Build with x64 MSVC and the Windows SDK.")
endif()
set(FIXER_SDK "" CACHE PATH "POEFixer directory containing imgui and plugin_sdk")
if(NOT EXISTS "${FIXER_SDK}/plugin_sdk/PluginSDK.h")
  message(FATAL_ERROR "Pass -DFIXER_SDK=<ExamplePlugin checkout>/POEFixer")
endif()
set(kit "${CMAKE_CURRENT_BINARY_DIR}/fixer-sdk-395")
file(GLOB kit_files RELATIVE "${FIXER_SDK}" "${FIXER_SDK}/plugin_sdk/*.h" "${FIXER_SDK}/imgui/*.cpp" "${FIXER_SDK}/imgui/*.h")
foreach(file IN LISTS kit_files)
  get_filename_component(name "${file}" NAME)
  if(file MATCHES "^plugin_sdk/" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/sdk/395/${name}")
    configure_file("sdk/395/${name}" "${kit}/${file}" COPYONLY)
  else()
    configure_file("${FIXER_SDK}/${file}" "${kit}/${file}" COPYONLY)
  endif()
endforeach()
set(FIXER_SDK "${kit}")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/EHsc;/W4>")
add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
add_library(merchant_imgui STATIC "${FIXER_SDK}/imgui/imgui.cpp" "${FIXER_SDK}/imgui/imgui_widgets.cpp" "${FIXER_SDK}/imgui/imgui_tables.cpp" "${FIXER_SDK}/imgui/imgui_draw.cpp")
target_include_directories(merchant_imgui PUBLIC "${FIXER_SDK}/imgui")
target_link_libraries(merchant_imgui PUBLIC imm32 gdi32)

set(plugin "${CMAKE_CURRENT_SOURCE_DIR}/Plugins/MerchantRestock")
set(src "${plugin}/src")
add_library(merchant_domain STATIC
  "${src}/Art/ItemArt.cpp"
  "${src}/Core/ListingHistory.cpp"
  "${src}/Core/MarketPrices.cpp"
  "${src}/Core/ShopSettings.cpp"
  "${src}/Game/MerchantScanner.cpp"
  "${src}/Shop/ListingMatch.cpp"
)
target_include_directories(merchant_domain PUBLIC "${src}" "${FIXER_SDK}" "${FIXER_SDK}/imgui")
target_link_libraries(merchant_domain PUBLIC user32 winsqlite3)

add_library(MerchantRestock SHARED
  "${plugin}/MerchantRestock.cpp"
  "${src}/Art/ItemArt.rc"
  "${src}/Game/PriceScreen.cpp"
  "${src}/Game/ShopInput.cpp"
  "${src}/Shop/PriceDialog.cpp"
  "${src}/Shop/RepricingQueue.cpp"
  "${src}/Shop/ShopController.cpp"
  "${src}/Shop/ShopRows.cpp"
  "${src}/UI/ItemCard.cpp"
  "${src}/UI/ShopCatalog.cpp"
  "${src}/UI/ShopLayout.cpp"
  "${src}/UI/ShopWindow.cpp"
)
target_include_directories(MerchantRestock PRIVATE "${src}/Art")
target_compile_definitions(MerchantRestock PRIVATE PLUGIN_EXPORTS)
target_link_libraries(MerchantRestock PRIVATE merchant_domain merchant_imgui windowsapp)
set_target_properties(MerchantRestock PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Plugins/MerchantRestock")
install(TARGETS MerchantRestock RUNTIME DESTINATION Plugins/MerchantRestock)

include(CTest)
if(BUILD_TESTING)
  add_executable(merchant_tests
    "${plugin}/tests/manager.cpp"
    "${plugin}/tests/shop.cpp"
    "${src}/Art/ItemArt.rc"
    "${src}/Game/PriceScreen.cpp"
    "${src}/UI/ItemCard.cpp"
    "${src}/UI/ShopLayout.cpp"
  )
  target_include_directories(merchant_tests PRIVATE "${src}/Art")
  target_link_libraries(merchant_tests PRIVATE merchant_domain merchant_imgui windowsapp)
  set_target_properties(merchant_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
  add_test(NAME merchant_manager COMMAND merchant_tests $<TARGET_FILE:MerchantRestock>)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics/CMakeLists.txt")
  option(BUILD_MERCHANT_SHOP_PROBE "Build the standalone shop diagnostics plugin" OFF)
  if(BUILD_MERCHANT_SHOP_PROBE)
    add_subdirectory(diagnostics)
  endif()
endif()

