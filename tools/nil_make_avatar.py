#!/usr/bin/env python3
"""Regenerate the Nil Passport avatar clips embedded in the firmware.

Input:  the CLIPS videos under assets/images/ (4 s loops, monochrome neon-green
        pixel art on black, each starting and ending on the same rest pose; the
        head is cropped by the left and top edges).
Output: main/assets/nil_avatar_clips.bin, decoded by main/nil_avatar_clip.c.

Every clip is sampled at 8 fps into FRAMES frames on a CELLS x CELLS pixel-art
grid. Each cell is quantised to one of the LEVELS brightness steps of NEON (so
the avatar stays a single hue and the background is pure black, COLOR_BG in
main/nil_ui.c) and shown as a SCALE x SCALE block of screen pixels.

The file stores frame 0 of the first clip once as the shared rest frame, and
every later frame as the TILE x TILE cell tiles that differ from the previous
frame. Cells are stored as little-endian RGB565 (LVGL native order; the BSP
swaps bytes for the panel).

File layout (all integers little-endian):
    header   "NAV1", u16 width, u16 height, u16 tile, u16 clips, u16 frames,
             u16 scale (screen pixels per cell; 0 means 1)
    rest     (width / scale) * (height / scale) * 2 bytes
    offsets  u32[clips * frames], byte offset of each frame record (frame 0 = 0)
    records  u16 tile_count, then tile_count * (u16 tile_index, tile*tile*2 bytes)
Width, height and tile indices are in screen pixels and cell tiles respectively.

Keep NIL_AVATAR_* and COLOR_* in main/nil_ui.c in sync with these values.
"""
import struct
import subprocess
import sys
from pathlib import Path

CLIPS = [
    "nil-passport-neon-blink.mp4",     # blink and nod
    "nil-passport-neon-look.mp4",      # glance right, then left
    "nil-passport-neon-surprise.mp4",  # eyebrows up, head bob
    "nil-passport-neon-sleepy.mp4",    # drowsy eyes, then wakes up
]
CELLS = 64
SCALE = 3
FRAMES = 32
TILE = 4
NEON = (0x39, 0xFF, 0x14)          # COLOR_NEON in main/nil_ui.c
LEVELS = (0.0, 0.33, 0.62, 1.0)    # black, dark, mid, full neon
CUTS = (50, 135, 215)              # source green channel thresholds between levels

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "main" / "assets" / "nil_avatar_clips.bin"
TILES_X = CELLS // TILE
TILE_COUNT = TILES_X * TILES_X


def rgb565(r, g, b):
    return (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)


PALETTE = [rgb565(*(round(c * level) for c in NEON)) for level in LEVELS]


def load_frames(video):
    raw = subprocess.run(
        ["ffmpeg", "-v", "error", "-i", str(video), "-an",
         "-vf", f"fps=8,scale={CELLS}:{CELLS}:flags=area", "-frames:v", str(FRAMES),
         "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
        check=True, capture_output=True).stdout
    frame_bytes = CELLS * CELLS * 3
    if len(raw) != frame_bytes * FRAMES:
        sys.exit(f"{video.name}: got {len(raw)} bytes, want {frame_bytes * FRAMES}")
    return [raw[i:i + frame_bytes] for i in range(0, len(raw), frame_bytes)]


def quantise(frame):
    # The art is green on black, so the green channel alone orders brightness.
    return [PALETTE[sum(frame[i + 1] >= c for c in CUTS)] for i in range(0, len(frame), 3)]


def tile_cells(tile):
    x0, y0 = (tile % TILES_X) * TILE, (tile // TILES_X) * TILE
    for y in range(y0, y0 + TILE):
        yield from range(y * CELLS + x0, y * CELLS + x0 + TILE)


def main():
    clips = [[quantise(f) for f in load_frames(ROOT / "assets" / "images" / name)]
             for name in CLIPS]

    rest = clips[0][0]
    tiles = [list(tile_cells(t)) for t in range(TILE_COUNT)]
    records, offsets = bytearray(), []
    base = 16 + len(rest) * 2 + len(CLIPS) * FRAMES * 4
    for c, frames in enumerate(clips):
        prev = rest
        offsets.append(0)
        changed_total = 0
        for frame in frames[1:]:
            changed = [t for t in range(TILE_COUNT)
                       if any(frame[p] != prev[p] for p in tiles[t])]
            offsets.append(base + len(records))
            records += struct.pack("<H", len(changed))
            for t in changed:
                records += struct.pack("<H", t)
                records += struct.pack(f"<{TILE * TILE}H", *(frame[p] for p in tiles[t]))
            changed_total += len(changed)
            prev = frame
        print(f"{CLIPS[c]}: {changed_total} tiles over {FRAMES - 1} frames")

    size = CELLS * SCALE
    out = bytearray(b"NAV1")
    out += struct.pack("<6H", size, size, TILE, len(CLIPS), FRAMES, SCALE)
    out += struct.pack(f"<{len(rest)}H", *rest)
    out += struct.pack(f"<{len(offsets)}I", *offsets)
    out += records
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(out)
    print(f"wrote {OUT.relative_to(ROOT)} ({len(out)} bytes)")


if __name__ == "__main__":
    main()
