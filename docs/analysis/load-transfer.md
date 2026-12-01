# Weight transfer from CAN acceleration

**What this does.** Uses the car's own longitudinal and lateral acceleration (`0x13B`) to estimate how
much load moves front-to-rear and side-to-side, frame by frame. It is a quasi-static, flat-road model: good
for "where did the weight go", not for exact tire loads or remaining grip.

![Modelled load transfer on a recorded drive](../images/load-transfer.png)

## Results on two road drives

686.6 s of forward driving above 5 km/h, with data gaps and flagged bumps excluded. Acceleration averaged
over 250 ms windows.

| Event | Measured | Model result (share of total weight) |
|---|---|---|
| Hard stop | 1.05 g braking | Front axle **74.6 %**, rear 25.4 % (static 56/44). CG height 0.42–0.50 m alone gives 73–76 % front. |
| First-gear pull | 0.47 g | Rear axle 52.3 %, front 47.7 % |
| Highest 250 ms lateral peak | 0.88 g lateral, 0.13 g braking | **76 %** on the outside tires. Using the board IMU (0.72 g) or speed × yaw (0.55 g) instead gives 71 % or 66 %. |
| Strongest 1 s lateral window | 0.83 g | 73–75 % outside |

The spread in the cornering row is the honest uncertainty: the CAN lateral channel, a separate board IMU
and speed × yaw disagree during transients (sideslip, roll, bank and sensor position all matter).

The hard stop went from 42 to 2 km/h in 1.65 s over 8.5 m, a distance-equivalent mean of 0.81 g.

## The equations

Axes: x forward, y left, positive yaw left. Inputs: wheelbase `L`, front/rear track `tf`, `tr`, loaded mass
`m`, gravity `g`, CG height `h`, static front fraction `f`, front share of lateral load transfer `λ`.

```text
W  = m g                       total normal load
P  = m ax h / L                load moved front -> rear when ax > 0
F  = f W - P                   front axle load
R  = (1-f) W + P               rear axle load
M  = m ay h                    roll moment, positive in a left turn
Qf = λ M / tf                  front load moved left -> right
Qr = (1-λ) M / tr              rear load moved left -> right
FL = F/2 - Qf    FR = F/2 + Qf
RL = R/2 - Qr    RR = R/2 + Qr
```

Assumes equal static left/right loads; use measured corner weights if you have them. `λ` depends on roll
stiffness and geometry and **cannot** be read from the static weight split, so sweep it. Flag any negative
load as outside the model.

**Numbers used:** wheelbase 2.575 m, tracks 1.520 / 1.550 m, CG height 0.456 m (US tS spec, load condition
unstated), static front fraction 56 %, `λ` = 0.55 for the four-corner illustration. The car was not weighed.

- [Subaru 2026 BRZ specifications (PDF)](https://www.sube.net/media/wysiwyg/landing_pages/brz/2026_BRZ_Specifications.pdf)
- [MotorTrend BRZ tS test with axle split](https://www.motortrend.com/features/2024-subaru-brz-ts-first-test-review)
- [Vertical-load equations, Chindamo et al.](https://www.mdpi.com/1996-1073/14/16/5118)

## Same stop, different tires

Constant deceleration equal to each published braking test, from 42 to 2 km/h. A rough comparison only:
the tests used different cars, surfaces and protocols.

| Setup | Source test | Mean braking | 42 → 2 km/h | Front load |
|---|---|---:|---:|---:|
| Stock BRZ tS, dry | MotorTrend 60–0 mph in 106 ft | 1.14 g | 6.1 m | 76 % |
| 245/40R17 on 9" wheels, −2.5° front camber, modified suspension, dry | Tire Rack RE-71RS / RE-71RZ, 101.1 / 99.7 ft | 1.19–1.21 g | 5.7–5.8 m | 77 % |
| Studless winter tires, light snow | Tire Rack winter test, 25–0 mph in 46–47 ft | 0.44–0.45 g | 15.3–15.7 m | 64 % |

- [Tire Rack RE-71RZ vs RE-71RS on a BRZ](https://www.tirerack.com/tires/tests/bridgestone-potenza-re-71rz-vs-re-71rs-comparison-test?ttid=354)
- [Tire Rack winter tire test](https://www.tirerack.com/tires/tests/testDisplay.jsp?ttid=304)

## Checks

The calculation satisfies total vertical load, pitch moment and roll moment at every sample, and mirrored
left/right inputs mirror the loads. That checks the arithmetic, not the car: individual wheel loads, damper
transients, ABS activity and available grip were not measured.

## Next steps

1. Calibrate the acceleration axes parked on level ground and on a gentle grade in both directions.
2. Weigh the car with driver and typical fuel for real static loads.
3. Use the four wheel speeds from `0x13C` (see [CAN signals](../can-signals.md)) to look for slip.
4. Only then consider a live "load moved" display, labelled with its assumptions.
