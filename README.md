# Merchant Restock

**Version 1.0.8** · Windows x64 · POE2Fixer

Merchant Restock shows the items in your active shop tab at Ange and lets you lower their asking prices in a batch. For uniques, you can also use the market price from the source and league selected in Fixer.

## How to use

1. Open **Manage Shop** at Ange and switch to the tab you want to reprice. On Fixer build 395 or newer, the overlay reads prices, currencies and locks as soon as the tab opens. On earlier compatible builds, click **Scan tab** to read prices.
2. Expand **Uniques** or **Other items**. Tick individual listings, or use **Select all** in a section header. Uniques are sorted by suggested price and other items by asking price, highest first. Locked items appear last in each section.
3. Set **Discount** and click **Discount selected**. For selected uniques with a lower market suggestion, you can click **Apply suggestions** instead. Use **Exclusions** to keep specific uniques out of market suggestions.

The queue works down each column, starting on the left. It checks each listing before submitting and skips items that were recently listed or secured by a buyer. Opening the game's **Sales History** hides the overlay until you close it.

The plugin reads the price dialog through Fixer when its controls expose text. If the dialog falls back to Windows OCR, install the OCR language pack for the game's language. [Windows OCR language packs](https://learn.microsoft.com/windows/powertoys/text-extractor#supported-languages)

## Prices

Fixer's **Settings → Prices** controls the league and the preferred source, poe.ninja or poe2scout. The active selection appears at the top of the shop overlay.

Discounts on Divine, Chaos and Exalted listings and suggested prices for uniques use Fixer's exchange rates. At one Divine or more, the price rounds down to whole Divine. From one Chaos up to one Divine, it rounds down to whole Chaos. Below one Chaos, it uses the nearest whole Exalted amount, with ties rounded down and a ceiling of one Chaos.

A 0% discount keeps the current asking price. A 100% discount targets one unit of the listing's current currency.

## Price history

**Price age** shows how long the plugin has observed the current price. Hover over the item or its price age to see when it first appeared and how its price changed. Hovering over the item also shows its stats.

Use **Time at this price** to filter by completed hours. At 24 hours the slider switches to days. Set it to zero days to return to hours. History is saved in `config/listing-history.sqlite` inside the plugin folder. If a price changes while Fixer is closed, the plugin records the change when it next sees the listing.

## Install

In Fixer, open **Plugins → Plugin Manager → Add from GitHub**, paste `https://github.com/i16xaNe/MerchantRestock` and click **Add**. Enable **Merchant Restock** in the **Plugins** tab.

For a manual install, close Fixer, open the release ZIP and copy `MerchantRestock.dll` into `Fixer\Plugins\MerchantRestock\`. Create the folder if needed, then start Fixer and enable the plugin. [Download MerchantRestock.zip](https://github.com/i16xaNe/MerchantRestock/releases/latest/download/MerchantRestock.zip)

The menu supports English, Russian and **Follow Fixer**. [Changelog](CHANGELOG.md)

<a id="source"></a>

## Build from source

1. Install Visual Studio 2022 with **Desktop development with C++** and the Windows SDK.
2. Set `FIXER_SDK` to the `POEFixer` directory in the SDK example. The build uses the merchant headers from `sdk/395`. [Fixer SDK example](https://github.com/POEFixer/ExamplePlugin/tree/84ac5ccfb3f9f06c259e38c684bf5d9b834e0204)
3. Open `MerchantRestock.sln` with that environment and build **Release | x64**. The DLL is written to `x64\Release\Plugins\MerchantRestock\MerchantRestock.dll`.

To build and run the test host from an x64 Developer PowerShell, use

```powershell
$env:FIXER_SDK = 'C:\SDK\ExamplePlugin\POEFixer'
.\build.ps1 -Sdk $env:FIXER_SDK -Test
```

The script writes `Plugins\MerchantRestock\MerchantRestock.dll`. The plugin folder contains the source modules, test fixtures and resource tools. [Browse the source](Plugins/MerchantRestock)
