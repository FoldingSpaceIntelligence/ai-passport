"""Compile exactly one exported project, in the calling shell's ESP-IDF environment."""

import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys

if len(sys.argv) != 2 or not re.fullmatch(r"(neon|dino)-[a-z0-9_]{8}", sys.argv[1]):
    sys.exit("请在商店生成工程，使用页面上的完整编译命令。")
work = Path(__file__).resolve().parents[1] / "build/studio"
project = work / sys.argv[1]
if project.is_symlink() or not (project / "studio.json").is_file():
    sys.exit("工程不存在，请重新生成。")
if not shutil.which("idf.py") or "v5.5.3" not in subprocess.check_output(
    ["idf.py", "--version"], text=True
):
    sys.exit("请先在本终端激活 ESP-IDF v5.5.3，再执行同一条命令。")
subprocess.run(["bash", "tools/validate.sh", "--firmware"], cwd=project, check=True)
full = project / "build/FoloToy-AI-Passport-full.bin"
archive = project / "build/firmware" / hashlib.sha256(full.read_bytes()).hexdigest()
subprocess.run(
    [sys.executable, "tools/archive_firmware.py", "verify", str(archive)],
    cwd=project,
    check=True,
)
manifest = json.loads((archive / "manifest.json").read_text())
print(
    "已验证，未烧录。请核对设备和分区后另行确认。应用镜像：",
    archive / "FoloToy-AI-Passport.bin",
)
print("应用 SHA256:", manifest["files"]["FoloToy-AI-Passport.bin"]["sha256"])
