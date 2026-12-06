# Merchant Restock

Merchant Restock is a Windows x64 plugin for PoE 2 Fixer. Open your shop at Ange to see the items in the active tab, hover over an item to inspect its stats, and see each listing’s asking price, currency, and lock status. Fixer build 395 and later supply these directly when you open the tab. Earlier builds use **Scan tab**. The overlay supports English and Russian.

The overlay hides while **Sales History** is open and returns when you close it.

Expand **Uniques** or **Other items** and use **Select all** in a section header to select its available listings. Uniques are sorted by suggested price and other items by listing price, highest first. Locked items appear last in each section. Batch repricing follows the shop grid down each column, from left to right. The **Discount** slider applies to both sections. At 0% the price stays the same. At 100% a listing can drop to one unit of its current currency. **Apply suggestions** uses market prices for selected uniques. Suggestions and currency conversions use the source and league selected in Fixer. The overlay shows both and updates when you switch between poe2scout and poe.ninja. Recently listed items and listings secured by a buyer are skipped. The plugin checks the listing again before submitting a price change.

Discounts on Divine, Chaos and Exalted listings use Fixer’s exchange rates. Unique suggestions use the same currency thresholds. At 1 Divine or more, the price rounds down to whole Divine (2.9 Divine becomes 2 Divine). From 1 Chaos up to 1 Divine, it rounds down to whole Chaos. Below 1 Chaos, it uses the nearest whole Exalted amount, with ties rounded down and a ceiling of 1 Chaos. Discounts always lower the asking price.

The **Price age** column shows how long the current asking price has been observed. Use **Time at this price** to filter by completed hours. The slider switches to days at 24 hours and returns to hours at 0 days. Hover over the item or its price age to see when it was first observed and its price history. History is saved locally in `config/listing-history.sqlite` inside the plugin folder. Changes made while Fixer is closed are dated when the shop is next observed.

## Install

In Fixer, open **Plugins → Plugin Manager → Add from GitHub**, paste `https://github.com/i16xaNe/MerchantRestock`, and click **Add**. For a manual install, close Fixer, open [MerchantRestock.zip](https://github.com/i16xaNe/MerchantRestock/releases/latest/download/MerchantRestock.zip), and copy `MerchantRestock.dll` to `Fixer\Plugins\MerchantRestock\`. Create the folder if needed. Open Fixer and enable **Merchant Restock** under **Plugins**.

## Build

Open the x64 Developer PowerShell for Visual Studio 2022 with MSVC and the Windows SDK installed. Pass the `POEFixer` folder from the [Fixer SDK example](https://github.com/POEFixer/ExamplePlugin/tree/84ac5ccfb3f9f06c259e38c684bf5d9b834e0204) to the build script. The build uses the two updated merchant SDK headers bundled in `sdk/395`.

```powershell
.\build.ps1 -Sdk 'C:\SDK\ExamplePlugin\POEFixer' -Test
```

The script builds the plugin, runs its tests, and writes the DLL to `Plugins\MerchantRestock\MerchantRestock.dll`.

[Changelog](CHANGELOG.md)
