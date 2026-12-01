# Waveshare touch dashboard and SD recorder

The Waveshare ESP32-S3-Touch-AMOLED-1.8 sketch (`firmware/waveshare_dashboard/ZD8_Waveshare_Dashboard`)
is a swipeable touch dashboard with a microSD recorder. It ships silent; you can add your own voice
clips (see the [setup guide](arduino-setup.md)).

![Waveshare pages, desktop render with test values](../images/waveshare-pages.png)

Pages: Overview, Gear, Track (temperatures, fuel, pedals), G-force, Attitude, Controls, Readings and
Recorder. Settings cover brightness, start page, voice-callout thresholds, used only if you add clips (defaults: downshift 1,700 rpm,
upshift 3,500 rpm, 7,200 rpm warning), the data source (vehicle gateway or LAB ONLY simulator), parked mount
level and touch alignment.

## Recording

1. With the board off, insert a FAT32 microSD card.
2. Swipe to **Recorder** and tap **Start Record**. Wait for **RECORDING** and check **LIVE** and **IMU LIVE**.
3. A passenger can tap **Add Event (flag)** to mark something (a bump, a missed shift). Never operate the
   screen while driving.
4. Tap **Stop Record** and wait for **SAVED** before switching off.
5. Read a file on the PC: `python tools/read_sd_recording.py path/to/R1234567.ZD8`

Each run is a plain-text `Rxxxxxxx.ZD8` file. Lines carry microsecond timestamps: `START`, `P` (every
authenticated gateway packet with its CAN frames), `I` (board accelerometer and gyro) and flags.

**Your recordings are yours.** They contain your car's raw CAN data and timing. Keep them in the
`recordings/` folder, which git ignores, and do not post raw files publicly.

## Mounting for dynamics work

- Mount rigidly, clear of airbags, visibility and controls. Note which edge faces forward.
- Record 20–30 s parked on level ground at the start and end of each session; tap **Set parked level** in
  Settings → Mount / gyro while parked.
- Useful first session: a few smooth straight-line accelerations and stops, then broad steady left and
  right turns at an easy speed, on a suitable open course with a separate driver.

## Tools that read recordings

| Tool | What it does |
|---|---|
| `tools/read_sd_recording.py` | Checks a file and summarises frames, IMU rate, gaps and flags. |
| `tools/build-can-replay.cjs` + `tools/can-replay.html` | Builds a self-contained offline replay page from a folder of your recordings. Keep the output private. |
| `tools/build-clutch-club-track.cjs` | Turns your drives into a playable Clutch Club track in `recordings/clutch-club/`. |
| `tools/gateway_simulator.cmd` | Windows panel: plays a recording into the LILYGO over USB, or drives the LAB ONLY radio simulator. |
