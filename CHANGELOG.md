# Changelog

What changed in each update, newest first. The firmware versions are in each sketch's first line.

## 2026-12-19: LILYGO v0.5.25, ZD8 dash clip brackets, wireless latency benchmark & CAN findings

- **LILYGO display v0.5.25:**
  - **Power-on startup animations** (persistent `On / Off` toggle in `/leds` under **Strip**, backwards-compatible with saved NVS): 20-LED welcome sweep (dual yellow sweeps → accelerating 1-by-1 medium-white stack → `100%` white collision → full RED shockwave → dim-off) + Alcy2 random-angle `"Hi~!"` boot splash and slide-in on the LCD.
  - **Live ABS, TC & EyeSight alerts:** `0x139` ABS (`B4.4`) & TC (`B4.5`) drive shift-light channels and Alcy2 blue/orange dialogue boxes (`1.2 s` hold); `0x322 B1.7` renders a global red EyeSight `BRAKE` center overlay across all pages.
  - **Shift-light modes & pure RGB controls (`/leds`):** added `Fill4k` (1-by-1 fill to 4,000 rpm then full-bar colour climb), **Adaptive Downshift** colour mode (gears 2–6 colour-coded by predicted downshift RPM; 1st, neutral, clutch and shift-flash untouched), pure RGB swatches with direct `R/G/B` sliders, and one-time Slot 4 `Adaptive` preset seed.
  - **Slosh-rejected fuel model & live `AIR` fix:** added `fuel_model.h` (thermal compensation, slosh rejection, NVS save on parking brake), fixed live `AIR --` (`0x390 B4`), added **Add Flag** button to the phone `.ZD8` logger, and expanded phone Readings to 93 decoded signals.
- **Mechanical (`mechanical/SL1-20-ReV1/`):** added two clip-on ZD8 dash mounting brackets (STEP) — full height (`SL1-ZD8-DashClip-ReV1.step`) and lower LEDs-only height (`SL1-ZD8-DashClip-LEDsOnlyHeight.step`) — with dash-scrape and GR86-unverified disclaimers.
- **Wireless latency benchmark (`docs/analysis/wireless-latency-vs-oem.md`):** 240 fps relative latency measurements (wireless phone web page leads the OEM BRZ digital cluster by `25–29 ms` throttle onset, `46–54 ms` peak, `79–83 ms` release, and `25–29 ms` at `1,000 rpm` / `42–63 ms` at peak) plus 50-minute in-car stability (`0.73–0.82%` loss at `200 pkts/s`, `99.93–99.94% <= 25 ms`).
- **CAN bus reference (`docs/can-signals.md`):** added winter-correlated ABS, TC/VSC intervention & torque cap, TC/VSC OFF modes, upgraded `0x13C` wheel-corner separation up to `113.5 km/h`, `0x118` EPS assist curve & unit temperature, live `0x390 B4` air temperature, EyeSight/BSM/fuel-flow/odometer candidates, A/C clutch unverified caveat, and parked trunk-load negative ride-height result (+ 57th ASC ID `0x641`).

## 2026-12-15: SL1-20-ReV1 shift light housing (STEP) and LILYGO v0.5.23

- **Mechanical (`mechanical/SL1-20-ReV1/`):** released 5-part 3D-printable STEP enclosure for the LILYGO T-Display-S3, 20-LED APA102 shift light strip, 20-channel clear light guide, and brightness potentiometer (`BRT`), plus front/rear/exploded CAD renders. Built and road-tested in the car.
- **LILYGO display v0.5.23 (road-test fixes):**
  - Full-range perceptual LCD brightness curve on the physical knob (`0%` = AW9364 hardware step 1 + 12.5% RGB565 pixel dimming for night driving, ramping smoothly to `100%` = step 16).
  - Fixed blank preset change toast box (`anime::drawToast` renders `LED P<n>: <name>`).
  - Fixed Alcy2 starting demo mode with stuck-closed eyes after bench idle (`anime::Brain::reset()` + backwards-clock guard).

## 2026-12-10: LILYGO v0.5.22 — Alcy2 anime gauge, live shift lights, cruise stalk and phone logger

