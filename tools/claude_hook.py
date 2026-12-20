#!/usr/bin/env python3
"""Claude Code hook: show what Claude is doing on the Desk Buddy.

Claude Code runs this on its hook events (see README, "Claude status buddy") with the event as
JSON on stdin. It keeps a small per-session state file, works out one overall state across all
open sessions, and sends it to the board over USB only when it changes (or once a minute while
busy, so the board knows the Mac is still there):

    claude working 2      a session is busy (2 = how many are)
    claude waiting 1      a session needs you: a permission prompt or a question
    claude idle 0         nothing running
    celebrate             a long turn just finished
    mood happy 1.5        a short turn just finished
    mood sad 4            a turn ended in an error

It never prints, never blocks Claude (the hooks run async) and always exits 0: if the board is
unplugged, busy being flashed, or anything else goes wrong, it does nothing.

Headless runs (claude -p, Agent SDK scripts) are skipped so scheduled jobs don't wake the buddy.
Set DESK_BUDDY_ALL=1 in their environment to include them.

Debug: tail ~/.local/state/desk-buddy/hook.log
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

WORKING_STALE = 20 * 60  # a session busy this long with no events is treated as idle
WAITING_STALE = 90 * 60
IDLE_FORGET = 12 * 3600  # forget sessions idle this long (closed without SessionEnd)
REFRESH = 60  # resend an unchanged busy state this often
BIG_TURN = 20  # turns at least this long (seconds) get the full celebration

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


def send(lines):
    """Write the lines to the board. True if they went out."""
    try:
        if time.time() - os.path.getmtime(PAUSE_FILE) < 600:
            return False  # being flashed (a stale pause file older than 10 min is ignored)
    except OSError:
        pass
    ports = sorted(glob.glob("/dev/cu.usbmodem*"))
    if not ports:
        return False
    import serial  # only when there is something to send: keeps the common path fast

    # Default DTR/RTS on open: setting them both low first resets the C6 (see tools/buddy.py).
    # exclusive=True takes a flock, so this backs off while esptool has the port.
    with serial.Serial(ports[0], 115200, timeout=0.2, write_timeout=0.5, exclusive=True) as port:
        port.write(("\n" + "\n".join(lines) + "\n").encode())  # leading \n clears any half line
        port.flush()
    return True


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
        for _ in range(40):  # wait up to ~2 s for other hook runs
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

        ok = False
        if lines:
            try:
                ok = send(lines)
            except Exception as e:  # board unplugged mid-write, port busy...
                log(f"send failed: {type(e).__name__}: {e}")
            if ok:
                sent.update(line=line, at=now)
        log(f"{data.get('hook_event_name')} {data.get('tool_name', '')} [{sid[:8]} {ep}] -> "
            f"{state} {busy} {'+'.join(lines) if lines else '(no change)'}{'' if ok or not lines else ' NOT SENT'}")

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
