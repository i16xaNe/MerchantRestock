# Merchant Restock

Merchant Restock is a Windows x64 plugin for PoE 2 Fixer. Open your shop at Ange to see the items in the active tab, hover over an item to inspect its stats, and click **Scan tab** to read your asking prices. The overlay supports English and Russian.

Select listings to discount by a percentage, or apply market suggestions to uniques. Suggestions and currency conversions use the source and league selected in Fixer. The overlay shows both and updates when you switch between poe2scout and poe.ninja. Reserved items are skipped. Under **Pricing**, set the maximum Exalted price per listing (default 200).

## Install

In Fixer, open **Plugins → Plugin Manager → Add from GitHub**, paste `https://github.com/i16xaNe/MerchantRestock`, and click **Add**. For a manual install, close Fixer and extract [MerchantRestock.zip](https://github.com/i16xaNe/MerchantRestock/releases/latest/download/MerchantRestock.zip) into your Fixer folder. Open Fixer and enable **Merchant Restock** under **Plugins**.

## Build

Open the x64 Developer PowerShell for Visual Studio 2022 with MSVC and the Windows SDK installed. Pass the `POEFixer` folder from the [Fixer SDK example](https://github.com/POEFixer/ExamplePlugin/tree/84ac5ccfb3f9f06c259e38c684bf5d9b834e0204) to the build script.

```powershell
.\build.ps1 -Sdk 'C:\SDK\ExamplePlugin\POEFixer' -Test
```

The script builds the plugin, runs its tests, and writes the DLL to `Plugins\MerchantRestock\MerchantRestock.dll`.

[Changelog](CHANGELOG.md)
