#!/usr/bin/env python3
"""Regenerate the Nil Passport LVGL fonts (main/fonts/nil_font_14.c, nil_font_18.c).

Source: Noto Sans SC Regular (SIL Open Font License 1.1), taken from the
@fontsource/noto-sans-sc npm package, which ships the font split into WOFF
subsets. This script collects every non-ASCII character used in main/*.c
string literals, finds which subset WOFF holds each one, and passes those
files with matching --symbols to lv_font_conv, together with printable ASCII.

Usage (needs Node.js; uses the npmmirror registry by default):
    python3 tools/nil_make_fonts.py [--fontsource-dir DIR]
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = ROOT / "main" / "fonts"
SIZES = (14, 18)
FONTSOURCE = "@fontsource/noto-sans-sc@5.3.2"
LV_FONT_CONV = "lv_font_conv@1.5.3"
REGISTRY = "https://registry.npmmirror.com"
STRING_RE = re.compile(r'"((?:[^"\\\n]|\\.)*)"')


def used_characters() -> str:
    chars: set[str] = set()
    for path in sorted((ROOT / "main").glob("*.c")):
        for literal in STRING_RE.findall(path.read_text(encoding="utf-8")):
            chars.update(ch for ch in literal if ord(ch) >= 0x80)
    return "".join(sorted(chars))


def fetch_fontsource(work: Path) -> Path:
    subprocess.run(["npm", "pack", FONTSOURCE, f"--registry={REGISTRY}"],
                   cwd=work, check=True, stdout=subprocess.DEVNULL)
    tgz = next(work.glob("fontsource-noto-sans-sc-*.tgz"))
    with tarfile.open(tgz) as tar:
        tar.extractall(work, filter="data")
    return work / "package"


def subset_cmaps(files_dir: Path) -> dict[Path, set[int]]:
    from fontTools.ttLib import TTFont  # pip install fonttools

    cmaps: dict[Path, set[int]] = {}
    for woff in sorted(files_dir.glob("noto-sans-sc-*-400-normal.woff")):
        cmaps[woff] = set(TTFont(woff).getBestCmap())
    return cmaps


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--fontsource-dir", type=Path,
                        help="extracted @fontsource/noto-sans-sc package directory")
    args = parser.parse_args()

    chars = used_characters()
    print(f"{len(chars)} non-ASCII characters: {chars}")
    with tempfile.TemporaryDirectory() as tmp:
        pkg = args.fontsource_dir or fetch_fontsource(Path(tmp))
        cmaps = subset_cmaps(pkg / "files")
        plan: dict[Path, str] = {}
        missing = []
        for ch in chars:
            owner = next((f for f, cps in cmaps.items() if ord(ch) in cps), None)
            if owner is None:
                missing.append(ch)
            else:
                plan[owner] = plan.get(owner, "") + ch
        if missing:
            print(f"missing from Noto Sans SC: {''.join(missing)}", file=sys.stderr)
            return 1
        latin = next(f for f, cps in cmaps.items() if all(c in cps for c in range(0x20, 0x7F)))

        OUT_DIR.mkdir(parents=True, exist_ok=True)
        for size in SIZES:
            name = f"nil_font_{size}"
            cmd = ["npx", "--yes", f"--registry={REGISTRY}", LV_FONT_CONV,
                   "--size", str(size), "--bpp", "4", "--format", "lvgl", "--no-compress",
                   "--lv-include", "lvgl.h", "--lv-font-name", name,
                   "--font", str(latin), "--range", "0x20-0x7E"]
            for woff, symbols in plan.items():
                cmd += ["--font", str(woff), "--symbols", symbols]
            cmd += ["-o", str(OUT_DIR / f"{name}.c")]
            subprocess.run(cmd, check=True)
            print(f"wrote main/fonts/{name}.c")
    return 0


if __name__ == "__main__":
    sys.exit(main())
