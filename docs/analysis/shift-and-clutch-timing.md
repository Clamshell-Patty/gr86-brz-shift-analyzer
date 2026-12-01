# Shift timing and clutch engagement on a 6MT

**What this is.** Measurements of 59 rolling shifts and 15 first-gear launches from two road drives,
reconstructed from CAN alone: RPM (`0x040`), speed (`0x139`), clutch switch and gear (`0x241`), neutral
(`0x040`), accelerator, brake estimate and acceleration. The Alcy1 shift scorer and Clutch Club are
built on these findings.

## Key findings

- **The clutch is already working before its switch says "released".** In 45 of 59 shifts, engine RPM was
  tracking the new gear more than one switch sample before the switch released. Grade a rev-match at the
  moment the engine is pulled onto the new ratio, not at switch release.
- **A good final match can hide a miss.** One 4 → 3 downshift overshot by about 490 rpm, swung to −134 rpm,
  and ended at +27 rpm at release. Looking only at release would score it as perfect.
- **The reported gear is late.** `0x241` shows the new gear a median 0.50 s after release. RPM ÷ speed
  finds it sooner.
- **Speed lags RPM by about 0.12 s.** Shift that alignment before comparing them.

## How long shifts took (switch press to release)

| Shift | Count | Median | Middle 50 % |
|---|---:|---:|---:|
| All upshifts | 40 | 1.25 s | 1.00–1.71 s |
| All downshifts | 19 | 1.25 s | 1.12–1.57 s |
| 1 → 2 | 15 | 1.75 s | 1.60–2.00 s |
| 2 → 3 | 12 | 1.25 s | 1.06–1.61 s |
| 3 → 4 | 10 | 1.03 s | 0.96–1.20 s |
| 4 → 3 | 8 | 1.13 s | 0.89–1.40 s |
| 3 → 2 | 7 | 1.25 s | 1.18–1.45 s |

| Phase | Upshifts, median | Downshifts, median |
|---|---:|---:|
| Clutch pressed → neutral | 0.36 s | 0.15 s |
| Time in neutral | 0.13 s | 0.16 s |
| Leaving neutral → clutch released | 0.79 s | 0.75 s |
| Old ratio left → new ratio settled | 0.77 s | 0.89 s |
| New ratio settled, relative to switch release | −0.20 s | −0.22 s |

For a simulator, sample a whole measured shift of the right gear pair rather than one fixed timer. The
phases are linked.

## Where the clutch corrects the match

- **Engine too slow:** on a 3 → 2 with zero throttle and zero brake, RPM rose 290 rpm while road speed
  fell. The wheels were pulling the engine up through the returning clutch.
- **Engine too fast:** on a 1 → 2, RPM fell 870 rpm under steady 22–24 % throttle while speed rose, so clutch
  torque was reaching the wheels before the switch released.

14 of 59 shifts had this kind of corroborated correction. The rest cannot separate driver, engine
management and clutch from CAN alone.

## First-gear launches (15 starts)

| Measure | Median | Middle 50 % |
|---|---:|---:|
| Forward acceleration starts before 1 km/h is displayed | 0.40 s | 0.35–0.45 s |
| 1 km/h → engine locked to first-gear ratio | 1.31 s | 1.12–1.70 s |
| 1 km/h → clutch switch released | 1.75 s | 1.56–2.20 s |
| Road speed at switch release | 13.9 km/h | 11.9–14.7 km/h |

The car is driven by a slipping clutch for over a second. A launch model needs initial torque, a slip
phase and lock-up.

## Method notes

- Resample to a 10 ms grid; interpolate continuous channels across gaps ≤ 100 ms, hold switches ≤ 100 ms,
  mark longer gaps unknown.
- Gear from RPM per km/h: 128.6, 77.5, 54.5, 42.9, 35.3 for gears 1–5. A gear is "settled" within
  max(75 rpm, 4 %) of target for at least 180 ms.
- Switch edges are only known to within about 50 ms (20 Hz frames), so finer timing is not claimed.

## Limits

No clutch pedal position, clamp force, delivered torque or gearbox input speed is available on the CAN
bus here. Bite point, true lock-up and clutch wear cannot be measured from these channels.
