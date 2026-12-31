#!/usr/bin/env python3
"""Check when the Terminal Server uses a user name from a Telnet client (the
NEW-ENVIRON option's USER variable): only with the TELNET_USERNAME option.

Runs a private, loopback-only Terminal Server.
"""
import argparse
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time

from server_fixture import create_ctrl

IAC, DONT, DO, WONT, WILL, SB, SE = 255, 254, 253, 252, 251, 250, 240
TERM_TYPE, NEW_ENVIRON = 24, 39
USER = 'Caller'
SENT_USER = bytes([IAC, SB, NEW_ENVIRON, 0, 0]) + b'USER\x01' + USER.encode() + bytes([IAC, SE])


def call(port, offer):
    """Answer as a client that knows its user's name, up to a login or password prompt.
    With 'offer', don't wait to be asked for the name.
    Returns the last prompt, and the server's NEW-ENVIRON commands."""
    commands = []
    text = b''
    data = b''
    with socket.create_connection(('127.0.0.1', port), 5) as sock:
        sock.settimeout(.5)
        if offer:
            sock.sendall(bytes([IAC, WILL, NEW_ENVIRON]) + SENT_USER)
        deadline = time.monotonic() + 25
        while time.monotonic() < deadline:
            try:
                received = sock.recv(4096)
                if not received:
                    break
                data += received
            except socket.timeout:
                if text.rstrip().endswith(b'Password:'):
                    return 'password', commands
                if text.rstrip().endswith(b'Login:'):
                    return 'login', commands
                continue
            while data:
                if data[0] != IAC:
                    end = data.find(bytes([IAC]))
                    end = len(data) if end < 0 else end
                    text += data[:end]
                    data = data[end:]
                    # Color changes follow the prompts
                    while b'\x1b[' in text:
                        start = text.index(b'\x1b[')
                        stop = next((i for i in range(start + 2, len(text)) if text[i] >= 0x40), None)
                        if stop is None:
                            break
                        text = text[:start] + text[stop + 1:]
                    continue
                if len(data) < 3:
                    break
                if data[1] == SB:
                    end = data.find(bytes([IAC, SE]))
                    if end < 0:
                        break
                    if data[2] == NEW_ENVIRON:
                        commands.append('SEND')
                        sock.sendall(SENT_USER)
                    elif data[2] == TERM_TYPE:
                        sock.sendall(bytes([IAC, SB, TERM_TYPE, 0]) + b'ansi' + bytes([IAC, SE]))
                    data = data[end + 2:]
                    continue
                if data[1] < WILL:
                    data = data[2:]
                    continue
                command, option = data[1:3]
                data = data[3:]
                if option == NEW_ENVIRON:
                    commands.append({DO: 'DO', DONT: 'DONT'}.get(command, str(command)))
                    if command == DO and not offer:
                        sock.sendall(bytes([IAC, WILL, option]))
                elif command == DO:
                    sock.sendall(bytes([IAC, WILL if option == TERM_TYPE else WONT, option]))
    raise AssertionError(f'no prompt: {commands} {text[-500:]!r}')


def check(sbbs, ctrl, root, enabled):
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        port = s.getsockname()[1]
    ini = ctrl / 'sbbs.ini'
    ini.write_text(f'[Global]\nCtrlDirectory={ctrl}\nTempDirectory={root}/temp\n'
                   'Interface=127.0.0.1\nBindRetryCount=0\nLoginAttemptDelay=0\nLoginAttemptThrottle=0\n'
                   f'[BBS]\nTelnetPort={port}\nFirstNode=1\nLastNode=1\n'
                   'Options=NO_HOST_LOOKUP | NO_EVENTS' + (' | TELNET_USERNAME' if enabled else '') + '\n')
    log = root / 'server.log'
    failures = []
    with log.open('wb') as out:
        proc = subprocess.Popen([sbbs, 'nd', 'f-', 'm-', 'w-', 's-', ini], cwd=root, stdin=subprocess.PIPE,
                                stdout=out, stderr=subprocess.STDOUT, env=dict(os.environ, SBBSCTRL=str(ctrl)))
        try:
            deadline = time.monotonic() + 15
            while b'Telnet Server listening' not in log.read_bytes():
                if proc.poll() is not None or time.monotonic() > deadline:
                    raise AssertionError('no Terminal Server')
                time.sleep(.1)
            for calls, offer in enumerate((False, True), 1):
                prompt, commands = call(port, offer)
                expected = 'password' if enabled else 'login'
                if prompt != expected:
                    failures.append(f'{enabled=} {offer=}: {prompt} prompt, not {expected}')
                asked = 'DO' in commands or 'SEND' in commands
                if asked != enabled:
                    failures.append(f'{enabled=} {offer=}: server sent {commands}')
                if offer and not enabled and commands != ['DONT']:
                    failures.append(f'{enabled=} {offer=}: offer answered with {commands}')
                deadline = time.monotonic() + 15
                while b'(0 node threads remain, %u clients served)' % calls not in log.read_bytes():
                    if time.monotonic() > deadline:
                        raise AssertionError('the node is still in use')
                    time.sleep(.1)
        except Exception:
            print(log.read_text(errors='replace')[-2500:])
            raise
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
            proc.stdin.close()
    return failures


def main(sbbs, jsexec, root):
    ctrl = create_ctrl(root)
    (root / 'text/answer.asc').write_text('Welcome\n')
    subprocess.run([jsexec, '-n', '-c', ctrl, '-r',
                    f'var u = system.new_user("{USER}"); u.security.level = 50; u.security.password = "CALLERPW";'],
                   check=True, cwd=root)
    failures = check(sbbs, ctrl, root, False) + check(sbbs, ctrl, root, True)
    if failures:
        raise SystemExit('\n'.join(failures))
    print('Telnet user name checks passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sbbs', required=True, type=Path)
    parser.add_argument('--jsexec', required=True, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        main(args.sbbs.resolve(), args.jsexec.resolve(), Path(directory))
