# Shift light breadboard bench test (10 LEDs)

How to wire the first bench test of the APA102 shift light on a breadboard:
10 LEDs, the LILYGO T-Display-S3 off the board on jumper wires, a SparkFun TXB0104
level translator breakout and a 20 kΩ potentiometer module for brightness.

![Breadboard wiring](../images/shift-light-breadboard.png)

Status: built and tested on a breadboard with the LILYGO display v0.5.12 (in this repository): the knob
sets both the LCD and the LED brightness, and every step of the LED demo shows as described below. The
wiring and drawing were also cross-checked by a second AI model from a different vendor. Not yet measured:
current and 5 V drop at full white (the firmware caps the LEDs at 25 % for now).

This is a bench version of the 40-LED shift light in [hardware](../hardware.md). Differences from the
planned in-car circuit:

| Planned circuit | Bench test |
|---|---|
| TI TXU0102 (fixed direction, surface mount) | TI TXB0104 on a SparkFun breakout (auto direction, 4 channels) |
| 47 kΩ pull-downs on DI and CI | None: the TXB0104 must not see pull resistors below about 50 kΩ |
| Pololu #2810 switch on GPIO2 | None: the LED supply is unplugged by hand. GPIO2 is not used. |
| B10K panel pot with 2.2 kΩ and 100 kΩ | 20 kΩ pot module on 3.3 V, then 1 kΩ and 100 nF |
| 4.7 µF ceramic at the strip | 100 µF electrolytic, 25 V or higher |
| 40 LEDs, 2.4 A | 10 LEDs, about 0.6 A at full white |

## Parts

| Ref | Part |
|---|---|
| U1 | **LILYGO T-Display-S3** (ESP32-S3, 1.9-inch LCD), off the board, powered from its own USB-C |
| U2 | **SparkFun Voltage-Level Translator Breakout - TXB0104**, 7 pins a side, rows 0.4 in apart, in a socket across the centre channel at columns 10 to 16 (A row in row e, B row in row g) |
| U3 | 20 kΩ potentiometer module (pins GND, VCC, OUT), off the board |
| R1, R2 | 68 Ω (75 Ω also works; anything from about 47 to 100 Ω) |
| R3 | 1 kΩ |
| C1, C2, C3 | 100 nF ceramic (marked 104) |
| C4 | 100 µF electrolytic, 25 V or higher (a 50 V part works) |
| F1 | 3 A fuse in an inline holder |
| J1 | **Maixbomr USB-C male to 2-pin bare wire cable** (20 AWG) on the USB-C2 port of a **UGREEN CD293** car charger (5 V / 3 A), (+) and (−) |
| LED1 | **TOPXCDZ APA102** strip (5 V, 144 LEDs/m), cut to 10 LEDs at a marked cut line, input end. On the strip used here the input lead was red 5 V, white GND, green DI, blue CI, plus an extra red and black power pair (tape those off if unused). Check yours with a meter: colours are not standard. |
| | Full-size breadboard, jumper wires, a multimeter |

## Breadboard layout

- Columns are numbered 1 to 30. Rows a to e are the top half, f to j the bottom half.
- Top rails: **3.3 V rail (+)** and **GND rail (−)**.
- Bottom rails: **5 V LED rail (+)** and **GND rail (−)**.
- Follow the **+ and − printed on your breadboard**, not the top/bottom position: many breadboards mirror the bottom pair. Orange in the drawing is only a colour for 5 V.
- The LILYGO pins in the drawing are **not in their physical order**. Read the labels on the board's header; the **5V** pin sits next to a GND pin and stays empty.
- If the breadboard's rails are split in the middle, bridge each rail across the break.
- U2 sits across the channel. Seen from above (chip side up, the pins leave the label side), its A row (3.3 V) is in row e and reads GND, VCCA, A4, A3, A2, A1, OE from column 10 to column 16. Its B row (5 V) is in row g and reads GND, VCCB, B4, B3, B2, B1, OE. Row f stays empty under the module. Details in the next section.

## The TXB0104 module (SparkFun breakout): pinout

Checked against a real board, chip side up:

![TXB0104 SparkFun breakout, chip side up](../images/txb0104-sparkfun-pinout.svg)

- 7 pins a side, rows 0.4 in apart. Header pins come out of the flat (label) side; the chip faces up.
- Chip side up, OE jumper at the top, GND end at the bottom:

| Position | Left row (A side, 3.3 V) | Right row (B side, 5 V) |
|---|---|---|
| 1 (top, OE jumper) | OE | OE |
| 2 | A1 | B1 |
| 3 | A2 | B2 |
| 4 | A3 | B3 |
| 5 | A4 | B4 |
| 6 | VCCA | VCCB |
| 7 (bottom) | GND | GND |

