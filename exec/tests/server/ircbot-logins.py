#!/usr/bin/env python3
"""Check that the IRC bot's logins (IDENT, PASS and DCC chat) ignore password
case (#1594), that IDENT in a channel changes no password, and that a DCC chat
request or a malformed message doesn't stop the bot.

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


def dcc(bot, nick, password, *commands):
    """Return the bot's reply to a DCC chat login, then to each command"""
    with socket.create_server(('127.0.0.1', 0)) as listener:
        listener.settimeout(8)
        ip = int.from_bytes(socket.inet_aton('127.0.0.1'), 'big')
        bot.send(f':{nick}!user@host.example PRIVMSG TestBot '
                 f':\x01DCC CHAT CHAT {ip} {listener.getsockname()[1]}\x01')
        with listener.accept()[0] as chat, chat.makefile('rwb') as f:
            chat.settimeout(8)
            assert b'password' in f.readline()
            replies = []
            for line in (password, *commands):
                f.write(line.encode() + b'\r\n')
                f.flush()
                replies.append(f.readline().decode('latin1').strip())
            return replies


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
    (root / f'data/user/{list(USERS).index("Mixed") + 1:04}.ircbot.ini').write_text('masks=*mixed@home.example\n')
    failures = []
    with socket.create_server(('127.0.0.1', 0)) as listener:
        listener.settimeout(20)
        (ctrl / 'ircbot.ini').write_text(
            'command_prefix=BOT\nreal_name=Test\n[server_Test]\naddresses=127.0.0.1\n'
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
                    for attempt, expected in [(pw + 'x', 'Access Denied.'), (pw, 'Welcome aboard.'),
                                              (pw.lower(), 'Welcome aboard.'), (pw.upper(), 'Welcome aboard.')]:
                        if dcc(bot, nick, attempt) != [expected]:
                            failures.append(f'DCC: stored {pw}, typed {attempt}: not "{expected}"')
                # A chat has its user's access, even if the nick has not used IDENT. PASS needs level 50
                bot.send(':Mixed!user@host.example PART #test')
                bot.send(':Mixed!user@host.example JOIN #test')
                reply = dcc(bot, 'Mixed', 'mixedpw1', 'PASS NEWPASS1 wrong')[1]
                if 'Password mismatch' not in reply:
                    failures.append('DCC command: ' + reply)
                reply = bot.command('Mixed', 'PASS NEWPASS1 wrong', 'sufficient access', 'mismatch')
                if reply != 'sufficient access':
                    failures.append('a DCC chat login identified the nick outside of the chat')
                bot.command('Upper', 'IDENT upperpw1', 'You are now recognized')
                bot.send(':Upper!user@host.example PRIVMSG #test :BOT IDENT Mixed wrong')
                bot.wait('public channel')
                bot.send(':Upper!user@host.example PRIVMSG')
                bot.command('Lower', 'IDENT lowerpw1', 'You are now recognized')
                if any(pw.encode() not in tab.read_bytes() for pw in USERS.values()):
                    failures.append('IDENT in a channel changed a password')
                # A blank password can be set by its owner (known by hostmask), not by another user
                subprocess.run([jsexec, '-n', '-c', ctrl, '-r',
                                'new User(system.matchuser("Mixed")).security.password = "";'], check=True, cwd=root)
                ok, bad = 'Your password has now been set', 'identified as another user'
                bot.command('Mixed', 'IDENT Upper upperpw1', 'You are now recognized')
                if bot.command('Mixed', 'PASS NEWPASS1', ok, bad) != bad:
                    failures.append("PASS set another user's blank password")
                bot.send(':Mixed!user@host.example PART #test')
                bot.send(':Mixed!mixed@home.example JOIN #test')
                bot.send(':Mixed!mixed@home.example PRIVMSG TestBot :PASS NEWPASS1')
                if bot.wait(ok, bad, 'sufficient access', 'old password') != ok:
                    failures.append('PASS: owner of a blank password could not set one')
                # IDENT lasts until the user leaves, changes nick or is replaced by someone else
                home, away = 'user@host.example', 'stranger@elsewhere.example'
                for what, line, nick, host, expected in [
                        ('another message', 'PRIVMSG #test :hi', 'Upper', home, 'mismatch'),
                        ('QUIT', 'QUIT :Bye now', 'Upper', home, 'sufficient access'),
                        ('QUIT without a message', 'QUIT', 'Upper', home, 'sufficient access'),
                        ('NICK (old nick)', 'NICK :Lower', 'Upper', home, 'sufficient access'),
                        ('NICK (new nick)', 'NICK :Lower', 'Lower', home, 'sufficient access'),
                        ('unseen QUIT', None, 'Upper', away, 'sufficient access')]:
                    bot.command('Upper', 'IDENT upperpw1', 'You are now recognized')
                    if line:
                        bot.send(f':Upper!{home} {line}')
                    bot.send(f':{nick}!{host} PRIVMSG TestBot :PASS NEWPASS1 wrong')
                    if bot.wait('sufficient access', 'mismatch') != expected:
                        failures.append(f'{nick} after {what}: not "{expected}"')
                    bot.send(f':{nick}!{host} QUIT :')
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
