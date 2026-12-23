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

## New: LILYGO v0.5.26 — Expanded CAN Signals & Shift-Light Functions

- **Additional CAN addresses & decoded signals ([docs/can-signals.md](docs/can-signals.md)):**
  - **EyeSight `0x322` separated:** Stage 1 early closing (`B1.7`, ~`1.1 s` early) vs. Stage 2 actual dash `BRAKE!` + chime (`B4 == 0x02`), Lane Departure Warning Right (`B4 == 0x0B`, `3.0 s`) & Left (`B4 == 0x0C`, `3.0 s`), Lead Vehicle Has Moved / LVSA (`B4 == 0x0E`, `3.0 s`), and confirmed `B2`/`B3 == 0x00` (active steering LKAS disabled on 6MT).
  - **`0x321 B7` spatial lead distance:** confirmed pure spatial following distance (`1..14` close→far, `15` clear — not time-to-collision).
  - **Rear corner radar `0x228` (`BSM` / `LCA` / `RCTA`):** corrected RHD-first bit order (`B6.0` Right / `B6.1` Left adjacent, `B7.2` Right / `B7.3` Left fast approaching) and added **Rear Cross Traffic Alert (`RCTA`)** (`B7.6` Right / `B7.7` Left, identical with brake ON vs. OFF).
  - **Turn-signal & WOT dynamics:** measured `0x390 B6` OEM cadence (`660.0 ms` / `1.515 Hz`, `~48 ms` behind `0x3AE`), WOT RPM climb rate (`909–985 RPM/s` in 2nd gear, `529 RPM/s` in 3rd), and `0x241` fuel flow validated across ~`30 km` (`~4%` agreement with tank float; `71.9–72.6 L/h` / `69–77 L/100km` WOT in 2nd).
- **More LED functions & shift-light toys (`/leds` + dedicated 50 Hz Core-1 `ledTask`):**
  - Any LED on the 20-LED strip can now be assigned to **BSM L/R** (2-colour Adjacent yellow / Approaching+RCTA red; flashes active colour at `6 Hz` on same-side turn signal or LDW), **EyeSight Distance bar** (`14 → 2` with Stage-2 `BRAKE` flash), **EyeSight BRAKE**, **LDW L/R**, **ABS** (`3 Hz` flash), **TC/VSC** (`3 Hz` flash), **Turn L/R** (`1.5 Hz` default or optional `Car sync`), or **Shift** — yes, half of these are completely unnecessary distracted-driving light shows, and you can turn them off or assign whatever you want per LED.
  - **Per-LED gear-ratio Adaptive Downshift map:** gears 2–6 colour each shift LED green / yellow (`5,500–6,500`) / red (`> 6,500`) for its own downshift RPM so you know which LEDs to clear while braking, plus a **1st-gear-only predictive `dRPM/dt` flash lead** toggle (`g1f`).
  - **4 updated factory presets** (`p0 Default`: `BSM | ABS | 16 adaptive shift | TC | BSM`, `p1 Track`: `BSM | ABS | 16 fixed shift | ABS | BSM`, `p2 Safety`: `Turn | BSM | ABS | 14 Distance | TC | BSM | Turn`, `p3 Adaptive`: 20-LED L→R adaptive) running on a dedicated 50 Hz LED task so LCD pushes never alias fast flashes.
- **Fuel model tuning & Alcy2 slosh flash:** relaxed major-slosh detection (`>= 12 L` / `5 s` or `>= 8 L` at `>= 0.5 g`) flashing `FUEL L` yellow at `4 Hz` on Alcy2 (keeping `< 8 L` bingo fuel red, or alternating yellow/red if major slosh occurs on bingo fuel), plus startup preservation of saved `remainingL` when there is no untracked odometer gap.
- **Phone / web `.ZD8` data logger:** streams every accepted gateway packet (`~850 CAN frames/s`, `~200 packets/s`) over `/logws` into IndexedDB with one-tap `Add Flag` event markers and **95** decoded live CAN readings.

### From v0.5.25: ZD8 Dash Clip Brackets, Wireless Latency & Snow-Day CAN Findings