- Check: turn the module over left to right (not end to end), so the label side faces you. The row that was on the left (the A side) is now on the right, and its labels read A1 to A4.
- On a breadboard the rows cannot straddle the 0.3 in channel evenly: put the A row in row **e** and the B row in row **g**.
  Never put both rows in the same half: each strip would join an A pin to the B pin opposite it.
- Plugged in, the label side faces the breadboard and the chip faces up. Turn the chip-side view above a quarter
  turn clockwise so the A row lands in row e: the OE end is then on the right (column 16) and the GND end on the left
  (column 10). Placement over columns 10 to 16, seen from above:

| Column | 10 | 11 | 12 | 13 | 14 | 15 | 16 |
|---|---|---|---|---|---|---|---|
| Row e (A, 3.3 V) | GND to GND | VCCA to 3.3 V | A4 to GND | A3 to GND | A2 from IO12 | A1 from IO11 | OE to 3.3 V |
| Row g (B, 5 V) | GND to GND | VCCB to 5 V | B4 open | B3 open | B2 to R2 | B1 to R1 | OE, empty |

  The connection list below and the drawing at the top use this placement. The mirror image (OE at column 10)
  cannot be built with the pins on the label side.
- **The module fits a socket turned 180°.** Turned round, its GND pin lands in column 16 top half, where the OE wire
  ties it to the 3.3 V rail: that shorts the LILYGO's 3.3 V to GND. A1 lands on the 5 V wire in column 11 bottom half,
  VCCB on the IO11 wire and B4 on the IO12 wire. Mark the OE/A1 corner on the module and on the board (row e, column 16), or key
  the socket (one blocked socket hole with the matching pin removed).
- What the OE solder jumper on the chip side connects is not known; wiring the OE pin to 3.3 V makes it irrelevant.

## Connections, by net

Each line is one connection. Every item listed under a net is joined to every other item under that net.

### 3V3 (top + rail)

1. U1 pin **3V** to the top + rail (column 1).
2. U2 **VCCA** (column 11, top half) to the top + rail.
3. U2 **OE** (column 16, top half) to the top + rail. OE must be high for the outputs to work.
4. U3 **VCC** to the top + rail (column 22).
5. C1 100 nF from the top + rail (column 7) to the top − rail (column 8), next to U2.

### GND (both − rails, joined)

6. U1 pin **GND** to the top − rail (column 2).
7. Jumper from the top − rail to the bottom − rail (column 3). This makes one ground for everything.
8. U2 **GND** on both rows: column 10 top half to the top − rail, column 10 bottom half to the bottom − rail.
9. U3 **GND** to the top − rail (column 19).
10. C1, C2 and C3: one leg each in a − rail (see their own lines).
10a. U2 **A3** and **A4** (columns 13 and 12, top half) to the top − rail, so the unused inputs do not float.
11. C4 **negative leg (stripe, shorter leg)** in the bottom − rail (column 25).
12. J1 **(−)** to the bottom − rail (column 26).
13. LED1 **GND** pad to the bottom − rail (column 30).

### 5V_LED (bottom + rail)

14. J1 **(+)** through F1 (3 A) to the bottom + rail (column 27).
15. U2 **VCCB** (column 11, bottom half) to the bottom + rail.
16. C2 100 nF from the bottom + rail (column 7) to the bottom − rail (column 8), next to U2.
17. C4 **positive leg** in the bottom + rail (column 24).
18. LED1 **5V** pad to the bottom + rail (column 28).

### Data path

19. U1 **IO11** (SPI data out) to column 15, top half: U2 **A1**.
20. U2 **B1** is column 15, bottom half. R1 68 Ω from column 15 to column 18 (bottom half).
21. Column 18 (bottom half) to LED1 **DI**. Keep this wire under 10 cm and run it beside the strip GND wire: the TXB0104 is rated for at most 70 pF of load.

### Clock path

22. U1 **IO12** (SPI clock out) to column 14, top half: U2 **A2**.
23. U2 **B2** is column 14, bottom half. R2 68 Ω from column 14 to column 20 (bottom half).
24. Column 20 (bottom half) to LED1 **CI**. Under 10 cm, beside the strip GND wire.

### Brightness knob

25. U3 **OUT** to column 25, top half.
26. R3 1 kΩ from column 25 to column 29, top half.
27. Column 29 (top half) is one node with three parts in it: R3's other leg, C3 100 nF (its other leg in any nearby hole of the top − rail; the drawing uses column 27) and the wire to U1 **IO1** (ADC1 channel 0).

### Left open

28. U1 **5V** pin: not connected. The LILYGO and the LEDs have separate USB supplies and share only ground.
29. U2 **B3, B4** (columns 13 and 12, bottom half) and the B-side **OE** (column 16, bottom half): not connected. (A3 and A4 go to ground, line 10a. Never tie both sides of one channel.)
30. LED1 output end (DO, CO): not connected.