- **Alcy2 anime gauge (new startup page):** replaces Alcy1 on the LILYGO LCD (Alcy1 remains on the phone).
  Includes 15 expressions, per-pose eye blinking, procedural sprite animations, Paper Mario horizontal spin on
  heel-and-toe downshifts, and a CAN `0x13B` 2-axis G-meter with a `0.4 g` deadzone.
- **Alcy2 sprites and tools (`tools/alcy2/`):** includes all 15 full-resolution hand-cropped transparent PNGs,
  LCD sprites, 11 blink patches, `anime_lcd_assets.py` to rebuild `anime_assets.h`, and the interactive
  `anime-gauge.html` browser preview.
- **Live APA102 shift lights (`/leds`):** configurable up to 20 LEDs (shift progression, turn signals, flash,
  four saved NVS presets) via `tools/phone-leds.html`, with knob brightness on by default and a saved phone
  slider override.
- **Cruise stalk control:** while cruise main is off, stalk up cycles saved shift light presets, stalk down
  cycles LCD pages, and a 2 s pull restarts the display with preset 1.
- **Phone `.ZD8` data logger:** records accepted gateway packets over `/logws` in the phone cluster.
- **Updated Overview layout** on the LILYGO LCD.

## 2026-12-05: RS gauge v1.1 screenshots, electronics folder

- README and gauge screenshots show RS gauge v1.1 (the LCD frames come from the firmware's own drawing code).
- New `electronics` folder for circuits you build yourself. The shift light wiring guide, its breadboard drawing,
  the translator pinout and the drawing script moved there from `docs/guides`, `docs/images` and `tools`.
- Hardware list: the shift light bench parts with exact models, next to the planned in-car parts.

## 2026-12-04: LILYGO v0.5.12, RS gauge v1.1 and a shift light bench test

- LILYGO display v0.5.12: the phone opens straight into a landscape **cluster** at http://192.168.4.1
  (tap the left third for the next page: Overview, Tach, Alcy1, Readings; the right third for the menu with
  Full screen, HUD mirror and the display settings). The old tabbed dashboard is at `/remote`.
- Faster phone updates: the display pushes each new reading over a WebSocket as soon as it arrives, with
  polling as the fallback. Gateway packets are handled on the second core, beside the radio. Measured on a
  bench with an Android phone: about 13 ms from the gateway to the phone page (it was about 85 ms).
- RS-style tach: thinner rail (14.0), the white rpm bar covers the shift lights, a fainter shift ghost with a
  thin outline, and the phone page no longer flashes the full-size gauge while it loads.
- Shift light bench test: a brightness knob on GPIO1 that sets both the LCD and the LED brightness, and a
  looping 10-LED APA102 demo, both in phone Settings. [Wiring guide](electronics/shift-light/)
  with a breadboard drawing, parts and step-by-step checks.
- `tools/phone-cluster.html`: the source of the phone cluster page.

## 2026-12-02: RS-style tach (I missed my RS5, so I made an RS gauge)

- LILYGO display v0.5.1: the RS-style "厂" tach as the LCD start page and as a phone **Tach** tab
  (`/tach`), with Welcome (power-on) and Wake (car data starts) animations. Red zone at 4,000 rpm with
  cold oil and 7,500 when warm, five shift lights with a red flash, shift marks while the clutch is in,
  gear and speed. Nothing on screen carries a brand name.
- `tools/rs_gauge`: the generator for the gauge SVG, the phone page and the LCD masks, plus a demo page.
- USB replay panel: playback slider with gear-change marks, -10 s / +10 s and previous/next shift.

## 2026-12-01: First public collection

- Vehicle gateway v0.3.0: receive-only, encrypted ESP-NOW broadcast.
- LILYGO display v0.4.9: Alcy1 shift game on the LCD and as a phone tab, Overview and Gear pages, phone
  dashboard with readings and raw CAN frames, HUD mirror button, USB replay. Gear stays blank in neutral and between gears.
- Waveshare dashboard v0.3.7: touch pages, microSD recorder with board IMU, parked mount
  level and touch alignment. Ships without voice clips.
- LAB ONLY LILYGO radio simulator v0.3.2.
- Tools for keys, recordings, replay and passive-CAN checks; offline Clutch Club and Alcy1 pages.
- CAN signal reference and analysis of fuel sender behaviour, load transfer and shift timing.
