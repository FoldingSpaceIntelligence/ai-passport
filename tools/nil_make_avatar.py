#!/usr/bin/env python3
"""Regenerate the Nil Passport avatar clips embedded in the firmware.

Input:  the CLIPS videos under assets/images/ (4 s loops, 480x480, each starting
        and ending on the same rest pose; the head is cropped by the left and top
        edges).
Output: main/assets/nil_avatar_clips.bin, decoded by main/nil_avatar_clip.c.

Every clip is sampled at 8 fps into FRAMES frames of SIZE x SIZE little-endian
RGB565 (LVGL native order; the BSP swaps bytes for the panel). Each video's dark
backdrop is shifted to the card background (COLOR_BLACK in main/nil_ui.c), so on
screen only the head itself is visible.

Raw frames would need 2.3 MB per clip, so the file stores frame 0 of the first
clip once as the shared rest frame, and every later frame as the TILE x TILE
tiles that differ from the previously decoded frame by more than THRESHOLD (on
the 8-bit scale). The encoder diffs against its own reconstruction, so the
decoded image never drifts further than THRESHOLD from the source.

File layout (all integers little-endian):
    header   "NAV1", u16 width, u16 height, u16 tile, u16 clips, u16 frames, u16 0
    rest     width * height * 2 bytes
    offsets  u32[clips * frames], byte offset of each frame record (frame 0 = 0)
    records  u16 tile_count, then tile_count * (u16 tile_index, tile*tile*2 bytes)

Keep NIL_AVATAR_* and COLOR_BLACK in main/nil_ui.c in sync with these values.
"""
import struct
import subprocess
import sys
from collections import Counter
from pathlib import Path

CLIPS = [
    "nil-passport-avatar-v2-edge.mp4",       # blink and nod
    "nil-passport-avatar-act-look.mp4",      # glance right, then left
    "nil-passport-avatar-act-surprise.mp4",  # eyebrows up, head bob
    "nil-passport-avatar-act-sleepy.mp4",    # drowsy eyes, then wakes up
]
SIZE = 192
FRAMES = 32
TILE = 8
THRESHOLD = 10
PANEL = (0x07, 0x08, 0x0A)  # COLOR_BLACK in main/nil_ui.c
NEAR, FAR = 30, 72          # distance from the backdrop: fully replaced .. untouched

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "main" / "assets" / "nil_avatar_clips.bin"
TILES_X = SIZE // TILE
TILE_COUNT = TILES_X * TILES_X


def load_frames(video):
    raw = subprocess.run(
        ["ffmpeg", "-v", "error", "-i", str(video), "-an",
         "-vf", f"fps=8,scale={SIZE}:{SIZE}:flags=lanczos", "-frames:v", str(FRAMES),
         "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
        check=True, capture_output=True).stdout
    frame_bytes = SIZE * SIZE * 3
    if len(raw) != frame_bytes * FRAMES:
        sys.exit(f"{video.name}: got {len(raw)} bytes, want {frame_bytes * FRAMES}")
    return [raw[i:i + frame_bytes] for i in range(0, len(raw), frame_bytes)]


def backdrop(frame):
    # Most common colour on the right and bottom borders (the head covers the
    # left and top edges).
    border = Counter()
    for i in range(SIZE):
        for x, y in ((SIZE - 1, i), (SIZE - 2, i), (i, SIZE - 1), (i, SIZE - 2)):
            o = (y * SIZE + x) * 3
            border[frame[o:o + 3]] += 1
    return tuple(border.most_common(1)[0][0])


def to_rgb565(frame, bg):
    shift = tuple(p - b for p, b in zip(PANEL, bg))
    out = []
    for i in range(0, len(frame), 3):
        r, g, b = frame[i], frame[i + 1], frame[i + 2]
        d = max(abs(r - bg[0]), abs(g - bg[1]), abs(b - bg[2]))
        w = 1.0 if d <= NEAR else 0.0 if d >= FAR else (FAR - d) / (FAR - NEAR)
        r = min(255, max(0, round(r + shift[0] * w)))
        g = min(255, max(0, round(g + shift[1] * w)))
        b = min(255, max(0, round(b + shift[2] * w)))
        out.append((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3))
    return out


def channel_diff(a, b):
    return max(abs((a >> 11) - (b >> 11)) * 8,
               abs(((a >> 5) & 0x3F) - ((b >> 5) & 0x3F)) * 4,
               abs((a & 0x1F) - (b & 0x1F)) * 8)


def tile_pixels(tile):
    x0, y0 = (tile % TILES_X) * TILE, (tile // TILES_X) * TILE
    for y in range(y0, y0 + TILE):
        yield from range(y * SIZE + x0, y * SIZE + x0 + TILE)


def main():
    clips = []
    for name in CLIPS:
        frames = load_frames(ROOT / "assets" / "images" / name)
        bg = backdrop(frames[0])
        clips.append([to_rgb565(f, bg) for f in frames])
        print(f"{name}: backdrop #{bg[0]:02x}{bg[1]:02x}{bg[2]:02x}")

    rest = clips[0][0]
    tiles = [list(tile_pixels(t)) for t in range(TILE_COUNT)]
    records, offsets = bytearray(), []
    base = 16 + SIZE * SIZE * 2 + len(CLIPS) * FRAMES * 4
    for c, frames in enumerate(clips):
        recon = list(rest)
        offsets.append(0)
        changed_total = 0
        for frame in frames[1:]:
            changed = [t for t in range(TILE_COUNT)
                       if any(channel_diff(frame[p], recon[p]) > THRESHOLD for p in tiles[t])]
            offsets.append(base + len(records))
            records += struct.pack("<H", len(changed))
            for t in changed:
                records += struct.pack("<H", t)
                for p in tiles[t]:
                    recon[p] = frame[p]
                    records += struct.pack("<H", frame[p])
            changed_total += len(changed)
        print(f"  clip {c}: {changed_total} tiles over {FRAMES - 1} frames")

    out = bytearray(b"NAV1")
    out += struct.pack("<6H", SIZE, SIZE, TILE, len(CLIPS), FRAMES, 0)
    out += struct.pack(f"<{len(rest)}H", *rest)
    out += struct.pack(f"<{len(offsets)}I", *offsets)
    out += records
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(out)
    print(f"wrote {OUT.relative_to(ROOT)} ({len(out)} bytes)")


if __name__ == "__main__":
    main()
