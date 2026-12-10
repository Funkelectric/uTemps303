#!/usr/bin/env python3
"""Package a self-contained cross-platform ACID-LOOP release bundle (.zip + .tar.gz + .hex)."""
from pathlib import Path
import shutil
import tarfile
import zipfile

ROOT = Path(__file__).resolve().parent.parent
VER = (ROOT / "version.txt").read_text().strip()
TAG = f"v{VER}"
HEX_SRC = ROOT / ".pio" / "build" / "teensy31" / "firmware.hex"
DIST = ROOT / "dist"
STAGE = DIST / f"acid-loop-{TAG}"

if not HEX_SRC.exists():
    raise SystemExit(f"Missing built firmware: {HEX_SRC}")

if DIST.exists():
    shutil.rmtree(DIST)
STAGE.mkdir(parents=True)

hex_bytes = HEX_SRC.read_text()
hex_name = f"acid-loop-{TAG}-teensy32.hex"

# Copy firmware under both generic and versioned names
(STAGE / "firmware.hex").write_text(hex_bytes)
shutil.copy2(HEX_SRC, DIST / hex_name)

# Copy CLI flashers
for name in ("flash.sh", "flash.bat", "flash.ps1"):
    dst = STAGE / name
    shutil.copy2(ROOT / "flash" / name, dst)
    if name == "flash.sh":
        dst.chmod(0o755)

(STAGE / "README_FLASH.txt").write_text(
    f"ACID-LOOP {TAG} for uTemps (Teensy 3.2) — Sarmiento Audio Bazar\n"
    "=================================================================\n\n"
    "HARDWARE POWER NOTICE (VUSB):\n"
    "  On most uTemps builds, the Teensy 3.2 VUSB trace is cut so USB cannot\n"
    "  back-power your rack rails. Keep Eurorack power ON while flashing via USB\n"
    "  if VUSB is cut, and NEVER bridge VUSB on a powered bus.\n\n"
    "1) macOS / Linux (Terminal):\n"
    "   ./flash.sh\n"
    "   (Uses teensy_loader_cli: 'brew install teensy_loader_cli' on macOS)\n\n"
    "2) Windows 10/11:\n"
    "   Double-click flash.bat (auto-triggers bootloader or opens Teensy Loader).\n\n"
    "3) GUI Teensy Loader (Windows / macOS / Linux):\n"
    "   Download Teensy Loader from https://www.pjrc.com/teensy/loader.html,\n"
    "   open firmware.hex, click Auto, and press the PROGRAM button on uTemps.\n"
)

zip_path = DIST / f"acid-loop-{TAG}-win-mac-linux.zip"
with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
    for p in sorted(STAGE.rglob("*")):
        zf.write(p, p.relative_to(DIST))

tgz_path = DIST / f"acid-loop-{TAG}-win-mac-linux.tar.gz"
with tarfile.open(tgz_path, "w:gz") as tf:
    tf.add(STAGE, arcname=STAGE.name)

print("Packaged release artifacts in", DIST)
for p in sorted(DIST.iterdir()):
    if p.is_file():
        print(" -", p.name, p.stat().st_size, "bytes")
