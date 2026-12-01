"""Saved-data and replay demo on two boards: a board keeps its data through a power cut and drops replayed packets.

Usage: chat/.venv/bin/python demo/saved.py [portA] [portB]
Prints a transcript and PASS/FAIL per check, exits non-zero on any FAIL.
"""
import os
import re
import sys
import threading
import time

import serial

PORTS = sys.argv[1:3] if len(sys.argv) >= 3 else ["/dev/cu.usbmodem101", "/dev/cu.usbmodem1101"]
QUIET = ("GPS ", "PEER ", "#")  # every 2 seconds, too noisy for the transcript
T0 = time.time()


def say(text):
    print(f"{time.time() - T0:6.1f}  {text}", flush=True)


class Board:
    def __init__(self, name, port):
        self.name, self.port, self.lines, self.id = name, port, [], None
        self.open()
        self.hello()

    def open(self):
        self.ser = serial.Serial()
        self.ser.port, self.ser.baudrate, self.ser.timeout = self.port, 115200, 0.1
        self.ser.dtr = self.ser.rts = False  # set before open: toggling them resets the board
        self.ser.open()
        threading.Thread(target=self._read, args=(self.ser,), daemon=True).start()

    def hello(self, since=0):
        # Opening the port may reset the board: ask until it answers with its ID.
        for _ in range(15):
            self.send("INFO", echo=False)
            m = self.wait(r"ID (\w{4})$", since, 1)
            if m:
                self.id = m.group(1)
                say(f"{self.name} on {self.port} is board {self.id}")
                return
        raise SystemExit(f"{self.name} on {self.port} did not answer")

    def _read(self, ser):
        buf = b""
        try:
            while True:
                buf += ser.read(ser.in_waiting or 1)
                while b"\n" in buf:
                    raw, buf = buf.split(b"\n", 1)
                    line = raw.decode("utf-8", "replace").strip()
                    if line:
                        self.lines.append(line)
                        if not line.startswith(QUIET):
                            say(f"{self.name} < {line}")
        except (serial.SerialException, OSError, TypeError):
            pass  # the board restarted and its port went away

    def send(self, line, echo=True):
        if echo:
            say(f"{self.name} > {line}")
        self.ser.write((line + "\n").encode())

    def mark(self):
        return len(self.lines)

    def wait(self, pattern, since, timeout):
        """First line from index `since` on that matches, waiting up to `timeout` seconds."""
        end = time.time() + timeout
        while True:
            for line in self.lines[since:]:
                m = re.match(pattern, line)
                if m:
                    return m
            if time.time() > end:
                return None
            time.sleep(0.05)

    def seen(self, pattern, since):
        return any(re.match(pattern, line) for line in self.lines[since:])

    def join(self, gid, key=None):
        since = self.mark()
        self.send(f"GROUP {gid} {key}" if key else f"GROUP {gid}")
        want = gid if key else r"\w{8}"  # the INFO replies at start also print GROUP lines
        m = self.wait(f"GROUP ({want})$", since, 3)
        return m.group(1) if m else None

    def hard_reset(self):
        """Pulls EN low through RTS, the way esptool does: the board restarts as after a power cut.
        Returns the line index from where the boot output starts."""
        say(f"--- {self.name} hard reset")
        since = self.mark()
        try:
            self.ser.rts = True
            time.sleep(0.1)
            self.ser.rts = False
        except (serial.SerialException, OSError):
            pass
        self.ser.close()
        for _ in range(50):  # the USB port goes away for a moment
            time.sleep(0.2)
            try:
                self.open()
                break
            except (serial.SerialException, OSError):
                pass
        else:
            raise SystemExit(f"{self.name} on {self.port} did not come back")
        self.hello(since)
        return since


results = []


def check(name, ok, detail=""):
    results.append(ok)
    say(f"{'PASS' if ok else 'FAIL'}  {name}{'  (' + detail + ')' if detail else ''}")


def new_group():
    return os.urandom(4).hex().upper(), os.urandom(16).hex()


def send(a, b, n, text):
    """A sends message n; returns (MSG on B, DELIVERED or FAILED on A, B's lines since the send)."""
    sa, sb = a.mark(), b.mark()
    a.send(f"SEND {n} {text}")
    result = a.wait(rf"(DELIVERED|FAILED) {n}\b", sa, 15)
    time.sleep(0.5)
    msg = b.wait(rf"MSG {a.id} {n} \S+ \S+ (.*)$", sb, 0)
    return msg.group(1) if msg else None, result.group(1) if result else None, sb


def replay(a, b, frame):
    """A sends the recorded frame again; returns (B's REPLAY line, whether B showed a message)."""
    sb = b.mark()
    a.send(f"RAWTX {frame}")
    rep = b.wait(rf"REPLAY {a.id} \d+$", sb, 5)
    time.sleep(1)
    return rep, b.seen(r"MSG ", sb)


