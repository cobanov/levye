#!/usr/bin/env python3
"""Smoke test for the portals, over RCON.

On levye_parkour it opens a portal on the floor of the tower's yard and one on the tower's
face, drops the player into the floor one and checks that they come out of the wall one.
It drives the game with the levye_* test commands, so it turns sv_cheats on.

Start the game with RCON open to this machine only, then run the test:

  sdk\\game\\mod_hl2mp_win64.exe -window -novid -usercon -ip 127.0.0.1 +rcon_password <password> +map levye_parkour
  set LEVYE_RCON_PASSWORD=<password>
  python repo\\scripts\\smoke_test.py

Without LEVYE_RCON_PASSWORD the password is read from rcon_password in the mod's
cfg\\levye_local.cfg. LEVYE_RCON is host:port (default 127.0.0.1:27015). The map changes to
levye_parkour if another one is loaded. Exit code 0 means the test passed.
"""
import math
import os
import pathlib
import re
import socket
import struct
import sys
import time

AUTH, EXEC, VALUE = 3, 2, 0


class Rcon:
    def __init__(self, host, port, password):
        self.sock = socket.create_connection((host, port), timeout=5)
        self.next_id = 10
        self._send(1, AUTH, password)
        while True:
            req_id, kind, _ = self._read()
            if kind == 2:
                if req_id == -1:
                    sys.exit("rcon: wrong password")
                return

    def _send(self, req_id, kind, body):
        data = body.encode() + b"\x00\x00"
        self.sock.sendall(struct.pack("<iii", len(data) + 8, req_id, kind) + data)

    def _read(self):
        head = b""
        while len(head) < 4:
            chunk = self.sock.recv(4 - len(head))
            if not chunk:
                raise ConnectionError("rcon: connection closed")
            head += chunk
        size = struct.unpack("<i", head)[0]
        data = b""
        while len(data) < size:
            chunk = self.sock.recv(size - len(data))
            if not chunk:
                raise ConnectionError("rcon: connection closed")
            data += chunk
        req_id, kind = struct.unpack("<ii", data[:8])
        return req_id, kind, data[8:-2].decode(errors="replace")

    def run(self, command):
        """Runs one command and returns its console output."""
        cmd_id, end_id = self.next_id, self.next_id + 1
        self.next_id += 2
        self._send(cmd_id, EXEC, command)
        # The server answers in order, so the reply to this empty packet marks the end of the output.
        self._send(end_id, VALUE, "")
        out = []
        while True:
            req_id, _, text = self._read()
            if req_id == end_id:
                break
            if req_id == cmd_id:
                out.append(text)
        return "".join(out)

    def close(self):
        self.sock.close()


def password():
    if os.environ.get("LEVYE_RCON_PASSWORD"):
        return os.environ["LEVYE_RCON_PASSWORD"]
    repo = pathlib.Path(__file__).resolve().parent.parent
    sdk = pathlib.Path(os.environ.get("LEVYE_SDK", repo.parent / "sdk"))
    cfg = sdk / "game" / "mod_hl2mp" / "cfg" / "levye_local.cfg"
    found = cfg.exists() and re.search(r'rcon_password\s+"([^"]+)"', cfg.read_text())
    if not found:
        sys.exit(f"Set LEVYE_RCON_PASSWORD, or put rcon_password in {cfg}")
    return found.group(1)


def connect(retry_for=0.0):
    host, _, port = os.environ.get("LEVYE_RCON", "127.0.0.1:27015").partition(":")
    deadline = time.time() + retry_for
    while True:
        try:
            return Rcon(host, int(port or 27015), password())
        except (OSError, ConnectionError):
            if time.time() > deadline:
                raise
            time.sleep(2)


NUM = r"(-?[\d.]+)"
VEC = rf"\({NUM} {NUM} {NUM}\)"


