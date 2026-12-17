"""Bluetooth setup demo on two boards: a phone-like client sets the group, name and friends over Bluetooth LE.

Usage: chat/.venv/bin/python demo/setup.py [portA] [portB]
Needs bleak (chat/.venv/bin/pip install bleak) and Bluetooth access for the app it runs in: run it from
Terminal.app or iTerm after allowing that app under System Settings > Privacy & Security > Bluetooth.
It reads the setup code with the serial command SETUP code, which exists for tests like this one.
Prints a transcript and PASS/FAIL per check, exits non-zero on any FAIL.
"""
import asyncio
import os
import re
import sys
import threading
import time

import serial
from bleak import BleakClient, BleakScanner

PORTS = sys.argv[1:3] if len(sys.argv) >= 3 else ["/dev/cu.usbmodem101", "/dev/cu.usbmodem1101"]
QUIET = ("GPS ", "PEER ", "#")  # every 2 seconds, too noisy for the transcript
UNLOCK = "424f0002-ceeb-4013-a183-aeb2de5dbed2"
GROUP = "424f0003-ceeb-4013-a183-aeb2de5dbed2"
NAME = "424f0004-ceeb-4013-a183-aeb2de5dbed2"
FRIENDS = "424f0005-ceeb-4013-a183-aeb2de5dbed2"
PRESETS = "424f0006-ceeb-4013-a183-aeb2de5dbed2"
DEFAULT_PRESETS = ["Waar ben je?", "Kom naar mij", "Wacht op mij", "Alles goed", "Bij de bar", "Ga naar huis"]
DEMO = bytes.fromhex("DE300001") + b"Kickstarter demo"  # the built-in demo group: ID and key
PREFIXES = ("Buddy-", "Vindje-")  # ../firmware and ../firmware-display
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

    async def await_line(self, pattern, since, timeout):
        """Like wait, but lets the Bluetooth event loop run meanwhile."""
        end = time.time() + timeout
        while True:
            m = self.wait(pattern, since, 0)
            if m or time.time() > end:
                return m
            await asyncio.sleep(0.1)

    def info(self):
        """GROUP, NAME, FRIEND and PRESETTEXT lines from INFO: (group, name or None, {id: name}, [presets])."""
        since = self.mark()
        self.send("INFO")
        self.wait(r"GROUP ", since, 3)
        time.sleep(0.5)
        lines = self.lines[since:]
        group = next((l[6:] for l in lines if l.startswith("GROUP ")), None)
        name = next((l[5:] for l in lines if l.startswith("NAME ")), None)
        friends = dict(l[7:].split(" ", 1) for l in lines if l.startswith("FRIEND "))
        self.presets = [l.split(" ", 2)[2] for l in lines if l.startswith("PRESETTEXT ")]
        return group, name, friends

    def hard_reset(self):
        """Pulls EN low through RTS, the way esptool does: the board restarts as after a power cut."""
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

    async def open_setup(self):
        """SETUP on, then the code the board shows on its screen (read over serial for this test)."""
        since = self.mark()
        self.send("SETUP on")
        await self.await_line(r"SETUP open$", since, 3)
        self.send("SETUP code")
        m = await self.await_line(r"SETUP code (\d{6})$", since, 3)
        return m.group(1) if m else None

    async def connect(self):
        names = [p + self.id for p in PREFIXES]
        found = await BleakScanner.find_device_by_filter(
            lambda dev, adv: (adv.local_name or dev.name) in names, timeout=15)
        if not found:
            return None
        client = BleakClient(found)
        await client.connect()
        say(f"{self.name} ~ connected over Bluetooth to {found.name}")
        return client


results = []


def check(name, ok, detail=""):
    results.append(ok)
    say(f"{'PASS' if ok else 'FAIL'}  {name}{'  (' + detail + ')' if detail else ''}")


async def advertised(boards, seconds=6):
    """IDs of the boards heard in a scan."""
    devices = await BleakScanner.discover(timeout=seconds, return_adv=True)
    names = {adv.local_name or dev.name for dev, adv in devices.values()}
    return [b.id for b in boards if any(p + b.id in names for p in PREFIXES)]


