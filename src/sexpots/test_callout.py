"""Exercise the SEXPOTS callout protocol and a direct SIP call in each direction."""
from contextlib import contextmanager
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

from test_sip import HOST, call, local_port, receive


def connect(port):
    return socket.create_connection((HOST, port), timeout=5)


@contextmanager
def running_server(exe, ini, status_port):
    with subprocess.Popen([exe, ini]) as server:
        try:
            end = time.monotonic() + 10
            while True:
                try:
                    with connect(status_port):
                        break
                except ConnectionRefusedError:
                    if server.poll() is not None or time.monotonic() > end:
                        raise
                    time.sleep(.1)
            yield
        finally:
            server.terminate()
            try:
                server.wait(timeout=10)
            except subprocess.TimeoutExpired:
                server.kill()
                raise
        assert server.returncode == 0


def response(sock):
    line = bytearray()
    while not line.endswith(b"\r\n"):
        ch = sock.recv(1)
        if not ch or len(line) > 128:
            raise AssertionError(f"Invalid protocol response {line!r}")
        line.extend(ch)
    return bytes(line[:-2])


def command(sock, text):
    sock.sendall(text + b"\r\n")
    return response(sock)


def reserve(status, first=b"AUTH TEST PASSWORD"):
    deadline = time.monotonic() + 15
    result = command(status, first)
    while result == b"BUSY" and time.monotonic() < deadline:
        time.sleep(.1)
        result = command(status, b"ACQUIRE")
    assert re.fullmatch(rb"OK [0-9a-f]{64}", result), result
    return result[3:]


