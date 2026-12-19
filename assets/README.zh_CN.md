<p align="right">
  <strong>简体中文</strong> · <a href="README.md">English</a>
</p>

# 资源目录（Assets）

本目录集中存放可复用的资源（字库、图片、音乐、电池参数等），按资源类型分子目录管理。每个资源放在其类型对应的子目录，并记录放置路径、命名方式、集成方式与来源/许可。二进制资源（字体、图片、音频）不属于纯 markdown 文档，请勿与文档混放。涉及版权/授权的资源需注明来源与许可。

## 字库（fonts）

可复用的字库文件与生成的字库源码放在 `fonts/`。

- 命名要能反映字族、字重、字级与格式。
- 记录来源、许可、字符范围、转换命令与目标放置路径。
- 添加字库前评估 Flash 与内部 RAM 影响；ESP32-C3 无 PSRAM。
- 不提交许可不允许分发的字库。

Nil Passport 使用像素字库 `main/fonts/nil_font_12.c`、`nil_font_24.c` 和
`nil_font_36.c`：由 Fusion Pixel Font 12px 比例宽度简体中文版（
[TakWolf/fusion-pixel-font](https://github.com/TakWolf/fusion-pixel-font) 2026.11.10 版，
SIL Open Font License 1.1，许可全文见 [`fonts/FusionPixel-OFL.txt`](fonts/FusionPixel-OFL.txt)，
其所含字体的许可见 `fonts/FusionPixel-*-OFL.txt`）生成的 LVGL 1 bpp 未压缩位图字库。
该字体按 12 像素网格绘制，只按 12、24、36 像素转换，保证每个像素清晰。12 像素字库
包含可打印 ASCII 以及 `main/*.c` 实际用到的中文字符；24 像素字库（录音标题）另外包含源字体
具备的全部 GB2312 字符，因为标题由大模型在运行时生成；36 像素字库（工牌上的名字）只含可打印
ASCII。`main/fonts/nil_font_16.c` 由 GNU Unifont 18.0.02（取自 ftp.gnu.org；双重授权，此处按
SIL Open Font License 1.1 使用，许可全文见 [`fonts/Unifont-OFL.txt`](fonts/Unifont-OFL.txt)）
生成的 16 像素 1 bpp 位图字库，字符集与 24 像素字库相同，用于工牌上的身份一行以及纪要与转写页。由 `lv_font_conv@1.5.3` 转换；修改任何显示的中文后，运行
`python3 tools/nil_make_fonts.py` 重新生成（需要 Node.js 和 fontTools）。

## 图片（images）

可复用的源图与生成的显示资产放在 `images/`。

| 文件 | 尺寸与格式 | 用途与来源 |
| --- | --- | --- |
| [`images/home.jpg`](images/home.jpg) | 3840 × 2160，JPEG | 嵌入中英文项目 README 的产品主图，突出 AI Passport 产品形象与开放、人人可创作的理念。 |
| [`images/readme-hardware-specs.png`](images/readme-hardware-specs.png) | 2172 × 724，PNG RGBA | 保留为可选技术参考图，不再用于首页主视觉。于 2026-09-17 使用内置图像生成工具为本仓库生成；已根据文档中的硬件能力契约核对图中的六项标签与参数。 |
| [`images/logo-wordmark.png`](images/logo-wordmark.png) | 1648 × 336，PNG RGBA | 从仓库原始 `images/logo.png` 中精确裁切并去除背景的黑色字标；用于中英文项目 README 的浅色主题。 |
| [`images/logo-wordmark-dark.png`](images/logo-wordmark-dark.png) | 1648 × 336，PNG RGBA | 提取字标的白色版本；README 使用 `<picture>` 在 GitHub 深色主题下显示。 |
| [`images/nil-passport-neon-blink.mp4`](images/nil-passport-neon-blink.mp4) | 480 × 480，H.264，4 秒，无音轨 | 头像动作 1（眨眼、小幅点头），单色荧光绿像素风，于 2026-12-17 由内置视频工具生成；起点是根据本人头像生成的像素风静止图（头部贴着左边和上边裁切）。这张静止图是每个动作的首帧和尾帧，所有动作共用同一个静止画面。 |
| [`images/nil-passport-neon-look.mp4`](images/nil-passport-neon-look.mp4) | 480 × 480，H.264，4 秒，无音轨 | 头像动作 2（先向右看、再向左看），以同样方式生成。 |
| [`images/nil-passport-neon-surprise.mp4`](images/nil-passport-neon-surprise.mp4) | 480 × 480，H.264，4 秒，无音轨 | 头像动作 3（扬眉、头部轻弹），以同样方式生成。 |
| [`images/nil-passport-neon-sleepy.mp4`](images/nil-passport-neon-sleepy.mp4) | 480 × 480，H.264，4 秒，无音轨 | 头像动作 4（犯困眯眼，随后醒来），以同样方式生成。 |

`tools/nil_make_avatar.py` 将四个动作视频转换为 `main/assets/nil_avatar_clips.bin`：每个动作 32 帧、每秒 8 帧，画在 64 × 64 的像素格上；每格归入荧光绿 `#39FF14` 的四档亮度之一（黑、暗、中、全亮），在屏幕上显示为 3 × 3 的方块，头像共占 192 × 192 像素，背景为纯黑。文件内含一张共用静止帧加上 4 × 4 格的分块差分（四个动作合计约 166 KB）；格式说明见脚本，`main/nil_avatar_clip.c` 把它展开到一块 72 KB 的内存缓冲区。

- 使用描述性命名，并记录尺寸、像素格式、转换步骤与目标路径。
- 优先采用适合 240 × 320 RGB565 显示的格式，并纳入 Flash 与内部 RAM 考量。
- 许可允许时保留可编辑源文件，并记录来源与许可。
- 图片中不得包含设备二维码秘密、凭证或个人数据。

## 音乐与音效（music）

可复用的音乐与音效源码放在 `music/`。

- 记录来源、许可、采样率、位深、声道、转换命令与目标路径。
- 与当前 BSP 音频路径匹配时优先采用 16 kHz、16 位单声道 PCM。
- 嵌入音频前评估 Flash 与内部 RAM 成本；长录音应流式或分块。
- 无再分发许可不提交媒体文件。

## 电池参数（battery）

[`battery/wanli-500mah-profile2-xil40x-20261020.txt`](battery/wanli-500mah-profile2-xil40x-20261020.txt)
保存万锂新能源 500 mAh 电芯的 CW2017 参数（profile2、XIL40X、2026-10-20）。
该文件是项目提供的 `喜梨_智能工卡_万锂新能源500mAh_profile2_XIL40X_20261020.txt`
的原样副本，按维护者要求保留用于本次固件更新；原文件没有附带单独的许可说明。

格式为 80 行两位十六进制数字，每行一个字节，按寄存器顺序排列。
BSP 在 `components/bsp/src/bsp_battery.c` 中嵌入这 80 字节，主机检查会验证
源文件及数组内容完全一致。文本文件 SHA-256：
`7ea96eba4634f4495a37c25ffacd54c1deaa0693b162c892d671a2ba68460919`。
解码后 80 字节 SHA-256：
`fa7365671093ef449c5bdcfb4adb279e3d275f888109f50b6b2f21e9b96220d5`。
这是电量计参数，不是充电配置，也不能通用于所有 500 mAh 电芯；详见
[硬件指南](../docs/hardware-design/AI_HARDWARE_DEVELOPMENT_GUIDE.zh_CN.md#9-cw2017-电池计)。
