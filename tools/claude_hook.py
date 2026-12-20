#!/usr/bin/env python3
"""Claude Code hook: show what Claude is doing on the Desk Buddy.

Claude Code runs this on its hook events (see README, "Claude status buddy") with the event as
JSON on stdin. It keeps a small per-session state file, works out one overall state across all
open sessions, and sends it to the board only when it changes (or once a minute while busy, so
the board knows the Mac is still there). It uses the USB cable when the board is plugged in,
otherwise Wi-Fi (after tools/wifi_setup.py; the access key is in ~/.config/desk-buddy/network.json):

    claude working 2      a session is busy (2 = how many are)
    claude waiting 1      a session needs you: a permission prompt or a question
    claude idle 0         nothing running
    celebrate             a long turn just finished
    mood happy 1.5        a short turn just finished
    mood sad 4            a turn ended in an error

It never prints, never blocks Claude (the hooks run async) and always exits 0: if the board is
off, out of reach, busy being flashed, or anything else goes wrong, it does nothing. After a
failed Wi-Fi send it waits 30 s before trying again, so an absent buddy costs almost nothing.

Headless runs (claude -p, Agent SDK scripts) are skipped so scheduled jobs don't wake the buddy.
Set DESK_BUDDY_ALL=1 in their environment to include them.

Debug: tail ~/.local/state/desk-buddy/hook.log
Force a route for testing: DESK_BUDDY_VIA=usb or DESK_BUDDY_VIA=wifi
Test without Claude:  echo '{"hook_event_name":"UserPromptSubmit","session_id":"t"}' | tools/claude_hook.py
"""

import fcntl
import glob
import json
import os
import sys
import time

STATE_DIR = os.path.expanduser("~/.local/state/desk-buddy")
STATE_FILE = os.path.join(STATE_DIR, "sessions.json")
LOCK_FILE = os.path.join(STATE_DIR, "lock")
PAUSE_FILE = os.path.join(STATE_DIR, "paused")  # tools/flash.sh holds this while flashing
LOG_FILE = os.path.join(STATE_DIR, "hook.log")
NET_FILE = os.path.expanduser("~/.config/desk-buddy/network.json")  # {"host": ..., "key": ...}

WORKING_STALE = 20 * 60  # a session busy this long with no events is treated as idle
WAITING_STALE = 90 * 60
IDLE_FORGET = 12 * 3600  # forget sessions idle this long (closed without SessionEnd)
REFRESH = 60  # resend an unchanged busy state this often
BIG_TURN = 20  # turns at least this long (seconds) get the full celebration
NET_TIMEOUT = 1.5  # seconds: the name lookup, and connecting
REPLY_TIMEOUT = 4  # seconds for the reply once connected (its Wi-Fi naps to save battery: 0.2-0.7 s is normal)
NET_BACKOFF = 30  # after a failed Wi-Fi send, don't try again for this long

ASK_TOOLS = {"AskUserQuestion", "ExitPlanMode"}
WAITING_NOTIFICATIONS = {"permission_prompt", "elicitation_dialog"}


def event_effect(data):
    """Return (new session state or None, extra board command or None, forget session)."""
    ev = data.get("hook_event_name", "")
    tool = data.get("tool_name", "")
    if ev == "SessionStart":
        return "idle", None, False
    if ev == "SessionEnd":
        return None, None, True
    if ev == "UserPromptSubmit":
        return "working", None, False
    if ev == "PreToolUse":
        return ("waiting" if tool in ASK_TOOLS else "working"), None, False
    if ev in ("PostToolUse", "PostToolUseFailure", "PermissionDenied", "ElicitationResult"):
        return "working", None, False
    if ev in ("PermissionRequest", "Elicitation"):
        return "waiting", None, False
    if ev == "Notification":
        kind = data.get("notification_type", "")
        msg = (data.get("message") or "").lower()
        if kind in WAITING_NOTIFICATIONS or (not kind and "permission" in msg):
            return "waiting", None, False
        return None, None, False
    if ev == "Stop":
        return "idle", "done", False
    if ev == "StopFailure":
        return "idle", "sad", False
    if ev == "Interrupt":
        return "idle", None, False
    return None, None, False


