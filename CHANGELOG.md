# Changelog

## [1.0.1](https://github.com/i16xaNe/MerchantRestock/releases/tag/v1.0.1) — 2026-12-06

- Percentage discounts that produce a fractional Chaos price now use Fixer's exchange rate to convert the result to the nearest whole Exalted Orb. Whole Chaos prices stay in Chaos.
- For example, a 20% discount on 3 Chaos gives 2.4 Chaos. At 0.03083 Chaos per Exalted, the preview and the listing both show 78 Exalted.
- If the required exchange rate is unavailable, the preview shows which rate is missing and the batch report explains why the listing was skipped.

## [1.0.0](https://github.com/i16xaNe/MerchantRestock/releases/tag/v1.0.0) — 2026-12-06

- Scan asking prices in the active Ange shop tab and apply percentage discounts to selected listings.
- Reprice uniques using poe.ninja suggestions for the selected league, manage exclusions, and skip reserved items.
