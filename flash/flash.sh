#!/usr/bin/env bash
# ACID-LOOP One-Command Firmware Flasher for uTemps / Teensy 3.2 (macOS & Linux)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEFAULT_HEX="${SCRIPT_DIR}/firmware.hex"
if [[ ! -f "${DEFAULT_HEX}" ]]; then
  DEFAULT_HEX="${SCRIPT_DIR}/../.pio/build/teensy31/firmware.hex"
fi

HEX_FILE="${DEFAULT_HEX}"
PORT=""
AUTO_YES=0
DRY_RUN=0

usage() {
  cat <<EOF
ACID-LOOP Firmware Flasher (uTemps / Teensy 3.2 — macOS & Linux)
Usage: $(basename "$0") [options]
  --hex <file>     Path to Intel .hex firmware (default: ${DEFAULT_HEX})
  --port <device>  Optional USB serial port for soft-reboot (e.g. /dev/cu.usbmodem* or /dev/ttyACM0)
  --yes, -y        Skip Eurorack VUSB power confirmation prompt
  --dry-run        Detect teensy_loader_cli and USB port without flashing
  --help, -h       Show this help
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --hex)     HEX_FILE="$2"; shift 2 ;;
    --port)    PORT="$2"; shift 2 ;;
    --yes|-y)  AUTO_YES=1; shift ;;
    --dry-run) DRY_RUN=1; shift ;;
    --help|-h) usage; exit 0 ;;
    *) echo "Unknown option: $1" >&2; usage; exit 1 ;;
  esac
done

if [[ ! -f "${HEX_FILE}" ]]; then
  echo "ERROR: Firmware .hex file not found at: ${HEX_FILE}" >&2
  exit 1
fi

find_teensy_cli() {
  if command -v teensy_loader_cli >/dev/null 2>&1; then
    command -v teensy_loader_cli
    return 0
  fi
  local candidates=(
    "/opt/homebrew/bin/teensy_loader_cli"
    "/usr/local/bin/teensy_loader_cli"
    "${HOME}/.platformio/packages/tool-teensy/teensy_loader_cli"
  )
  for c in "${candidates[@]}"; do
    if [[ -x "$c" ]]; then
      echo "$c"
      return 0
    fi
  done
  local ard
  ard=$(find "${HOME}/Library/Arduino15/packages/teensy/tools" "${HOME}/.arduino15/packages/teensy/tools" -name teensy_loader_cli -type f 2>/dev/null | head -n 1 || true)
  if [[ -n "$ard" && -x "$ard" ]]; then
    echo "$ard"
    return 0
  fi
  return 1
}

CLI_BIN="$(find_teensy_cli || true)"
if [[ -z "${CLI_BIN}" ]]; then
  echo "ERROR: teensy_loader_cli was not found on this system." >&2
  if [[ "$(uname -s)" == "Darwin" ]]; then
    echo "Install via Homebrew:  brew install teensy_loader_cli" >&2
  else
    echo "Install via apt/aur or PJRC:  https://www.pjrc.com/teensy/loader_cli.html" >&2
  fi
  echo "Or open Teensy Loader GUI (https://www.pjrc.com/teensy/loader.html) and load: ${HEX_FILE}" >&2
  exit 1
fi

detect_port() {
  if [[ "$(uname -s)" == "Darwin" ]]; then
    ls -1 /dev/cu.usbmodem* 2>/dev/null | head -n 1 || true
  else
    ls -1 /dev/ttyACM* 2>/dev/null | head -n 1 || true
  fi
}

if [[ -z "${PORT}" ]]; then
  PORT="$(detect_port)"
fi

echo "============================================================"
echo " ACID-LOOP Firmware Flasher — Sarmiento Audio Bazar"
echo "============================================================"
echo " Target   : uTemps (Teensy 3.2 / MK20DX256)"
echo " Firmware : ${HEX_FILE}"
echo " Loader   : ${CLI_BIN}"
echo " USB Port : ${PORT:-HalfKay Bootloader / Press PROGRAM button}"
echo "============================================================"

if [[ "${DRY_RUN}" -eq 1 ]]; then
  echo "Dry run complete."
  exit 0
fi

if [[ "${AUTO_YES}" -eq 0 ]]; then
  echo ""
  echo "POWER NOTICE (VUSB): If your uTemps Teensy VUSB trace is cut,"
  echo "keep Eurorack case power (+12V/-12V) ON while flashing via USB."
  read -r -p "Press ENTER to flash (or Ctrl+C to cancel)... " _
fi

# Attempt soft-reboot into HalfKay bootloader if a USB Serial port is active
if [[ -n "${PORT}" && -e "${PORT}" ]]; then
  echo "Triggering 134-baud soft-reboot on ${PORT}..."
  if [[ "$(uname -s)" == "Darwin" ]]; then
    stty -f "${PORT}" 134 2>/dev/null || true
  else
    stty -F "${PORT}" 134 2>/dev/null || true
  fi
  sleep 0.6
fi

echo "Flashing via Teensy HalfKay loader (press PROGRAM button if waiting)..."
"${CLI_BIN}" --mcu=TEENSY32 -w -s -v "${HEX_FILE}"
echo ""
echo "SUCCESS: ACID-LOOP flashed to uTemps (Teensy 3.2)!"
