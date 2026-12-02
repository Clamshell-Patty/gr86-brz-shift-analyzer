# Changelog

## Unreleased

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
