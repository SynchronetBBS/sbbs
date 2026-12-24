"""Exercise DRAIN with simulated serial flow control and carrier loss."""
import os
from pathlib import Path
import shutil
import socket
import sys
import tempfile
import time
import tty

from test_callout import HOST, command, connect, receive, reserve, running_server


def wait_status(control, field):
    end = time.monotonic() + 5
    while field not in command(control, b"STATUS"):
        assert time.monotonic() < end, field
        time.sleep(.05)


def exercise(master, status_port, data_port):
    with connect(status_port) as control:
        control.settimeout(15)
        token = reserve(control)
        for mode in (b"S", b"D", b"O"):
            with connect(data_port) as data:
                assert command(data, b"AUTH " + token) == b"OK"
                data.sendall(mode)
                wait_status(control, b"DCD=1")
                # Stalled CTS leaves bytes queued behind the blocked write,
                # so the bridge cannot observe the FIN before DRAIN.
                data.sendall(b"x" * 8192 if mode == b"S" else b"last")
                data.shutdown(socket.SHUT_WR)
                if mode != b"S":
                    receive(master, b"last", 5)
                if mode == b"O":
                    # Fetch the successful result only after reset.
                    assert data.recv(1) == b""
                    wait_status(control, b"STATE=IDLE")
                start = time.monotonic()
                result = command(control, b"DRAIN")
                assert result == (b"OK" if mode == b"O" else b"ERROR"), (mode, result)
                if mode == b"S":
                    assert time.monotonic() - start >= 9
                assert command(control, b"DCD") == b"OK 0"
                assert command(control, b"DRAIN") == b"ERROR"
            token = reserve(control, b"ACQUIRE")


def main(exe):
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        (root / "main.ini").write_text("password=TEST PASSWORD\n")
        with socket.socket() as status, socket.socket() as data:
            status.bind((HOST, 0))
            data.bind((HOST, 0))
            sp, dp = status.getsockname()[1], data.getsockname()[1]
        master, slave = os.openpty()
        try:
            tty.setraw(slave)
            (root / "serial.ini").write_text(f"""[COM]
Device={os.ttyname(slave)}
NullModem=true
[Callout]
Enabled=true
CtrlDirectory={root}
StatusPort={sp}
DataPort={dp}
""")
            with os.fdopen(master, "rb", buffering=0, closefd=False) as stream:
                with running_server(shutil.copy(exe, root / "sexpots"), root / "serial.ini", sp):
                    exercise(stream, sp, dp)
        finally:
            os.close(master)
            os.close(slave)
    print("Serial callout drain passed")


if __name__ == "__main__":
    main(sys.argv[1])
