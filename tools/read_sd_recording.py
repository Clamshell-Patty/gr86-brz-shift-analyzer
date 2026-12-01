"""Summarize a Waveshare SD recording offline, retaining evidence from interrupted runs."""
import argparse
import json
import math
from pathlib import Path

if __package__:
    from .capture_usb import Summary, decode_packet
else:
    from capture_usb import Summary, decode_packet


COUNTERS = ("radio_queue_drops", "radio_sequence_gaps", "bad_radio_packets",
            "sd_packet_drops", "sd_imu_drops", "sd_flag_drops", "accepted_flags")


def unsigned(value, bits):
    result = int(value)
    if not 0 <= result < 1 << bits:
        raise ValueError("unsigned field out of range")
    return result


def numbers(fields):
    values = [float(value) for value in fields]
    if not all(map(math.isfinite, values)):
        raise ValueError("nonfinite measurement")
    return values


def summarize(path):
    radio = Summary()
    flags = []
    start = stop = last_imu = first_imu = None
    source = imu_available = bias = counters = initial_counters = None
    mount_gravity = None
    max_gateway_age = None
    last = imu_count = max_gap = errors = 0
    with Path(path).open("rb") as src:
        header = src.readline(100).rstrip(b"\r\n").split(b",")
        if len(header) != 3 or header[0] != b"ZD8REC" or header[1] not in (b"1", b"2"):
            raise ValueError("unrecognized SD recording header")
        while line := src.readline(551):
            if len(line) > 550:
                while line and not line.endswith(b"\n"):
                    line = src.readline(8192)
                errors += 1
                continue
            try:
                if not line.endswith(b"\n") or stop is not None:
                    raise ValueError("partial, oversize or trailing record")
                kind, raw_time, *fields = line.strip().decode("ascii").split(",")
                stamp = unsigned(raw_time, 64)
                if kind == "START":
                    if start is not None or len(fields) != (10 if header[1] == b"2" else 6) or fields[0] not in ("simulator", "vehicle"):
                        raise ValueError("invalid start")
                    imu_available = bool(unsigned(fields[1], 1))
                    calibrated = unsigned(fields[2], 1)
                    values = numbers(fields[3:6])
                    if header[1] == b"2":
                        available = unsigned(fields[6], 1)
                        gravity = numbers(fields[7:])
                        if available and not 0.799 <= math.hypot(*gravity) <= 1.201:
                            raise ValueError("invalid level reference")
                        mount_gravity = gravity if available else None
                    start, source, bias = stamp, fields[0], values if calibrated else None
                elif start is None or stamp < start:
                    raise ValueError("record before start")
                elif kind == "P" and len(fields) == 1:
                    packet = decode_packet(bytes.fromhex(fields[0]))
                    radio.add(packet)
                    for frame in packet["frames"]:
                        age = (packet["uptime_ms"] - frame["source_ms"]) & 0xffffffff
                        if age < 0x80000000 and (max_gateway_age is None or age > max_gateway_age):
                            max_gateway_age = age
                elif kind == "I" and len(fields) == 6:
                    numbers(fields)
                    if last_imu is not None:
                        if stamp <= last_imu:
                            raise ValueError("IMU clock moved backwards")
                        max_gap = max(max_gap, stamp - last_imu)
                    else:
                        first_imu = stamp
                    imu_count += 1
                    last_imu = stamp
                elif kind == "E" and len(fields) == 1:
                    flag = unsigned(fields[0], 32)
                    if flag == 0 or (flags and flag <= flags[-1]["number"]):
                        raise ValueError("invalid flag number")
                    flags.append({"number": flag, "seconds_since_start": (stamp - start) / 1e6})
                elif kind in ("H", "STOP") and len(fields) == len(COUNTERS):
                    counts = dict(zip(COUNTERS, (unsigned(v, 32) for v in fields)))
                    if kind == "H" and stamp == start and initial_counters is None:
                        initial_counters = counts
                    if kind == "STOP":
                        if stamp < last:
                            raise ValueError("stop precedes samples")
                        stop = stamp
                    counters = counts
                else:
                    raise ValueError("unknown record")
                last = max(last, stamp)
            except (ValueError, OverflowError):
                errors += 1
    report = radio.report()
    report["sequence_gaps_in_file"] = report.pop("sequence_gaps_at_pc")
    radio_change = {name: (counters[name] - initial_counters[name]) & 0xffffffff
                    for name in COUNTERS[:3]} if initial_counters is not None else None
    return {"firmware": header[2].decode("ascii"), "source": source,
            "stop_present": stop is not None, "malformed_records": errors,
            "duration_observed_s": (last - start) / 1e6 if start is not None else None,
            "imu_initialized": imu_available, "gyro_bias_dps": bias, "mount_gravity_g": mount_gravity, "imu_samples": imu_count,
            "imu_mean_hz": round((imu_count - 1) * 1e6 / (last_imu - first_imu), 2) if imu_count > 1 else None,
            "imu_max_gap_ms": max_gap / 1000 if imu_count > 1 else None,
            "events": flags, "last_receiver_counters": counters, "radio_errors_during_recording": radio_change,
            "max_frame_age_at_gateway_ms": max_gateway_age, "radio": report}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recording", type=Path)
    args = parser.parse_args()
    try:
        report = summarize(args.recording)
    except (OSError, ValueError) as exc:
        parser.exit(2, f"{exc}\n")
    print(json.dumps(report, indent=2))
    return 0 if report["stop_present"] and not report["malformed_records"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
