# Third-party code, data and assets

| Item | Where | Source | License |
|---|---|---|---|
| Adafruit XCA9554 I/O expander driver | `firmware/waveshare_dashboard/ZD8_Waveshare_Dashboard/Adafruit_XCA9554.*` | Adafruit Industries, written by Limor Fried | BSD; the license text in the file header must be kept |
| ES8311 audio codec driver | `firmware/waveshare_dashboard/ZD8_Waveshare_Dashboard/es8311*` | Espressif Systems | Apache-2.0 |
| Gen2 CAN signal definitions | `docs/can-signals.md`, decoder headers | [timurrrr/ft86](https://github.com/timurrrr/ft86), [RaceChronoDiyBleDevice](https://github.com/timurrrr/RaceChronoDiyBleDevice) | See those repositories |
| Barlow typeface | `tools/fonts/barlow/`, embedded in `tools/alcy1-shift-game.html`; the LCD lettering in `firmware/lilygo_display/ZD8_LILYGO_Display/raijin_art.h` and `anime_assets.h` is rasterized from it, and `barlow_fonts.h` there carries the SemiBold and Bold files for the phone's Alcy1 tab; the RS-style tach labels (`tools/rs_gauge`, `tach_html.h`, `tach_lcd_assets.h`) are outlines drawn from it | Copyright 2017 The Barlow Project Authors, [github.com/jpt/barlow](https://github.com/jpt/barlow) | SIL Open Font License 1.1, see `tools/fonts/barlow/OFL.txt` |
| Alcy2 character sprites | `tools/alcy2/poses/`, `tools/alcy2/lcd/`, packed into `firmware/lilygo_display/ZD8_LILYGO_Display/anime_assets.h` | AI-generated with Google Gemini (NanoBanana) and hand-cropped | Provided under the repository's [MIT](LICENSE) terms |

Libraries installed through the Arduino IDE (TFT_eSPI, GFX Library for Arduino, SensorLib and the
Espressif ESP32 core) are not included here and keep their own licenses.
