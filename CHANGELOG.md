# Changelog

## 1.0.8

- Fixed price dialog title matching for rare items with colour markup and accents, including Maelström Crown.
- Read the price dialog through Fixer when its controls expose text. When Windows OCR is needed, report which language pack to install if recognition is unavailable.
- Combine partial dialog reads from Fixer and OCR. Handle rare items whose snapshot only contains the base type and recognise more of the supported currency names in Russian.

## 1.0.7

- Aim near the upper edge of weapons and armour to reduce the chance of clicking a socket. Retry at a different point along the same edge.
- Keep the mouse move and click together and wait for the price dialog to close before processing the next listing.

## 1.0.6

- Fixed price entry when the caret is between digits. The plugin checks the full amount before listing and retries once if the game misses the edit.
- Reduced repeated text recognition and the wait for shop updates during repricing.
- Added a Visual Studio 2022 solution for building the Windows x64 plugin.
- Moved discount calculations into the pricing module and separated shop focus, tab refresh and price dialog handling. Updated the setup and build instructions.

## 1.0.5

- Fixed an item matching issue that caused some listings to be skipped during repricing.
- Made checkboxes easier to see, highlighted selected rows and added a padlock to locked listings.

## 1.0.4

- Fixer build 395 and later supply asking prices, currencies and lock states when the shop tab opens.
- Added persistent price history and a filter for hours or days at the current price.
- Added separate selection for uniques and other items. The overlay hides while Sales History is open.
- Discounts and unique suggestions now choose Divine, Chaos or Exalted automatically. Divine and Chaos amounts round down.
- Sped up batch repricing and improved matching for unidentified items when the price dialog shows only the base name.
- Removed the duplicate suggestion when an unidentified unique is already listed at its suggested price.

## 1.0.3

- Unique suggestions and exchange rates follow the source and league selected in Fixer. Switching between poe2scout and poe.ninja takes effect immediately.
- The shop overlay and exclusions list show the active source. Changing source or league cancels pending changes calculated with the previous selection.

## 1.0.2

- Added a per-item Exalted limit in **Pricing**. It defaulted to 200, with zero disabling Exalted listings.
- For prices below one Divine, discounts and poe.ninja suggestions converted fractional Chaos amounts to Exalted within the limit. Amounts above the limit rounded down to whole Chaos.
- Prices worth a whole number of Divine Orbs were listed in Divine.

## 1.0.1

- Discounts that produced fractional Chaos amounts used Fixer's exchange rate to list in Exalted. Whole Chaos amounts stayed in Chaos.
- Listings were skipped when the required exchange rate was unavailable.

## 1.0.0

- Added asking price scans and percentage discounts for selected listings in the active Ange shop tab.
- Added poe.ninja price suggestions for uniques, an exclusions list and handling for reserved items.

[Release dates and downloads](https://github.com/i16xaNe/MerchantRestock/releases)