def overall(sessions):
    busy = [s for s in sessions.values() if s.get("state") in ("working", "waiting")]
    if any(s["state"] == "waiting" for s in busy):
        return "waiting", len(busy)
    if busy:
        return "working", len(busy)
    return "idle", 0


def prune(sessions, now):
    for sid in list(sessions):
        s = sessions[sid]
        age = now - s.get("seen", 0)
        if s.get("state") == "working" and age > WORKING_STALE:
            s["state"] = "idle"
        elif s.get("state") == "waiting" and age > WAITING_STALE:
            s["state"] = "idle"
        elif age > IDLE_FORGET:
            del sessions[sid]


def send_usb(port_path, lines):
    import serial  # only when there is something to send: keeps the common path fast

    # Default DTR/RTS on open: setting them both low first resets the C6 (see tools/buddy.py).
    # exclusive=True takes a flock, so this backs off while esptool has the port.
    with serial.Serial(port_path, 115200, timeout=0.2, write_timeout=0.5, exclusive=True) as port:
        port.write(("\n" + "\n".join(lines) + "\n").encode())  # leading \n clears any half line
        port.flush()


def load_net():
    try:
        with open(NET_FILE) as f:
            cfg = json.load(f)
        return cfg if cfg.get("key") else None
    except (OSError, ValueError):
        return None


def resolve(host):
    """desk-buddy.local -> IP, giving up after NET_TIMEOUT (a missing .local name can hang ~5 s)."""
    import socket
    import threading

    found = []

    def look():
        try:
            found.append(socket.getaddrinfo(host, 80, socket.AF_INET, socket.SOCK_STREAM)[0][4][0])
        except OSError:
            pass

    t = threading.Thread(target=look, daemon=True)
    t.start()
    t.join(NET_TIMEOUT)
    return found[0] if found else None


class NotThere(Exception):
    """Couldn't connect at all: wrong address, buddy off or out of range."""


def post(ip, key, lines):
    """POST the commands to the buddy; returns its reply (ends with its status line)."""
    import base64
    import http.client  # plain HTTP on the local network; never goes through a proxy
    import urllib.parse

    body = urllib.parse.urlencode({"c": "\n".join(lines)})
    auth = base64.b64encode(f"buddy:{key}".encode()).decode()
    conn = http.client.HTTPConnection(ip, 80, timeout=NET_TIMEOUT)
    try:
        try:
            conn.connect()
        except OSError as e:
            raise NotThere(f"{type(e).__name__}: {e}")
        conn.sock.settimeout(REPLY_TIMEOUT)
        conn.request("POST", "/cmd", body, {"Authorization": "Basic " + auth,
                                            "Content-Type": "application/x-www-form-urlencoded"})
        r = conn.getresponse()
        reply = r.read(4000).decode(errors="replace")
    finally:
        conn.close()
    if r.status != 200 or "desk-buddy v" not in reply:
        raise OSError(f"HTTP {r.status}: not the buddy, or the key doesn't match")
    return reply


def send_wifi(st, lines):
    cfg = load_net()
    if not cfg:
        return False
    now = time.time()
    if now - st.get("net_fail", 0) < NET_BACKOFF:
        return False
    ip = st.get("ip")
    for _ in range(2):  # the remembered address first, then look the name up again
        if not ip:
            ip = resolve(cfg.get("host") or "desk-buddy.local")
            if not ip:
                break
        try:
            post(ip, cfg["key"], lines)
            st["ip"] = ip
            st.pop("net_fail", None)
            return True
        except NotThere as e:
            log(f"wifi: no buddy at {ip}: {e}")
            if st.get("ip") != ip:
                break  # a fresh lookup that also failed
            st.pop("ip", None)
            ip = None
        except Exception as e:
            # Connected but no good reply (slow, or a bad key). Don't resend now: it may already have
            # acted on it (a second celebration). Not marked sent, so the next event tries again.
            log(f"wifi send to {ip} failed: {type(e).__name__}: {e}")
            return False
    st["net_fail"] = now
    return False


