# LILYGO phone dashboard, Alcy2 and Alcy1

The LILYGO T-Display-S3 sketch (`firmware/lilygo_display/ZD8_LILYGO_Display`) does three things:

- shows **Alcy2** (the anime gauge, start page), the **Tach** (RS-style gauge), Overview and Gear pages on its own 1.9-inch screen;
- runs its own Wi-Fi network and serves a **phone cluster** (Overview, Tach, Alcy1, Readings, Logger, with a menu for the settings), live APA102 shift light configuration (`/leds`) and the older tabbed dashboard;
- accepts a recorded drive over USB so you can test everything at a desk.

Phone Overview and Readings, portrait and landscape (v0.4.7; the Overview shots use test values):

| Overview, portrait | Readings, portrait |
|---|---|
| ![Overview portrait](../images/phone-overview.png) | ![Readings portrait](../images/phone-readings.png) |

![Overview landscape](../images/phone-landscape.png)

![Readings landscape](../images/phone-readings-landscape.png)

| LCD pages | Alcy2 (LCD start page) | Alcy1 shift game |
|---|---|---|
| ![LCD pages](../images/lilygo-lcd-pages.png) | ![Alcy2](../images/alcy2-lcd.png) | ![Alcy1](../images/alcy1-lcd.png) |

## Connect a phone

1. Tap **BOOT (GPIO0)** on the LILYGO. It shows its Wi-Fi name, a 16-character password and the address.
   The password is random per board and stored on it.
2. Join that network on the phone. If the phone warns there is no internet, stay connected.
3. Open **http://192.168.4.1**. Tap BOOT again to close the join screen.

## Cluster (http://192.168.4.1)

The cluster is landscape first and has no top bar. Tap the **left third** of the screen for the next page:
Overview, Tach, Alcy1, Readings, Logger, then Overview again. Tap the **right third** for the menu: **Return**,
**Full screen** (Android browsers; hidden on the iPhone, where Safari has no full screen for a page),
HUD mirror, LED settings (`/leds`) and the display settings. The display pushes each new reading to the phone as soon as it arrives;
if the push connection drops, the page falls back to asking about ten times a second. The **Logger** page streams
accepted gateway packets over `/logws` into IndexedDB so you can save a `.ZD8` recording from your phone.
After uploading new firmware, reload the page on the phone.

## Tabbed dashboard (http://192.168.4.1/remote)

The older dashboard with tabs is still there:

- **Tach:** the RS-style gauge from [tools/rs_gauge](../../tools/rs_gauge/), drawn as SVG on the phone
  and fed by the display. It plays the Welcome when opened. See that folder for what each part does.
- **Overview:** continuous 0–8,000 rpm bar (red from 7,250), RPM, gear, speed, estimated fuel, oil and
  coolant, clutch, brake and throttle. The gear stays blank in neutral and between gears, so it does not
  flash N or -- on every shift.
- **Alcy1:** the display's shift game screen, drawn on the phone as large as it fits. The display does the
  scoring; the phone asks for its state about ten times a second. Turn the phone sideways for the largest view.
- **HUD mirror:** the button beside the tabs flips the Overview tiles and the Alcy1 screen left to right so the reflection in
  the windshield reads normally. Lay the phone flat with its top edge toward you. The phone remembers it. A windshield without a HUD layer shows a faint
  double image (one reflection from each glass surface).
- **Readings:** every decoded value with its CAN ID and age, plus a **Raw CAN frames** list showing the
  latest payload of each ID seen. Useful for exploring the bus yourself.
- **Settings:** choose what the LCD shows (Tach, Overview, Gear or Alcy1) and set the backlight (16 steps).
  **Shift light bench test** shows the knob reading, lets the knob set the brightness (**Use knob**) and runs
  the LED demo. See the [shift light breadboard test](../../electronics/shift-light/README.md).

## Replay a recording over USB (no car needed)

1. Upload the sketch, then close Serial Monitor so the port is free.
2. On Windows run `tools/gateway_simulator.cmd`, choose **Recorded drive over USB**, pick a `.ZD8` file
   recorded by the Waveshare dashboard, select the LILYGO's port and click **Play recording**.
3. The phone shows **Bench**. Telemetry follows the recording's own clock.
4. To skip ahead, use the slider under **Play recording**. Orange marks are gear changes. Set it before
   playing to pick the start, or drag it while playing, or use **-10 s**, **+10 s**, **Previous shift** and
   **Next shift** (jumps land 3 s before the shift). Each jump starts a fresh USB session on the display,
   so the Alcy1 score starts again.

Hold **GPIO14** for one second to switch between live gateway reception and the built-in demo. In demo mode
BOOT steps through the built-in scenarios. While receiving live gateway data with cruise main off, the
cruise stalk also controls the display: **up** cycles saved shift light presets, **down** cycles LCD pages,
and a **2 s pull** restarts the display with preset 1.

## Alcy2 and Alcy1 scoring in short

Alcy1 finds the destination gear when RPM locks to a new ratio, and grades the RPM gap just before the
clutch forced the engine onto that gear. A late gear report cannot hide a missed blip. Results are PERFECT, GREAT, GOOD or MISS; OVER-REV warns when
the downshift target is above 7,000 rpm, and NO SCORE means the data could not support a grade. See
[shift and clutch timing](../analysis/shift-and-clutch-timing.md) for the measurements behind it.

The same scorer runs offline in `tools/alcy1-shift-game.html` and `tools/clutch-club.html`. The Alcy2 sprites, asset packer and browser preview are in [tools/alcy2](../../tools/alcy2/).
