#!/usr/bin/env python3
"""Regenerate the Nil Passport pixel fonts (main/fonts/nil_font_{12,14,16,24,36}.c).

Sources, both converted at 1 bpp so every glyph pixel stays sharp and single-coloured:
- Fusion Pixel Font 12px proportional, Simplified Chinese build (SIL Open Font
  License 1.1), from the TakWolf/fusion-pixel-font GitHub release. It is drawn on
  a 12 px grid. The card's role line uses a 14 px conversion.
- GNU Unifont (dual SIL Open Font License 1.1 / GPL 2+ with the font embedding
  exception; used here under the OFL), a 16 px bitmap font, converted at 16 px
  for text that needs to be larger than 12 px but still fit on one line.

nil_font_12 and nil_font_14 hold printable ASCII plus every non-ASCII character used in
main/*.c string literals. nil_font_16 (the minutes reader) and nil_font_24
(recording titles) also hold every GB2312 character the source font has, because
they show text written by the speech and language models. nil_font_36 (the name
on the card) holds printable ASCII only.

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
FUSION_SIZES = (12, 14, 24)
GB2312_SIZES = (16, 24)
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
    for path in sorted((ROOT / "main").glob("*.c")):
        for literal in STRING_RE.findall(path.read_text(encoding="utf-8")):
            chars.update(ch for ch in literal if ord(ch) >= 0x80)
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
    parser.add_argument("--unifont", type=Path, help=f"local copy of unifont-{UNIFONT_VERSION}.otf")
    args = parser.parse_args()

    chars = used_characters()
    print(f"{len(chars)} non-ASCII characters: {chars}")
    with tempfile.TemporaryDirectory() as tmp:
        font = args.font or fetch_font(Path(tmp))
        unifont = args.unifont
        if unifont is None:
            unifont = Path(tmp) / "unifont.otf"
            urllib.request.urlretrieve(UNIFONT_URL, unifont)
        from fontTools.ttLib import TTFont  # pip install fonttools

        gb2312 = gb2312_characters()
        symbols = {}
        for label, path in (("Fusion Pixel", font), ("Unifont", unifont)):
            cmap = TTFont(path).getBestCmap()
            missing = [ch for ch in chars if ord(ch) not in cmap]
            if missing:
                print(f"missing from {label}: {''.join(missing)}", file=sys.stderr)
                return 1
            extra = [ch for ch in gb2312 if ord(ch) in cmap and ch not in chars and ord(ch) > 0x7E]
            print(f"{label}: {len(extra)} of {len(gb2312)} GB2312 characters added")
            symbols[label] = chars + "".join(extra)

        OUT_DIR.mkdir(parents=True, exist_ok=True)
        for size in FUSION_SIZES:
            full = size in GB2312_SIZES
            convert(font, f"nil_font_{size}", size, symbols["Fusion Pixel"] if full else chars)
        for size in LATIN_SIZES:
            convert(font, f"nil_font_{size}", size, "")
        convert(unifont, f"nil_font_{UNIFONT_SIZE}", UNIFONT_SIZE, symbols["Unifont"])
    return 0


if __name__ == "__main__":
    sys.exit(main())
