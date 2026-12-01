# Build and upload with Arduino IDE

Each board has one self-contained sketch folder. Open the `.ino` file and keep every file in that folder
together; they open as tabs. `setup()` and `loop()` are in `application.cpp` or `main.cpp`.

The sketches check the board, core version and key settings at compile time and stop with a clear error if
something is wrong.

## 1. Make your radio key

All boards in your set share one random key, and each receiver must know which sender to trust.

1. Upload the gateway sketch **without** a key (step 3 below). With no key it starts in identification
   mode: CAN stays off and it prints its MAC on the serial monitor at 115200 baud.
2. For the LAB ONLY simulator board, read its Wi-Fi station MAC with `esptool.py --port <port> read_mac`
   (esptool ships with the ESP32 core). Sending boards check that their own MAC matches the key file.
3. Run:

   ```text
   python tools/make_broadcast_key.py --gateway-mac AA:BB:CC:DD:EE:FF [--simulator-mac 11:22:33:44:55:66]
   ```

   This writes `broadcast_local.h` (and `vehicle_source_local.h` for the Waveshare) into each sketch folder.
   They are ignored by git. **Never commit or share them, or binaries built with them.**
4. Rebuild and upload every board.

## 2. Voice clips (optional, Waveshare only)

The Waveshare build is silent: no voice clips are included. If you have your own clips that you are allowed
to use, put 16 WAV files (mono, 16-bit, 32 kHz, names listed in `tools/pack_voice_assets.py`) in
`firmware/waveshare_dashboard/audio/` and run:

```text
python tools/pack_voice_assets.py
```

Run it again if you move the folder. Do not commit your clips or the generated files.

## 3. Board settings

Install **esp32 by Espressif Systems** in Boards Manager. The sketches were built with different core
versions; use the one listed for each board.

| | Gateway | LILYGO display + phone | Waveshare dashboard | LILYGO simulator (LAB ONLY) |
|---|---|---|---|---|
| Sketch | `firmware/gateway/ZD8_CAN_Gateway` | `firmware/lilygo_display/ZD8_LILYGO_Display` | `firmware/waveshare_dashboard/ZD8_Waveshare_Dashboard` | `simulator/ZD8_Gateway_Simulator_S3` |
| ESP32 core | 3.3.12 (2.0.14 also accepted) | 4.0.0 | 3.3.13 (3.3.12 accepted) | 3.3.12 |
| Board | DOIT ESP32 DEVKIT V1 | LilyGo T-Display-S3 | Waveshare ESP32-S3-Touch-AMOLED-1.8, or ESP32S3 Dev Module | LilyGo T-Display-S3 |
| Libraries | none (uses Espressif TWAI) | TFT_eSPI 2.5.43 with Setup206 | GFX Library for Arduino 1.6.9, SensorLib 0.5.2 | TFT_eSPI 2.5.43 with Setup206 |
| USB CDC On Boot | — | Enabled | Enabled | Enabled |
| USB Mode | — | Hardware CDC and JTAG | Hardware CDC and JTAG | Hardware CDC and JTAG |
| PSRAM | — | OPI PSRAM | **Enabled** (OPI on Dev Module) — the screen stays black without it | OPI PSRAM |
| Flash / partition | board default | 16 MB, 3 MB APP | 16 MB, an app partition of at least 3 MB | 16 MB, 3 MB APP |

**TFT_eSPI:** in the library's `User_Setup_Select.h`, select `Setup206_LilyGo_T_Display_S3.h`. A library
update can reset this.

If esp32 is missing from Boards Manager, add this URL in File > Preferences > Additional Boards Manager URLs:
`https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`

## 4. Upload

Plug in one board at a time and check which port it is before each upload. Port numbers change.
