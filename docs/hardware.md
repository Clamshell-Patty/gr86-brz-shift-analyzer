# Hardware

Everything here is an ordinary retail product. Names are given in full so you can find them from any seller.
Check each seller's listing against the name and version before buying.

## What this project uses

| Role | Product | Notes |
|---|---|---|
| Vehicle access | **Ansix Auto 2022+ BRZ/GR86 CANbus adapter** | Plugs in behind the glovebox and gives an OBD-shaped CAN tee. This is the only connection to the car. [ansixauto.com](https://ansixauto.com/2022-brz-gr86-canbus-adapter/) |
| Gateway board | **ESP32 DevKit V1 (ESP-WROOM-32), CH340C, USB-C**, 30-pin | Runs the receive-only gateway. Some USB-C cables did not work for uploads; try another cable if the port does not appear. |
| CAN interface | **MrDIY ESP32 CAN Bus Shield v1.3** | CAN RX on GPIO4, TX on GPIO5, loopback control on GPIO33, green LED GPIO26, blue LED GPIO27. Has a physical **R / RW** switch and an optional 120 Ω `CAN 120` solder jumper. OBD-shaped plug: pin 6 CAN-H, 14 CAN-L, 16 +12 V, 4 ground. [store.mrdiy.ca](https://store.mrdiy.ca/p/esp32-can-bus-shield/) |
| Phone dashboard and Alcy1 shift game | **LILYGO T-Display-S3**, ESP32-S3, 1.9-inch ST7789 LCD, 170 × 320 | Receives the gateway over ESP-NOW and serves the phone dashboard over its own Wi-Fi. [LILYGO T-Display-S3 on GitHub](https://github.com/Xinyuan-LilyGO/T-Display-S3) |
| Touch dashboard and SD recorder | **Waveshare ESP32-S3-Touch-AMOLED-1.8**, V2, 368 × 448 AMOLED | CO5300 panel, CST820 touch, IMU, speaker, microSD slot, 16 MB flash, 8 MB PSRAM. [Waveshare docs](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.8) |
| Recording | microSD card in the Waveshare | Raw packets, board IMU and touch flags, one file per run. |

You can run with only the gateway and one display. The LILYGO and Waveshare are independent receivers.

## Gateway switch and termination (do this first)

- Set the shield's switch to **R** before connecting to the car. In R the transceiver driver is off and
  only the receiver works. This is the hardware guarantee that nothing is sent onto the bus.
- Leave the `CAN 120` termination jumper **open**. The car's bus is already terminated.
- Power down before changing wiring or the switch.

The firmware also configures the ESP32 CAN controller as listen-only with no transmit queue, and
`tools/check_passive_can.py` checks the gateway source for any transmit call. Software is not a substitute
for the R switch.

## Shift light

An APA102 LED shift light driven by the LILYGO, with one knob for the LED and LCD brightness. The circuit,
wiring drawing and test steps are in [electronics/shift-light](../electronics/shift-light/).

### Bench test (built, 10 LEDs on a breadboard)

| Part | Product or value |
|---|---|
| Display and controller | **LILYGO T-Display-S3** (the same board as the phone dashboard), on its own USB-C |
| Level translator | **SparkFun Voltage-Level Translator Breakout - TXB0104** (3.3 V to 5 V, 7 pins a side, rows 0.4 in apart) |
| Brightness knob | 20 kΩ potentiometer module with GND, VCC and OUT pins |
| LEDs | **TOPXCDZ APA102 addressable LED strip**, 5 V, 144 LEDs/m, cut to 10 LEDs |
| LED power lead | **Maixbomr USB-C male to 2-pin bare wire cable**, 20 AWG, 5 V / 5 A |
| LED power | **UGREEN CD293 car charger**, dedicated USB-C2 port (5 V / 3 A) |
| Resistors | 2 × 68 Ω (75 Ω also works) in the data and clock lines, 1 × 1 kΩ for the knob filter |
| Capacitors | 3 × 100 nF ceramic (marked 104), 1 × 100 µF electrolytic, 25 V or higher |
| Fuse | 3 A in an inline holder on the LED (+) lead |
| Other | Full-size breadboard, jumper wires, a multimeter |

### In-car version (planned, 40 LEDs, not built)

| Part | Product |
|---|---|
| LED strip | **TOPXCDZ APA102 addressable LED strip**, 5 V, 144 LEDs/m, 1 m, black PCB, IP65 |
| LED power lead | **Maixbomr USB-C male to 2-pin bare wire cable**, 20 AWG, 5 V / 5 A |
| LED power | **UGREEN CD293 car charger**; its dedicated USB-C2 port is rated 5 V / 3 A |
| Display power | The car's factory USB port powers the LILYGO separately |

Full-white current, voltage drop and brightness still need measuring before use in the car.

## Lab only

| Part | Use |
|---|---|
| A second LILYGO T-Display-S3 (or the same one, reflashed) | Runs the **LAB ONLY** gateway simulator, which sends fake telemetry over ESP-NOW so displays can be tested at a desk. |
| OBD-II simulator | Bench CAN source. Never connect a CAN-transmitting device or sketch to the car. |
