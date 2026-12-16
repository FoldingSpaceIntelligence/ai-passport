#!/usr/bin/env bash
# Regenerate the Nil Passport avatar frames embedded in the firmware.
#
# Input:  assets/images/nil-passport-avatar-v1.mp4 (4 s loop, 480x640)
# Output: main/assets/nil_avatar_132x176_rgb565.bin
#         32 frames, 8 fps, 132x176, raw little-endian RGB565 (LVGL native order;
#         the BSP swaps bytes for the panel), frames stored back to back.
# The video's dark backdrop is shifted to the card's avatar panel color
# (COLOR_BLACK in main/nil_ui.c) so the frame edge does not show on screen.
# Keep NIL_AVATAR_* and COLOR_BLACK in main/nil_ui.c in sync with these values.
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
src="${repo_root}/assets/images/nil-passport-avatar-v1.mp4"
out="${repo_root}/main/assets/nil_avatar_132x176_rgb565.bin"
rgb="$(mktemp /tmp/nil-avatar-rgb24.XXXXXX)"
trap 'rm -f "${rgb}"' EXIT

mkdir -p "$(dirname "${out}")"
ffmpeg -v error -y -i "${src}" -an \
    -vf "fps=8,scale=132:176:flags=lanczos" -frames:v 32 \
    -f rawvideo -pix_fmt rgb24 "${rgb}"

python3 - "${rgb}" "${out}" <<'PY'
import struct
import sys
from collections import Counter

W, H, FRAMES = 132, 176, 32
PANEL = (0x07, 0x08, 0x0A)     # COLOR_BLACK in main/nil_ui.c
NEAR, FAR = 30, 72             # distance from the backdrop: fully replaced .. untouched

src, dst = sys.argv[1], sys.argv[2]
data = open(src, "rb").read()
if len(data) != W * H * 3 * FRAMES:
    sys.exit(f"unexpected rgb24 size {len(data)}")

# Backdrop = most common colour on the frame border (first frame).
border = Counter()
for x in range(W):
    for y in (0, 1, 2):
        border[data[(y * W + x) * 3:(y * W + x) * 3 + 3]] += 1
for y in range(H):
    for x in (0, W - 1):
        border[data[(y * W + x) * 3:(y * W + x) * 3 + 3]] += 1
bg = tuple(border.most_common(1)[0][0])
shift = tuple(p - b for p, b in zip(PANEL, bg))

out = bytearray()
for i in range(0, len(data), 3):
    r, g, b = data[i], data[i + 1], data[i + 2]
    d = max(abs(r - bg[0]), abs(g - bg[1]), abs(b - bg[2]))
    w = 1.0 if d <= NEAR else 0.0 if d >= FAR else (FAR - d) / (FAR - NEAR)
    r = min(255, max(0, round(r + shift[0] * w)))
    g = min(255, max(0, round(g + shift[1] * w)))
    b = min(255, max(0, round(b + shift[2] * w)))
    out += struct.pack("<H", (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3))
open(dst, "wb").write(out)
print(f"backdrop #{bg[0]:02x}{bg[1]:02x}{bg[2]:02x} -> #{PANEL[0]:02x}{PANEL[1]:02x}{PANEL[2]:02x}")
PY

expected=$((132 * 176 * 2 * 32))
actual=$(wc -c < "${out}" | tr -d ' ')
if [[ "${actual}" != "${expected}" ]]; then
    echo "unexpected size ${actual}, want ${expected}" >&2
    exit 1
fi
echo "wrote ${out} (${actual} bytes)"
