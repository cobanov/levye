#!/usr/bin/env python3
"""Run console commands on the running levye listen server over Source RCON (127.0.0.1:27015, choso only).

Usage: python rcon.py "give weapon_crowbar" "use weapon_crowbar"
An argument like sleep:0.1 waits that many seconds before the next command.
The password is in sdk/game/mod_hl2mp/cfg/levye_local.cfg on choso, which is not in the repo.
"""
import pathlib
import re
import socket
import struct
import sys
import time

AUTH, EXEC = 3, 2


def packet(req_id, kind, body):
    data = body.encode() + b"\x00\x00"
    return struct.pack("<iii", len(data) + 8, req_id, kind) + data


def read(sock):
    size = struct.unpack("<i", sock.recv(4))[0]
    data = b""
    while len(data) < size:
        data += sock.recv(size - len(data))
    req_id, kind = struct.unpack("<ii", data[:8])
    return req_id, kind, data[8:-2].decode(errors="replace")


cfg = pathlib.Path.home() / "levye/sdk/game/mod_hl2mp/cfg/levye_local.cfg"
password = re.search(r'rcon_password\s+"([^"]+)"', cfg.read_text()).group(1)

sock = socket.create_connection(("127.0.0.1", 27015), timeout=5)
sock.sendall(packet(1, AUTH, password))
while True:
    req_id, kind, _ = read(sock)
    if kind == 2:
        if req_id == -1:
            sys.exit("rcon: wrong password")
        break

for n, command in enumerate(sys.argv[1:], start=10):
    if command.startswith("sleep:"):
        time.sleep(float(command[6:]))
        continue
    sock.sendall(packet(n, EXEC, command))
    sock.settimeout(0.3)
    try:
        while True:
            _, _, text = read(sock)
            if text:
                print(text, end="" if text.endswith("\n") else "\n")
    except socket.timeout:
        pass
