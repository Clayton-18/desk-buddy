#!/bin/bash
# Download the firmware GitHub built for the current commit and put it on the board:
# over USB when the cable is plugged in, otherwise over Wi-Fi (after tools/wifi_setup.py).
#   tools/flash.sh            wait for this commit's build, download, flash
#   tools/flash.sh <run-id>   flash a specific build
#   VIA=wifi tools/flash.sh   send it over Wi-Fi even with the cable in
#   PORT=/dev/cu.usbmodemXXXX tools/flash.sh   pick the USB port by hand
#   FULL=1 tools/flash.sh     USB: also write the bootloader and partition table (new layout; settings kept)
# Normally only the app is written, so saved settings (eye colour, Wi-Fi, access key) survive.
set -euo pipefail
cd "$(dirname "$0")/.."

REPO="Clayton-18/desk-buddy"
PY=".venv/bin/python"
NET="$HOME/.config/desk-buddy/network.json"

VIA="${VIA:-}"
PORT="${PORT:-$(ls /dev/cu.usbmodem* 2>/dev/null | head -1 || true)}"
if [ -z "$VIA" ]; then
  if [ -n "$PORT" ]; then VIA=usb; elif [ -f "$NET" ]; then VIA=wifi; fi
fi
if [ -z "$VIA" ]; then
  echo "No board found. Plug it in with a USB data cable (battery unplugged). If it still doesn't show up, hold BOOT, tap RESET, let go of BOOT." >&2
  exit 1
fi
if [ "$VIA" = wifi ] && [ "${FULL:-0}" = "1" ]; then
  echo "FULL=1 needs the USB cable." >&2
  exit 1
fi

RUN_ID="${1:-}"
if [ -z "$RUN_ID" ]; then
  SHA="$(git rev-parse HEAD)"
  echo "Waiting for the GitHub build of ${SHA:0:7}..."
  for _ in $(seq 1 30); do
    RUN_ID="$(gh run list -R "$REPO" --commit "$SHA" --workflow build.yml --limit 1 --json databaseId --jq '.[0].databaseId // empty')"
    [ -n "$RUN_ID" ] && break
    sleep 5
  done
  [ -n "$RUN_ID" ] || { echo "No build found for ${SHA:0:7}. Was it pushed, and did it touch firmware/?" >&2; exit 1; }
  gh run watch "$RUN_ID" -R "$REPO" --exit-status --interval 10 >/dev/null || {
    echo "The build failed. Log: gh run view $RUN_ID -R $REPO --log-failed" >&2; exit 1; }
fi

rm -rf build && mkdir -p build
gh run download "$RUN_ID" -R "$REPO" -n firmware -D build

# Keep the Claude status hook (tools/claude_hook.py) quiet while the board is being written.
PAUSE="$HOME/.local/state/desk-buddy/paused"
mkdir -p "$(dirname "$PAUSE")" && touch "$PAUSE"
trap 'rm -f "$PAUSE"' EXIT

if [ "$VIA" = wifi ]; then
  NAME="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("host") or "desk-buddy.local")' "$NET")"
  # Look the name up once and use the address: it stays the same across the restart.
  HOST="${HOST:-$(python3 -c 'import socket,sys; print(socket.gethostbyname(sys.argv[1]))' "$NAME" 2>/dev/null || echo "$NAME")}"
  echo "Sending it over Wi-Fi to $NAME ($HOST)..."
  # The key goes in through stdin, not the command line, so it never shows up in a process list.
  python3 -c 'import json,sys; print("user = \"buddy:%s\"" % json.load(open(sys.argv[1]))["key"])' "$NET" |
    curl -sS --fail-with-body -K - --max-time 180 -F "firmware=@build/desk-buddy.ino.bin" "http://$HOST/update"
  printf "Waiting for it to restart"
  BACK=""
  for _ in $(seq 1 30); do
    sleep 2
    printf "."
    if BACK="$(HOST="$HOST" VIA=wifi "$PY" tools/buddy.py send status 2>/dev/null)" && [ -n "$BACK" ]; then break; fi
    BACK=""
  done
  echo
  [ -n "$BACK" ] && echo "Back up: $BACK" || echo "It hasn't come back on Wi-Fi after a minute. Plug in the cable to see why." >&2
else
  echo "Flashing to $PORT over USB..."
  # After a Wi-Fi update the board boots from its second app slot. Blanking the boot-choice
  # record (otadata) makes it boot the slot written here (app0) again.
  python3 -c 'import sys; open(sys.argv[1], "wb").write(b"\xff" * 0x2000)' build/otadata-blank.bin
  if [ "${FULL:-0}" = "1" ]; then
    # Separate pieces, not the merged image: that one carries an empty settings area (NVS) and would wipe it.
    "$PY" -m esptool --chip esp32c6 -p "$PORT" -b 921600 write-flash \
      0x0 build/desk-buddy.ino.bootloader.bin \
      0x8000 build/desk-buddy.ino.partitions.bin \
      0xe000 build/otadata-blank.bin \
      0x10000 build/desk-buddy.ino.bin
  else
    "$PY" -m esptool --chip esp32c6 -p "$PORT" -b 921600 write-flash \
      0xe000 build/otadata-blank.bin \
      0x10000 build/desk-buddy.ino.bin
  fi
fi
# The board rebooted and forgot the Claude state: make the next hook event resend it.
python3 -c 'import json,os,sys; p=os.path.expanduser("~/.local/state/desk-buddy/sessions.json"); s=json.load(open(p)); s["sent"]={}; json.dump(s,open(p,"w"))' 2>/dev/null || true
echo "Done. Build $RUN_ID is on the board."
