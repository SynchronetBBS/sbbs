#!/usr/bin/env python3
"""Check the old web interface's password change page (web/root/members).

Runs a private, loopback-only web server.
"""
import argparse
import base64
import http.client
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time
import urllib.parse

from server_fixture import ROOT, create_ctrl

STORED = 'mixedPw1'  # As stored in the user record


def main(sbbs, jsexec, root):
    ctrl = create_ctrl(root)
    (root / 'web').symlink_to(ROOT / 'web')
    subprocess.run([jsexec, '-n', '-c', ctrl, '-r',
                    f'var u = system.new_user("Tester"); u.security.level = 50; u.security.password = "{STORED}";'],
                   check=True, cwd=root)
    # The password property stores uppercase: put the mixed-case spelling in the file
    tab = root / 'data/user/user.tab'
    original = tab.read_bytes()
    assert original.count(STORED.upper().encode()) == 1
    original = original.replace(STORED.upper().encode(), STORED.encode())
    with socket.create_server(('127.0.0.1', 0)) as s:
        port = s.getsockname()[1]
    ini = ctrl / 'sbbs.ini'
    ini.write_text(f'[Global]\nCtrlDirectory={ctrl}\nTempDirectory={root}/temp\n'
                   'Interface=127.0.0.1\nBindRetryCount=0\nLoginAttemptDelay=0\nLoginAttemptThrottle=0\n'
                   'LoginAttemptHackThreshold=0\nLoginAttemptTempBanThreshold=0\n'
                   f'[Web]\nPort={port}\nRootDirectory={ROOT}/web/root\nErrorDirectory=error\n'
                   'Authentication=Basic\nOptions=NO_CGI | NO_HOST_LOOKUP\n')

    def request(page, fields=None):
        # (not urllib: with its "Connection: close", the server cuts these pages short)
        conn = http.client.HTTPConnection('127.0.0.1', port, timeout=10)
        headers = {'Authorization': 'Basic ' + base64.b64encode(f'Tester:{STORED}'.encode()).decode()}
        try:
            if fields is None:
                conn.request('GET', '/members/' + page, headers=headers)
            else:
                conn.request('POST', '/members/' + page, urllib.parse.urlencode(fields),
                             headers | {'Content-Type': 'application/x-www-form-urlencoded'})
            return conn.getresponse().read().decode('latin1')
        finally:
            conn.close()

    def password():
        return subprocess.run([jsexec, '-n', '-c', ctrl, '-r', 'write("<" + new User(1).security.password + ">")'],
                              check=True, cwd=root, capture_output=True,
                              text=True).stdout.rsplit('<', 1)[1].rsplit('>', 1)[0]

    log = root / 'server.log'
    failures = []
    with log.open('wb') as out:
        proc = subprocess.Popen([sbbs, 'nd', 'w!', ini], cwd=root, stdin=subprocess.PIPE, stdout=out,
                                stderr=subprocess.STDOUT, env=dict(os.environ, SBBSCTRL=str(ctrl)))
        try:
            deadline = time.monotonic() + 15
            while True:
                try:
                    socket.create_connection(('127.0.0.1', port), 2).close()
                    break
                except ConnectionRefusedError:
                    if proc.poll() is not None or time.monotonic() > deadline:
                        raise
                    time.sleep(.1)
            tab.write_bytes(original)
            if request('newpw.ssjs').count('maxlength="40"') != 3:
                failures.append('the form does not take passwords of the maximum length')
            long = 'L' * 40
            for what, old, new, verify, result in [
                    ('old password as stored', STORED, 'newpass1', 'newpass1', 'NEWPASS1'),
                    ('old password in lowercase', STORED.lower(), 'newpass1', 'NEWPASS1', 'NEWPASS1'),
                    ('old password in uppercase', STORED.upper(), 'newpass1', 'newpass1', 'NEWPASS1'),
                    ('longest password', STORED, long, long, long),
                    ('wrong old password', 'wrong', 'newpass1', 'newpass1', STORED),
                    ('no old password', '', 'newpass1', 'newpass1', STORED),
                    ('missing old password field', None, 'newpass1', 'newpass1', STORED),
                    ('blank new password', STORED, '', '', STORED),
                    ('spaces for a new password', STORED, '      ', '      ', STORED),
                    ('short new password', STORED, 'abc', 'abc', STORED),
                    ('too long new password', STORED, long + 'L', long + 'L', STORED),
                    ('different new passwords', STORED, 'newpass1', 'newpass2', STORED),
                    ('tab in new password', STORED, 'new\tpass', 'new\tpass', STORED),
                    ('line break in new password', STORED, 'new\npass', 'new\npass', STORED)]:
                tab.write_bytes(original)
                fields = {'oldpass': old, 'newpass1': new, 'newpass2': verify}
                page = request('changepw.ssjs', {k: v for k, v in fields.items() if v is not None})
                if password() != result:
                    failures.append(f'{what}: password is now "{password()}", not "{result}"')
                if ('Password Changed Successfully' in page) != (result != STORED):
                    failures.append(f'{what}: wrong message shown')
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
    print('Password change page checks passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sbbs', required=True, type=Path)
    parser.add_argument('--jsexec', required=True, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        main(args.sbbs.resolve(), args.jsexec.resolve(), Path(directory))
