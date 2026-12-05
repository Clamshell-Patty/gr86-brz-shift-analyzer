# Electronics

Circuits you build yourself, with their wiring drawings and part lists. The boards that run the firmware
(gateway, LILYGO, Waveshare) are ordinary retail modules: see [hardware](../docs/hardware.md).

| Folder | What it is | State |
|---|---|---|
| [shift-light](shift-light/) | APA102 shift light driven by the LILYGO: 3.3 V to 5 V level translator, brightness knob, LED power. Breadboard wiring for 10 LEDs, chip-side pinout of the translator, step-by-step checks before power. | Built and tested on a breadboard with 10 LEDs. The 40-LED in-car version is not built yet. |

Each folder holds:

- `README.md`: parts, connections by net, checks before power and the test steps;
- the drawings (PNG or SVG);
- the script that draws the breadboard picture, so a change to the wiring changes the drawing too.