def outgoing(helper, status, data, status_port, remote_hangup=False):
    port = local_port()
    with subprocess.Popen([helper, "-p", str(port), "-L", "-A", HOST, "-s"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as peer:
        try:
            peer.stdin.write(b"ATS0=1\r")
            receive(peer.stdout, b"OK")
            data.sendall(f"ATX3DTsip:test@{HOST}:{port}\r".encode())
            receive(data, b"CONNECT", 90)
            receive(peer.stdout, b"CONNECT", 90)
            assert command(status, b"DCD") == b"OK 1"
            with connect(status_port) as other:
                assert command(other, b"AUTH TEST PASSWORD") == b"BUSY"
                assert b"STATE=BUSY DCD=1" in command(other, b"STATUS")
                assert command(other, b"HANGUP") == b"ERROR"
                assert command(other, b"DRAIN") == b"ERROR"
            payload = b"command\x00\xff\r\nNO CARRIER\r\n+++binary"
            data.sendall(payload)
            receive(peer.stdout, payload)
            peer.stdin.write(payload[::-1])
            receive(data, payload[::-1])
            if remote_hangup:
                # A result-looking payload does not signal a hangup. Loss
                # of carrier must wake a blocked reader without a DCD poll.
                peer.stdin.write(payload)
                receive(data, payload)
                peer.stdin.close()
                peer.wait(timeout=10)
                data.settimeout(10)
                assert data.recv(4096) == b""
                assert command(status, b"DCD") == b"OK 0"
                data.shutdown(socket.SHUT_WR)
                assert command(status, b"DRAIN") == b"ERROR"
                return
            # The status socket can overtake the last data segment.
            tail = b"last block\x00\xff" * 80 + b"\x06"
            data.sendall(tail)
            data.shutdown(socket.SHUT_WR)
            status.settimeout(15)
            assert command(status, b"DRAIN") == b"OK"
            receive(peer.stdout, tail)
            assert data.recv(1) == b""
            assert command(status, b"DCD") == b"OK 0"
            assert command(status, b"DRAIN") == b"ERROR"
        finally:
            peer.stdin.close()
            try:
                peer.wait(timeout=10)
            except subprocess.TimeoutExpired:
                peer.kill()
                raise


def cancel_dial(control, data):
    # A ringing modem might never print NO CARRIER. Check the SIP transaction.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer:
        peer.bind((HOST, 0))
        peer.settimeout(5)
        port = peer.getsockname()[1]
        data.sendall(f"ATX3DTsip:test@{HOST}:{port}\r".encode())
        invite, addr = peer.recvfrom(8192)
        assert invite.startswith(b"INVITE ")

        def reply(request, status):
            headers = [b"SIP/2.0 " + status]
            for line in request.split(b"\r\n")[1:]:
                if line.startswith((b"Via:", b"From:", b"Call-ID:", b"CSeq:")):
                    headers.append(line)
                if line.startswith(b"To:"):
                    headers.append(line + b";tag=unanswered")
            headers.append(b"Content-Length: 0\r\n\r\n")
            peer.sendto(b"\r\n".join(headers), addr)

        reply(invite, b"180 Ringing")
        assert command(control, b"DCD") == b"OK 0"
        control.close()
        while data.recv(4096):
            pass
        cancel, source = peer.recvfrom(8192)
        assert source == addr and cancel.startswith(b"CANCEL "), cancel[:100]
        reply(cancel, b"200 OK")
        reply(invite, b"487 Request Terminated")


def exercise(helper, listener, sip_port, status_port, data_port):
    with connect(status_port) as bad:
        assert command(bad, b"AUTH wrong") == b"ERROR"
    with connect(data_port) as bad:
        assert command(bad, b"AUTH TEST PASSWORD") == b"ERROR"
    with connect(status_port) as control:
        old = reserve(control)
        assert b"STATE=RESERVED DCD=0" in command(control, b"STATUS")
        time.sleep(15.2)
        assert b"STATE=IDLE" in command(control, b"STATUS")
        with connect(data_port) as expired:
            assert command(expired, b"AUTH " + old) == b"ERROR"
        old = reserve(control, b"ACQUIRE")
        assert command(control, b"QUIT") == b"OK"
    with connect(status_port) as control:
        token = reserve(control)
        assert token != old
        with connect(data_port) as bad:
            assert command(bad, b"AUTH " + old) == b"ERROR"
        with connect(data_port) as data:
            data.sendall(b"AUTH " + token + b"\r\nAT\r")
            assert response(data) == b"OK"
            receive(data, b"OK")
            assert b"STATE=ACTIVE DCD=0" in command(control, b"STATUS")
            with connect(data_port) as replay:
                assert command(replay, b"AUTH " + token) == b"ERROR"
            outgoing(helper, control, data, status_port)
        token = reserve(control, b"ACQUIRE")
        with connect(data_port) as data:
            assert command(data, b"AUTH " + token) == b"OK"
            outgoing(helper, control, data, status_port, remote_hangup=True)
        token = reserve(control, b"ACQUIRE")
        with connect(data_port) as data:
            assert command(data, b"AUTH " + token) == b"OK"
            cancel_dial(control, data)

    # A reservation alone must not intercept an incoming call.
    with connect(status_port) as control:
        token = reserve(control)
        def connected():
            assert b"STATE=BUSY DCD=1" in command(control, b"STATUS")
            with connect(data_port) as bad:
                assert command(bad, b"AUTH " + token) == b"ERROR"
        call(helper, listener, sip_port, True, connected)
        token = reserve(control, b"ACQUIRE")
        with connect(data_port) as data:
            assert command(data, b"AUTH " + token) == b"OK"
        # The control socket survives a data disconnect. Wait for reset.
        end = time.monotonic() + 10
        while b"STATE=IDLE DCD=0" not in command(control, b"STATUS"):
            assert time.monotonic() < end
            time.sleep(.1)


def main(sexpots, helper):
    os.environ["SIP_LISTEN_ADDR"] = HOST
    with tempfile.TemporaryDirectory() as temp, socket.socket() as listener:
        root = Path(temp)
        exe = shutil.copy(sexpots, root / "sexpots")
        listener.bind((HOST, 0))
        listener.listen()
        listener.settimeout(15)
        with socket.socket() as status, socket.socket() as data:
            status.bind((HOST, 0))
            data.bind((HOST, 0))
            status_port, data_port = status.getsockname()[1], data.getsockname()[1]
        sip_port = local_port()
        ini = root / "test.ini"
        ini.write_text(f"""[Callout]
Enabled=true
CtrlDirectory={root}
StatusPort={status_port}
DataPort={data_port}
[SIP]
Enabled=true
Port={sip_port}
AcceptFrom={HOST}
[TCP]
Host={HOST}
Port={listener.getsockname()[1]}
[Telnet]
Enabled=false
""")
        (root / "main.ini").write_text("password=\n")
        assert subprocess.run([exe, ini], timeout=10).returncode != 0
        (root / "main.ini").write_text("password=TEST PASSWORD\n")
        with running_server(exe, ini, status_port):
            exercise(helper, listener, sip_port, status_port, data_port)
    print("Callout loopback passed")


if __name__ == "__main__":
    main(*sys.argv[1:])