def info(rcon):
    """levye_info, parsed: the player, the crowbar and every portal."""
    text = rcon.run("levye_info")
    state = {"portals": []}
    m = re.search(rf"player origin {VEC}.*? weapon (\S+) thrown (-?\d)", text)
    if m:
        state["origin"] = tuple(map(float, m.groups()[:3]))
        state["weapon"], state["thrown"] = m.group(4), int(m.group(5))
    m = re.search(rf"crowbar anchored (\d) anchor {VEC}", text)
    if m:
        state["anchored"] = int(m.group(1))
        state["anchor"] = tuple(map(float, m.groups()[1:4]))
    for m in re.finditer(rf"levye_portal #(\d+) (\w+) origin {VEC} angles {VEC} normal {VEC} linked #(-?\d+)", text):
        g = m.groups()
        state["portals"].append({"index": int(g[0]), "color": g[1], "origin": tuple(map(float, g[2:5])),
                                 "normal": tuple(map(float, g[8:11])), "linked": int(g[11])})
    return state


def wait_for(rcon, test, what, seconds=4.0):
    deadline = time.time() + seconds
    while True:
        state = info(rcon)
        if test(state):
            return state
        if time.time() > deadline:
            fail(f"timed out waiting for {what}; last state {state}")
        time.sleep(0.2)


def fail(message):
    print("FAIL:", message)
    sys.exit(1)


def dist2d(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def open_portal(rcon, pitch, yaw, pos, want_normal):
    """Stands at pos, throws, opens a portal where the crowbar sticks, and returns that portal."""
    wait_for(rcon, lambda s: s.get("thrown") == 0, "the crowbar back in hand")
    rcon.run("levye_aim %g %g %g %g %g" % (pitch, yaw, *pos))
    time.sleep(0.3)
    rcon.run("levye_test")
    stuck = wait_for(rcon, lambda s: s.get("anchored") == 1, "the crowbar to stick")
    rcon.run("levye_portal")
    time.sleep(0.3)
    for portal in info(rcon)["portals"]:
        n = portal["normal"]
        if dist2d(portal["origin"], stuck["anchor"]) < 100 and sum(a * b for a, b in zip(n, want_normal)) > 0.7:
            return portal
    fail(f"no portal opened at the crowbar, stuck at {stuck['anchor']}")


def main():
    rcon = connect()
    rcon.run("sv_cheats 1")
    m = re.search(r"map\s*:\s*(\S+)", rcon.run("status"))
    if not m or m.group(1) != "levye_parkour":
        print("loading levye_parkour")
        rcon.run("map levye_parkour")
        rcon.close()
        time.sleep(5)
        rcon = connect(retry_for=60)
        rcon.run("sv_cheats 1")
    state = wait_for(rcon, lambda s: "origin" in s, "a player on the server", 60)
    if state["weapon"] != "weapon_crowbar":
        fail(f"player 1 holds {state['weapon']}, not the crowbar")
    if state["thrown"]:
        rcon.run("levye_test")  # call it back

    # The tower's yard: its floor is at z 0 and the tower's face at x 1664 looks back along -x.
    floor = open_portal(rcon, 40, 0, (1180, 0, 8), (0, 0, 1))
    wall = open_portal(rcon, -5, 0, (1400, 0, 8), (-1, 0, 0))
    print(f"floor portal #{floor['index']} at {floor['origin']}, wall portal #{wall['index']} at {wall['origin']}")
    floor = next(p for p in info(rcon)["portals"] if p["index"] == floor["index"])
    if floor["linked"] != wall["index"]:
        fail(f"the floor portal is linked to #{floor['linked']}, not to the wall portal")

    # Drop in through the floor portal: the player must come out of the wall one, in front of it.
    rcon.run("levye_aim 60 0 %g %g %g" % (floor["origin"][0], floor["origin"][1], floor["origin"][2] + 48))
    time.sleep(1.5)
    origin = info(rcon)["origin"]
    out = sum((o - w) * n for o, w, n in zip(origin, wall["origin"], wall["normal"]))
    if dist2d(origin, floor["origin"]) < 100 or dist2d(origin, wall["origin"]) > 400 or out < 0:
        fail(f"after the drop the player is at {origin}, not out of the wall portal at {wall['origin']}")
    print(f"player came out of the wall portal at {origin}")
    print("PASS")


if __name__ == "__main__":
    main()
