"""Create independent, local-only firmware projects from Studio previews."""

import base64
import io
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

from PIL import Image, ImageOps, ImageDraw
import zxingcpp as zx

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / "build/studio"
BG = (16, 25, 50)
VERSION = "1.0.0"


def image(data, size=None):
    try:
        raw = base64.b64decode(data.split(",", 1)[1], validate=True)
        im = Image.open(io.BytesIO(raw), formats=("PNG", "JPEG", "WEBP"))
        if im.width * im.height > 16000000 or (size and im.size != size):
            raise ValueError()
        return ImageOps.exif_transpose(im).convert("RGB")
    except Exception as err:
        raise ValueError("图片格式或尺寸不正确，请使用 PNG、JPG 或 WebP。") from err


def png(im):
    buf = io.BytesIO()
    im.save(buf, format="PNG")
    return "data:image/png;base64," + base64.b64encode(buf.getvalue()).decode()


def rgb565(im):
    pixels = struct.iter_unpack("BBB", im.convert("RGB").tobytes())
    return b"".join(
        struct.pack("<H", (r >> 3) << 11 | (g >> 2) << 5 | b >> 3) for r, g, b in pixels
    )


def decode(im):
    results = zx.read_barcodes(im, formats=zx.BarcodeFormat.QRCode)
    if len(results) != 1 or not results[0].valid:
        raise ValueError("需要一张只有一个清晰标准二维码的图片，请裁剪后重试。")
    return results[0].bytes


