# Fuel sender in left turns, right turns, hard braking and bumps

**Question.** Aftermarket suppliers describe fuel pickup problems in high-g left-hand corners on the
86/BRZ platform and list the ZD8 as affected. Does the CAN fuel reading show fuel moving on the ZD8?

**Short answer.** The fuel **sender** dips lower on **left-turn entry**. In all seven matched pairs of
similar left and right turns, the left turn reached the lower reading, by a median **3.57 L**. Hard
braking caused the biggest and most repeatable swings (about 18–24 L). Two speed bumps caused small ones
(about 4 L). This shows fuel moving at the sender. It does **not** prove the engine was starved: that
needs a fuel-pressure trace.

![Fuel sender by manoeuvre](../images/fuel-sender-by-manoeuvre.png)

**Data.** Two complete road drives (an outbound and a return leg, about 8–9 minutes each) on a 2026 BRZ
tS 6MT with roughly 40 L indicated. CAN recorded by the Waveshare dashboard's SD recorder. Fuel from
`0x393` at about 10 Hz, converted on a nominal 50 L scale. The raw recordings are not published.

## Left and right turns

| Measure | Left | Right |
|---|---:|---:|
| Qualifying turns, outbound / return | 4 / 10 | 7 / 13 |
| Median minimum in the seven matched pairs | 36.12 L | 40.86 L |
| Median typical reading while lateral load ≥ 0.20 g | 44.57 L | 44.67 L |
| Median largest fall within the matched turn | 7.38 L | 6.55 L |

- Clearest unbraked case: a left turn at up to 0.69 g with zero brake pressure. The sender fell from
  **43.2 to 22.7 L** in half a second.
- Largest fall: **48.4 to 21.6 L** in 0.7 s, a left turn just after braking eased (0.67–0.88 g lateral).
- The lowest unbraked right-turn reading was 34.4 L.
- 13 of 14 left turns bottomed in the **first third** of the turn. Right turns were less consistent.

Through the middle of a turn, left and right typical readings were within half a litre. The difference is
at **turn entry**.

## Hard braking

Four stops above 0.5 g, all nearly straight (≤ 0.13 g lateral). Each started at the sender's top observed
reading (48.4 L) and fell **18–24 L** within two seconds of release.

| Peak brake estimate | Peak deceleration | Lowest reading after |
|---:|---:|---:|
| 65 bar | 0.94 g | 24.1 L |
| 74 bar | 1.03 g | 24.5 L |
| 51 bar | 0.79 g | 24.3 L |
| 78 bar | 1.05 g | 30.4 L |

## Speed bumps

Two bumps at about 50 km/h, marked with the recorder's flag button and located by the board's vertical
accelerometer. The sender dipped about 0.35 s after impact, with swings of 4.6 and 4.0 L. Ordinary straight
road at the same speed gave median 2-second swings of 1.9–2.4 L, so bumps are a small effect.

## How turns were selected and matched

1. Turns are found from motion only, never from fuel: speed ≥ 10 km/h, steering ≥ 5°, yaw ≥ 2°/s and
   lateral acceleration ≥ 0.15 g in a consistent direction, at least 0.5 s long.
2. Direction uses the published left-positive steering sign. Steering, lateral acceleration and the
   independently mounted board accelerometer all agreed. The turn indicator agreed in 18 of 21 cases.
3. Pairs are opposite directions on the same drive, with brake ≤ 2 bar from one second before entry, peak
   lateral load within 0.15 g, median speed within 12 km/h and duration within a factor of two.
4. Robustness: requiring three brake-free seconds before entry kept five pairs, all still lower on the left.
   Sampling only eight points per turn kept all seven, median gap 2.79 L.

## Limits

- One car, one fill level (about 40 L), two drives. Six of seven pairs came from one drive.
- The sender measures fuel at its own position. It cannot locate the pickup or show starvation.
- To confirm starvation, log fuel pressure together with turn direction and engine demand on the same clock.

## Background

- [GKTECH: fuel starvation door flap, lists ZD8 applicability](https://us.gktech.com/products/zn6-86-brz-fuel-starvation-door-flap)
- [Holley: fuel pickup during hard cornering and braking](https://documents.holley.com/hydramat_brochure.pdf)

What this means for a display: see [a steadier fuel estimate](fuel-level-estimate.md).
