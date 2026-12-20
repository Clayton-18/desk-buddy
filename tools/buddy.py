"""Talk to the Desk Buddy over USB serial.

  .venv/bin/python tools/buddy.py listen [seconds]    print what it says (default 10 s)
  .venv/bin/python tools/buddy.py send "poke" [secs]  send a command, print replies (default 3 s)
  .venv/bin/python tools/buddy.py port                show which port it is on
"""
import glob
import os
import sys
import time

import serial  # pyserial, installed with esptool


def find_port():
    port = os.environ.get("PORT") or next(iter(sorted(glob.glob("/dev/cu.usbmodem*"))), None)
    if not port:
        sys.exit("No board found. Plug it in with a USB data cable.")
    return port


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


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ("listen", "send", "port"):
        sys.exit(__doc__)
    cmd = sys.argv[1]
    port = find_port()
    if cmd == "port":
        print(port)
        return
    # The ESP32-C6's built-in USB resets the chip when RTS is high and DTR is low. macOS raises both on
    # open; pyserial then applies DTR before RTS, so asking for both low passes through that reset state.
    # Leaving both high (the default) never does, and closing drops both together.
    ser = serial.Serial()
    ser.port, ser.baudrate, ser.timeout = port, 115200, 0.1
    ser.open()
    try:
        if cmd == "listen":
            read_for(ser, float(sys.argv[2]) if len(sys.argv) > 2 else 10)
        else:
            if len(sys.argv) < 3:
                sys.exit("send needs a command, e.g. send poke")
            ser.write(("\n" + sys.argv[2] + "\n").encode())  # leading \n clears any half-typed junk
            read_for(ser, float(sys.argv[3]) if len(sys.argv) > 3 else 3)
    finally:
        ser.close()


if __name__ == "__main__":
    main()