async def write(board, client, uuid, value, label):
    say(f"{board.name} ~ write {label}")
    await client.write_gatt_char(uuid, value, response=True)


async def setup(board, group, name, friends, presets=None):
    """Opens the window and writes group, name, friends and, if given, presets; returns what the board answered.
    Before valid presets it writes a list with one preset of 27 characters, which the board must refuse."""
    say(f"--- {board.name}: setup over Bluetooth")
    code = await board.open_setup()
    client = await board.connect()
    if not code or not client:
        return {"open": False}
    since = board.mark()
    await write(board, client, UNLOCK, code.encode(), "the code from the screen")
    unlocked = await board.await_line(r"SETUP unlocked$", since, 5)
    await write(board, client, GROUP, group, f"group {group[:4].hex().upper()} and its key")
    await write(board, client, NAME, name.encode(), f"name {name!r}")
    await write(board, client, FRIENDS, friends.encode(), f"friends {friends!r}")
    refused = None
    if presets is not None:
        if presets:
            since_bad = board.mark()
            await write(board, client, PRESETS, ("x" * 27).encode(), "a preset of 27 characters")
            refused = bool(await board.await_line(r"SETUP bad value$", since_bad, 5))
        await write(board, client, PRESETS, "\n".join(presets).encode(), f"presets {presets!r}")
    joined = await board.await_line(rf"GROUP {group[:4].hex().upper()}$", since, 5)
    await asyncio.sleep(1)
    read_name = (await client.read_gatt_char(NAME)).decode()
    read_friends = (await client.read_gatt_char(FRIENDS)).decode()
    read_presets = (await client.read_gatt_char(PRESETS)).decode().split("\n")
    say(f"{board.name} ~ read name {read_name!r}, friends {read_friends!r}, presets {read_presets!r}")
    try:
        key = await client.read_gatt_char(GROUP)
        say(f"{board.name} ~ read group gave {len(key)} bytes")
        group_read = True
    except Exception as e:  # the characteristic has no read property
        say(f"{board.name} ~ read group refused: {e}")
        group_read = False
    since_close = board.mark()
    await client.disconnect()
    closed = await board.await_line(r"SETUP closed$", since_close, 5)
    return {"open": True, "unlocked": bool(unlocked), "joined": bool(joined), "name": read_name,
            "friends": read_friends, "presets": read_presets, "too_long_refused": refused, "group_read": group_read,
            "closed": bool(closed)}


