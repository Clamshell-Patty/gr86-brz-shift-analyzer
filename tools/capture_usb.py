"""Read-only USB capture for the T-Display-S3. Raw captures stay in recordings/ (not committed)."""
import argparse
from collections import Counter
from datetime import datetime, timezone
import json
from pathlib import Path
import struct
import time
import zlib

HEALTH_NAMES = ("received", "rejected", "driver_missed", "driver_overrun", "bus_errors",
                "capture_drops", "send_enqueue_failures", "send_callback_failures", "last_source_ms", "driver_state")

def decode_packet(data):
    n = len(data)
    if n < 68 or n > 248:
        raise ValueError("packet length")
    magic, version, flags, count, reserved, session, sequence, uptime = struct.unpack_from("<4sBBBBQII", data)
    if magic != b"Z8C1" or version != 1 or flags & ~3 or count > 9 or reserved or n != 68 + 20 * count:
        raise ValueError("header")
    if zlib.crc32(data[:-4]) != struct.unpack_from("<I", data, n - 4)[0]:
        raise ValueError("CRC")
    health = dict(zip(HEALTH_NAMES, struct.unpack_from("<10I", data, 24)))
    frames = []
    for i in range(count):
        stamp, identifier, dlc, fmt, payload, reserved = struct.unpack_from("<IIBB8sH", data, 64 + 20 * i)
        if dlc > 8 or fmt & ~3 or reserved or identifier > (0x1fffffff if fmt & 1 else 0x7ff):
            raise ValueError("frame")
        if any(payload[0 if fmt & 2 else dlc:]):
            raise ValueError("padding / remote payload")
        frames.append({"source_ms": stamp, "id": f"{identifier:08x}" if fmt & 1 else f"{identifier:03x}",
                       "extended": bool(fmt & 1), "remote": bool(fmt & 2), "dlc": dlc,
                       "data": "" if fmt & 2 else payload[:dlc].hex()})
    return {"session": f"{session:016x}", "sequence": sequence, "uptime_ms": uptime,
            "can_ready": bool(flags & 1), "source_seen": bool(flags & 2), "health": health, "frames": frames}

class Summary:
    def __init__(self):
        self.packets = self.frames = self.gaps = self.duplicates = self.sessions = self.id_overflow = 0
        self.session = self.sequence = None
        self.ids = Counter()
        self.latest_health = None

    def add(self, packet):
        session, sequence = packet["session"], packet["sequence"]
        if session != self.session:
            self.sessions += 1
        else:
            delta = (sequence - self.sequence) & 0xffffffff
            if not delta or delta >= 0x80000000:
                self.duplicates += 1
                return
            self.gaps += delta - 1
        self.session, self.sequence = session, sequence
        self.packets += 1
        self.frames += len(packet["frames"])
        self.latest_health = packet["health"]
        for frame in packet["frames"]:
            key = ("ext:" if frame["extended"] else "std:") + frame["id"] + (":rtr" if frame["remote"] else "")
            if key in self.ids or len(self.ids) < 4096:
                self.ids[key] += 1
            else:
                self.id_overflow += 1

    def report(self):
        return {"packets": self.packets, "frames": self.frames, "sequence_gaps_at_pc": self.gaps,
                "duplicates_or_out_of_order": self.duplicates, "gateway_sessions": self.sessions,
                "id_table_overflow": self.id_overflow, "ids": dict(sorted(self.ids.items())),
                "last_gateway_health": self.latest_health,
                "completeness": "NOT PROVEN: counters cannot detect traffic on other buses or all hardware losses"}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--port")
    parser.add_argument("--seconds", type=int, default=60)
    args = parser.parse_args()
    import serial
    from serial.tools import list_ports
    if args.list:
        for port in list_ports.comports():
            print(port.device, port.description)
        return
    if not args.port or not 1 <= args.seconds <= 3600:
        parser.error("Provide --port COMn and --seconds 1..3600.")
    root = Path(__file__).resolve().parents[1] / "recordings"
    folder = root / datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S_%fZ")
    folder.mkdir(parents=True, exist_ok=False)
    summary = Summary()
    bad_lines = overlong = 0
    receiver_status = None
    link = serial.Serial(port=None, baudrate=115200, timeout=0.2)
    link.dtr = False
    link.rts = False
    link.port = args.port
    link.open()  # No commands or vehicle-facing channel exist.
    started = time.monotonic()
    last_report = started
    buffer = bytearray()
    discarding = False
    try:
        with (folder / "capture.jsonl").open("x", encoding="utf-8") as output:
            while time.monotonic() - started < args.seconds:
                for byte in link.read(4096):
                    if discarding:
                        if byte == 10:
                            discarding = False
                        continue
                    if byte != 10:
                        buffer.append(byte)
                        if len(buffer) > 1024:
                            overlong += 1
                            buffer.clear()
                            discarding = True
                        continue
                    line = bytes(buffer).rstrip(b"\r")
                    buffer.clear()
                    try:
                        if line.startswith(b"P "):
                            packet = decode_packet(bytes.fromhex(line[2:].decode("ascii")))
                            summary.add(packet)
                            record = {"pc_elapsed_s": time.monotonic() - started, "packet": packet}
                        elif line.startswith(b"R "):
                            receiver_status = line.decode("ascii")
                            record = {"pc_elapsed_s": time.monotonic() - started, "receiver_status": receiver_status}
                        else:
                            bad_lines += 1
                            continue
                    except (ValueError, UnicodeError):
                        bad_lines += 1
                        continue
                    output.write(json.dumps(record, separators=(",", ":")) + "\n")
                now = time.monotonic()
                if now - last_report >= 5:
                    print(f"packets={summary.packets} frames={summary.frames} IDs={len(summary.ids)} gaps={summary.gaps} malformed_lines={bad_lines}", flush=True)
                    if receiver_status:
                        print(receiver_status, flush=True)
                    last_report = now
    except KeyboardInterrupt:
        pass
    finally:
        link.close()
        result = summary.report()
        result.update({"duration_s": time.monotonic() - started, "malformed_lines": bad_lines,
                       "overlong_lines": overlong, "incomplete_line_bytes": len(buffer), "last_receiver_status": receiver_status})
        (folder / "summary.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
        print(f"Saved {summary.frames} frames to {folder}")

if __name__ == "__main__":
    main()
