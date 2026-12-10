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
| `0x139` | 50 Hz | Brake pressure estimate, kPa | `B5 × 128` | Low confidence; coefficient inherited from Gen1 |
| `0x143` | 50 Hz | Second vehicle speed | same as `0x139` | Matched `0x139` exactly in every comparison; likely the same source |
| `0x13B` | 50 Hz | Lateral acceleration, m/s² | signed `B6 × 0.2` | Correlated with board IMU (r ≈ 0.995); positive = left |
| `0x13B` | 50 Hz | Longitudinal acceleration, m/s² | signed `B7 × −0.1` | Correlated with speed slope |
| `0x146` | — | Cruise control stalk | `B5` (rest `0x01`): up `0x10`, down `0x08`, pull `0x20`, side button `0x04` | Observed; used only while `0x241` `B6 & 0x40` (cruise main) is off |
| `0x228` | — | Reverse | `B2 & 0x01` | Observed |
| `0x241` | 20 Hz | Forward gear 1–6 | unsigned LE bits 35–37; 0 = neutral or unknown | Driver compared it with the dash gear indicator |
| `0x241` | 20 Hz | Clutch pedal switch | `B5 & 0x80` | Observed. A switch, not pedal position |
| `0x241` | — | Cruise main switch | `B6 & 0x40` | Observed; toggles with the cruise stalk side button |
| `0x345` | 10 Hz | Oil temperature, °C | `B3 − 40` | Observed, plausible warm-up |
| `0x345` | 10 Hz | Coolant temperature, °C | `B4 − 40` | Observed, plausible warm-up |
| `0x390` | 10 Hz | Intake air temperature, °C | see upstream map | Observed |
| `0x393` | 10 Hz | Fuel sender code | unsigned LE bits 32–41; litres ≈ `50 × (1023 − code) / 1023` | Observed. Very noisy in motion; codes 1022/1023 suppressed. See [fuel analysis](analysis/fuel-sender-in-turns.md) |
| `0x3AC` | — | Parking brake | `B6 & 0x20` | Observed |
| `0x6E2` | 1 Hz | TPMS | market-specific | This car has no factory TPMS; all bytes `0xFE` |

`0x13A` (four wheel speeds in the upstream map) is **not present** on the ASC connector. Use `0x13C` below instead.

## New findings on the ASC connector

| ID | Signal | Decode | Evidence |
|---|---|---|---|
| `0x13C` | Four relative wheel speeds | Unsigned `B2`, `B3`, `B4`, `B5` are rolling counters, median frame interval 20 ms. Take each positive modulo-96 difference between frames, sum ten valid intervals, multiply by 0.0201545 m/count and divide by elapsed seconds for m/s. Order FL, FR, RL, RR fit best. | One scale fitted on one drive reproduced vehicle speed on the other. In corners the outside wheels run faster, as expected. Absolute wheel labels need an independent check. ![Wheel speeds](images/wheel-speeds-0x13c.png) |
| `0x328` | Drive-mode events | About 10 Hz. `B3 & 0x40` with `B4 & 0x01` while TRACK was held, then `B4 & 0x01` with `B5 & 0x80` while TC-off was held. | Driver-reported button order on one stop. Treat as candidates. |
| `0x3A2`, `0x68D` | Distance counters | `0x3A2` `B2` (≈10 Hz) and `0x68D` `B2` (≈0.83 Hz) step about every 100 m. | Cross-checked against integrated speed on two drives. Odometer or trip identity is open. |
| `0x660` | Elapsed-time counter | `B6..B7` unsigned big-endian, +5 counts per 0.5 s. | Origin of the timer is open. |
| `0x6B1` | Local time of day | `hour = (B2 >> 1) & 0x1F`, `minute = B3`, `second = B4`; about every 1.2 s. | 735 samples gave the right local hour; minute rollovers matched seconds rollovers. Midnight and DST untested. |
| `0x138` `B1` bit 7 | Hard-braking event candidate | Set during four strong-braking episodes. | Candidate only. |
| `0x13B` `B1` bit 6 | Cornering event candidate | Set in two unbraked corners and briefly under hard braking. | Candidate only. ABS/TC/VSC intervention is not identified. |

### Timing worth knowing

- Comparing engine RPM at time *t* with `0x139` speed about **0.12 s later** cut the gear-ratio error from
  about 33 rpm to 4 rpm. The speed channel lags RPM by roughly that much.
- `0x241` gear shows the new gear a median **0.50 s** after the clutch switch releases. A display that
  waits for the reported gear will feel late; RPM ÷ speed finds the gear sooner.
- Fitted overall ratios (rpm per km/h, gears 1–5): 128.6, 77.5, 54.5, 42.9, 35.3.

### Searched for and not found

Body pitch, pitch rate, ride height and headlight-leveling aim were searched for across all 56 IDs seen on
the ASC connector: 18,168 integer interpretations tested against a rigidly mounted board gyro. No field
followed pitch (best match r = 0.26). The leveler may send it rarely, in another format, or only
internally. A parked test with load added to the trunk, holding each state for 30 s, would settle it.

## Rates and data age through the gateway

On this setup the gateway saw about 850 frames/s. Time from receive to packet was a median 2 ms
(95th percentile 5 ms). Over a long capture, a small share of fast frames was already more than 200 ms old
when packed, so always check age rather than average rate.
