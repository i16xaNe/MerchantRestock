# Merchant Restock

Merchant Restock is a Windows x64 plugin for PoE 2 Fixer. Open Ange’s shop to see asking prices, choose listings and lower their prices in one batch. The overlay supports English and Russian.

## Install

In Fixer, open **Plugins → Plugin Manager → Add from GitHub**, paste `https://github.com/i16xaNe/MerchantRestock`, and click **Add**. For a manual install, close Fixer, open [MerchantRestock.zip](https://github.com/i16xaNe/MerchantRestock/releases/latest/download/MerchantRestock.zip), and copy `MerchantRestock.dll` to `Fixer\Plugins\MerchantRestock\`. Create the folder if needed. Open Fixer and enable **Merchant Restock** under **Plugins**.

## Shop overlay

- **Listings.** The active tab shows each item, its asking price and its lock status. Hover over an item for its stats. Fixer build 395 and later supply listing data directly. On earlier builds, use **Scan tab**.
- **Selection.** **Uniques** and **Other items** each have a **Select all** button. Uniques sort by suggested price and other items by asking price, highest first. Recently listed items and items secured by a buyer appear last in their section and are skipped.
- **Repricing.** Use **Discount** for either group or **Apply suggestions** for selected uniques. The overlay shows the current league and price source from Fixer. The queue checks each listing before submitting and works down the shop grid one column at a time.
- **History.** **Price age** shows how long the current price has been observed. Filter by hours, or by days once the slider reaches 24 hours. Set days to zero to return to hours. Hover over the item or its price age for the full history. History is saved in `config/listing-history.sqlite`. Changes made while Fixer is closed are dated on the next visit.
- **Sales History.** Opening the game’s sales history hides the overlay. Closing it brings the overlay back.

For Divine, Chaos and Exalted listings, discounts and unique suggestions use Fixer’s exchange rates. Values of at least one Divine round down to whole Divine. Values from one Chaos to below one Divine round down to whole Chaos. Smaller values round to the nearest whole Exalted, with ties rounded down and a ceiling of one Chaos. A 0% discount keeps the asking price. A 100% discount targets one unit of the current currency.

## Source

Open `MerchantRestock.sln` in Visual Studio. The [plugin folder](Plugins/MerchantRestock) contains the SDK entry points, source modules, tests and resource tools.

| Module | Responsibility |
| --- | --- |
| [Core](Plugins/MerchantRestock/src/Core) | Currency conversion, discounts, market prices, settings and listing history |
| [Game](Plugins/MerchantRestock/src/Game) | Merchant snapshots, price window recognition and input |
| [Shop](Plugins/MerchantRestock/src/Shop) | Active tab, item matching, repricing queue and price dialog |
| [UI](Plugins/MerchantRestock/src/UI) | Overlay, item cards, exclusions and layout |
| [Art](Plugins/MerchantRestock/src/Art) | Inventory icons and unique item descriptions |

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
