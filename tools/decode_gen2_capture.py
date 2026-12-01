"""Offline exploratory Gen2 decode. No serial access or firmware integration.

Equations: https://github.com/timurrrr/ft86/blob/main/can_bus/gen2.md
Cross-check: https://github.com/timurrrr/RaceChronoDiyBleDevice/blob/master/can_db/ft86_gen2.md
Reviewed 2026-11-14. Values are hypotheses, not validated vehicle signals.
"""
import argparse
import collections
import csv
import json
from pathlib import Path

try:
    from .capture_usb import decode_packet
except ImportError:
    from capture_usb import decode_packet


def decode_signals(frame):
    """Return candidate values; require standard data frames with eight bytes."""
    if frame['extended'] or frame['remote'] or frame['dlc'] != 8:
        return {}
    b = bytes.fromhex(frame['data'])
    if len(b) != 8:
        return {}
    bits = int.from_bytes(b, 'little')
    signed = lambda start, length: int.from_bytes(b[start:start+length], 'little', signed=True)
    ident = int(frame['id'], 16)
    if ident == 0x040:
        return dict(rpm=(bits >> 16) & 0x3fff, neutral=bool(b[3] & 128), accelerator_pct=b[4]/2.55)
    if ident == 0x041:
        return dict(ac_clutch=bool(b[7] & 2))
    if ident == 0x138:
        return dict(steering_deg=signed(2, 2)*-0.1, yaw_deg_s=signed(4, 2)*-0.2725)
    if ident == 0x139:
        return dict(speed_source_units=((bits >> 16) & 8191)*0.015694,
                    brake_switch=bool(b[4] & 4), brake_pressure_candidate_kpa=b[5]*128)
    if ident == 0x143:
        return dict(speed_alternate_source_units=((bits >> 24) & 16383)*0.015694)
    if ident == 0x13b:
        return dict(lateral_source_units=signed(6, 1)*0.2, longitudinal_source_units=signed(7, 1)*-0.1)
    if ident == 0x228:
        return dict(reverse=bool(b[2] & 1))
    if ident == 0x241:
        return dict(clutch_candidate_pct=(b[5] & 128)/1.28, gear_candidate=(bits >> 35) & 7)
    if ident == 0x345:
        return dict(oil_c=b[3]-40, coolant_c=b[4]-40)
    if ident == 0x390:
        return dict(air_c=b[4]/2-40)
    if ident == 0x393:
        return dict(fuel_candidate_pct=100-((bits >> 32) & 1023)/10.23)
    if ident == 0x6e2:
        # No market/unit inference. FE/FF shifted values are unavailable, not pressure.
        return {f'tpms_{wheel}_raw': None if b[i] >> 1 >= 126 else b[i]
                for i, wheel in enumerate(('fl', 'fr', 'rl', 'rr'), 3)}
    return {}


def analyze(folder):
    values = collections.defaultdict(list)
    ids = collections.defaultdict(list)
    rows = []
    buffer = ''
    seen = set()
    for raw in (folder/'arrival-chunks.jsonl').read_text(encoding='utf-8-sig').splitlines():
        chunk = json.loads(raw)
        buffer += chunk['text']
        while '\n' in buffer:
            line, buffer = buffer.split('\n', 1)
            if chunk['elapsed_ms'] < 2000 or not line.startswith('P '):
                continue
            packet = decode_packet(bytes.fromhex(line[2:]))
            key = (packet['session'], packet['sequence'])
            if key in seen:
                continue
            seen.add(key)
            for frame in packet['frames']:
                ids[frame['id']].append(frame['source_ms'])
                age = (packet['uptime_ms'] - frame['source_ms']) & 0xffffffff
                for name, value in decode_signals(frame).items():
                    values[name].append(value)
                    rows.append((packet['session'], packet['sequence'], frame['source_ms'], age,
                                 frame['id'], name, value, 'unavailable' if value is None else 'unvalidated_candidate'))
    result = {'capture': folder.name, 'source': __doc__, 'confidence': 'unvalidated candidates',
              'limitations': 'First 2 seconds excluded; source age is at packet creation, not live freshness. '
                             'No independent sensor comparison; units unspecified where sources omit them.',
              'signals': {}, 'ids': {}}
    for name, samples in values.items():
        valid = [v for v in samples if v is not None]
        result['signals'][name] = dict(samples=len(samples), unavailable=len(samples)-len(valid),
                                      minimum=min(valid) if valid else None, maximum=max(valid) if valid else None)
    for ident, stamps in ids.items():
        span = (stamps[-1]-stamps[0]) & 0xffffffff
        result['ids'][ident] = dict(frames=len(stamps), hz=(len(stamps)-1)*1000/span if span else None)
    with (folder/'decoded-candidates.csv').open('w', newline='', encoding='utf-8') as out:
        writer = csv.writer(out)
        writer.writerow(('session', 'sequence', 'source_ms', 'source_age_ms', 'can_id', 'signal', 'value', 'validity'))
        writer.writerows(rows)
    (folder/'decoded-summary.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    args = parser.parse_args()
    print(json.dumps(analyze(args.capture)['signals'], indent=2))
