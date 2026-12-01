"""Closed-group demo on two boards: messages only reach boards with the same group ID and key.

Usage: chat/.venv/bin/python demo/groups.py [portA] [portB]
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
        self.name, self.lines, self.id = name, [], None
        self.ser = serial.Serial()
        self.ser.port, self.ser.baudrate, self.ser.timeout = port, 115200, 0.1
        self.ser.dtr = self.ser.rts = False  # set before open: toggling them resets the board
        self.ser.open()
        threading.Thread(target=self._read, daemon=True).start()
        # Opening the port may reset the board: ask until it answers with its ID.
        for _ in range(15):
            self.send("INFO", echo=False)
            m = self.wait(r"ID (\w{4})$", 0, 1)
            if m:
                self.id = m.group(1)
                say(f"{name} on {port} is board {self.id}")
                return
        raise SystemExit(f"{name} on {port} did not answer")

    def _read(self):
        buf = b""
        while True:
            buf += self.ser.read(self.ser.in_waiting or 1)
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode("utf-8", "replace").strip()
                if line:
                    self.lines.append(line)
                    if not line.startswith(QUIET):
                        say(f"{self.name} < {line}")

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


a = Board("A", PORTS[0])
b = Board("B", PORTS[1])
n = int(time.time()) % 50000 + 1000
text = "hallo groep"
gid, key = new_group()

try:
    say(f"--- a. both boards join new group {gid}")
    joined = a.join(gid, key), b.join(gid, key)
    msg, result, _ = send(a, b, n, text)
    check("a. same group: message arrives and is confirmed",
          joined == (gid, gid) and msg == text and result == "DELIVERED", f"B got {msg!r}, A says {result}")

    say("--- b. test positions 500 m apart")
    sb = b.mark()
    b.send("SETPOS 52.3776 4.8925")
    time.sleep(1)  # the boards send a position right away; keep them from talking over each other
    a.send("SETPOS 52.3731 4.8925")
    peer = b.wait(rf"PEER {a.id} \S+ \S+ \S+ (4[5-9]\d|5[0-4]\d) ", sb, 40)
    if peer:
        say(f"B < {peer.group(0)}...")
    check("b. B sees A at about 500 m", bool(peer), f"{peer.group(1)} m" if peer else "no PEER line")
    a.send("SETPOS off")
    b.send("SETPOS off")

    say("--- c. B moves to another group")
    gid2, key2 = new_group()
    b.join(gid2, key2)
    n += 1
    msg, result, sb = send(a, b, n, text)
    foreign = b.wait(rf"FOREIGN {gid} \S+ ([0-9A-F]+)$", sb, 0)
    plain = f"M {a.id} {n} {text}".encode()
    dump = bytes.fromhex(foreign.group(1)) if foreign else b""
    leaked = [plain[i:i + 4] for i in range(len(plain) - 3) if plain[i:i + 4] in dump]
    if foreign:
        say(f"    plaintext  {plain.hex().upper()}  {plain.decode()!r}")
        say(f"    on the air {foreign.group(1)}  (group ID, nonce, start of ciphertext)")
    check("c. other group: no message, B logs FOREIGN with A's group ID, A gets FAILED",
          msg is None and result == "FAILED" and bool(foreign), f"MSG {msg!r}, A says {result}")
    check("c. FOREIGN bytes hold none of the plaintext", bool(foreign) and not leaked,
          f"{len(leaked)} 4-byte runs of plaintext found")

    say("--- d. B joins A's group ID with a wrong key")
    b.join(gid, os.urandom(16).hex())
    n += 1
    msg, result, sb = send(a, b, n, text)
    check("d. wrong key: B logs BADTAG, no message", msg is None and b.seen(r"BADTAG ", sb) and result == "FAILED",
          f"MSG {msg!r}, A says {result}")

    say("--- e. B rejoins A's group with the right key")
    b.join(gid, key)
    n += 1
    msg, result, _ = send(a, b, n, text)
    check("e. right key again: message arrives and is confirmed", msg == text and result == "DELIVERED",
          f"B got {msg!r}, A says {result}")
finally:
    say("--- f. both boards back on the demo group")
    demo = a.join("demo"), b.join("demo")
    check("f. both on the demo group", demo[0] is not None and demo[0] == demo[1], f"GROUP {demo[0]} / {demo[1]}")

passed = sum(results)
print(f"\n{passed}/{len(results)} checks passed")
sys.exit(0 if passed == len(results) else 1)
