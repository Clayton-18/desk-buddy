"""Talk to the Desk Buddy over USB serial, or over Wi-Fi when no cable is plugged in.

  .venv/bin/python tools/buddy.py listen [seconds]    print what it says (default 10 s; USB only)
  .venv/bin/python tools/buddy.py send "poke" [secs]  send a command, print replies (default 3 s)
  .venv/bin/python tools/buddy.py port                show which port it is on
  VIA=wifi .venv/bin/python tools/buddy.py send status   use Wi-Fi even with the cable in

Wi-Fi needs tools/wifi_setup.py run once (it saves the access key in ~/.config/desk-buddy/network.json).
"""
import base64
import glob
import json
import os
import sys
import time
import urllib.parse
import urllib.request

NET_FILE = os.path.expanduser("~/.config/desk-buddy/network.json")


def usb_port():
    return os.environ.get("PORT") or next(iter(sorted(glob.glob("/dev/cu.usbmodem*"))), None)


def read_for(ser, seconds):
    end = time.time() + seconds
    buf = b""
    while time.time() < end:
        chunk = ser.read(256)
        if chunk:
            buf += chunk
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                print(line.decode(errors="replace").rstrip("\r"), flush=True)
    if buf:
        print(buf.decode(errors="replace"), flush=True)


def open_usb(port):
    import serial  # pyserial, installed with esptool

    # The ESP32-C6's built-in USB resets the chip when RTS is high and DTR is low. macOS raises both on
    # open; pyserial then applies DTR before RTS, so asking for both low passes through that reset state.
    # Leaving both high (the default) never does, and closing drops both together.
    ser = serial.Serial()
    ser.port, ser.baudrate, ser.timeout = port, 115200, 0.1
    ser.open()
    return ser


def send_wifi(command):
    try:
        with open(NET_FILE) as f:
            cfg = json.load(f)
    except (OSError, ValueError):
        sys.exit("No board on USB, and Wi-Fi isn't set up yet (run tools/wifi_setup.py with the cable in).")
    host = os.environ.get("HOST") or cfg.get("host") or "desk-buddy.local"
    body = urllib.parse.urlencode({"c": command}).encode()
    auth = base64.b64encode(f"buddy:{cfg['key']}".encode()).decode()
    req = urllib.request.Request(f"http://{host}/cmd", data=body, headers={"Authorization": "Basic " + auth})
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    try:
        with opener.open(req, timeout=8) as r:
            print(r.read().decode(errors="replace"), end="")
    except Exception as e:
        sys.exit(f"Couldn't reach the buddy at {host} over Wi-Fi: {e}")


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ("listen", "send", "port"):
        sys.exit(__doc__)
    cmd = sys.argv[1]
    port = None if os.environ.get("VIA") == "wifi" else usb_port()

    if cmd == "port":
        print(port or "no board on USB")
        return
    if cmd == "send" and len(sys.argv) < 3:
        sys.exit("send needs a command, e.g. send poke")
    if not port:
        if cmd == "listen":
            sys.exit("No board on USB. listen needs the cable; over Wi-Fi use: send status")
        send_wifi(sys.argv[2])
        return

    ser = open_usb(port)
    try:
        if cmd == "listen":
            read_for(ser, float(sys.argv[2]) if len(sys.argv) > 2 else 10)
        else:
            ser.write(("\n" + sys.argv[2] + "\n").encode())  # leading \n clears any half-typed junk
            read_for(ser, float(sys.argv[3]) if len(sys.argv) > 3 else 3)
    finally:
        ser.close()


if __name__ == "__main__":
    main()
