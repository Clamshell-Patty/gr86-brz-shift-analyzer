# A steadier fuel estimate from a jumpy sender

**Problem.** Converted straight to litres, the `0x393` fuel reading jumps by up to 27 L within ten seconds
of normal driving. A display that follows it is useless while moving.

**Proposal.** Show a slowly averaged **estimate** for "how much is in the tank", and use the raw sender
only for a separate **fuel movement** warning. Status: designed and tested offline on two drives; not yet
in firmware.

![Fuel estimate on a drive](../images/fuel-estimate.png)

## How much each method moved

Largest high-to-low difference inside any ten-second window:

| Method | Outbound drive | Return drive |
|---|---:|---:|
| Raw sender converted to litres | 17.01 L | 26.83 L |
| Five-second median | 7.04 L | 8.82 L |
| Exponential average, 60 s time constant | 0.61 L | 0.81 L |
| **Proposed moving/stopped model** | **0.43 L** | **0.63 L** |

## The model

1. **Seed.** Keep up to 64 valid samples from the last five seconds. After five seconds and at least
   25 samples, start from their median. This also catches a refill after a restart.
2. **While moving, follow slowly.** On each new sample, take the difference between the five-second median
   and the estimate, clamp it to ±2 L, and apply the fraction `1 − exp(−dt / 60 s)`. That is at most
   about 0.33 L per ten seconds, however hard a corner pushes the sender.
3. **At a quiet stop, catch up faster.** After ten continuous seconds below 0.5 km/h with combined
   acceleration under 0.08 g (data ≤ 200 ms old) and the middle half of fuel samples within 0.75 L, use a
   12 s time constant. A larger jump at rest is accepted at that rate only with the engine off for ten
   seconds; otherwise flag it as uncertain and show `--` after 30 s.
4. **Display in half litres** with hysteresis: move to a new half-litre mark only when the estimate is
   0.35 L away. On the return drive at four display updates per second, a tenth-litre readout changed
   1,561 times; this changed 12 times.
5. Keep the two-second timeout, suppress codes 1022 and 1023, and restart after a session change or a
   minute without valid fuel.

## The fuel movement warning

Turn the whole fuel box red and label it **FUEL MOVEMENT** when fresh raw readings drop sharply (for
example 40 → 20 L), while keeping the averaged litres visible. Hold it briefly so the rebound inside a long
corner does not clear it. Keep it active for **both** turn directions and under braking; see the
[manoeuvre comparison](fuel-sender-in-turns.md). A normal box does not prove the pickup is covered.

## Checks so far

- At three stops of 15 s or more, the estimate ended within 0.74 L of the settled sender.
- Synthetic 10 L refill at rest, engine off: 9 L shown after 31.5 s (fixed average: 139 s).
- Synthetic 5 L bias while idling: correctly flagged uncertain.
- Synthetic 1 L burn over ten minutes: ended 0.10 L high.
- Known weakness: over four minutes of driving the estimate drifted up 2.5 L with no refill. A car parked
  on a slope also biases the start.

## Still to measure

Fill on level ground and compare the settled reading before and after with the litres pumped, at several
tank levels including near empty. Subaru lists 50 L nominal capacity; the true sender scale is unknown.
