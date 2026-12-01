# Safety

This project connects electronics to a car's CAN bus. A device that transmits on that bus can interfere
with brakes, stability control, steering assist and the engine. The design rule is simple: **the vehicle
gateway is receive-only, enforced in hardware and in software.**

## Rules for the vehicle gateway

- The MrDIY shield's switch must be in **R** before connecting to the car. In R the CAN transceiver's driver
  is off. Software is not a substitute for this switch.
- The shield's optional 120 Ω termination (`CAN 120` jumper) stays **open**.
- The ESP32 CAN controller runs in `TWAI_MODE_LISTEN_ONLY` with `tx_queue_len = 0`.
- Gateway source must never call `twai_transmit` or `twai_transmit_v2`, use `TWAI_MODE_NORMAL` or
  `TWAI_MODE_NO_ACK`, use a nonzero transmit queue, or send OBD request `0x7DF`.
  `python tools/check_passive_can.py` checks for these. It is one safety layer, not proof.
- No OBD/UDS requests, diagnostic sessions, coding, flashing or configuration changes, ever.
- Connect only through the plug-in adapter. Do not cut or splice factory wiring.
- An unprovisioned gateway (no key file) keeps CAN off.

## The simulator

`simulator/` is **LAB ONLY**. It sends fake telemetry over the radio for desk testing. Any CAN-transmitting
test equipment must be physically isolated from a car. Never connect a simulator or a bench CAN source to
the adapter or the car's wiring.

## Working on the car

- Test on the bench first, then parked, before any drive.
- Power down before changing wiring or switch positions.
- Do not troubleshoot or touch a display while driving. Moving tests need a separate driver; a passenger
  operates the recorder.
- Mount displays away from airbags, controls and your view of the road, and secure cables.

## Data is an estimate

Decoded values come from reverse engineering. None is verified against calibrated instruments. Never rely
on them for safety-critical decisions. Displays show `--` rather than zero when data is missing or stale.

## Your keys and recordings

- `broadcast_local.h` and `vehicle_source_local.h` contain your radio key and board identities. Never
  commit or share them, or firmware binaries built with them.
- Raw recordings contain your car's CAN traffic and timing. Keep them in `recordings/` (ignored by git).
