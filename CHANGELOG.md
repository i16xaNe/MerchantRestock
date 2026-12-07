# Changelog

## [1.0.5](https://github.com/i16xaNe/MerchantRestock/releases/tag/v1.0.5) — 2026-12-07

- Fixed repricing for items whose names were misread, including rare gloves and boots.
- The plugin now checks that List Item is still visible before clicking. If the button disappears or moves, the queue stops.
- Clearer checkboxes, highlighted selections and lock icons make listings easier to read. The overlay also adapts to narrow windows.

## [1.0.4](https://github.com/i16xaNe/MerchantRestock/releases/tag/v1.0.4) — 2026-12-06

- Open Ange's shop to see asking prices, currencies and locks instantly in Fixer build 395 or later.
- View each item's price history and filter by hours or days at its current price. History survives restarts.
- Select uniques and other items separately. The overlay hides while Sales History is open.
- Discounts and unique suggestions now choose Divine, Chaos or Exalted automatically. Divine and Chaos round down.
- Batch repricing is faster. Unidentified items can be repriced when the price dialog shows only their base name.
- Fixed a duplicate price suggestion for unidentified uniques already listed at the suggested price.

## [1.0.3](https://github.com/i16xaNe/MerchantRestock/releases/tag/v1.0.3) — 2026-12-06

- Unique price suggestions and currency conversions now follow the source and league selected in Fixer. Switch between poe2scout and poe.ninja without restarting.
- The shop overlay and exclusions list show the active source. Switching source or league cancels pending price changes based on the previous selection.

## [1.0.2](https://github.com/i16xaNe/MerchantRestock/releases/tag/v1.0.2) — 2026-12-06

- Set a per-item Exalted limit in **Pricing**. The default is 200. Set it to 0 to disable Exalted listings.
- For prices below 1 Divine, discounts and poe.ninja suggestions convert fractional Chaos to Exalted within the limit. Above the limit, they round down to whole Chaos.
- Prices worth a whole number of Divine Orbs are listed in Divine.

## [1.0.1](https://github.com/i16xaNe/MerchantRestock/releases/tag/v1.0.1) — 2026-12-06

- If a discount gives a fractional Chaos price, the plugin now lists the item in Exalted using Fixer's rate. Whole prices stay in Chaos.
- If the rate is missing, the plugin skips the item.

## [1.0.0](https://github.com/i16xaNe/MerchantRestock/releases/tag/v1.0.0) — 2026-12-06

- Scan asking prices in the active Ange shop tab and apply percentage discounts to selected listings.
- Reprice uniques using poe.ninja suggestions for the selected league, manage exclusions, and skip reserved items.
