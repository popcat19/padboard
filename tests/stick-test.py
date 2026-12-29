# Purpose: Exercise stick lifecycle and modifier flicks through the real socket.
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
    for command, value in [
        (b"right", "h"),
        (b"repeat-right", "j"),
        (b"left", "h"),
        (b"repeat-left", "g"),
    ]:
        client.send(command)
        run("status")
        if run("select") != value:
            raise AssertionError(f"{command} did not move to {value}")
    run("release")
    client.send(b"repeat-left")
    run("status")
    if run("select") != "g":
        raise AssertionError("repeat continued after release")
    for packet, expected in [(b"shift-down", "G"), (b"shift-up", "g")]:
        client.send(packet)
        run("status")
        if [run("select"), run("select")] != [expected, expected]:
            raise AssertionError(f"{packet} did not update held Shift")
    for packet in [b"release", b"reset", b"space", b"backspace"]:
        run("shift")
        client.send(packet)
        run("status")
        if run("select") != "g":
            raise AssertionError(f"{packet} left Shift held")
    ls = Path(os.environ["XDG_RUNTIME_DIR"]) / "padboard-test-stick.ls"
    assert not ls.exists()
    run("comb")
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as left:
        left.connect(str(ls))
        for sample, expected in [
            (b"10921 0", "g"),
            (b"10922 0", "h"),
            (b"32766 0", "j"),
            (b"6000 0", "j"),
            (b"32766 0", "j"),
        ]:
            left.send(sample)
            run("status")
            assert run("select") == expected
        run("jump-nav")
        assert run("left") == "cursorLeft"
        run("jump-nav")
        assert run("select") == "j"
        left.send(b"-32767 0")
        run("status")
        assert run("select") == "j"
        left.send(b"0 0")
        run("status")
        left.send(b"-32766 0")
        run("status")
        assert run("select") == "g"
        run("comb")
        assert not ls.exists()
    run("comb")
    client.send(b"release")
    run("status")
    assert not ls.exists()
    run("cycle")
    for _ in range(2):
        run("left")
    hide = b"24000 -24000"
    client.send(hide)
    run("status")
    time.sleep(5.1)
    client.send(b"0 0")
    if run("status") != "shown":
        raise AssertionError("Expired flick closed the keyboard")
    for packet in [hide, b"reset", b"0 0"]:
        client.send(packet)
        run("status")
    client.send(hide)
    client.send(b"0 0")
    for _ in range(50):
        status = subprocess.run(["./padboard", "status"], capture_output=True)
        if status.returncode == 1:
            break
        time.sleep(0.01)
    else:
        raise AssertionError("Meta southeast did not hide the keyboard")
    run("show")
    assert ls.is_socket()
    run("left")
    assert run("select") == "tab"
    for action in ("cycle", "up", "left", "up"):
        run(action)
    assert run("select") == "g"
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as again:
        again.connect(str(ls.with_suffix(".sock")))
        again.send(b"shift-down")
        assert run("select") == "G"
        run("hide")
        run("show")
        assert run("select") == "g"
