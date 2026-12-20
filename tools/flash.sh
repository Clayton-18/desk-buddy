#!/bin/bash
# Download the firmware GitHub built for the current commit and flash it to the board over USB.
#   tools/flash.sh            wait for this commit's build, download, flash
#   tools/flash.sh <run-id>   flash a specific build
#   PORT=/dev/cu.usbmodemXXXX tools/flash.sh   pick the port by hand
#   FULL=1 tools/flash.sh     write the whole 4 MB image (fresh board; wipes saved settings)
# Normally only the app is written (0x10000), so saved settings (eye colour, later Wi-Fi) survive.
set -euo pipefail
cd "$(dirname "$0")/.."

REPO="Clayton-18/desk-buddy"
PY=".venv/bin/python"

PORT="${PORT:-$(ls /dev/cu.usbmodem* 2>/dev/null | head -1 || true)}"
if [ -z "$PORT" ]; then
  echo "No board found. Plug it in with a USB data cable. If it still doesn't show up, hold BOOT, tap RESET, let go of BOOT." >&2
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
MERGED="$(ls build/*.merged.bin 2>/dev/null | head -1 || true)"

# Keep the Claude status hook (tools/claude_hook.py) off the port while esptool has it.
PAUSE="$HOME/.local/state/desk-buddy/paused"
mkdir -p "$(dirname "$PAUSE")" && touch "$PAUSE"
trap 'rm -f "$PAUSE"' EXIT

echo "Flashing to $PORT..."
if [ "${FULL:-0}" = "1" ] && [ -n "$MERGED" ]; then
  "$PY" -m esptool --chip esp32c6 -p "$PORT" -b 921600 write-flash 0x0 "$MERGED"
elif [ "${FULL:-0}" = "1" ]; then
  "$PY" -m esptool --chip esp32c6 -p "$PORT" -b 921600 write-flash \
    0x0 build/desk-buddy.ino.bootloader.bin \
    0x8000 build/desk-buddy.ino.partitions.bin \
    0x10000 build/desk-buddy.ino.bin
else
  "$PY" -m esptool --chip esp32c6 -p "$PORT" -b 921600 write-flash 0x10000 build/desk-buddy.ino.bin
fi
# The board rebooted and forgot the Claude state: make the next hook event resend it.
python3 -c 'import json,os,sys; p=os.path.expanduser("~/.local/state/desk-buddy/sessions.json"); s=json.load(open(p)); s["sent"]={}; json.dump(s,open(p,"w"))' 2>/dev/null || true
echo "Done. Build $RUN_ID is on the board."
