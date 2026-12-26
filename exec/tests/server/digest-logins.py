#!/usr/bin/env python3
"""Check which spellings of a password the digest logins accept: POP3 APOP and
SMTP CRAM-MD5 (#1512), and HTTP Digest (#1594).

Runs a private, loopback-only mail and web server.
"""
import argparse
import os
from pathlib import Path
import poplib
import smtplib
import socket
import subprocess
import tempfile
import time
import urllib.error
import urllib.request

from server_fixture import create_ctrl

# User name: password as stored in the user record
USERS = {'Upper': 'UPPERPW1', 'Lower': 'lowerpw1', 'Mixed': 'MixedPw1'}


def apop(port, user, password):
    pop = poplib.POP3('127.0.0.1', port, timeout=8)
    try:
        pop.apop(user, password)
        return True
    except poplib.error_proto:
        return False
    finally:
        pop.close()


def cram_md5(port, user, password):
    with smtplib.SMTP('127.0.0.1', port, 'localhost', timeout=8) as smtp:
        smtp.ehlo()
        smtp.user, smtp.password = user, password
        try:
            return smtp.auth('CRAM-MD5', smtp.auth_cram_md5)[0] == 235
        except (smtplib.SMTPAuthenticationError, smtplib.SMTPServerDisconnected):
            return False


def http_digest(port, user, password):
    url = f'http://127.0.0.1:{port}/index.html'
    passwords = urllib.request.HTTPPasswordMgrWithDefaultRealm()
    passwords.add_password(None, url, user, password)
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}),
                                         urllib.request.HTTPDigestAuthHandler(passwords))
    try:
        with opener.open(url, timeout=8) as response:
            return response.read() == b'private'
    except urllib.error.HTTPError as e:
        assert e.code == 401, e
        return False


def main(sbbs, jsexec, root):
    ctrl = create_ctrl(root)
    subprocess.run([jsexec, '-n', '-c', ctrl, '-r', ''.join(
        f'var u = system.new_user("{name}"); u.security.level = 50; u.security.password = "{pw}";'
        for name, pw in USERS.items())], check=True, cwd=root)
    # The password property stores uppercase: put the other spellings in the file
    tab = root / 'data/user/user.tab'
    data = tab.read_bytes()
    for pw in USERS.values():
        assert data.count(pw.upper().encode()) == 1, pw
        data = data.replace(pw.upper().encode(), pw.encode())
    tab.write_bytes(data)
    ports = []
    for _ in range(3):
        with socket.socket() as s:
            s.bind(('127.0.0.1', 0))
            ports.append(s.getsockname()[1])
    www = root / 'www'
    www.mkdir()
    (www / 'index.html').write_text('private')
    (www / 'webctrl.ini').write_text('AccessRequirements=LEVEL 50\n')
    ini = ctrl / 'sbbs.ini'
    ini.write_text(f'[Global]\nCtrlDirectory={ctrl}\nTempDirectory={root}/temp\n'
                   'Interface=127.0.0.1\nBindRetryCount=0\nLoginAttemptDelay=0\nLoginAttemptThrottle=0\n'
                   'LoginAttemptHackThreshold=0\nLoginAttemptTempBanThreshold=0\n'
                   f'[Mail]\nHostName=local.example\nSMTPPort={ports[0]}\nPOP3Port={ports[1]}\n'
                   'Options=ALLOW_POP3 | NO_SENDMAIL | NO_HOST_LOOKUP\n'
                   f'[Web]\nPort={ports[2]}\nRootDirectory={www}\nAuthentication=Digest\n'
                   'Options=NO_CGI | NO_HOST_LOOKUP\n')
    log = root / 'server.log'
    failures = []
    with log.open('wb') as out:
        proc = subprocess.Popen([sbbs, 'nd', 'm!', 'w+', ini], cwd=root, stdin=subprocess.PIPE, stdout=out,
                                stderr=subprocess.STDOUT, env=dict(os.environ, SBBSCTRL=str(ctrl)))
        try:
            for port in ports:
                deadline = time.monotonic() + 15
                while True:
                    try:
                        socket.create_connection(('127.0.0.1', port), 2).close()
                        break
                    except ConnectionRefusedError:
                        if proc.poll() is not None or time.monotonic() > deadline:
                            raise
                        time.sleep(.1)
            for method, port in [(cram_md5, ports[0]), (apop, ports[1]), (http_digest, ports[2])]:
                for user, pw in USERS.items():
                    for attempt, expected in [(pw, True), (pw.lower(), True), (pw.upper(), True),
                                              (pw.swapcase() if user == 'Mixed' else pw.title(), False),
                                              (pw + 'x', False)]:
                        if method(port, user, attempt) != expected:
                            failures.append(f'{method.__name__}: stored {pw}, client {attempt}: '
                                            + ('rejected' if expected else 'accepted'))
                    if pw.encode() not in tab.read_bytes():
                        failures.append(f'{method.__name__}: a login changed the stored password {pw}')
                        tab.write_bytes(data)
        except Exception:
            print(log.read_text(errors='replace')[-1800:])
            raise
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
            proc.stdin.close()
    if failures:
        raise SystemExit('\n'.join(failures))
    print('Digest login checks passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sbbs', required=True, type=Path)
    parser.add_argument('--jsexec', required=True, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        main(args.sbbs.resolve(), args.jsexec.resolve(), Path(directory))