def send(st, lines):
    """Send the lines to the board. Returns "usb", "wifi", or "" if they didn't go out."""
    try:
        if time.time() - os.path.getmtime(PAUSE_FILE) < 600:
            return ""  # being flashed (a stale pause file older than 10 min is ignored)
    except OSError:
        pass
    via = os.environ.get("DESK_BUDDY_VIA", "")
    ports = sorted(glob.glob("/dev/cu.usbmodem*"))
    if ports and via != "wifi":
        send_usb(ports[0], lines)
        return "usb"
    if via != "usb" and send_wifi(st, lines):
        return "wifi"
    return ""


def log(line):
    try:
        if os.path.exists(LOG_FILE) and os.path.getsize(LOG_FILE) > 200_000:
            os.replace(LOG_FILE, LOG_FILE + ".1")
        with open(LOG_FILE, "a") as f:
            f.write(time.strftime("%m-%d %H:%M:%S ") + line + "\n")
    except OSError:
        pass


def main():
    started = time.time()  # async hooks can reach the lock out of order; this keeps them in order
    ep = os.environ.get("CLAUDE_CODE_ENTRYPOINT", "")
    if ep.startswith("sdk") and not os.environ.get("DESK_BUDDY_ALL"):
        return
    try:
        data = json.load(sys.stdin)
    except ValueError:
        return
    sid = data.get("session_id") or "unknown"
    new_state, extra, forget = event_effect(data)
    if new_state is None and extra is None and not forget:
        return

    os.makedirs(STATE_DIR, exist_ok=True)
    with open(LOCK_FILE, "w") as lock:
        for _ in range(160):  # wait up to ~8 s for other hook runs (a Wi-Fi send can take ~5 s)
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                break
            except OSError:
                time.sleep(0.05)
        else:
            return

        try:
            with open(STATE_FILE) as f:
                st = json.load(f)
        except (OSError, ValueError):
            st = {}
        sessions = st.setdefault("sessions", {})
        sent = st.setdefault("sent", {})
        now = time.time()

        s = sessions.get(sid)
        if s and started < s.get("t", 0):
            return  # an older event that lost the race to a newer one: ignore it
        if forget:
            sessions.pop(sid, None)
        else:
            if s is None:
                s = sessions[sid] = {"state": "idle", "turn": now}
            was = s["state"]
            if new_state in ("working", "waiting") and was == "idle":
                s["turn"] = now  # a turn starts
            if new_state:
                s["state"] = new_state
            s["t"] = started
            s["seen"] = now
            s["ep"] = ep
            if extra == "done":
                extra = "celebrate" if was != "idle" and now - s.get("turn", now) >= BIG_TURN else "smile"

        prune(sessions, now)
        state, busy = overall(sessions)
        lines = []
        line = f"claude {state} {busy}"
        if line != sent.get("line") or (state != "idle" and now - sent.get("at", 0) > REFRESH):
            lines.append(line)
        lines += {"celebrate": ["celebrate"], "smile": ["mood happy 1.5"], "sad": ["mood sad 4"]}.get(extra, [])

        via = ""
        if lines:
            try:
                via = send(st, lines)
            except Exception as e:  # board unplugged mid-write, port busy...
                log(f"send failed: {type(e).__name__}: {e}")
            if via:
                sent.update(line=line, at=now)
        log(f"{data.get('hook_event_name')} {data.get('tool_name', '')} [{sid[:8]} {ep}] -> "
            f"{state} {busy} {'+'.join(lines) if lines else '(no change)'}"
            f"{'' if not lines else (' via ' + via) if via else ' NOT SENT'}")

        tmp = STATE_FILE + ".tmp"
        with open(tmp, "w") as f:
            json.dump(st, f)
        os.replace(tmp, STATE_FILE)


if __name__ == "__main__":
    try:
        main()
    except Exception:
        pass
    sys.exit(0)
