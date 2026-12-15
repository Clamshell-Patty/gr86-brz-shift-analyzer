# GR86 / BRZ Shift Analyzer

A **receive-only** CAN gateway and wireless displays for the 2022+ Subaru BRZ and Toyota GR86 (ZD8 / ZN8),
built on ESP32 boards and Arduino. It reads what the car already broadcasts, sends it over encrypted
ESP-NOW, and shows it on a small LCD, a touch AMOLED and your phone, with a rev-match scorer for manual
drivers.

> [!CAUTION]
> The vehicle gateway only listens. It never sends CAN frames, diagnostic requests or acknowledgements, and it
> never changes anything in the car. Keep it that way: set the CAN shield's switch to **R**, leave
> termination off, and read [SAFETY.md](SAFETY.md) before connecting anything to a car.
> Do not look at or operate a display while driving.

| Phone dashboard | Alcy1 shift game | Waveshare touch dashboard |
|---|---|---|
| ![Phone](docs/images/phone-overview.png) | ![Alcy1](docs/images/alcy1-lcd.png) | ![Waveshare](docs/images/waveshare-pages.png) |

![Phone dashboard in landscape](docs/images/phone-landscape.png)

## New: SL1-20-ReV1 3D-printable shift light housing & LILYGO v0.5.23

- **`SL1-20-ReV1` housing (STEP):** 5-part 3D-printable enclosure for the LILYGO T-Display-S3, 20-LED APA102 shift light strip, 20-channel clear light guide, and brightness potentiometer (`BRT`) — built and road-tested in the car (cruise stalk gauge/preset switching confirmed working on the road). See [mechanical/SL1-20-ReV1](mechanical/SL1-20-ReV1/).
- **LILYGO v0.5.23 road-test fixes:**
  - Full-range perceptual LCD brightness curve on the physical knob (`0%` = AW9364 hardware step 1 + 12.5% RGB565 pixel dimming for night driving, ramping smoothly to `100%` = step 16).
  - Preset change toast now renders the preset name (e.g. `LED P1: Track`).
  - Fixed Alcy2 starting demo mode with stuck-closed eyes after sitting idle on the bench.

| Front view | Exploded assembly |
|---|---|
| ![SL1-20-ReV1 front view](mechanical/SL1-20-ReV1/sl1-20-rev1-front.png) | ![SL1-20-ReV1 exploded view](mechanical/SL1-20-ReV1/sl1-20-rev1-exploded.png) |

## Alcy2 anime gauge, live shift lights and cruise stalk control (v0.5.22)

- **Alcy2** is now the LILYGO's startup page (replaces Alcy1 on the LCD; Alcy1 stays available on the phone):
  15 expressions, per-pose eye blinking, procedural animations, a Paper Mario horizontal spin on heel-and-toe
  downshifts, and a CAN `0x13B` 2-axis G-meter with a `0.4 g` deadzone.
- **Full-resolution sprites and preview:** all 15 hand-cropped transparent PNGs, LCD sprites, blink patches,
  asset packer and interactive browser preview live in [tools/alcy2](tools/alcy2/).
- **Live APA102 shift lights (`/leds`):** configure up to 20 LEDs (shift progression, turn signals, flash,
  four saved NVS presets) from the phone (`tools/phone-leds.html`). The brightness knob is on by default,
  with a saved phone slider override.
- **Cruise stalk control:** when cruise main is off, stalk up cycles saved shift light presets, stalk down
  cycles LCD pages, and a 2 s pull restarts the display with preset 1.
- **Phone `.ZD8` data logger:** record accepted gateway packets over `/logws` directly from the phone cluster.
- **Updated Overview layout** on the LILYGO LCD.

![Alcy2 anime gauge on the LILYGO LCD](docs/images/alcy2-lcd.png)

## RS gauge v1.1, more accurate

I missed my RS5, so I made an RS gauge. The angled "厂" (boomerang) tachometer, redrawn from scratch,
is the LILYGO's start page and the **Tach** page of the phone cluster, with a Welcome animation at power-on
and a Wake animation when car data starts. The red zone follows oil temperature: 4,000 rpm cold, 7,500 warm.
Every file needed to rebuild it is in [tools/rs_gauge](tools/rs_gauge/).

What v1.1 fixes, measured again against the reference photo:

- **Rail width 14.0 instead of 14.9.** Measured column by column; the old value was a median over a rail
  that sat slightly tilted in the photo, which smeared it wider. The outer edge stays where it was and the
  rpm bar takes up the space.
- **The white rpm bar covers the shift lights**, as on the original, instead of letting their colours tint it.
- **A fainter shift ghost** with a thin white outline all round, instead of a half-white block.
- The phone page no longer flashes the gauge at full size while it loads.

![RS-style tach at a 6,700 rpm redline with all five shift lights](docs/images/rs-gauge-6700.png)

| Custom 4,000 rpm redline | 7,500 rpm redline (warm oil) |
|---|---|
| ![4,000 rpm redline](docs/images/rs-gauge-4000.png) | ![7,500 rpm redline](docs/images/rs-gauge-7500.png) |

In the [demo page](tools/rs_gauge/demo.html) the redline is a setting: a fixed 6,700 like the original,
a custom value, or the BRZ / GR86 rule. The LILYGO uses the BRZ / GR86 rule: 4,000 until the oil reaches
80 °C, then 7,500.

On the LILYGO's own 320 x 170 screen:

![RS-style tach on the LILYGO LCD](docs/images/rs-gauge-lcd.png)

| Phone (Welcome, then live) | Welcome on the LCD | Wake on the LCD |
|---|---|---|
| ![Phone tach](docs/images/rs-gauge-phone.png) | ![Welcome](docs/images/rs-gauge-welcome.png) | ![Wake](docs/images/rs-gauge-wake.png) |

