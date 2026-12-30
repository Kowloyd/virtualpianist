#!/usr/bin/env python3
"""Builds resources/piano from the Salamander Grand Piano V3 (Alexander Holm, CC BY 3.0).

Usage: prepare_piano.py <SalamanderGrandPiano checkout> <output folder>
Needs numpy and ffmpeg. Source: https://github.com/sfzinstruments/SalamanderGrandPiano

Changes made to the recordings: five of sixteen layers kept, silence before the attack removed, ends
shortened and faded, converted to 16 bit. Levels are not changed; the correction that evens out neighbouring
notes is stored in piano.json. The piano's own stretched tuning is kept.
"""
import json
import pathlib
import subprocess
import sys

import numpy as np

RATE = 48000
LAYERS = [(2, 16), (5, 40), (8, 64), (12, 96), (16, 127)]  # Recorded layer, MIDI velocity it stands for.
NAMES = {0: "C", 3: "Ds", 6: "Fs", 9: "A"}
rng = np.random.default_rng(1)


def decode(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-f", "f32le", "-ac", "2", "-ar", str(RATE), "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, "<f4").reshape(-1, 2).astype(np.float64)


def encode(path, x):
    dither = (rng.random(x.shape) - rng.random(x.shape)) / 32768
    pcm = np.clip(np.round((x + dither) * 32767), -32768, 32767).astype("<i2")
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", "2", "-i", "-", "-compression_level", "12", "-map_metadata", "-1", "-fflags", "+bitexact", str(path)],
                   input=pcm.tobytes(), check=True)


def trim(x, seconds, fade_from=0.55):
    level = np.abs(x).max(1)
    onset = int(np.flatnonzero(level > 0.1 * level.max())[0])
    x = x[max(0, onset - 96):][: int(seconds * RATE)].copy()
    x[:48] *= np.linspace(0, 1, 48)[:, None]
    n = len(x)
    start = int(n * fade_from)
    x[start:] *= (0.5 + 0.5 * np.cos(np.linspace(0, np.pi, n - start)))[:, None]
    return x


def main(source, out):
    source, out = pathlib.Path(source) / "Samples", pathlib.Path(out)
    (out / "samples").mkdir(parents=True, exist_ok=True)
    keys = list(range(21, 109, 3))
    level, bright = np.zeros((len(keys), len(LAYERS))), np.zeros((len(keys), len(LAYERS)))
    files = {}
    for i, key in enumerate(keys):
        original = NAMES[key % 12].replace("s", "#") + str(key // 12 - 1)
        for j, (layer, _) in enumerate(LAYERS):
            x = trim(decode(source / f"{original}v{layer}.flac"), 12.0 if key < 48 else 10.0 if key < 72 else 7.0)
            head = x[96:96 + 14400]
            level[i, j] = 10 * np.log10((head**2).mean())
            power = np.abs(np.fft.rfft(head.sum(1))) ** 2
            freq = np.fft.rfftfreq(len(head), 1 / RATE)
            split = max(2000.0, 3.0 * 440.0 * 2 ** ((key - 69) / 12))  # The same split as SampledPiano::noteOn.
            bright[i, j] = 10 * np.log10(power[freq > split].sum() / power[freq <= split].sum())
            files[i, j] = f"{NAMES[key % 12]}{key // 12 - 1}_{layer:02d}.flac"
            encode(out / "samples" / files[i, j], x)
    # What each layer should sound like, smoothed along the keyboard so no key sticks out.
    position = np.linspace(-1, 1, len(keys))
    smooth = lambda table: np.stack([np.polyval(np.polyfit(position, table[:, j], 4), position) for j in range(len(LAYERS))], 1)
    target, target_bright = np.maximum.accumulate(smooth(level), 1), np.maximum.accumulate(smooth(bright), 1)
    manifest = {
        "format": "va-piano", "version": 1, "name": "Concert Grand (Yamaha C5)",
        "credit": "Salamander Grand Piano V3 by Alexander Holm, CC BY 3.0, shortened and converted to 16 bit",
        "velocities": [v for _, v in LAYERS],
        "notes": [{"key": key, "layers": [
            {"file": files[i, j], "level": round(level[i, j], 2), "target": round(target[i, j], 2), "bright": round(bright[i, j], 2), "targetBright": round(target_bright[i, j], 2)}
            for j in range(len(LAYERS))]} for i, key in enumerate(keys)],
        "releases": [], "pedalDown": [], "pedalUp": [],
    }
    for n in range(1, 89):
        name = f"release_{n:02d}.flac"
        encode(out / "samples" / name, trim(decode(source / f"rel{n}.flac"), 0.6))
        manifest["releases"].append(name)
    for kind, short in (("pedalDown", "pedalD"), ("pedalUp", "pedalU")):
        for n in (1, 2):
            name = f"{short}{n}.flac"
            encode(out / "samples" / name, trim(decode(source / f"{short}{n}.flac"), 2.0))
            manifest[kind].append(name)
    (out / "piano.json").write_text(json.dumps(manifest, indent=1))


if __name__ == "__main__":
    main(*sys.argv[1:3])
