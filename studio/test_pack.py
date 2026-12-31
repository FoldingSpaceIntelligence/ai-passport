import struct
import tempfile
import unittest
from pathlib import Path
import pack
from PIL import Image


class StudioTests(unittest.TestCase):
    def test_offline(self):
        with tempfile.TemporaryDirectory() as d:
            card = pack.png(Image.new("RGB", (720, 960), "navy"))
            path = Path(d) / pack.prepare(
                dict(template="dino", zh=card, en=card, wechat=None, xhs=None), Path(d)
            )
            self.assertEqual((path / "main/assets/card_zh.bin").stat().st_size, 153600)
            self.assertFalse((path / "main/main.c").exists())
            self.assertFalse((path / "main/nil_secrets.h").exists())
            for kind in ("wechat", "xhs"):
                code = (path / f"main/assets/{kind}_code.bin").read_bytes()
                self.assertEqual(len(code), 87280)
                # Recover the image from the ten independently paletted I1 strips.
                bits = b"".join(
                    code[i + 8 : i + 728] for i in range(80000, len(code), 728)
                )
                im = Image.frombytes("1", (240, 240), bits).convert("L")
                self.assertEqual(
                    pack.decode(im), f"Badge Studio • {kind} • DEMO".encode()
                )
                screenshot = Image.new("RGB", (510, 800), "white")
                screenshot.paste(im, (125, 374))
                self.assertEqual(pack.qr(kind, pack.png(screenshot))[0], code)

    def test_neon(self):
        with tempfile.TemporaryDirectory() as d:
            photo = pack.png(Image.new("RGB", (64, 64), "black"))
            folder = Path(d) / pack.prepare(
                dict(template="neon", name="Nova", title="Design", cells=photo), Path(d)
            )
            self.assertFalse((folder / "main/nil_secrets.h").exists())
            self.assertTrue((folder / "main/nil_audio.c").exists())
            self.assertFalse((folder / "main/badge.c").exists())
            self.assertIn('"Nova"', (folder / "main/nil_member.h").read_text())
            clip = (folder / "main/assets/nil_avatar_clips.bin").read_bytes()
            self.assertEqual(clip[:4], b"NAV1")
            self.assertEqual(
                struct.unpack_from("<I", clip, 8208 + 127 * 4)[0], len(clip) - 2
            )

    def test_bad_inputs(self):
        with tempfile.TemporaryDirectory() as d:
            for req in [
                dict(template="../"),
                dict(template="neon", name="N\nX", title="T"),
                dict(template="dino", zh="bad"),
            ]:
                with self.assertRaises(ValueError):
                    pack.prepare(req, Path(d))
            self.assertFalse(list(Path(d).iterdir()))
            with self.assertRaises(ValueError):
                pack.qr("wechat", pack.png(Image.new("RGB", (400, 500))))


if __name__ == "__main__":
    unittest.main()