## Steps

1. Check that U2 sits with its marked OE/A1 corner at column 16, top half (chip up), and check the pad labels and arrow direction on LED1. If the strip differs from the drawing, wire by name.
2. With nothing plugged in, plug the pigtail J1 into the UGREEN USB-C2 port alone. Measure with a multimeter: about 5.0 V, and note which wire is (+). Turn the plug over and measure again. Unplug it.
3. Wire everything above with both supplies unplugged.
4. With both supplies still unplugged, use the multimeter's continuity or resistance mode: no short between 3.3 V and GND, 5 V and GND, or 3.3 V and 5 V.
5. Check that only these touch 5 V: the bottom + rail, the fused pigtail (+), U2 VCCB (column 11, bottom half), C2, C4 (+) and LED1 5V. Nothing on 5 V may touch the 3.3 V rail, IO11, IO12 or IO1. Column 11 top half (VCCA) must read 3.3 V, never 5 V.
6. Check C4's stripe is in the − rail.
7. Plug in the LILYGO USB-C, then the UGREEN pigtail last.
8. Unplug the pigtail first when changing anything.

What to expect:

- The strip may light random colours at power-on until the first frame is sent. That is normal: there are no pull-downs on DI and CI.
- If the UGREEN port shuts off when the pigtail is plugged in, the 100 µF draws too much at once for its protection. Use 10 to 47 µF instead.
- This breadboard power path is for 10 LEDs (about 0.6 A). Do not use it for the 40-LED strip (2.4 A): wire that one directly.

## Firmware

The [LILYGO display sketch](../../firmware/lilygo_display/ZD8_LILYGO_Display/) has both tests (since v0.5.4).
Its code is in [`shift_light.h`](../../firmware/lilygo_display/ZD8_LILYGO_Display/shift_light.h).

| Setting | Value |
|---|---|
| Knob | GPIO1, highest ADC attenuation, sampled every 20 ms, smoothed over about 100 ms, 1 % deadband |
| Knob ends | 150 mV reads 0 %, 3000 mV reads 100 %. The ADC saturates near 3.1 V, so the last few percent of travel read as 100 %: expected. |
| Screen brightness from the knob | step 2 + round(14 × knob), so 2 to 16 |
| LED brightness | colour scale 0.25 × knob², so the knob's minimum turns the LEDs off. While the knob is not in use, the demo runs at 6.25 % (knob at half). |
| LED output | SPI on GPIO11 (data) and GPIO12 (clock) at 1 MHz, 10 LEDs, APA102 order blue-green-red |
| LEDs when not in the demo | an all-off frame every 500 ms, so a strip plugged in later goes dark |

### Test 1: the knob, strip not plugged in

1. Wire everything except the strip's four leads. The UGREEN pigtail may stay unplugged for this test.
2. Upload the LILYGO sketch, join the display's Wi-Fi and open Settings on the phone.
3. **Shift light bench test → Knob** shows the reading, for example `48 % · 1520 mV · screen 9`. Turn the knob: the numbers follow within about 2 s (the Settings page polls every 1.5 s). Fully counter-clockwise reads 0 % near 0 mV; fully clockwise reads 100 % near 3100 to 3300 mV.
4. Press **Use knob**. The LCD now follows the knob, from dim (step 2) to full (16), and the brightness slider shows "Knob sets it". Press **Use the slider** to give brightness back to the slider.

If the reading jumps around with nothing touched, the OUT wire, the 1 kΩ or the column 29 connection is loose. If it stays near 0 mV, check the module's VCC on the 3.3 V rail.

### Test 2: the LEDs

1. Unplug the UGREEN pigtail. Connect the strip's four leads. Plug the pigtail in last.
2. In Settings press **Run LED demo**. The LEDs row shows the current step and the LED scale.
3. Check each step against the strip:

| Step | Shown on the phone | What the strip should do |
|---|---|---|
| 1 | chase | one white LED walks from the wire end to the far end (3 s) |
| 2 | red | all red (1.5 s) |
| 3 | green | all green |
| 4 | blue | all blue |
| 5 | sweep | fills from the wire end: green, then yellow, then red (3 s) |
| 6 | flash | all red, flashing fast (1 s) |
| 7 | rainbow | moving rainbow (4 s) |
| 8 | off | dark for 1 s, then the demo starts again |

4. With **Use knob** on, the knob changes the LED brightness while the demo runs.
5. Press **LEDs off** to stop.

If red, green and blue come out in the wrong colours, the strip uses another colour order: note which colour shows for each step. If nothing lights, check OE on 3.3 V, the 5 V on the strip, and that DI and CI are not swapped.
