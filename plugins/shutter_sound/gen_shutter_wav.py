#!/usr/bin/env python3
"""Generate a two-click shutter WAV or validate a WAV for shutter_sound."""

import argparse
import json
import math
from pathlib import Path
import struct
import wave

MAX_WAV = 256 * 1024
OUTPUT_RATE = 16000
MAX_SAMPLES = 8000


def inspect_wav(path):
    with path.open("rb") as stream:
        wav = stream.read(MAX_WAV + 1)
    if not 12 <= len(wav) <= MAX_WAV:
        raise ValueError("WAV must contain a RIFF header and fit within 256 KiB")
    riff, size, form = struct.unpack_from("<4sI4s", wav)
    if riff != b"RIFF" or form != b"WAVE" or size != len(wav) - 8:
        raise ValueError("invalid RIFF/WAVE header or length")

    fmt = data_size = None
    offset = 12
    while offset < len(wav):
        kind, size = struct.unpack_from("<4sI", wav, offset)
        offset += 8
        end = offset + size + (size & 1)
        if end > len(wav):
            raise ValueError("truncated WAV chunk")
        if kind == b"fmt ":
            if fmt is not None or size < 16:
                raise ValueError("duplicate or short fmt chunk")
            fmt = struct.unpack_from("<HHIIHH", wav, offset)
        elif kind == b"data":
            if data_size is not None:
                raise ValueError("duplicate data chunk")
            data_size = size
        offset = end

    if fmt is None or not data_size:
        raise ValueError("WAV requires fmt and nonempty data chunks")
    encoding, channels, rate, byte_rate, stride, bits = fmt
    if (encoding != 1 or channels not in (1, 2) or bits not in (8, 16)
            or not 8000 <= rate <= 48000):
        raise ValueError("expected mono or stereo 8/16-bit PCM at 8–48 kHz")
    if stride != channels * (bits // 8) or byte_rate != rate * stride or data_size % stride:
        raise ValueError("inconsistent PCM frame layout")
    frames = data_size // stride
    return dict(channels=channels, bits=bits, sample_rate=rate, frames=frames,
                output_samples=min(MAX_SAMPLES, (frames * OUTPUT_RATE + rate - 1) // rate))


def generate_wav(path):
    samples = bytearray()
    # Two short, damped transients with different resonances.
    for i in range(OUTPUT_RATE // 8):
        value = 0.0
        for start, gain, frequency in ((0, 0.85, 2200), (640, 0.65, 1550)):
            if i >= start:
                t = (i - start) / OUTPUT_RATE
                value += gain * math.exp(-550 * t) * (
                    0.7 * math.cos(math.tau * frequency * t)
                    + 0.3 * math.cos(math.tau * 3850 * t)
                )
        samples.extend(struct.pack("<h", round(value * 32767)))
    with wave.open(str(path), "wb") as stream:
        stream.setparams((1, 2, OUTPUT_RATE, 0, "NONE", "not compressed"))
        stream.writeframes(samples)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("generate", help="write a synthetic shutter WAV").add_argument("path", type=Path)
    commands.add_parser("inspect", help="validate and describe a WAV").add_argument("path", type=Path)
    args = parser.parse_args()
    try:
        if args.command == "generate":
            generate_wav(args.path)
        print(json.dumps(inspect_wav(args.path)))
    except (OSError, struct.error, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
