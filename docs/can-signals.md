# CAN signals on the 2022+ BRZ / GR86 (ZD8 / ZN8)

What this project reads from the car, how to decode it, and how sure we are.

**Where the data comes from.** A 2026 Subaru BRZ tS, Canadian market, 6-speed manual, read through the
Ansix Auto BRZ/GR86 CAN adapter at the ASC connector behind the glovebox. The gateway only listens; it
never sends a frame. Other model years, markets, the automatic, the GR86 and other access points may differ.

**Credit.** Most base equations come from the community Gen2 map by timurrrr and the RaceChrono DIY BLE
device profile. This page adds what was checked or found on this car.

- [timurrrr/ft86 Gen2 CAN map](https://github.com/timurrrr/ft86/blob/main/can_bus/gen2.md)
- [RaceChronoDiyBleDevice Gen2 profile](https://github.com/timurrrr/RaceChronoDiyBleDevice/blob/master/can_db/ft86_gen2.md)

## Conventions

- Standard 11-bit IDs, 8-byte data frames, 500 kbit/s.
- **Bytes are numbered from zero.** `B4` is the fifth byte.
- Bit ranges are little-endian, as in the upstream map.
- Every decoded value should carry its age. Treat a value as stale after: 200 ms for fast dynamics,
  500 ms for switches and gear, 2 s for temperatures and fuel. Never show zero for missing data.

## Confidence levels

| Level | Meaning |
|---|---|
| Hypothesis | Published elsewhere, not yet seen on this car. |
| Observed | The ID, rate and byte changes were seen on this car. |
| Correlated | Matches an independent reference (dash, board IMU, speed × yaw, timing) across many points. |
| Verified | Direction, scale, units, staleness and repeatability meet a documented acceptance test. |

Nothing below is **Verified** yet. Treat everything as an engineering estimate, not a calibrated instrument.

## Core signals

| ID | Rate seen | Signal | Decode | Status on this car |
|---|---|---|---|---|
| `0x040` | 100 Hz | Engine RPM | unsigned LE bits 16–29 | Correlated (dash, gear ratios) |
| `0x040` | 100 Hz | Accelerator pedal % | `B4 / 2.55` | Observed; `B5`, `B6` carry companion copies |
| `0x040` | 100 Hz | Neutral | `B3 & 0x80` | Observed |
| `0x138` | 50 Hz | Steering wheel angle, deg | signed LE `B2..B3 × −0.1` | Correlated; positive = left |
| `0x138` | 50 Hz | Yaw rate, deg/s | signed LE `B4..B5 × −0.2725` | Correlated with board gyro (\|r\| 0.998); sign opposite to the gyro convention |
| `0x138` | 50 Hz | Brake estimate channels A/B | `B6`, `B7` | Observed; track the pressure estimate |
| `0x139` | 50 Hz | Vehicle speed, km/h | unsigned LE bits 16–28 `× 0.015694 × 3.6` | Correlated; reads about 0.5 km/h under the dash. Magnitude only: it does not go negative in reverse |
| `0x139` | 50 Hz | Brake light switch | `B4 & 0x04` | Observed |
| `0x139` | 50 Hz | ABS active intervention | `B4 & 0x10` (bit 4) | Correlated across winter ABS lockup stops (`0x13C` wheel drops); inactive below ~4–5 km/h. Zero false positives across ~50 min of driving |
| `0x139` | 50 Hz | TC / VSC active intervention | `B4 & 0x20` (bit 5) | Correlated across winter RWD wheelspin with TC ON; silent during TC/VSC-OFF wheelspin. Pure yaw VSC separation still open |
| `0x139` | 50 Hz | Brake pressure estimate, kPa | `B5 × 128` | Low confidence; coefficient inherited from Gen1 |
| `0x143` | 50 Hz | Second vehicle speed | same as `0x139` | Matched `0x139` exactly in every comparison; likely the same source |
| `0x13B` | 50 Hz | Lateral acceleration, m/s² | signed `B6 × 0.2` | Correlated with board IMU (r ≈ 0.995); positive = left |
| `0x13B` | 50 Hz | Longitudinal acceleration, m/s² | signed `B7 × −0.1` | Correlated with speed slope |
| `0x13B` | 50 Hz | ABS active mirror | `B1 & 0x80` (bit 7) | Correlated; rises within 1 ms of `0x139 B4.4`, clears slightly earlier near ~5 km/h |
| `0x13B` | 50 Hz | TC / VSC active mirror | `B1 & 0x20` (bit 5) | Correlated; exact 1:1 timestamp match with `0x139 B4.5` |
| `0x13B` | 50 Hz | VSC-to-ECM torque cap | unsigned LE `B4..B5` (`0xFFFF` idle) | Correlated; drops during TC intervention to match `0x041 B4..B5` delivered-torque scale while driver demand (`0x041 B2..B3`) stays high |
| `0x146` | 50 Hz | Cruise control stalk | `B5` (rest `0x01`): up `0x10`, down `0x08`, pull `0x20`, side button `0x04` | Observed; used only while `0x241` `B6 & 0x40` (cruise main) is off |
| `0x228` | 20 Hz | Reverse | `B2 & 0x01` | Observed |
| `0x241` | 20 Hz | Forward gear 1–6 | unsigned LE bits 35–37; 0 = neutral or unknown | Driver compared it with the dash gear indicator |
| `0x241` | 20 Hz | Clutch pedal switch | `B5 & 0x80` | Observed. A switch, not pedal position |
| `0x241` | 20 Hz | Cruise main switch | `B6 & 0x40` | Observed; toggles with the cruise stalk side button |
| `0x345` | 10 Hz | Oil temperature, °C | `B3 − 40` | Observed, plausible warm-up |
| `0x345` | 10 Hz | Coolant temperature, °C | `B4 − 40` | Observed, plausible warm-up |
| `0x390` | 10 Hz | Air temperature, °C | `B4 / 2.0 − 40` | Correlated; live on ASC bus including sub-zero winter temps (`-1.5..+3.0 °C`), tracks ambient air rather than engine/EPS heat |
| `0x393` | 10 Hz | Fuel sender code | unsigned LE bits 32–41; litres ≈ `50 × (1023 − code) / 1023` | Observed. Very noisy in motion; codes 1022/1023 suppressed. See [fuel analysis](analysis/fuel-sender-in-turns.md) |
| `0x3AC` | 10 Hz | Parking brake | `B6 & 0x20` | Observed |
| `0x6E2` | 1 Hz | TPMS | market-specific | This car has no factory TPMS; all bytes `0xFE` |

`0x13A` (four wheel speeds in the upstream map) is **not present** on the ASC connector. Use `0x13C` below instead.

## New findings on the ASC connector

### Wheel speeds, stability control, EPS and driver-assistance signals

| ID | Rate seen | Signal | Decode | Evidence & caveats |
|---|---|---|---|---|
| `0x13C` | 50 Hz | Four relative wheel speeds | Unsigned `B2`, `B3`, `B4`, `B5` are rolling modulo-96 counters (median interval 20 ms). Sum 10 valid `15..25 ms` deltas, multiply by `0.0201545 m/count` and divide by elapsed seconds for m/s. Order: **FL, FR, RL, RR**. | Correlated across ~50 min of snow and highway driving up to `113.5 km/h`: straight-line median `\|err\| = 0.20–0.26 km/h` (ratio `0.9993`) vs `0x139`; RWD wheelspin cleanly separates rear (`B4, B5`) from front (`B2, B3`); left/right turns match `0x138` steering angle in `91.9–99.8%` of samples. Physical jack-up wheel-label test still open. ![Wheel speeds](images/wheel-speeds-0x13c.png) |
| `0x328` | 10 Hz | TC / VSC mode states & slip lamp | `B4 & 0x01`: any TC/VSC disabled; `B5 & 0x80`: full TC/VSC OFF; `B3 & 0x40`: Track / VSC Sport; `B4 & 0x02`: cluster slip lamp (~190 ms lag vs `0x139 B4.5`). | Correlated across OFF→ON and ON→OFF transitions (on the 2026 BRZ, full VSC-OFF requires entering Track mode first, then holding TC-OFF). `B0` is a frame checksum. |
| `0x13C` | 50 Hz | VSC / TC enabled flag (inverted) | `B6 & 0x40` (`1` = enabled / Track, `0` = full TC/VSC OFF) | Correlated; flips within `18 ms` of `0x328 B5.7`. |
| `0x321` | 10 Hz | Cluster OFF indicators & EyeSight lead distance | `B1 & 0x30` (bits 4–5): cluster TC/VSC OFF lamps (~0.5 s lag on ON→OFF). `B7`: EyeSight lead-vehicle spatial distance (`1..14` close→far, `15` = clear, `0` = unavailable). | `B1` correlated; `B7` confirmed spatial following distance (not TTC: reads `1..9` stopped at `0 km/h`, `4..14` at `80+ km/h`). |
| `0x322` | 10 Hz | EyeSight forward obstacle BRAKE, LDW & LVSA | `B1 & 0x80` (bit 7): Pre-Collision Stage 1 (early closing, ~1.1 s early); `B4 == 0x02`: Stage 2 dash `BRAKE!` + chime; `B4 == 0x0B`: LDW Right (`3.0 s`); `B4 == 0x0C`: LDW Left (`3.0 s`); `B4 == 0x0E`: Lead Vehicle Has Moved / LVSA (`3.0 s`). | Correlated against flagged road events (`B2`/`B3` stay `0x00`: active steering lane-centering disabled on ZD8 6MT). |
| `0x228` | 20 Hz | Blind-spot radar (BSM / LCA / RCTA) | RHD-first order: `B6 & 0x01` (Right adj), `B6 & 0x02` (Left adj), `B7 & 0x04` (Right fast/LCA), `B7 & 0x08` (Left fast/LCA), `B7 & 0x40` (RCTA Right), `B7 & 0x80` (RCTA Left). | Correlated against `0x3AE` turn crossovers and reverse RCTA flags; `0x228 B7` transmits identically with brake ON vs. OFF. |
| `0x118` | 50 Hz | Electric power steering (EPS) assist & unit temp | Checksum `B0 = (0x19 + B1..B7) & 0xFF`. `B3..B4` (`u16` LE): assist magnitude candidate. `B5 − 40`: EPS unit temperature candidate (°C). | Observed across `147,368` frames up to `113.5 km/h`: assist per lateral-G drops smoothly with speed (`~65 → ~22` from `15–30` to `80–115 km/h`) and spikes during split-mu ABS lockup. Unit temp warmed `7 → 28 °C` independently of ambient air. Physical units (A vs N·m) and dry TC-ON/OFF comparison open. |
| `0x138` | 50 Hz | Hard-braking / brake-assist candidate | `B1 & 0x80` (bit 7) | Observed on high-pressure ABS stop only (did not fire on lower-pressure ABS stop); not a complete ABS indicator. |
| `0x13B` | 50 Hz | Cornering / stability event candidate | `B1 & 0x40` (bit 6), companion word `B2..B3` | Candidate only. |

### Engine, fuel, odometer and chassis candidates

| ID | Rate seen | Signal | Decode | Evidence & caveats |
|---|---|---|---|---|
| `0x041` | 100 Hz | Torque demand, delivered torque & fuel cut | `B2..B3` (`u16` LE): driver torque demand; `B4..B5` (`u16` LE): ECM delivered torque; `B7 & 0x04`: injector fuel cut (DFCO / limiter); `B3 & 0x80`: closed-loop idle candidate. | Correlated: `B4..B5` tracks `0x13B B4..B5` VSC torque cap during TC intervention. **Caveat:** `B7 & 0x02` (A/C clutch in some maps) did **not** match actual A/C operation in winter tests — treat A/C clutch as unverified. |
| `0x241` | 20 Hz | Fuel injection flow rate | `u16` LE `B2..B3` in `µL/s` (`× 0.0036` L/h) | Correlated across ~`30 km`: integrated flow agrees with `0x393` tank float within ~`4%`; `0.81–0.96 L/h` idle, `71.9–72.6 L/h` (`69–77 L/100km`) WOT in 2nd gear, drops to `0` on DFCO. |
| `0x39A` | 10 Hz | Instant fuel economy candidate | `((B5 & 0x0F) << 8 \| B4) × 0.1` L/100 km | Observed. |
| `0x3A2`, `0x68D` | 10 Hz / 0.83 Hz | Vehicle odometer (24-bit) | `(B2 \| (B3 << 8) \| (B4 << 16)) × 0.1` km | Correlated against integrated speed and cluster odometer (`B2` steps every 100 m). |
| `0x68C` | 0.83 Hz | Range / DTE candidate | `B2 × 10` km | Observed. |
| `0x345` | 10 Hz | Barometric pressure & smart alternator | `B6 × 0.5` kPa (baro est); `B7` (smart alternator raw candidate) | Observed candidates. |
| `0x146` | 50 Hz | 50 Hz RPM mirror & throttle plate | `(u16 LE B2..B3) & 0x3FFF` (RPM); `B4` (throttle plate candidate) | Observed candidates. |
| `0x32B` | 10 Hz | Vehicle moving flag | `B6 & 0x01` | Observed candidate. |
| `0x660` | 2 Hz | Elapsed-time counter | `B6..B7` unsigned big-endian, +5 counts per 0.5 s | Origin of timer open. |
| `0x6B1` | 0.83 Hz | Local time of day | `hour = (B2 >> 1) & 0x1F`, `minute = B3`, `second = B4` | Correlated across 735 samples; midnight and DST untested. |
| `0x641` | Event burst | Trunk release event (57th ASC ID) | `B2 = 0x15`, `B3 = 0x40` burst on trunk release | Observed during parked trunk-load test. |

### Timing worth knowing

- Comparing engine RPM at time *t* with `0x139` speed about **0.12 s later** cut the gear-ratio error from
  about 33 rpm to 4 rpm. The speed channel lags RPM by roughly that much.
- `0x241` gear shows the new gear a median **0.50 s** after the clutch switch releases. A display that
  waits for the reported gear will feel late; RPM ÷ speed finds the gear sooner.
- Fitted overall ratios (rpm per km/h, gears 1–5): 128.6, 77.5, 54.5, 42.9, 35.3.
- OEM turn-signal cadence (`0x390 B6` bits 2/3): exact `660.0 ms` period (`1.515 Hz`, ~`340 ms` ON / `320 ms` OFF), with event-driven bursts lagging `0x3AE` stalk state by ~`48 ms`.
- WOT engine RPM climb rate (`dRPM/dt`): `909–985 RPM/s` in 2nd gear (`0.66–0.71 s` from `6,800` to `~7,450 RPM` fuel cut) and `529 RPM/s` in 3rd gear.

### Searched for and not found

- **Body pitch, ride height and headlight-leveling aim:** searched across all 56 periodic IDs against a
  rigidly mounted board gyro (18,168 integer interpretations, best `r = 0.26`), and followed up with a
  **parked trunk-load squat test** (`+0.17–0.22°` pitch change visible on `0x13B B7` longitudinal
  accelerometer). No headlight-leveling or ride-height signal appeared on the ASC bus (the test did
  surface event-only ID `0x641` when opening the trunk).
- **A/C compressor clutch:** previously suspected bits (`0x041 B7.1`, `0x2D2`) did not match confirmed
  winter A/C engagement and remain open for warm-weather testing.

## Rates and data age through the gateway

On this setup the gateway saw about 850 frames/s (~200 ESP-NOW packets/s). Time from receive to packet
was a median 2 ms (95th percentile 5 ms). Over a long capture, a small share of fast frames was already
more than 200 ms old when packed, so always check age rather than average rate. For end-to-end wireless
latency and packet-loss measurements against the OEM cluster, see
[Wireless latency vs. OEM cluster](analysis/wireless-latency-vs-oem.md).
