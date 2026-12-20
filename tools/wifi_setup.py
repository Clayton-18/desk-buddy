"""Put the buddy on Wi-Fi (run once, with the USB cable plugged in).

  .venv/bin/python tools/wifi_setup.py                 asks for the network name and password
  printf '%s\\n%s\\n' NAME PASSWORD | .venv/bin/python tools/wifi_setup.py

It saves the network on the board (never in this repo), gives the board a random access key, and keeps the
same key in ~/.config/desk-buddy/network.json (readable only by you) so the Claude hook, tools/buddy.py
and tools/flash.sh can reach it over Wi-Fi. The board only joins 2.4 GHz networks.
"""
import getpass
import json
import os
import secrets
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from buddy import NET_FILE, open_usb, usb_port  # noqa: E402

PAUSE_FILE = os.path.expanduser("~/.local/state/desk-buddy/paused")  # keeps the Claude hook off the port


def load_or_make_config():
    try:
        with open(NET_FILE) as f:
            cfg = json.load(f)
    except (OSError, ValueError):
        cfg = {}
    cfg.setdefault("host", "desk-buddy.local")
    cfg.setdefault("key", secrets.token_urlsafe(18))
    os.makedirs(os.path.dirname(NET_FILE), mode=0o700, exist_ok=True)
    fd = os.open(NET_FILE, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w") as f:
        json.dump(cfg, f, indent=1)
    os.chmod(NET_FILE, 0o600)
    return cfg


def ask():
    if sys.stdin.isatty():
        ssid = input("Wi-Fi name: ").strip()
        password = getpass.getpass("Wi-Fi password: ")
    else:
        lines = sys.stdin.read().splitlines()
        if len(lines) < 2:
            sys.exit("Give the network name and the password on two lines.")
        ssid, password = lines[0].strip(), lines[1]
    if not ssid:
        sys.exit("No network name.")
    if len(ssid) > 32 or len(password) > 63:
        sys.exit("Too long: Wi-Fi names are at most 32 characters, passwords 63.")
    return ssid, password


def main():
    port = usb_port()
    if not port:
        sys.exit("Plug the buddy in with the USB cable first (the battery unplugged).")
    ssid, password = ask()
    cfg = load_or_make_config()

    os.makedirs(os.path.dirname(PAUSE_FILE), exist_ok=True)
    open(PAUSE_FILE, "w").close()
    ser = open_usb(port)
    ip = None
    try:
        ser.write(b"\n")
        time.sleep(0.2)
        ser.reset_input_buffer()
        for line in (f"key {cfg['key']}", f"wifi ssid {ssid}", f"wifi pass {password}"):
            ser.write((line + "\n").encode())
            time.sleep(0.3)
        end, buf = time.time() + 30, b""
        while time.time() < end and not ip:
            buf += ser.read(256)
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                text = raw.decode(errors="replace").strip()
                if password and password in text:
                    text = text.replace(password, "********")  # the board never echoes it; just in case
                if text.startswith(("wifi", "key")):
                    print("  board:", text, flush=True)
                if text.startswith("wifi: connected") and " ip=" in text:
                    ip = text.split(" ip=")[1].split()[0]
    finally:
        ser.close()
        try:
            os.remove(PAUSE_FILE)
        except OSError:
            pass

    if not ip:
        sys.exit("It didn't connect within 30 s. Check the name and password (it needs a 2.4 GHz network).")

    # Prove the Wi-Fi route works end to end, by name and by address.
    import subprocess

    for host in (cfg["host"], ip):
        r = subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), "buddy.py"), "send", "status"],
                           env={**os.environ, "VIA": "wifi", "HOST": host}, capture_output=True, text=True)
        print(f"  over Wi-Fi via {host}:", (r.stdout or r.stderr).strip())
    print(f"Done. The buddy is on {ssid} at {ip} (http://{cfg['host']}).")


if __name__ == "__main__":
    main()
