# RS-style tach (v1.1)

I missed my RS5, so I made an RS gauge. This folder draws a replica of the angled "厂"-shaped (boomerang)
tachometer from scratch, as SVG, and turns it into everything the LILYGO needs: the phone page and the
LCD masks. The screen itself carries no brand names.

![6,700 rpm redline with all five shift lights](../../docs/images/rs-gauge-6700.png)

| Custom 4,000 rpm redline | 7,500 rpm redline (warm oil) |
|---|---|
| ![4,000 rpm redline](../../docs/images/rs-gauge-4000.png) | ![7,500 rpm redline](../../docs/images/rs-gauge-7500.png) |

The demo's **Car** setting picks the redline: **6.7k fixed** (like the original), **Custom** (any value
with the slider), or **7.4k, oil-temp cap** (the BRZ / GR86 rule: 4,000 until the oil reaches 80 °C, then
7,500). The LILYGO firmware uses the BRZ / GR86 rule. The same shots come from the URL, for example
`demo.html?car=rs5&rpm=6400&flash=0&style=audi&gear=3&speed=114&mode=MANUAL`.

On the LILYGO's 320 x 170 screen:

![LCD frames](../../docs/images/rs-gauge-lcd.png)

The geometry was fitted by hand from phone photos of a real cluster (the photos are not included). No
manufacturer artwork, drawings or fonts are used. The digits are hand-drawn strokes. The labels are outlines
of [Barlow](../fonts/barlow/) (SIL Open Font License 1.1).

Open [demo.html](demo.html) in a browser to play with it: rpm, speed, gear, clutch, oil temperature and
ignition, a timeline autoplay, and the Welcome and Wake animations.

## What it shows

| Part | Behaviour |
|---|---|
| Rpm bar | 0–8,000 rpm. The leading edge stays parallel to the 8,000 end. |
| Red zone | Starts at the redline: 7,500 rpm with warm oil, 4,000 while the oil is below 80 °C or unknown. Digits inside the zone turn red. |
| Shift lights | Five fixed blocks over the dot field, the first lit 2,200 rpm below the redline. When all five are lit, the dot area and the rest of the bar flash red. |
| Shift marks | Clutch in: a mark where the rpm was, a ghost of the rpm drop, and lines where every other gear would land at the current speed. They fade 0.6 s after the clutch comes up. |
| Readout | Gear (P, R, N, 1–6, R in orange) over the speed. Two styles in the demo. |
| Off | Grey-blue outline, gear only. |
| Welcome | From a black screen: grid, a system check list, the outline drawn in grey, then the Wake if car data is there. Plays at power-on. |
| Wake | The off gauge turns white behind a glowing scan, the red zone lights, the bar sweeps to 8,000 and back. Plays when car data starts. |

| Welcome | Wake |
|---|---|
| ![Welcome](../../docs/images/rs-gauge-welcome.png) | ![Wake](../../docs/images/rs-gauge-wake.png) |

The redline rule, gear ratios and shift-light thresholds are for the FA24 BRZ / GR86 manual. They are
constants near the top of `gen.py` and `live.py`.

## Files

| File | Job |
|---|---|
| `gen.py`, `geom.json` | The static gauge: outline, rail, ticks, digits, dot field, red zone, labels. `geom.json` holds the fitted measurements. |
| `readout.py`, `readout.js` | Gear, speed and mode readout. |
| `live.py`, `live.js` | Moving layers (rpm bar, shift lights, flash) and the page builder. |
| `shiftmark.js` | Shift marks. |
| `boot.py`, `startup.js` | Welcome and Wake animations. |
| `phone_feed.js` | Phone mode: reads `/api/state` from the LILYGO about ten times a second. |
| `lcd_assets.py`, `render.ps1` | LCD build: renders each SVG layer in headless Edge, shrinks it to 320 x 170 coverage masks and writes `tach_lcd_assets.h`. |
| `demo.html`, `tach_phone.html` | Generated pages: the demo, and the phone page the LILYGO serves at `/tach`. |

## Rebuild

Needs Python 3 with `numpy`, `scipy`, `Pillow` and `fontTools`. The LCD step also needs Windows with Microsoft Edge.

```text
cd tools/rs_gauge
python live.py                                  # demo.html, tach_phone.html, rs_gauge_live.svg
python lcd_assets.py tach_lcd_assets.h          # LCD masks (takes a minute)
```

Copy `tach_lcd_assets.h` into `firmware/lilygo_display/ZD8_LILYGO_Display/`. For the phone page, gzip
`tach_phone.html` into `tach_html.h` in the same folder, in the format that file already has. The LCD
drawing code is `tach_lcd.h` there: it blends the masks every frame at 20 fps.
