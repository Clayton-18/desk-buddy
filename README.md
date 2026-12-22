# Desk Buddy

A desk companion on the **Waveshare ESP32-C6-LCD-1.47** (1.47" 172x320 colour screen, RGB LED, BOOT button; no touch, no motion sensor, no battery charger). Two animated eyes that blink, look around, react to pokes, get tired after 90 s alone and fall asleep after 4 min.

- **BOOT button:** tap = poke (happy hop), hold = next eye colour (saved). Six pokes in six seconds makes it angry.
- **Over USB or Wi-Fi:** `.venv/bin/python tools/buddy.py send help` lists the commands (poke, mood, color, claude, celebrate, status, restart, wifi).
- **Claude status:** it shows what Claude Code on this Mac is doing (below).
- **Wi-Fi:** so it can run on a battery away from the Mac. Claude status and firmware updates both work over Wi-Fi (below).

## Claude status buddy

| Claude Code | Buddy |
|---|---|
| working | lids down a little, eyes read along lines, three thinking dots, faint glow on the LED |
| waiting for you (permission prompt, a question, plan approval) | big eyes looking at you, amber `?`, a hop every few seconds, amber LED pulse; wakes it from sleep |
| done, after a turn of 20 s or more | happy `^ ^` bounce with sparkles and a green flash |
| done, short reply | a quick smile |
| error | sad for a few seconds |
| more than one session busy | `x2`, `x3` in the corner |

`tools/claude_hook.py` is a Claude Code hook in `~/.claude/settings.json` (user level, so every session counts) on SessionStart, SessionEnd, UserPromptSubmit, Pre/PostToolUse, PostToolUseFailure, PermissionRequest, PermissionDenied, Notification, Stop, StopFailure and Interrupt. The hooks are `async`, so Claude never waits on them. It keeps per-session state in `~/.local/state/desk-buddy/sessions.json` and sends to the board only when the overall state changes (and once a minute while busy): over USB when the cable is in, otherwise over Wi-Fi. Buddy off or out of reach, or flashing in progress: it does nothing (after a failed Wi-Fi send it waits 30 s before trying again).

- Debug: `tail ~/.local/state/desk-buddy/hook.log` (each line says whether it went `via usb` or `via wifi`)
- Force a route to test: `DESK_BUDDY_VIA=wifi` or `DESK_BUDDY_VIA=usb` in the hook's environment.
- Headless runs (`claude -p`, Agent SDK scripts) are skipped; set `DESK_BUDDY_ALL=1` in their environment to include them.
- Try a face by hand: `.venv/bin/python tools/buddy.py send "claude waiting"`, `"claude working 3"`, `"claude done"`, `"claude idle"`.
- Turn it off: remove the entries whose command runs `claude_hook.py` from `~/.claude/settings.json` (or use `/hooks`).
- If the board hears nothing for 20 min while "working" (90 min while "waiting") it goes back to idle on its own.

## Wi-Fi

Set up once, with the USB cable in (and the battery unplugged):

```
.venv/bin/python tools/wifi_setup.py      # asks for the network name and password
```

- The network name, password and a random access key are saved **on the board** (NVS), never in this repo. The Mac keeps the same key in `~/.config/desk-buddy/network.json` (only you can read it).
- The board joins **2.4 GHz** networks only, and shows up as `desk-buddy.local`.
- Over Wi-Fi the board takes the same commands as over USB at `POST /cmd` (form field `c`, one command per line; HTTP basic auth, user `buddy`, password = the key) and replies with its status line. `GET /` just says its version. Changing the Wi-Fi settings or the key works over USB only.
- `tools/buddy.py send status` uses Wi-Fi automatically when no cable is plugged in (`VIA=wifi` forces it).
- A dim amber dot in the top-left corner means it has been off Wi-Fi for 20 s or more, so no word from Claude is reaching it.
- Over USB: `wifi` shows the connection, `wifi off` / `wifi on`, `wifi forget`.

**Updates over Wi-Fi:** `tools/flash.sh` sends new firmware to `POST /update` when no cable is plugged in (`VIA=wifi tools/flash.sh` forces it). The board writes it to its other app slot, restarts into it, and `flash.sh` waits until it answers again. A USB flash afterwards blanks the boot-choice record (otadata) so the board boots the slot USB wrote.

**Battery:** the board has no charger. The 380 mAh LiPo powers it through the **USB-C port**: a USB-C plug with screw terminals (red to +, black to −) and two jumper wires whose pins push into the battery's JST-PH plug, red to red. The battery is charged off the board in its own charger. Because the battery uses the board's only USB port, a cable and the battery can never be connected together. That matters, because the board passes USB power straight through and would force-charge the battery. With Wi-Fi on, expect roughly 2-4 hours per charge. The header pins aren't used: they'd need soldering, and pushed in loose they press on the back of the screen. The case is built around this setup, see [`case/`](case/).

## How building works

The MacBook Air has no disk room for the ESP32 toolchain (~3-4 GB), so GitHub Actions compiles it (`.github/workflows/build.yml`, ESP32 core 3.3.12 (3.3.13 has a USB serial receive bug, arduino-esp32 #13137), GFX Library for Arduino 1.7.0, board "ESP32C6 Dev Module" with USB CDC on boot, 8 MB flash with two 3.2 MB app slots). Changing the partition layout needs one USB flash with `FULL=1 tools/flash.sh` (it keeps saved settings). Only esptool lives on the Mac, in `.venv` (~47 MB).

1. Edit `firmware/desk-buddy/desk-buddy.ino`, commit, `git push`.
2. `tools/flash.sh` waits for that commit's build, downloads the `.bin`, and puts it on the board: over USB if the cable is in, otherwise over Wi-Fi.
3. `.venv/bin/python tools/buddy.py listen` shows what the board prints.

Fresh Mac: `python3 -m venv .venv && .venv/bin/pip install esptool`.

## Hardware notes

- Plug in with a USB **data** cable. It shows up as `/dev/cu.usbmodem*` (the chip has USB built in, no driver needed). Not showing up: hold BOOT, tap RESET, let go of BOOT, then flash.
- Backlight stays at 50% or lower: Waveshare warns about a heat spot above that.
- Add-ons it could take (not wired yet): TTP223 touch pad (pet it), MPU6050 motion sensor (dizzy when shaken), INMP441 mic + MAX98357A amp + small speaker (talk to it). All 3.3 V, on the header pins.
- The board has **no battery connector or charger**. The 380 mAh 702030 LiPo (JST PH2.0) is charged off the board (a PH2.0 LiPo charger at 0.2 A) and feeds the USB-C port through a screw-terminal plug (see Wi-Fi, Battery). Check the plug's red/black polarity before connecting anything: JST PH plugs aren't wired the same by every seller.
- **Case:** [`case/`](case/) has a 3D-printable retro-TV case (OpenSCAD source, ready-to-print STLs, assembly steps).
- The chip is an ESP32-C6FH8 with **8 MB** flash (the Waveshare wiki says 4 MB).
- Pins: `firmware/desk-buddy/pins.h`. Reference design: printpal "Slab eyes" (printpal.io/projects/slab-eyes) uses the same board; its 3D-printed case fits.