def recorded(a, b, n, sb):
    """The frame of A's message n that B decoded: the last RAW line before its MSG line."""
    frame = None
    for line in b.lines[sb:]:
        if line.startswith("RAW "):
            frame = line[4:]
        elif line.startswith(f"MSG {a.id} {n} "):
            return frame
    return None


a = Board("A", PORTS[0])
b = Board("B", PORTS[1])
n = int(time.time()) % 50000 + 1000
text = "hallo na de stroomstoring"
gid, key = new_group()

try:
    say(f"--- a. both boards join new group {gid}, B records every frame")
    joined = a.join(gid, key), b.join(gid, key)
    b.send("SNIFF on")
    msg, result, sb = send(a, b, n, text)
    frame = recorded(a, b, n, sb)
    check("a. message arrives and B records its frame", joined == (gid, gid) and msg == text and bool(frame),
          f"B got {msg!r}, frame {len(frame or '') // 2} bytes")

    say("--- b. A sends the recorded frame again")
    rep, shown = replay(a, b, frame)
    check("b. B drops the replay", bool(rep) and not shown, rep.group(0) if rep else "no REPLAY line")

    say("--- c. test positions 500 m apart")
    sb = b.mark()
    b.send("SETPOS 52.3776 4.8925")
    time.sleep(1)  # the boards send a position right away; keep them from talking over each other
    a.send("SETPOS 52.3731 4.8925")
    peer = b.wait(rf"PEER {a.id} \S+ \S+ \S+ (4[5-9]\d|5[0-4]\d) ", sb, 40)
    check("c. B sees A at about 500 m", bool(peer), f"{peer.group(1)} m" if peer else "no PEER line")

    say("--- d. A sends one more message, B loses power within 5 seconds and starts again")
    a.send("SETPOS off")  # no new position from A, so B can only show the saved one
    time.sleep(1)
    n += 1
    text = "net voor de stroomstoring"
    t_msg = time.time()
    msg, result, sb = send(a, b, n, text)
    frame2 = recorded(a, b, n, sb)
    late = time.time() - t_msg if msg else None
    say(f"    A sent the message {late:.1f} s ago, well within the 60 s lazy save" if msg else "    B got no message")
    sb = b.hard_reset()
    b.send("INFO")
    same = b.wait(rf"GROUP {gid}$", sb, 5)
    old = b.wait(rf"PEER {a.id} \S+ \S+ (-?\d+) ", sb, 5)
    last = b.wait(rf"LAST {a.id} (.*)$", sb, 5)
    if old:
        say(f"B < {old.group(0)}...")
    check("d. B keeps its group, A's position (age -1) and the last message",
          bool(same) and bool(old) and old.group(1) == "-1" and bool(last) and last.group(1) == text,
          f"GROUP {'same' if same else 'lost'}, PEER age {old.group(1) if old else 'none'}, "
          f"LAST {last.group(1) if last else None!r}")
    rep, shown = replay(a, b, frame)
    check("d. B still drops the replay after the restart", bool(rep) and not shown,
          rep.group(0) if rep else "no REPLAY line")
    rep, shown = replay(a, b, frame2)
    check("d. B drops a replay of the message that came in just before the power cut",
          bool(frame2) and late is not None and late < 5 and bool(rep) and not shown,
          rep.group(0) if rep else "no REPLAY line")

    say("--- e. A loses power and starts again")
    a.hard_reset()
    n += 1
    msg, result, _ = send(a, b, n, "weer terug")
    check("e. B accepts A's next message: A's counter carried on", msg == "weer terug" and result == "DELIVERED",
          f"B got {msg!r}, A says {result}")

    say(f"--- e. B leaves for another group and comes back to {gid}, A sends the first recorded frame again")
    other_gid, other_key = new_group()
    back = b.join(other_gid, other_key), b.join(gid, key)
    rep, shown = replay(a, b, frame)
    check("e. B still drops the replay after rejoining the group", back == (other_gid, gid) and bool(rep) and not shown,
          rep.group(0) if rep else "no REPLAY line")
finally:
    say("--- f. clean up: no test position, no sniffing, both boards back on the demo group")
    for board in (a, b):
        board.send("SETPOS off")
        board.send("SNIFF off")
    demo = a.join("demo"), b.join("demo")
    check("f. both on the demo group", demo[0] is not None and demo[0] == demo[1], f"GROUP {demo[0]} / {demo[1]}")

passed = sum(results)
print(f"\n{passed}/{len(results)} checks passed")
sys.exit(0 if passed == len(results) else 1)
