# Changelog

## Unreleased

### LILYGO v0.5.12 and a shift light bench test

- LILYGO display v0.5.12: the phone opens straight into a landscape **cluster** at http://192.168.4.1
  (tap the left third for the next page: Overview, Tach, Alcy1, Readings; the right third for the menu with
  Full screen, HUD mirror and the display settings). The old tabbed dashboard is at `/remote`.
- Faster phone updates: the display pushes each new reading over a WebSocket as soon as it arrives, with
  polling as the fallback. Gateway packets are handled on the second core, beside the radio. Measured on a
  bench with an Android phone: about 13 ms from the gateway to the phone page (it was about 85 ms).
- RS-style tach: thinner rail (14.0), the white rpm bar covers the shift lights, a fainter shift ghost with a
  thin outline, and the phone page no longer flashes the full-size gauge while it loads.
- Shift light bench test: a brightness knob on GPIO1 that sets both the LCD and the LED brightness, and a
  looping 10-LED APA102 demo, both in phone Settings. [Wiring guide](docs/guides/shift-light-breadboard.md)
  with a breadboard drawing, parts and step-by-step checks.
- `tools/phone-cluster.html`: the source of the phone cluster page.

### RS-style tach (I missed my RS5, so I made an RS gauge)

- LILYGO display v0.5.1: the RS-style "厂" tach as the LCD start page and as a phone **Tach** tab
  (`/tach`), with Welcome (power-on) and Wake (car data starts) animations. Red zone at 4,000 rpm with
  cold oil and 7,500 when warm, five shift lights with a red flash, shift marks while the clutch is in,
  gear and speed. Nothing on screen carries a brand name.
- `tools/rs_gauge`: the generator for the gauge SVG, the phone page and the LCD masks, plus a demo page.
- USB replay panel: playback slider with gear-change marks, -10 s / +10 s and previous/next shift.

### First public collection

First public collection:

- Vehicle gateway v0.3.0: receive-only, encrypted ESP-NOW broadcast.
- LILYGO display v0.4.9: Alcy1 shift game on the LCD and as a phone tab, Overview and Gear pages, phone
  dashboard with readings and raw CAN frames, HUD mirror button, USB replay. Gear stays blank in neutral and between gears.
- Waveshare dashboard v0.3.7: touch pages, microSD recorder with board IMU, parked mount
  level and touch alignment. Ships without voice clips.
- LAB ONLY LILYGO radio simulator v0.3.2.
- Tools for keys, recordings, replay and passive-CAN checks; offline Clutch Club and Alcy1 pages.
- CAN signal reference and analysis of fuel sender behaviour, load transfer and shift timing.
