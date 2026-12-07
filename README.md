# Merchant Restock

Merchant Restock is a Windows x64 plugin for PoE 2 Fixer. Open your shop at Ange to see the items in the active tab, hover over an item to inspect its stats, and see each listing’s asking price, currency, and lock status. Fixer build 395 and later supply these directly when you open the tab. Earlier builds use **Scan tab**. The overlay supports English and Russian.

The overlay hides while **Sales History** is open and returns when you close it.

Expand **Uniques** or **Other items** and use **Select all** in a section header to select its available listings. Uniques are sorted by suggested price and other items by listing price, highest first. Locked items appear last in each section. Batch repricing follows the shop grid down each column, from left to right. The **Discount** slider applies to both sections. At 0% the price stays the same. At 100% a listing can drop to one unit of its current currency. **Apply suggestions** uses market prices for selected uniques. Suggestions and currency conversions use the source and league selected in Fixer. The overlay shows both and updates when you switch between poe2scout and poe.ninja. Recently listed items and listings secured by a buyer are skipped. The plugin checks the listing again before submitting a price change.

Discounts on Divine, Chaos and Exalted listings use Fixer’s exchange rates. Unique suggestions use the same currency thresholds. At 1 Divine or more, the price rounds down to whole Divine (2.9 Divine becomes 2 Divine). From 1 Chaos up to 1 Divine, it rounds down to whole Chaos. Below 1 Chaos, it uses the nearest whole Exalted amount, with ties rounded down and a ceiling of 1 Chaos. Discounts always lower the asking price.

The **Price age** column shows how long the current asking price has been observed. Use **Time at this price** to filter by completed hours. The slider switches to days at 24 hours and returns to hours at 0 days. Hover over the item or its price age to see when it was first observed and its price history. History is saved locally in `config/listing-history.sqlite` inside the plugin folder. Changes made while Fixer is closed are dated when the shop is next observed.

## Install

In Fixer, open **Plugins → Plugin Manager → Add from GitHub**, paste `https://github.com/i16xaNe/MerchantRestock`, and click **Add**. For a manual install, close Fixer, open [MerchantRestock.zip](https://github.com/i16xaNe/MerchantRestock/releases/latest/download/MerchantRestock.zip), and copy `MerchantRestock.dll` to `Fixer\Plugins\MerchantRestock\`. Create the folder if needed. Open Fixer and enable **Merchant Restock** under **Plugins**.

## Project layout

The Visual Studio solution is `MerchantRestock.sln`. `Plugins/MerchantRestock/MerchantRestock.cpp` contains the Fixer entry points. The adjacent `src` directory contains the following modules.

| Directory | Contents |
| --- | --- |
| `Core` | Market prices, currency conversion, settings and listing history |
| `Game` | Merchant tab snapshots, price window recognition and game input |
| `Shop` | Active tab state, item matching, repricing queue and price dialog handling |
| `UI` | Shop overlay, item cards, exclusions and window layout |
| `Art` | Embedded inventory icons and unique item descriptions |

The repository also includes the test host and its fixtures in `tests/` and the scripts for rebuilding artwork and item descriptions in `tools/`.

## Build

Install the **Desktop development with C++** workload for Visual Studio 2022 and the Windows SDK. Set `FIXER_SDK` to the `POEFixer` folder from the SDK example. The build combines the example with the merchant headers in `sdk/395`. [Fixer SDK example](https://github.com/POEFixer/ExamplePlugin/tree/84ac5ccfb3f9f06c259e38c684bf5d9b834e0204)

From a Developer PowerShell, run

```powershell
$env:FIXER_SDK = 'C:\SDK\ExamplePlugin\POEFixer'
msbuild MerchantRestock.sln /m /p:Configuration=Release /p:Platform=x64
```

You can also open the solution in Visual Studio with the same environment and build **Release | x64**. Both write `x64\Release\Plugins\MerchantRestock\MerchantRestock.dll`.

To build and run the test host from the x64 Developer PowerShell, use

```powershell
.\build.ps1 -Sdk $env:FIXER_SDK -Test
```

The script writes `Plugins\MerchantRestock\MerchantRestock.dll`.

[Changelog](CHANGELOG.md)
