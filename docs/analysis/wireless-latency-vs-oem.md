# Wireless Latency vs. OEM Instrument Cluster

Measured relative display-to-display latency and long-drive packet stability for the full wireless chain:

```text
ASC CAN bus (500 kbit/s)
  -> Gateway ESP32 (receive-only)
  -> ESP-NOW broadcast (AES-128-GCM encrypted payload, ~200 pkts/s)
  -> LILYGO ESP32-S3 T-Display (Core 0 instant push, TCP_NODELAY)
  -> Wi-Fi SoftAP WebSocket (/ws)
  -> Phone browser (tested on a 2018-era Huawei P20 Lite)
```

## 1. 240 fps Relative Latency Benchmark

A stationary throttle blip (`0% -> 36% -> 0%`, idle `~830 -> 1,280 rpm`) was filmed at **240 fps** (`1 frame = 4.167 ms`, 261 frames) with the OEM 2026 BRZ digital instrument cluster, the LILYGO T-Display-S3 + 20-LED shift light bar, and the phone web dashboard side-by-side in the same frame.

**Result:** Even running on an older Android phone over two wireless hops (ESP-NOW + Wi-Fi), the phone web page rendered **faster than the OEM digital cluster** on both throttle pedal and engine RPM:

| Event | Phone Web Page | LILYGO Shift LEDs / LCD | OEM BRZ Cluster | Phone vs. OEM |
|---|---|---|---|---|
| Throttle onset (`0% -> >0%`) | `12.5–16.7 ms` (`6%`) | — | `41.7 ms` (first G-meter arc dot) | **Phone `25–29 ms` faster** (`6–7` frames) |
| Throttle peak (`36%`) | `54.2 ms` | — | `100.0–108.3 ms` | **Phone `46–54 ms` faster** (`11–13` frames) |
| Throttle release (`-> 0%`) | `125.0 ms` | — | `204.2–208.3 ms` | **Phone `79–83 ms` faster** (`19–20` frames) |
| RPM crosses `1,000 rpm` | `208.3–212.5 ms` | LEDs ON at `195.8 ms` (~`970 rpm`); LCD `241.7–245.8 ms` | `233.3–241.7 ms` | **Phone `25–29 ms` faster** (`6–7` frames) |
| RPM crosses `1,100 rpm` | `250.0 ms` | LCD `325.0 ms` | `279.2–287.5 ms` | **Phone `29–38 ms` faster** (`7–9` frames) |
| RPM peak (`~1,274–1,290`) | `383.3 ms` | LCD `400.0 ms` (`1270`), `458.3 ms` (`1290`) | `425.0–445.8 ms` | **Phone `42–63 ms` faster** (`10–15` frames) |

### Why it beats the OEM cluster

1. **Zero-wait Core 0 push path:** Incoming ESP-NOW packets wake `dataTask` on Core 0 and push immediately over WebSocket with `TCP_NODELAY` (eliminating Nagle's ~40 ms delayed-ACK stall) without waiting for Core 1's 20 Hz (`50 ms`) LCD redraw loop.
2. **50 Hz APA102 shift light LEDs:** Updated directly on Core 1 every `20 ms`, landing within `~8 ms` of the phone and `~35–40 ms` ahead of the OEM tach.
3. **No artificial gauge damping:** The phone dashboard renders raw `0x040` pedal and RPM directly, whereas the OEM cluster visibly damps both the G-meter throttle arc (`~50–80 ms` decay lag) and the segmented tachometer bar.

*Scope note:* These figures are **relative display-to-display latency** from a single stationary throttle blip (`n = 1`); absolute CAN-wire-to-glass latency (which requires an electrical bus trigger) was not measured.

## 2. 50-Minute In-Car Wireless Stability & Packet Loss

Measured end-to-end across two road drives (`49.5` minutes total, `572,540` received packets out of `577,040` transmitted at `~200 pkts/s`, `5.0 ms` median interval) while simultaneously streaming full raw-CAN logging over `/logws`:

| Drive | Duration | Received Packets | Packet Loss | Inter-Packet Gap `p50 / p95 / p99 / p99.9` | Max Gap | Share `<= 25 ms` |
|---|---|---|---|---|---|---|
| Drive 1 | `23.5 min` | `271,736` | `0.733%` | `5.0 / 8.0 / 12.0 / 21.0 ms` | `796 ms` (1 Wi-Fi stall) | **`99.94%`** |
| Drive 2 | `26.0 min` | `300,804` | `0.822%` | `5.0 / 8.0 / 13.0 / 23.0 ms` | `64 ms` (`0` gaps `> 100 ms`) | **`99.93%`** |

At `200 pkts/s`, an isolated dropped packet stretches a `5 ms` interval to `10 ms` — invisible on a 20–60 Hz display. Across nearly 50 minutes of driving, **`99.93–99.94%`** of packets arrived within `25 ms`, keeping the wireless display consistently faster than the OEM cluster.
