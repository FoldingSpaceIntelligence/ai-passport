<p align="right">
  <a href="README.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Assets

This directory stores reusable fonts, images, music, sound effects, and battery profiles, organized by asset type.

Keep each asset in the matching subdirectory and document its destination, naming, integration method, and source/license. Do not mix binary assets with Markdown documentation.

## Fonts

Store reusable font files and generated font sources in `fonts/`.

- Use descriptive names that include the family, weight, size, and format when relevant.
- Document the source, license, character range, conversion command, and expected destination.
- Check Flash and internal-RAM impact before adding a font; the ESP32-C3 has no PSRAM.
- Do not commit fonts whose license does not permit redistribution.

Nil Passport uses `main/fonts/nil_font_14.c` and `main/fonts/nil_font_18.c`:
LVGL 4 bpp uncompressed bitmaps from Noto Sans SC Regular
(`@fontsource/noto-sans-sc@5.3.2`, SIL Open Font License 1.1; license text in
[`fonts/NotoSansSC-OFL.txt`](fonts/NotoSansSC-OFL.txt)). Each contains printable
ASCII plus exactly the Chinese characters used by `main/*.c`, converted with
`lv_font_conv@1.5.3`. Regenerate them with `python3 tools/nil_make_fonts.py`
(requires Node.js and fontTools) after changing any displayed Chinese text.

## Images

Store reusable source images and generated display assets in `images/`.

| File | Dimensions and format | Use and source |
| --- | --- | --- |
| [`images/home.jpg`](images/home.jpg) | 3840 × 2160, JPEG | Product hero image embedded in both project README files to foreground AI Passport and its open, maker-oriented identity. |
| [`images/readme-hardware-specs.png`](images/readme-hardware-specs.png) | 2172 × 724, PNG RGBA | Optional technical infographic retained as a reference asset; it is no longer used as the homepage hero. Generated for this repository with the built-in image generation tool on 2026-09-17; the six labels and values were checked against the documented hardware contract. |
| [`images/logo-wordmark.png`](images/logo-wordmark.png) | 1648 × 336, PNG RGBA | Transparent black wordmark extracted from the repository's original `images/logo.png`; embedded in both project README files for light backgrounds. |
| [`images/logo-wordmark-dark.png`](images/logo-wordmark-dark.png) | 1648 × 336, PNG RGBA | White version of the extracted wordmark, used by the README `<picture>` element when GitHub is in dark mode. |
| [`images/nil-passport-avatar-v1.mp4`](images/nil-passport-avatar-v1.mp4) | 480 × 640, H.264, 4 s, no audio | First Nil Passport avatar loop (blink, small nod, hair movement), generated with the built-in video tool from the owner's portrait on 2026-12-17. Kept as the earlier design; no longer embedded. |
| [`images/nil-passport-avatar-v2-edge.mp4`](images/nil-passport-avatar-v2-edge.mp4) | 480 × 480, H.264, 4 s, no audio | Avatar action 1 (blink, small nod) with the head cropped by the left and top edges, generated the same way on 2026-12-17. Its first frame is the rest pose shared by every action. |
| [`images/nil-passport-avatar-act-look.mp4`](images/nil-passport-avatar-act-look.mp4) | 480 × 480, H.264, 4 s, no audio | Avatar action 2 (glance right, then left), generated on 2026-12-17 with the rest pose as both first and last frame. |
| [`images/nil-passport-avatar-act-surprise.mp4`](images/nil-passport-avatar-act-surprise.mp4) | 480 × 480, H.264, 4 s, no audio | Avatar action 3 (eyebrows up, head bob), generated the same way. |
| [`images/nil-passport-avatar-act-sleepy.mp4`](images/nil-passport-avatar-act-sleepy.mp4) | 480 × 480, H.264, 4 s, no audio | Avatar action 4 (drowsy eyes, then wakes up), generated the same way. |

`tools/nil_make_avatar.py` converts the four action videos into `main/assets/nil_avatar_clips.bin`: 32 frames per action at 8 fps, 192 × 192 little-endian RGB565, with each backdrop shifted to the card colour `#07080A` so only the head is visible. The file holds one shared rest frame plus 8 × 8 tile deltas (about 2 MB for all four actions instead of 9.4 MB raw); the script documents the format and `main/nil_avatar_clip.c` decodes it into one 72 KB RAM buffer.

- Use descriptive names and document dimensions, pixel format, conversion steps, and destination.
- Prefer formats suitable for the 240 × 320 RGB565 display and account for Flash and internal RAM.
- Preserve editable sources where licensing permits, and record the source and license.
- Never commit device QR secrets, credentials, or personal data in images.

## Music and sound effects

Store reusable music and sound-effect sources in `music/`.

- Document the source, license, sample rate, bit depth, channels, conversion command, and destination.
- Prefer 16 kHz, 16-bit mono PCM when it matches the current BSP audio path.
- Check Flash and internal-RAM cost before embedding audio; stream or chunk long recordings.
- Do not commit media without redistribution permission.

## Battery profiles

[`battery/wanli-500mah-profile2-xil40x-20261020.txt`](battery/wanli-500mah-profile2-xil40x-20261020.txt)
contains the supplied CW2017 profile for the Wanli New Energy 500 mAh cell
(profile2, XIL40X, 2026-10-20). It is an unchanged copy of the project-supplied
file, retained at the maintainer's request for this firmware update. Its
original filename is recorded in the paired Chinese document. No separate
license was included in the supplied file.

The format is 80 lines of two hexadecimal digits, one byte per line in register
order. The BSP embeds those bytes in `components/bsp/src/bsp_battery.c`; the
host gate checks the source file and initializer for an exact match. Text-file
SHA-256: `7ea96eba4634f4495a37c25ffacd54c1deaa0693b162c892d671a2ba68460919`.
Decoded 80-byte SHA-256:
`fa7365671093ef449c5bdcfb4adb279e3d275f888109f50b6b2f21e9b96220d5`.
This is a fuel-gauge profile, not a charging configuration or a generic profile
for every 500 mAh cell; see the [hardware guide](../docs/hardware-design/AI_HARDWARE_DEVELOPMENT_GUIDE.md#9-cw2017-fuel-gauge).
