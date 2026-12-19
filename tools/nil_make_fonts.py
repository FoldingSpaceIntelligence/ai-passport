#!/usr/bin/env python3
"""Regenerate the Nil Passport pixel fonts (main/fonts/nil_font_{12,14,16,24,36}.c).

Source, converted at 1 bpp so every glyph pixel stays sharp and single-coloured:
Fusion Pixel Font 12px proportional, Simplified Chinese build (SIL Open Font
License 1.1), from the TakWolf/fusion-pixel-font GitHub release.

All five sizes are converted from Fusion Pixel, so the panel uses one typeface.
Fusion Pixel is drawn on a 12 px grid; 14 px and 16 px are scaled conversions of
that same face.

nil_font_12, nil_font_14, nil_font_16 and nil_font_24 hold printable ASCII plus
every GB2312 character the source font has. The 12 px and 14 px sizes used to
keep only the characters found in main/*.c string literals, which missed member
titles written in headers and titles added after the fonts were generated.
nil_font_36 (the name on the card) holds printable ASCII plus every non-ASCII
character used in main/*.c and main/*.h, including the member names.

Usage (needs Node.js and fontTools; uses the npmmirror registry for npx):
    python3 tools/nil_make_fonts.py [--font PATH_TO_zh_hans.otf.woff] [--unifont PATH.otf]
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = ROOT / "main" / "fonts"
FUSION_SIZES = (12, 14, 16, 24)
GB2312_SIZES = (12, 14, 16, 24)
LATIN_SIZES = (36,)
RELEASE = "2026.11.10"
ZIP_URL = ("https://github.com/TakWolf/fusion-pixel-font/releases/download/"
           f"{RELEASE}/fusion-pixel-font-12px-proportional-otf.woff-v{RELEASE}.zip")
WOFF_NAME = "fusion-pixel-12px-proportional-zh_hans.otf.woff"
UNIFONT_VERSION = "18.0.02"
UNIFONT_URL = f"https://ftp.gnu.org/gnu/unifont/unifont-{UNIFONT_VERSION}/unifont-{UNIFONT_VERSION}.otf"
UNIFONT_SIZE = 16
LV_FONT_CONV = "lv_font_conv@1.5.3"
REGISTRY = "https://registry.npmmirror.com"
STRING_RE = re.compile(r'"((?:[^"\\\n]|\\.)*)"')


def used_characters() -> str:
    chars: set[str] = set()
    paths = list((ROOT / "main").glob("*.c")) + list((ROOT / "main").glob("*.h"))
    for path in sorted(paths):
        if path.name.startswith("nil_secrets"):
            continue
        for literal in STRING_RE.findall(path.read_text(encoding="utf-8")):
            chars.update(ch for ch in literal if ord(ch) >= 0x80)
    packs = ROOT.parent / "member-packs"
    if packs.is_dir():
        for path in sorted(packs.glob("*/member.json")):
            chars.update(ch for ch in path.read_text(encoding="utf-8") if ord(ch) >= 0x80)
    return "".join(sorted(chars))


def gb2312_characters() -> str:
    chars = []
    for hi in range(0xA1, 0xF8):
        for lo in range(0xA1, 0xFF):
            try:
                chars.append(bytes([hi, lo]).decode("gb2312"))
            except UnicodeDecodeError:
                pass
    return "".join(chars)


def fetch_font(work: Path) -> Path:
    archive = work / "fusion-pixel.zip"
    urllib.request.urlretrieve(ZIP_URL, archive)
    with zipfile.ZipFile(archive) as zf:
        zf.extract(WOFF_NAME, work)
    return work / WOFF_NAME


def convert(font: Path, name: str, size: int, symbols: str) -> None:
    cmd = ["npx", "--yes", f"--registry={REGISTRY}", LV_FONT_CONV,
           "--size", str(size), "--bpp", "1", "--format", "lvgl", "--no-compress",
           "--lv-include", "lvgl.h", "--lv-font-name", name,
           "--font", str(font), "--range", "0x20-0x7E"]
    if symbols:
        cmd += ["--symbols", symbols]
    if size == 14:
        cmd += ["--no-kerning"]
    cmd += ["-o", str(OUT_DIR / f"{name}.c")]
    subprocess.run(cmd, check=True)
    print(f"wrote main/fonts/{name}.c")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--font", type=Path, help=f"local copy of {WOFF_NAME}")
    parser.add_argument("--unifont", type=Path, help="ignored; kept so older commands still run")
    args = parser.parse_args()

    chars = used_characters()
    print(f"{len(chars)} non-ASCII characters: {chars}")
    with tempfile.TemporaryDirectory() as tmp:
        font = args.font or fetch_font(Path(tmp))
        from fontTools.ttLib import TTFont  # pip install fonttools

        gb2312 = gb2312_characters()
        cmap = TTFont(font).getBestCmap()
        missing = [ch for ch in chars if ord(ch) not in cmap]
        if missing:
            print(f"missing from Fusion Pixel: {''.join(missing)}", file=sys.stderr)
            return 1
        extra = [ch for ch in gb2312 if ord(ch) in cmap and ch not in chars and ord(ch) > 0x7E]
        print(f"Fusion Pixel: {len(extra)} of {len(gb2312)} GB2312 characters added")
        full_symbols = chars + "".join(extra)

        OUT_DIR.mkdir(parents=True, exist_ok=True)
        for size in FUSION_SIZES:
            convert(font, f"nil_font_{size}", size, full_symbols)
        for size in LATIN_SIZES:
            convert(font, f"nil_font_{size}", size, chars)
    return 0


if __name__ == "__main__":
    sys.exit(main())
