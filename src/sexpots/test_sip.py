"""Test two direct SIP calls to SEXPOTS using D-Modem's embed_cat."""
import os
from pathlib import Path
import select
import shutil
import socket
import subprocess
import sys
import tempfile
import time

HOST = "127.0.0.1"


def local_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((HOST, 0))
        return sock.getsockname()[1]


def receive(stream, marker, timeout=20):
    data = bytearray()
    end = time.monotonic() + timeout
    while marker not in data:
        if not select.select([stream], [], [], max(0, end - time.monotonic()))[0]:
            raise TimeoutError(f"Waiting for {marker!r}, got {data[-256:]!r}")
        chunk = os.read(stream.fileno(), 4096)
        if not chunk:
            raise EOFError(f"Waiting for {marker!r}, got {data[-256:]!r}")
        data.extend(chunk)


def call(helper, listener, port, remote_hangup, connected=None):
    with subprocess.Popen([helper, "-p", str(local_port()), "-s"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as caller:
        try:
            caller.stdin.write(b"AT\r")
            receive(caller.stdout, b"OK")
            caller.stdin.write(f"ATX3DTsip:bbs@{HOST}:{port}\r".encode())
            receive(caller.stdout, b"CONNECT", 90)
            with listener.accept()[0] as conn:
                if connected:
                    connected()
                conn.sendall(b"Welcome to the test BBS\r\n")
                receive(caller.stdout, b"Welcome to the test BBS")
                # Result codes in the data stream must not drop carrier.
                data = b"\x00\xff\r\nNO CARRIER\r\nStill connected"
                caller.stdin.write(data)
                receive(conn, data)
                if remote_hangup:
                    caller.stdin.close()
                    caller.wait(timeout=10)
                    conn.settimeout(10)
                    if conn.recv(4096):
                        raise AssertionError("Modem result leaked into BBS data")
            if not remote_hangup:
                receive(caller.stdout, b"NO CARRIER")
        finally:
            caller.stdin.close()
            try:
                caller.wait(timeout=10)
            except subprocess.TimeoutExpired:
                caller.kill()
                raise
        assert caller.returncode == 0


def main(sexpots, helper):
    os.environ["SIP_LISTEN_ADDR"] = HOST
    with tempfile.TemporaryDirectory() as temp, socket.socket() as listener:
        listener.bind((HOST, 0))
        listener.listen()
        listener.settimeout(15)
        port = local_port()
        ini = Path(temp) / "sip.ini"
        ini.write_text(f"""[SIP]
Enabled=true
Port={port}
AcceptFrom={HOST}
[TCP]
Host={HOST}
Port={listener.getsockname()[1]}
[Telnet]
Enabled=false
""")
        # Keep any sexpots.ini beside the real executable out of this test.
        exe = shutil.copy(sexpots, Path(temp) / "sexpots")
        with subprocess.Popen([exe, ini]) as server:
            try:
                for remote in (True, False):
                    time.sleep(2)
                    assert server.poll() is None
                    call(helper, listener, port, remote)
                time.sleep(2)
                assert server.poll() is None
            finally:
                server.terminate()
                try:
                    server.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    server.kill()
                    raise
            assert server.returncode == 0
    print("SIP loopback passed")


if __name__ == "__main__":
    main(*sys.argv[1:])
