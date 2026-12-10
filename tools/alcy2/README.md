# Alcy2 Anime Gauge Assets & Preview

Assets, asset generator and interactive browser preview for the **Alcy2** LILYGO T-Display-S3 startup page (`firmware/lilygo_display/ZD8_LILYGO_Display/anime_page.h`).

## Contents

- `poses/` — 15 full-resolution hand-cropped transparent PNGs (`gemini_01_normal.png` .. `gemini_14_excited.png`, `gemini_16_overload.png`), AI-generated with Google Gemini (NanoBanana).
- `lcd/` — 152 × 170 LCD-sized sprites (`gemini_*_lcd.png`) and 11 per-pose eye-blink overlay patches (`gemini_*_blink.png`).
- `anime-gauge.html` — interactive 320 × 170 browser preview with the demo drive, heel-and-toe Paper Mario spin, blinking, animations, and 2-axis `0.4 g` G-meter pad.
- `anime_sprites.py` — crops full-res poses down to the LCD sprite dimensions.
- `anime_lcd_assets.py` — packs the `lcd/` sprites, blink patches and Barlow Bold glyphs into `firmware/lilygo_display/ZD8_LILYGO_Display/anime_assets.h`.

## Rebuild firmware assets

From the repository root:

```text
python tools/alcy2/anime_lcd_assets.py
```

Check whether `anime_assets.h` is up to date:

```text
python tools/alcy2/anime_lcd_assets.py --check
```
