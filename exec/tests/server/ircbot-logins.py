#!/usr/bin/env python3
"""Check that the IRC bot's IDENT and PASS commands ignore password case (#1594).

Runs exec/ircbot.js against a minimal, loopback-only IRC server.
"""
import argparse
from pathlib import Path
import socket
import subprocess
import tempfile
import time

from server_fixture import ROOT, create_ctrl

# User name: password as stored in the user record
USERS = {'Upper': 'UPPERPW1', 'Lower': 'lowerpw1', 'Mixed': 'MixedPw1'}


class Bot:
    def __init__(self, listener):
        self.sock = listener.accept()[0]
        self.sock.settimeout(.2)
        self.data = b''
        self.wait('USER ')
        self.send(':irc.example 001 TestBot :Welcome')

    def send(self, line):
        self.sock.sendall(line.encode() + b'\r\n')

    def wait(self, *texts, seconds=15):
        """Return which of the texts arrives first, dropping what came before it"""
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            while b'\n' in self.data:
                line, self.data = self.data.split(b'\n', 1)
                for text in texts:
                    if text in line.decode('latin1'):
                        return text
            try:
                data = self.sock.recv(4096)
            except socket.timeout:
                continue
            if not data:
                break
            self.data += data
        raise AssertionError(f'no reply containing {texts}')

    def command(self, nick, text, *replies):
        self.send(f':{nick}!user@host.example PRIVMSG TestBot :{text}')
        return self.wait(*replies)


def main(jsexec, root):
    ctrl = create_ctrl(root)
    subprocess.run([jsexec, '-n', '-c', ctrl, '-r', ''.join(
        f'var u = system.new_user("{name}"); u.security.level = 50; u.security.password = "{pw}";'
        for name, pw in USERS.items())], check=True, cwd=root)
    # The password property stores uppercase: put the other spellings in the file
    tab = root / 'data/user/user.tab'
    original = tab.read_bytes()
    for pw in USERS.values():
        assert original.count(pw.upper().encode()) == 1, pw
        original = original.replace(pw.upper().encode(), pw.encode())
    tab.write_bytes(original)
    failures = []
    with socket.create_server(('127.0.0.1', 0)) as listener:
        listener.settimeout(20)
        (ctrl / 'ircbot.ini').write_text(
            'command_prefix=TestBot\nreal_name=Test\n[server_Test]\naddresses=127.0.0.1\n'
            f'nick=TestBot\nport={listener.getsockname()[1]}\nchannels=#test\n'
            f'[module_Admin]\nglobal=true\ndir={ROOT}/exec/ircbots/admin/\n')
        log = root / 'bot.log'
        with log.open('wb') as out:
            proc = subprocess.Popen([jsexec, '-n', '-c', ctrl, ROOT / 'exec/ircbot.js'], cwd=root,
                                    stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT)
            try:
                bot = Bot(listener)
                for nick, pw in USERS.items():
                    bot.send(f':{nick}!user@host.example JOIN #test')
                    ok, bad = 'You are now recognized', 'Incorrect password'
                    for attempt, expected in [(pw + 'x', bad), (pw, ok), (pw.lower(), ok), (pw.upper(), ok)]:
                        if bot.command(nick, 'IDENT ' + attempt, ok, bad) != expected:
                            failures.append(f'IDENT: stored {pw}, typed {attempt}: not "{expected}"')
                    # PASS needs the access that IDENT gives, so skip it when IDENT is broken
                    if any(pw in f for f in failures):
                        continue
                    ok, bad = 'Your password has now been set', 'Password mismatch'
                    for attempt, expected in [(pw + 'x', bad), (pw, ok), (pw.lower(), ok), (pw.upper(), ok)]:
                        tab.write_bytes(original)
                        if bot.command(nick, f'PASS NEWPASS1 {attempt}', ok, bad) != expected:
                            failures.append(f'PASS: stored {pw}, typed {attempt}: not "{expected}"')
                    tab.write_bytes(original)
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
    if failures:
        raise SystemExit('\n'.join(failures))
    print('IRC bot login checks passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--jsexec', required=True, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        main(args.jsexec.resolve(), Path(directory))