def qr(kind, source):
    if kind not in ("wechat", "xhs"):
        raise ValueError("未知二维码类型")
    target = (
        decode(image(source)) if source else f"Badge Studio • {kind} • DEMO".encode()
    )
    if len(target) > 380:
        raise ValueError("二维码内容过长，请换用简短的个人码。")
    code = zx.create_barcode(target, zx.BarcodeFormat.QRCode, ec_level="M")
    grid = zx.write_barcode_to_image(code, add_quiet_zones=False)
    n = grid.shape[0]
    pitch = 200 // n
    if pitch < 3:
        raise ValueError("二维码过密，请换用更简短的个人码。")
    # An integer pitch avoids resampling the modules. The surrounding panel adds quiet space.
    matrix = Image.frombytes("L", (n, n), bytes(grid))
    side = pitch * n
    mask = Image.new("L", (200, 200), 255)
    mask.paste(
        matrix.resize((side, side), Image.Resampling.NEAREST), ((200 - side) // 2,) * 2
    )
    ink = Image.new("RGB", mask.size)
    a, b = (
        ((176, 255, 205), (87, 240, 216))
        if kind == "wechat"
        else ((255, 207, 192), (255, 141, 176))
    )
    draw = ImageDraw.Draw(ink)
    for y in range(200):
        draw.line((0, y, 199, y), tuple(x + (z - x) * y // 199 for x, z in zip(a, b)))
    dark = Image.new("RGB", mask.size, BG)
    dark.paste(ink, mask=ImageOps.invert(mask))
    plain = Image.new("1", (240, 240), 1)
    plain.paste(mask.convert("1"), (20, 20))
    paper = 0xFFE2FFF1 if kind == "wechat" else 0xFFFFEDEF
    positive = Image.new("RGB", plain.size, BG)
    positive.paste("#%06x" % (paper & 0xFFFFFF), (0, 0, 240, 240), plain)
    palette = struct.pack("<II", 0xFF101932, paper)
    bits = plain.tobytes()
    packed = rgb565(dark) + b"".join(
        palette + bits[i : i + 720] for i in range(0, 7200, 720)
    )
    screen = Image.new("RGB", (240, 320), BG)
    screen.paste(
        dark.point([v & m for m in (248, 252, 248) for v in range(256)]), (20, 60)
    )
    if any(decode(im) != target for im in (screen, positive)):
        raise ValueError("屏幕尺寸下校验失败，请更换二维码。")
    return packed, {"dark": png(dark), "plain": png(positive), "demo": not source}


def static_clips(im):
    # NAV1, identical dimensions and empty frame deltas to personalization.js.
    header = struct.pack("<4s6H", b"NAV1", 192, 192, 4, 4, 32, 3)
    rest = rgb565(im)
    first = len(header) + len(rest) + 128 * 4
    offsets = [
        0 if i == 0 else first + 2 * (31 * c + i - 1)
        for c in range(4)
        for i in range(32)
    ]
    return header + rest + struct.pack("<128I", *offsets) + bytes(4 * 31 * 2)


def copy_sources(project, offline):
    for name in ("CMakeLists.txt", "dependencies.lock", "partitions.csv"):
        shutil.copy2(ROOT / name, project / name)
    shutil.copytree(
        ROOT / "components/bsp",
        project / "components/bsp",
        ignore=shutil.ignore_patterns("build", ".*"),
    )
    (project / "tools").mkdir()
    for name in (
        "validate.sh",
        "verify_firmware.py",
        "archive_firmware.py",
        "check_glyphs.py",
    ):
        shutil.copy2(ROOT / "tools" / name, project / "tools" / name)
    main = project / "main"
    main.mkdir()
    (main / "assets").mkdir()
    source = ROOT / "studio/firmware" if offline else ROOT / "main"
    shutil.copy2(source / "CMakeLists.txt", main)
    shutil.copy2((source if offline else ROOT) / "sdkconfig.defaults", project)
    for pat in ("*.c", "*.h"):
        for file in source.glob(pat):
            if file.name not in (
                "nil_secrets.h",
                "nil_member.h",
                "nil_member_catalog.c",
            ):
                shutil.copy2(file, main)
        if offline:
            shutil.copy2(ROOT / "main" / ("nil_backlight" + pat[1:]), main)
    if not offline:
        shutil.copytree(ROOT / "main/fonts", main / "fonts")


def neon(project, request):
    name, title = (request[k].strip() for k in ("name", "title"))
    for raw, limit in ((name, 16), (title, 28)):
        if not raw or len(raw) > limit or not raw.isprintable():
            raise ValueError("请检查姓名和职位的长度及字符。")
    main = project / "main"

    def text(value):
        return json.dumps(value, ensure_ascii=False)

    header = (
        '#pragma once\n#define NIL_MEMBER_ID "studio"\n'
        f"#define NIL_MEMBER_NAME {text(name)}\n#define NIL_MEMBER_NAME_ZH {text(name)}\n"
        f'#define NIL_MEMBER_TITLE {text(title)}\n#define NIL_NET_DEVICE_NAME "BLUFI_StudioPassport"\n'
    )
    (main / "nil_member.h").write_text(header, encoding="utf-8")
    (main / "nil_member_catalog.c").write_text(
        '#include "nil_member.h"\nconst char *const nil_all_member_titles[] = {NIL_MEMBER_TITLE};\nconst unsigned nil_all_member_titles_count = 1;\n'
    )
    for size in (14, 24):
        check = subprocess.run(
            [
                sys.executable,
                "tools/check_glyphs.py",
                "--fonts",
                f"main/fonts/nil_font_{size}.c",
                "--sources",
                "main/nil_member.h",
            ],
            cwd=project,
            capture_output=True,
        )
        if check.returncode:
            raise ValueError("原版字库不支持这些文字，请换用常用汉字或英文。")
    dest = main / "assets/nil_avatar_clips.bin"
    if request.get("cells"):
        dest.write_bytes(static_clips(image(request["cells"], (64, 64))))
    else:
        shutil.copy2(ROOT / "main/assets/nil_avatar_clips.bin", dest)


def prepare(request, work=WORK):
    key = request["template"]
    if key not in ("dino", "neon"):
        raise ValueError("请选择一个模板。")
    work.mkdir(parents=True, exist_ok=True, mode=0o700)
    project = Path(tempfile.mkdtemp(prefix=key + "-", dir=work))
    try:
        copy_sources(project, key == "dino")
        assets = project / "main/assets"
        if key == "neon":
            neon(project, request)
        else:
            for lang in ("zh", "en"):
                card = image(request[lang], (720, 960)).resize(
                    (240, 320), Image.Resampling.LANCZOS
                )
                (assets / f"card_{lang}.bin").write_bytes(rgb565(card))
            for kind in ("wechat", "xhs"):
                packed, _ = qr(kind, request[kind])
                (assets / f"{kind}_code.bin").write_bytes(packed)
        (project / "studio.json").write_text(
            json.dumps({"template": key, "version": VERSION})
        )
        return project.name
    except Exception:
        shutil.rmtree(project)
        raise
