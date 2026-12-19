"""Judge a recording of the game's sound without listening to it.

    python tools/run.py usa --env RECOMP_AUDIO_WAV=build/runs/usa.wav
    python tools/sound.py build/runs/usa.wav            one line per second
    python tools/sound.py build/runs/usa.wav --picture   and a spectrogram next to it

Loudness is in dB below full scale. "holes" are stretches of exact silence
from 2 to 100 ms inside sound, which is what a stream that runs dry leaves
behind; "clipped" counts samples at the limit. Needs numpy. A recording is
the game's sound: keep it in build/, which git ignores.
"""

import argparse
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from run import write_png  # noqa: E402


def read_wav(path):
    """Rate and samples (frames x channels). A run that was stopped leaves a
    header without lengths, so the data goes on to the end of the file."""
    data = path.read_bytes()
    at, rate, channels, bits = 12, 0, 0, 0
    while at + 8 <= len(data):
        kind, size = data[at:at + 4], struct.unpack_from("<I", data, at + 4)[0]
        if kind == b"fmt ":
            _, channels, rate, _, _, bits = struct.unpack_from("<HHIIHH", data, at + 8)
        elif kind == b"data":
            body = data[at + 8:]
            if 0 < size < len(body):
                body = body[:size]
            break
        at += 8 + size
    else:
        sys.exit(f"{path} has no sound in it")
    if bits != 16:
        sys.exit(f"{path} has {bits} bits a sample, only 16 is supported")
    frames = len(body) // (2 * channels)
    return rate, np.frombuffer(body, "<i2", frames * channels).reshape(frames, channels)


def decibels(samples):
    level = np.sqrt(np.mean(np.square(samples.astype(np.float64)))) / 32768 if samples.size else 0
    return 20 * np.log10(level) if level > 0 else -99.0


def find_holes(samples, rate):
    """Start frames of short exact silences with sound on both sides."""
    silent = np.concatenate(([0], ~samples.any(axis=1), [0])).astype(np.int8)
    edges = np.flatnonzero(np.diff(silent))
    starts, ends = edges[::2], edges[1::2]
    length = ends - starts
    inside = (starts > 0) & (ends < len(samples))
    return starts[inside & (length >= rate * 0.002) & (length <= rate * 0.1)]


def spectrogram(samples, rate, path):
    """Time to the right, 0 to 12 kHz upwards, loud is bright."""
    mono = samples.astype(np.float64).mean(axis=1)
    size, width = 1024, 1200
    step = max(1, (len(mono) - size) // width)
    columns = np.array([mono[i:i + size] for i in range(0, len(mono) - size, step)][:width])
    power = np.abs(np.fft.rfft(columns * np.hanning(size), axis=1))[:, :size * 12000 // rate]
    level = np.clip((20 * np.log10(power + 1) - 40) / 80, 0, 1)
    grey = (np.flipud(level.T) * 255).astype(np.uint8)
    write_png(path, grey.shape[1], [np.repeat(row, 3).tobytes() for row in grey])


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("recording", type=Path)
    parser.add_argument("--picture", action="store_true")
    args = parser.parse_args()

    rate, samples = read_wav(args.recording)
    holes = find_holes(samples, rate)
    print(f"{len(samples) / rate:.1f} s, {rate} Hz, {samples.shape[1]} channels")
    print("second   left  right  peak  clipped  holes")
    for second in range(len(samples) // rate):
        part = samples[second * rate:(second + 1) * rate]
        loud = [decibels(part[:, c]) for c in range(part.shape[1])]
        peak = int(np.abs(part.astype(np.int32)).max())
        clipped = int((np.abs(part.astype(np.int32)) >= 32767).sum())
        count = int(((holes >= second * rate) & (holes < (second + 1) * rate)).sum())
        print(f"{second:6} {loud[0]:6.1f} {loud[-1]:6.1f} {peak:5} {clipped:8} {count:6}")
    if args.picture:
        path = args.recording.with_suffix(".png")
        spectrogram(samples, rate, path)
        print(path)


if __name__ == "__main__":
    sys.exit(main())
