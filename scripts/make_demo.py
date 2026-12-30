#!/usr/bin/env python3
"""Writes resources/demo/evening_waltz.mid: a short original piece for trying the application."""
import pathlib
import struct

PPQ = 480
BAR = 3 * PPQ
# One entry per bar: bass note, two chord notes, melody as (pitch, quarter-note length).
BARS = [
    (45, (60, 64), [(76, 2), (74, 1)]), (50, (57, 65), [(77, 3)]),
    (43, (59, 65), [(74, 2), (72, 1)]), (48, (55, 64), [(76, 3)]),
    (41, (57, 60), [(72, 1), (74, 1), (76, 1)]), (47, (57, 62), [(74, 2), (71, 1)]),
    (40, (56, 62), [(68, 1), (71, 1), (74, 1)]), (45, (57, 60), [(72, 3)]),
    (45, (60, 64), [(76, 2), (81, 1)]), (50, (57, 65), [(81, 1.5), (79, 0.5), (77, 1)]),
    (43, (59, 65), [(79, 2), (77, 1)]), (48, (55, 64), [(76, 3)]),
    (50, (57, 65), [(77, 1), (76, 1), (74, 1)]), (45, (57, 60), [(76, 2), (72, 1)]),
    (40, (56, 62), [(71, 1), (74, 1), (71, 1)]), (45, (57, 64), [(69, 3)]),
]


def var(n):
    out = [n & 0x7F]
    while n > 0x7F:
        n >>= 7
        out.insert(0, (n & 0x7F) | 0x80)
    return bytes(out)


def track(events, name):
    data, last = b"", 0
    for tick, _, payload in sorted([(0, 0, b"\xff\x03" + var(len(name)) + name.encode())] + events, key=lambda e: e[:2]):
        data += var(tick - last) + payload
        last = tick
    data += b"\x00\xff\x2f\x00"
    return b"MTrk" + struct.pack(">I", len(data)) + data


def note(events, start, length, pitch, velocity):
    events.append((int(start), 2, bytes([0x90, pitch, velocity])))
    events.append((int(start + length), 0, bytes([0x80, pitch, 64])))


right, left = [], []
for i, (bass, chord, melody) in enumerate(BARS):
    at = i * BAR
    left += [(at + 30, 1, bytes([0xB0, 64, 127])), (at + BAR, 1, bytes([0xB0, 64, 0]))]
    note(left, at, PPQ * 0.95, bass, 58)
    for beat in (1, 2):
        for p in chord:
            note(left, at + beat * PPQ, PPQ * 0.6, p, 42)
    position = at
    for pitch, quarters in melody:
        note(right, position, quarters * PPQ * 0.96, pitch, 74)
        position += quarters * PPQ

tempo = 60_000_000 // 108
conductor = [(0, 0, b"\xff\x51\x03" + tempo.to_bytes(3, "big")), (0, 0, b"\xff\x58\x04\x03\x02\x18\x08"), (0, 0, b"\xff\x59\x02\x00\x01")]
target = pathlib.Path(__file__).resolve().parent.parent / "resources/demo/evening_waltz.mid"
target.write_bytes(b"MThd" + struct.pack(">IHHH", 6, 1, 3, PPQ) + track(conductor, "Evening Waltz") + track(right, "Right hand") + track(left, "Left hand"))
print(f"Wrote {target}")
