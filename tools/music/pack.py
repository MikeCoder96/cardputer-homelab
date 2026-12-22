#!/usr/bin/env python3
"""Packs an IMA ADPCM WAV (from ffmpeg) into the audio partition image the firmware plays.

Layout: a 16-byte header, then the WAV data blocks unchanged.
  magic "ADP1" | sample rate u32 | block size u16 | samples per block u16 | block count u32
"""
import struct
import sys


def main(wav_path, out_path):
    data = open(wav_path, "rb").read()
    assert data[:4] == b"RIFF" and data[8:12] == b"WAVE", "not a WAV file"
    pos, fmt, audio = 12, None, None
    while pos + 8 <= len(data):
        chunk_id, size = data[pos:pos + 4], struct.unpack("<I", data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + size]
        if chunk_id == b"fmt ":
            fmt = body
        elif chunk_id == b"data":
            audio = body
        pos += 8 + size + (size & 1)
    tag, channels, rate, _, block_align, bits = struct.unpack("<HHIIHH", fmt[:16])
    samples_per_block = struct.unpack("<H", fmt[18:20])[0]  # after cbSize
    assert tag == 0x11 and channels == 1 and bits == 4, "expected mono IMA ADPCM"
    blocks = len(audio) // block_align
    with open(out_path, "wb") as out:
        out.write(b"ADP1" + struct.pack("<IHHI", rate, block_align, samples_per_block, blocks))
        out.write(audio[:blocks * block_align])
    print(f"{out_path}: {blocks} blocks, {rate} Hz, {blocks * samples_per_block / rate:.1f} s, "
          f"{16 + blocks * block_align} bytes")


if __name__ == "__main__":
    main(*sys.argv[1:3])