- **Power-on startup animations** (toggleable `On / Off` in `/leds`): 20-LED Audi-inspired welcome sweep + Alcy2 random-angle `"Hi~!"` boot splash and slide-in on the LCD, plus pure RGB sliders, `Fill4k` mode, and `0x139` ABS/TC Alcy2 dialogue boxes.
- **Wireless latency benchmark — faster than the OEM cluster:** 240 fps side-by-side testing shows the full wireless path (`Gateway ESP32 → ESP-NOW → LILYGO S3 → Wi-Fi → Phone`) beats the 2026 BRZ OEM digital cluster by **`25–29 ms`** on throttle onset (`46–54 ms` peak, `79–83 ms` release) and **`25–29 ms`** crossing `1,000 rpm` (`42–63 ms` at peak), with `99.93–99.94%` of packets arriving within `25 ms` across 50 minutes of driving. See [Wireless latency vs. OEM cluster](docs/analysis/wireless-latency-vs-oem.md).
- **ZD8 clip-on dash mounting brackets (STEP):** added two tool-free clip-on brackets to [mechanical/SL1-20-ReV1](mechanical/SL1-20-ReV1/) — **full height** (`SL1-ZD8-DashClip-ReV1.step`) and **LEDs-only height** (`SL1-ZD8-DashClip-LEDsOnlyHeight.step`). No glue, Velcro, or dash screws (may mark dash trim; GR86 fitment unverified).
- **New CAN bus findings ([docs/can-signals.md](docs/can-signals.md)):** correlated ABS (`0x139 B4.4`, `0x13B B1.7`), TC/VSC active intervention & ECM torque cap (`0x139 B4.5`, `0x13B B1.5 / B4..B5`, `0x328 B4.1`), TC/VSC OFF modes (`0x328`, `0x13C B6.6`, `0x321 B1`), winter-confirmed `0x13C` wheel-corner separation up to `113.5 km/h`, `0x118` EPS speed sensitivity & unit temperature, EyeSight/BSM/fuel-flow/odometer candidates, and parked trunk-load negative ride-height result (+ 57th ASC ID `0x641` trunk-release burst).

## SL1-20-ReV1 3D-printable shift light housing & LILYGO v0.5.23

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
| `firmware/lilygo_display` | LILYGO T-Display-S3, v0.5.26: Alcy2 anime gauge as the start page (random-angle `"Hi~!"` boot splash, 15 poses, blinking, animations, heel-and-toe spin, 0.4 g G-meter, ABS/TC boxes, yellow fuel-slosh flash, global EyeSight `BRAKE` overlay), RS-style tach, Overview and Gear pages, slosh-rejected fuel model, full-range perceptual LCD knob dimming, dedicated 50 Hz Core-1 `ledTask` for APA102 shift lights (`/leds` with per-LED BSM/RCTA, Distance, Brake, LDW, ABS/TC, Turn, per-LED Adaptive Downshift, 1st-gear `dRPM/dt` lead, `Fill4k`, pure RGB sliders, 4 saved presets), cruise stalk control with preset toast, landscape phone cluster with WebSocket push, `.ZD8` logger with event flags (`/logws`) and 95 decoded Readings, Alcy1 on the phone, and USB replay with a playback slider. |
| `firmware/waveshare_dashboard` | Waveshare AMOLED dashboard, v0.3.7: eight swipe pages, microSD recorder with board IMU. Ships silent: voice clips are not included. |
| `simulator` | **LAB ONLY** LILYGO radio simulator, v0.3.2, for testing displays at a desk. Never connect it to a car. |
| `tools` | Key generation, recording reader, USB replay panel with a seek slider and shift jumps, [Alcy2 sprites, asset packer and preview](tools/alcy2/), [phone LED settings](tools/phone-leds.html), the [RS-style tach generator](tools/rs_gauge/), passive-CAN source check, and offline HTML tools: Clutch Club, the Alcy1 shift game and a CAN replay viewer. |
| `electronics` | Circuits you build yourself: the [shift light](electronics/shift-light/) with its breadboard drawing, translator pinout, parts and checks before power. |
| `mechanical` | 3D-printable enclosures and mounts (STEP files and CAD renders): the road-tested [SL1-20-ReV1](mechanical/SL1-20-ReV1/) shift light + LILYGO housing and clip-on ZD8 dash brackets. |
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

- [CAN signals](docs/can-signals.md): decoded IDs with confidence levels, including winter-correlated ABS/TC/VSC intervention & OFF modes, `0x13C` four wheel speeds, `0x118` EPS assist & unit temp, EyeSight/BSM/fuel-flow/odometer candidates, and parked trunk-load ride-height findings (`0x641`).
- [Wireless latency vs. OEM cluster](docs/analysis/wireless-latency-vs-oem.md): 240 fps side-by-side latency benchmark (wireless phone web page beats the OEM digital cluster by `25–83 ms`) and 50-minute packet-loss stability.
- [Fuel sender in left and right turns](docs/analysis/fuel-sender-in-turns.md): the reading dips lower on
  left-turn entry, and hard braking moves it most.
- [A steadier fuel estimate](docs/analysis/fuel-level-estimate.md): turning a ±25 L jumpy sender into a
  usable gauge.
- [Weight transfer from CAN acceleration](docs/analysis/load-transfer.md): model, equations and results
  on real drives.
- [Shift and clutch timing](docs/analysis/shift-and-clutch-timing.md): 59 shifts and 15 launches measured
  from CAN alone.

## In development

- **Dedicated gauge UI tiles** for the new `fuel_model.h` outputs (separate fuel flow rate, trip fuel used, and remaining fuel — the model is already live and visible on the phone Readings page).
- **Car-agnostic shift-light hardware:** custom LILYGO T-Display-S3 LED driver shield PCB, enclosures, and modular mounts.
- **Remaining CAN captures:** pure yaw VSC vs. longitudinal TC separation and warm-weather A/C clutch verification.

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