## Phone cluster and shift light hardware

- The phone opens straight into a landscape **cluster** (Overview, Tach, Alcy1, Readings): tap the left third
  for the next page, the right third for the menu. Readings are pushed to the phone as they arrive, about
  13 ms from the gateway to the phone page on the bench.
- A **shift light** on the LILYGO: a 3.3 V to 5 V translator, APA102 LEDs and one knob that sets both the
  LED and the LCD brightness. Built and tested on a breadboard with 10 LEDs:
  [electronics/shift-light](electronics/shift-light/).

![Shift light breadboard wiring](electronics/shift-light/breadboard.png)

## How it fits together

```text
Car CAN (ASC connector, behind glovebox)
  -> Ansix BRZ/GR86 CAN adapter
  -> ESP32 + MrDIY CAN shield, switch in R      firmware/gateway        receive-only gateway
  -> encrypted ESP-NOW broadcast
       -> LILYGO T-Display-S3                    firmware/lilygo_display  Alcy2, RS tach, LCD pages, phone cluster over Wi-Fi
       -> Waveshare 1.8" AMOLED                  firmware/waveshare_dashboard  touch pages, SD recorder
```

No OBD port and no OBD polling: the data comes from frames the car already sends.

## What's here

| Folder | Contents |
|---|---|
| `firmware/gateway` | Receive-only gateway, v0.3.0. Listen-only CAN controller, no transmit queue. |
| `firmware/lilygo_display` | LILYGO T-Display-S3, v0.5.23: Alcy2 anime gauge as the start page (15 poses, blinking, animations, heel-and-toe spin, 0.4 g G-meter), RS-style tach, updated Overview and Gear pages, full-range perceptual LCD knob dimming for night driving, live APA102 shift lights (`/leds` with 4 saved presets and brightness knob), cruise stalk control with preset toast display, landscape phone cluster with WebSocket push and `.ZD8` logger (`/logws`), Alcy1 on the phone, and USB replay with a playback slider. The gear stays blank in neutral and between gears, so nothing flashes during shifts. |
| `firmware/waveshare_dashboard` | Waveshare AMOLED dashboard, v0.3.7: eight swipe pages, microSD recorder with board IMU. Ships silent: voice clips are not included. |
| `simulator` | **LAB ONLY** LILYGO radio simulator, v0.3.2, for testing displays at a desk. Never connect it to a car. |
| `tools` | Key generation, recording reader, USB replay panel with a seek slider and shift jumps, [Alcy2 sprites, asset packer and preview](tools/alcy2/), [phone LED settings](tools/phone-leds.html), the [RS-style tach generator](tools/rs_gauge/), passive-CAN source check, and offline HTML tools: Clutch Club, the Alcy1 shift game and a CAN replay viewer. |
| `electronics` | Circuits you build yourself: the [shift light](electronics/shift-light/) with its breadboard drawing, translator pinout, parts and checks before power. |
| `mechanical` | 3D-printable enclosures (STEP files and CAD renders): the road-tested [SL1-20-ReV1](mechanical/SL1-20-ReV1/) shift light + LILYGO housing. |
| `docs` | [CAN signals](docs/can-signals.md), [hardware](docs/hardware.md), guides and analysis. |

## Getting started

1. Get the parts in [docs/hardware.md](docs/hardware.md).
2. Follow [docs/guides/arduino-setup.md](docs/guides/arduino-setup.md): make your own radio key, set the board
   options, upload.
3. Test at your desk first with the LAB ONLY simulator or a USB replay.
   See [phone dashboard](docs/guides/phone-dashboard.md) and [Waveshare recorder](docs/guides/waveshare-recorder.md).
4. Check the gateway source any time you change it:

   ```text
   python tools/check_passive_can.py
   ```

## What we learned about the car

- [CAN signals](docs/can-signals.md): decoded IDs with confidence levels, plus new finds on the ASC
  connector: four wheel speeds on `0x13C`, drive-mode events, distance and time-of-day counters.
- [Fuel sender in left and right turns](docs/analysis/fuel-sender-in-turns.md): the reading dips lower on
  left-turn entry, and hard braking moves it most.
- [A steadier fuel estimate](docs/analysis/fuel-level-estimate.md): turning a ±25 L jumpy sender into a
  usable gauge.
- [Weight transfer from CAN acceleration](docs/analysis/load-transfer.md): model, equations and results
  on real drives.
- [Shift and clutch timing](docs/analysis/shift-and-clutch-timing.md): 59 shifts and 15 launches measured
  from CAN alone.

## In development

- **Shift light on a bigger screen:** a 40-LED APA102 shift light driven by the LILYGO (parts in
  [hardware](docs/hardware.md)), and a larger shift display.
- A smoothed fuel gauge with a fuel movement warning, as described in the fuel analysis.

## Tested on

One 2026 BRZ tS, Canadian market, 6-speed manual, through the Ansix adapter. Signal behaviour on the GR86,
the automatic or other model years has not been checked here. Reports are welcome.

## Credits

Base CAN decoding builds on [timurrrr/ft86](https://github.com/timurrrr/ft86) and
[RaceChronoDiyBleDevice](https://github.com/timurrrr/RaceChronoDiyBleDevice). Third-party code and assets
are listed in [THIRD_PARTY.md](THIRD_PARTY.md).

Not affiliated with Subaru, Toyota, Audi, LILYGO, Waveshare, MrDIY or Ansix Auto. Use at your own risk.

## License

[MIT](LICENSE). Third-party files keep their own licenses; see [THIRD_PARTY.md](THIRD_PARTY.md).
