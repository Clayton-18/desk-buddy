# Desk Buddy

A desk companion on the **Waveshare ESP32-C6-LCD-1.47** (1.47" 172x320 colour screen, RGB LED, BOOT button; no touch, no motion sensor, no battery charger). Two animated eyes that blink, look around, react to pokes, get tired after 90 s alone and fall asleep after 4 min.

- **BOOT button:** tap = poke (happy hop), hold = next eye colour (saved). Six pokes in six seconds makes it angry.
- **Over USB:** `.venv/bin/python tools/buddy.py send help` lists the commands (poke, mood, color, claude, celebrate, status).
- **Claude status:** it shows what Claude Code on this Mac is doing (below).

## Claude status buddy

| Claude Code | Buddy |
|---|---|
| working | lids down a little, eyes read along lines, three thinking dots, faint glow on the LED |
| waiting for you (permission prompt, a question, plan approval) | big eyes looking at you, amber `?`, a hop every few seconds, amber LED pulse; wakes it from sleep |
| done, after a turn of 20 s or more | happy `^ ^` bounce with sparkles and a green flash |
| done, short reply | a quick smile |
| error | sad for a few seconds |
| more than one session busy | `x2`, `x3` in the corner |

`tools/claude_hook.py` is a Claude Code hook in `~/.claude/settings.json` (user level, so every session counts) on SessionStart, SessionEnd, UserPromptSubmit, Pre/PostToolUse, PostToolUseFailure, PermissionRequest, PermissionDenied, Notification, Stop, StopFailure and Interrupt. The hooks are `async`, so Claude never waits on them. It keeps per-session state in `~/.local/state/desk-buddy/sessions.json` and writes to the board only when the overall state changes (and once a minute while busy). Unplugged board, or flashing in progress: it does nothing.

- Debug: `tail ~/.local/state/desk-buddy/hook.log`
- Headless runs (`claude -p`, Agent SDK scripts) are skipped; set `DESK_BUDDY_ALL=1` in their environment to include them.
- Try a face by hand: `.venv/bin/python tools/buddy.py send "claude waiting"`, `"claude working 3"`, `"claude done"`, `"claude idle"`.
- Turn it off: remove the entries whose command runs `claude_hook.py` from `~/.claude/settings.json` (or use `/hooks`).
- If the board hears nothing for 20 min while "working" (90 min while "waiting") it goes back to idle on its own.

## How building works

The MacBook Air has no disk room for the ESP32 toolchain (~3-4 GB), so GitHub Actions compiles it (`.github/workflows/build.yml`, ESP32 core 3.3.12 (3.3.13 has a USB serial receive bug, arduino-esp32 #13137), GFX Library for Arduino 1.7.0, board "ESP32C6 Dev Module" with USB CDC on boot). Only esptool lives on the Mac, in `.venv` (~47 MB).

1. Edit `firmware/desk-buddy/desk-buddy.ino`, commit, `git push`.
2. `tools/flash.sh` waits for that commit's build, downloads the `.bin`, and flashes it to the board over USB.
3. `.venv/bin/python tools/buddy.py listen` shows what the board prints.

Fresh Mac: `python3 -m venv .venv && .venv/bin/pip install esptool`.

## Hardware notes

- Plug in with a USB **data** cable. It shows up as `/dev/cu.usbmodem*` (the chip has USB built in, no driver needed). Not showing up: hold BOOT, tap RESET, let go of BOOT, then flash.
- Backlight stays at 50% or lower: Waveshare warns about a heat spot above that.
- Add-ons it could take (not wired yet): TTP223 touch pad (pet it), MPU6050 motion sensor (dizzy when shaken), INMP441 mic + MAX98357A amp + small speaker (talk to it). All 3.3 V, on the header pins.
- The board has **no battery connector or charger**. The 380 mAh 702030 LiPo (JST PH2.0) needs a separate charger board (e.g. TP4056 with protection) wired to the 5V/GND pins. Check the plug's red/black polarity before connecting anything; JST PH plugs are not wired the same by every seller.
- Pins: `firmware/desk-buddy/pins.h`. Reference design: printpal "Slab eyes" (printpal.io/projects/slab-eyes) uses the same board; its 3D-printed case fits.
