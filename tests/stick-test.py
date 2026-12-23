# Purpose: Exercise the real test datagram socket via Ctrl's numeric corner.
import os
import socket
import subprocess
import time
from pathlib import Path


def run(action):
    return subprocess.check_output(["./padboard", action], text=True).strip()


if os.environ.get("PADBOARD_HEADLESS") != "1":
    raise RuntimeError("Requires a headless test server")

with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as client:
    client.connect(
        str(Path(os.environ["XDG_RUNTIME_DIR"]) / "padboard-test-stick.sock")
    )
    client.send(b"cycle")
    run("status")
    if run("select") != "space":
        raise AssertionError("Datagram cycle did not select Space")
    client.send(b"cycle")
    run("status")
    if run("select") != "g":
        raise AssertionError("Datagram cycle did not restore G")
    for packet in [b"release", b"reset", b"space", b"backspace"]:
        run("shift")
        client.send(packet)
        run("status")
        if run("select") != "g":
            raise AssertionError(f"{packet} left Shift held")
    for action in ["left"] * 4 + ["down", "down"]:
        run(action)
    client.send(b"24000 -24000")
    run("status")
    time.sleep(5.1)
    client.send(b"0 0")
    for packet in [
        b"32000 0",
        b"24000 -24000",
        b"reset",
        b"0 0",
        b"28000 -28000",
        b"0 0",
    ]:
        client.send(packet)
    for _ in range(8):
        run("status")
    run("up")
    run("up")
    for _ in range(4):
        run("right")
    if run("select") != "-":
        raise AssertionError("Datagram flick failed to enable numeric mode")
    run("symbols")
