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

## New: RS gauge v1.1, more accurate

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

## Also new: phone cluster and a shift light bench test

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
       -> LILYGO T-Display-S3                    firmware/lilygo_display  tach, LCD pages, Alcy1, phone dashboard over Wi-Fi
       -> Waveshare 1.8" AMOLED                  firmware/waveshare_dashboard  touch pages, SD recorder
```

No OBD port and no OBD polling: the data comes from frames the car already sends.

## What's here

| Folder | Contents |
|---|---|
| `firmware/gateway` | Receive-only gateway, v0.3.0. Listen-only CAN controller, no transmit queue. |
| `firmware/lilygo_display` | LILYGO T-Display-S3, v0.5.12: RS-style tach as the start page, a landscape phone cluster (Overview, Tach, Alcy1, Readings) with live push updates, a shift light bench test (brightness knob and APA102 LED demo), Alcy1 shift game on the LCD and the phone, Overview/Gear pages, phone dashboard with live readings, raw CAN frames and a HUD mirror button, USB replay with a playback slider. The gear stays blank in neutral and between gears, so nothing flashes during shifts. |
| `firmware/waveshare_dashboard` | Waveshare AMOLED dashboard, v0.3.7: eight swipe pages, microSD recorder with board IMU. Ships silent: voice clips are not included. |
| `simulator` | **LAB ONLY** LILYGO radio simulator, v0.3.2, for testing displays at a desk. Never connect it to a car. |
| `tools` | Key generation, recording reader, USB replay panel with a seek slider and shift jumps, the [RS-style tach generator](tools/rs_gauge/), passive-CAN source check, and offline HTML tools: Clutch Club, the Alcy1 shift game and a CAN replay viewer. |
| `electronics` | Circuits you build yourself: the [shift light](electronics/shift-light/) with its breadboard drawing, translator pinout, parts and checks before power. |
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