async def main():
    a = Board("A", PORTS[0])
    b = Board("B", PORTS[1])
    n = int(time.time()) % 50000 + 1000
    gid, key = os.urandom(4), os.urandom(16)
    names = {a: "Anna", b: "Bram"}
    presets = ["Waar ben je?", "Ik ben hier", "Kom naar mij toe", "Ik ben bij het hoofdpodium"]  # the last is 26
    try:
        say("--- a. setup closed: no advert, no code")
        heard = await advertised([a, b])
        since = a.mark()
        a.send("SETUP code")
        refused = a.wait(r"ERR setup closed$", since, 3)
        check("a. setup closed: neither board advertises and SETUP code is refused", not heard and bool(refused),
              f"heard {heard}")

        say("--- b. A opens setup, a client writes a wrong code three times")
        code = await a.open_setup()
        heard = await advertised([a])
        client = await a.connect()
        check("b. setup open: A advertises with its ID", heard == [a.id] and bool(client), f"heard {heard}")
        wrong = f"{(int(code) + 1) % 1000000:06d}"
        since = a.mark()
        await write(a, client, UNLOCK, wrong.encode(), f"wrong code {wrong}")
        bad = await a.await_line(r"SETUP wrong code$", since, 5)
        await write(a, client, GROUP, gid + key, "a group without unlocking")
        locked = await a.await_line(r"SETUP locked$", since, 5)
        group, _, _ = a.info()
        check("b. wrong code rejected, group write refused, group unchanged",
              bool(bad) and bool(locked) and group == "DE300001", f"GROUP {group}")
        for _ in range(2):
            try:
                await write(a, client, UNLOCK, wrong.encode(), f"wrong code {wrong}")
            except Exception as e:  # the board may drop the link right after the third
                say(f"A ~ write failed: {e}")
        closed = await a.await_line(r"SETUP closed$", since, 5)
        await asyncio.sleep(2)
        connected = client.is_connected
        if connected:
            await client.disconnect()
        check("b. three wrong codes close the window and drop the link", bool(closed) and not connected)

        say(f"--- c. both boards get group {gid.hex().upper()}, a name and each other as friend")
        got = {}
        for board, other in ((a, b), (b, a)):
            got[board] = await setup(board, gid + key, names[board], f"{other.id} {names[other]}",
                                     presets if board is a else None)
            r = got[board]
            check(f"c. {board.name} unlocked with the code and took group, name and friend",
                  r["open"] and r["unlocked"] and r["joined"] and r["name"] == names[board]
                  and r["friends"] == f"{other.id} {names[other]}", str(r))
            check(f"c. {board.name}: reading the group characteristic fails", r["open"] and not r["group_read"])
            check(f"c. {board.name}: disconnecting after the writes closes the window", r.get("closed", False))
        check("c. A refused a preset of 27 characters and took 4 presets, B kept the 6 defaults",
              got[a].get("too_long_refused") is True and got[a].get("presets") == presets
              and got[b].get("presets") == DEFAULT_PRESETS, f"A {got[a].get('presets')}, B {got[b].get('presets')}")
        heard = await advertised([a, b])
        check("c. windows closed: neither board advertises", not heard, f"heard {heard}")

        say("--- d. both boards lose power and start again")
        for board in (a, b):
            board.hard_reset()
        ok = True
        for board, other in ((a, b), (b, a)):
            group, name, friends = board.info()
            ok = ok and group == gid.hex().upper() and name == names[board] and friends == {other.id: names[other]}
            ok = ok and board.presets == (presets if board is a else DEFAULT_PRESETS)
            say(f"    {board.name}: GROUP {group}, NAME {name}, FRIENDS {friends}, PRESETS {board.presets}")
        check("d. group, name, friends and presets survive a hard reset", ok)

        say("--- e. A sends a message and both share test positions")
        sa, sb = a.mark(), b.mark()
        a.send(f"SEND {n} hallo via bluetooth groep")
        result = a.wait(rf"(DELIVERED|FAILED) {n}\b", sa, 15)
        msg = b.wait(rf"MSG {a.id} {n} \S+ \S+ (.*)$", sb, 1)
        check("e. A's message reaches B in the new group", bool(msg and result and result.group(1) == "DELIVERED"),
              f"B got {msg.group(1) if msg else None!r}, A says {result.group(1) if result else None}")
        sb = b.mark()
        b.send("SETPOS 52.3776 4.8925")
        time.sleep(1)
        a.send("SETPOS 52.3731 4.8925")
        peer = b.wait(rf"PEER {a.id} ", sb, 40)
        _, _, friends = b.info()
        check("e. B's locate data has A, and B knows A by name (the screen shows the name)",
              bool(peer) and friends.get(a.id) == names[a], f"PEER {'yes' if peer else 'no'}, FRIEND {friends}")
    finally:
        say("--- f. clean up over Bluetooth: demo group, no name, no friends, default presets")
        for board in (a, b):
            board.send("SETPOS off")
        for board in (a, b):
            try:
                r = await setup(board, DEMO, "", "", [])
                say(f"    {board.name}: {r}")
            except Exception as e:
                say(f"{board.name} ~ Bluetooth clean up failed: {e}")
            board.send("SETUP off")
        ok = True
        for board in (a, b):
            group, name, friends = board.info()
            if group != "DE300001":
                board.send("GROUP demo")  # leave the board usable even if Bluetooth failed
            ok = ok and group == "DE300001" and name is None and not friends and board.presets == DEFAULT_PRESETS
        check("f. both on the demo group with no name or friends and the default presets", ok)

    passed = sum(results)
    print(f"\n{passed}/{len(results)} checks passed")
    sys.exit(0 if passed == len(results) else 1)


asyncio.run(main())
