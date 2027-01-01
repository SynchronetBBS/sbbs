#!/usr/bin/env python3
"""Exercise a native Synchronet SSH listener with OpenSSH and a private BBS."""
import argparse
import contextlib
import fcntl
import hashlib
import sys
import os
from pathlib import Path
import re
import select
import shutil
import signal
import socket
import struct
import subprocess
import tempfile
import time

from server_fixture import ROOT, create_ctrl
LEGACY = ROOT / 'src/xptls/testdata/ssh-rsa-345.p15'
SHA1_WARNING = 'SSH_LEGACY_SHA1 enabled: deprecated SHA-1 algorithms'
SPKI_SHA256 = '29183e8a2b1a5000381b71bd3cd77ccf15d28a1daaaf6f3f0045e88352794c05'


def wait_log(process, log, text, offset=0):
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        with log.open('rb') as stream:
            stream.seek(offset)
            if text.encode() in stream.read():
                return
        if process.poll() is not None:
            break
        time.sleep(.05)
    raise AssertionError(f'{text!r} missing from server log: {log.read_bytes()[-1500:]!r}')


def wait_node_idle(process, log, offset=0):
    # The fixture has one node. Wait for teardown before the next connection.
    wait_log(process, log, 'Node 1 thread terminated (0 node threads remain,', offset)


def create_bbs(root, jsexec):
    ctrl = create_ctrl(root)
    # Each server restart must reclaim the same port used by the known_hosts files.
    (ctrl / 'sockopts.ini').write_text('[ssh]\nREUSEADDR=true\n')
    script = '''var u=system.new_user("SSH Test");
if (!u || u.number!==1) throw new Error("expected first test account");
u.security.level=50; u.security.password="TESTPASS";
u=system.new_user("SSH Sysop");
if (!u || u.number!==2) throw new Error("expected second test account");
u.security.level=90; u.security.password="TESTPASS";'''
    subprocess.run([jsexec, '-n', '-c', ctrl, '-r', script], check=True, cwd=root)
    shutil.copyfile(LEGACY, ctrl / 'cryptlib.key')
    subprocess.run(['ssh-keygen', '-q', '-t', 'ed25519', '-N', '', '-f', root / 'userkey'], check=True)
    for number in (1, 2):
        shutil.copyfile(root / 'userkey.pub', root / f'data/user/{number:04d}.sshkeys')


@contextlib.contextmanager
def listener(root, sbbs, port, anyauth=False, ready=True, telnet_port=None, key_lock=None, ssh_options='',
             bbs_settings=''):
    ctrl = root / 'ctrl'
    options = 'ALLOW_SSH | ALLOW_SFTP | NO_EVENTS | NO_TELNET | NO_SPY_SOCKETS | NO_HOST_LOOKUP'
    if telnet_port:
        options = options.replace(' | NO_TELNET', '')
    if anyauth:
        options += ' | SSH_ANYAUTH'
    if ssh_options:
        options += ' | ' + ssh_options
    ini = ctrl / 'sbbs.ini'
    ini.write_text(f'[Global]\nCtrlDirectory={ctrl}\nTempDirectory={root}/temp\n'
                   f'Interface=127.0.0.1\nLogLevel=Debug\nBindRetryCount=0\n'
                   f'LoginAttemptDelay=0\nLoginAttemptThrottle=0\n[BBS]\nFirstNode=1\nLastNode=1\n'
                   f'SSHPort={port}\nTelnetPort={telnet_port or 23}\nSSHConnectTimeout=5\nOptions={options}\n'
                   + bbs_settings)
    log = root / 'server.log'
    with log.open('wb') as stream:
        process = subprocess.Popen([sbbs, 'nd', 't!', ini], cwd=root, stdin=subprocess.PIPE,
                                   stdout=stream, stderr=subprocess.STDOUT, start_new_session=True,
                                   env=dict(os.environ, SBBSCTRL=str(ctrl)))
        try:
            if key_lock is not None:
                wait_log(process, log, 'Waiting for SSH host key lock')
                key_lock.close()
            if ready:
                wait_log(process, log, f'SSH Server listening on socket 127.0.0.1 port {port}')
                wait_log(process, log, 'Terminal Server thread started')
                assert log.read_bytes().count(SHA1_WARNING.encode()) == int('SSH_LEGACY_SHA1' in ssh_options)
            else:
                wait_log(process, log, 'SSH listener disabled')
            try:
                yield process, log
            except Exception:
                print(log.read_text(errors='replace')[-3000:], file=sys.stderr)
                raise
        finally:
            if process.poll() is None:
                process.send_signal(signal.SIGINT)
            try:
                process.wait(timeout=12)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
                raise
            process.stdin.close()


def sftp_request(process, request, expected):
    process.stdin.write(struct.pack('>I', len(request)) + request)
    process.stdin.flush()
    assert select.select([process.stdout], [], [], 10)[0], 'SFTP request timed out'
    length = int.from_bytes(process.stdout.read(4), 'big')
    assert 5 <= length <= 262144, length
    reply = process.stdout.read(length)
    assert len(reply) == length and reply[0] == expected and reply[1:5] == request[1:5], reply
    return reply[5:]


def sftp_version(command, env=None, login_timeout=10, after_version=None):
    # Hold stdin open until the server has replied, then test graceful channel EOF.
    with subprocess.Popen(command, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as process:
        try:
            process.stdin.write(struct.pack('>IBI', 5, 1, 3))
            process.stdin.flush()
            assert select.select([process.stdout], [], [], login_timeout)[0], 'SFTP handshake timed out'
            version = process.stdout.read(9)
            if not version:
                _, errors = process.communicate(timeout=5)
                detail = errors.decode(errors='replace').strip()
                raise AssertionError(f'SSH exited {process.returncode} before SFTP version: {detail}')
            assert version[4:] == bytes.fromhex('0200000003'), version
            # Drain advertised extensions before asking for the home directory.
            remaining = int.from_bytes(version[:4], 'big') - 5
            assert 0 <= remaining <= 262144
            assert len(process.stdout.read(remaining)) == remaining
            if after_version:
                after_version(process)
            reply = sftp_request(process, struct.pack('>BII', 16, 77, 1) + b'.', 104)
            name_length = int.from_bytes(reply[4:8], 'big')
            assert reply[8:8 + name_length] == b'/home/SSH Test'
            process.stdin.close()
            assert process.wait(timeout=8) == 0, process.stderr.read()
        finally:
            if process.poll() is None:
                process.kill()


@contextlib.contextmanager
def multiplexed_shell(root, mux):
    # Keep the OpenSSH master separate so we can observe the shell's exit
    # status while the subsystem is still using the same connection.
    with subprocess.Popen(mux + ['-M', '-N', '127.0.0.1'], stdin=subprocess.DEVNULL,
                          stderr=subprocess.PIPE) as master:
        try:
            deadline = time.monotonic() + 10
            while not (root / 'mux').exists():
                assert master.poll() is None and time.monotonic() < deadline
                time.sleep(.05)
            with subprocess.Popen(mux + ['-T', '127.0.0.1'], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE) as shell:
                try:
                    yield shell
                finally:
                    if shell.poll() is None:
                        shell.kill()
        finally:
            if master.poll() is None:
                master.terminate()


def download_across_logoff(channel, shell):
    # OPEN plan for reading, then READ twice with the same handle.
    handle = sftp_request(channel, struct.pack('>BII4sII', 3, 1, 4, b'plan', 1, 0), 102)
    first = struct.pack('>BI', 5, 2) + handle + struct.pack('>QI', 0, 6)
    assert sftp_request(channel, first, 103) == struct.pack('>I', 6) + b'before'
    shell.stdin.write(b'Q')
    shell.stdin.flush()
    assert shell.wait(timeout=10) == 0, shell.stderr.read()
    assert b'Goodbye' in shell.stdout.read()
    time.sleep(1.5)  # Outlast the transport's normal one-second close deadline.
    last = struct.pack('>BI', 5, 3) + handle + struct.pack('>QI', 6, 5)
    assert sftp_request(channel, last, 103) == struct.pack('>I', 5) + b'after'
    status = sftp_request(channel, struct.pack('>BI', 4, 4) + handle, 101)
    assert status[:4] == bytes(4), status


def check_identification(process, log, port, line, error=None):
    offset = log.stat().st_size
    with socket.create_connection(('127.0.0.1', port), timeout=10) as client, client.makefile('rb') as stream:
        banner = stream.readline(256)
        assert banner.startswith(b'SSH-2.0-Synchronet') and banner.endswith(b'\r\n'), banner
        client.sendall(line)
        if error:
            wait_log(process, log, error, offset)
        else:
            # The server sends SSH_MSG_KEXINIT only after accepting the identification.
            header = stream.read(6)
            assert header[5:] == b'\x14', header
    wait_node_idle(process, log, offset)


def legacy_transport(root, sbbs, port, command, sftp):
    # Pin the RSA identity learned with RSA-SHA2. Force each old method
    # separately to catch accidental exposure even if another is disabled.
    kex = 'diffie-hellman-group14-sha1'
    if any(name not in subprocess.check_output(['ssh', '-Q', category], text=True).splitlines()
           for category, name in [('kex', kex), ('sig', 'ssh-rsa'), ('mac', 'hmac-sha1')]):
        print('Skipping legacy transport checks because OpenSSH lacks a required algorithm')
        return
    command = command + ['-oStrictHostKeyChecking=yes', '-c', 'aes256-ctr', '-oCompression=no']
    old_kex = '-oKexAlgorithms=' + kex
    old_host = '-oHostKeyAlgorithms=ssh-rsa'
    old_mac = '-oMACs=hmac-sha1'
    with listener(root, sbbs, port) as (process, log):
        for method, error in [(old_kex, b'no matching key exchange method'),
                              (old_host, b'no matching host key type'), (old_mac, b'no matching MAC')]:
            offset = log.stat().st_size
            denied = subprocess.run(command + [method] + sftp, input=b'', capture_output=True,
                                    timeout=12, env=dict(os.environ, LC_ALL='C'))
            assert denied.returncode and error in denied.stderr, denied.stderr
            wait_node_idle(process, log, offset)

    with listener(root, sbbs, port, ssh_options='SSH_LEGACY_SHA1') as (process, log):
        sftp_version(command + [old_kex, old_host, old_mac] + sftp)
        wait_log(process, log, f'Handshake complete: kex={kex} hostkey=ssh-rsa cipher=aes256-ctr mac=hmac-sha1')
        wait_node_idle(process, log)

        # Host keys and registrations are cached across recycles. The warning must recur.
        offset = log.stat().st_size
        process.send_signal(signal.SIGHUP)
        wait_log(process, log, 'Terminal Server thread started', offset)
        wait_log(process, log, SHA1_WARNING, offset)
        sftp_version(command + ['-oHostKeyAlgorithms=rsa-sha2-512', '-oMACs=hmac-sha2-256'] + sftp)
        wait_node_idle(process, log, offset)


def full_login(root, sbbs, port, command, baja=None):
    # Let the stock login.js run. End the call from the logon module.
    (root / 'text/answer.asc').write_bytes(b'Test answer screen\r\n')
    (root / 'mods/testlogoff.js').write_text(
        'if (bbs.pending_login !== null) throw new Error("Still pending after login");\n'
        'require("sbbsdefs.js", "SS_FASTLOGON");\n'
        'console.writeln("Logged on as " + (bbs.sys_status & SS_FASTLOGON ? "!" : "") + user.alias); bbs.hangup();')
    # The mutable protocol username must not change the authenticated alias.
    wrapper = root / 'mods/login.js'
    wrapper.write_text(
        'bbs.rlogin_name = ""; bbs.pending_login = null;\n'
        'var pending = bbs.pending_login;\n'
        'if (!(pending instanceof User) || pending.alias !== [null, "SSH Test", "SSH Sysop"][pending.number])\n'
        '    throw new Error("Missing authenticated user");\n'
        'if (bbs.pending_login !== pending) throw new Error("Not the same object");\n'
        'load(system.exec_dir + "login.js");')

    def check_output(source, send, enabled, name=b'SSH Test', menu=None, entered=None):
        if entered is None:
            entered = (b'Login: ' + name, b'Password: ********')
        output = bytearray()
        prompts = [(b'\x1b[6n', b'\x1b[24;80R')]
        if menu:
            prompts.append((menu, b'\r'))  # Choose the highlighted item
        system_password = name.lstrip(b'!') == b'SSH Sysop'
        if system_password:
            # Direct logins ask before terminal detection, full logins after the user password.
            prompts.insert(len(prompts) if enabled else 0, (b'SY: ', b'TestSystem\r'))
        while select.select([source], [], [], 10)[0]:
            chunk = os.read(source.fileno(), 4096)
            if not chunk:
                break
            output.extend(chunk)
            if prompts and prompts[0][0] in output:
                send(prompts.pop(0)[1])
        text = re.sub(rb'\x1b\[[0-9;]*m', b'', output)
        assert text.count(b'Logged on as ' + name) == 1, text[-300:]
        assert b'TESTPASS' not in text and b'TESTSYSTEM' not in text.upper()
        assert text.count(b'SY: ') == int(system_password), text[-300:]
        if system_password:
            if not enabled:
                assert text.index(b'SY: ') < text.index(b'\x1b[0c'), text
            elif menu:  # The matrix moves to the first row below the form, as for a typed password.
                rows = 3 if b'Fast logon' in text else 2
                assert entered[-1] + b'\r\n' * rows + b'\x1b[JSY: ' in text, text[-300:]
            else:
                assert entered[-1] + b'\r\nSY: ' in text, text[-300:]
        for line in (b'Test answer screen', *entered):
            assert text.count(line) == int(enabled), text[-300:]
        assert text.count(b'Copyright ') == 1, text
        return text

    for option in ('SSH_FULL_LOGIN', 'RLOGIN_FULL_LOGIN'):
        with socket.socket() as sock:
            sock.bind(('127.0.0.1', 0))
            rport = sock.getsockname()[1]
        with listener(root, sbbs, port, ssh_options='ALLOW_RLOGIN | ' + option,
                      bbs_settings=f'RLoginPort={rport}\n') as (process, log):
            def check_ssh(enabled, first=False, name=b'SSH Test', **kwargs):
                offset = log.stat().st_size
                with subprocess.Popen(command + ['-l', name, '-T', '127.0.0.1'], stdin=subprocess.PIPE,
                                      stdout=subprocess.PIPE, stderr=subprocess.PIPE) as shell:
                    try:
                        text = check_output(shell.stdout, lambda data: os.write(shell.stdin.fileno(), data),
                                            enabled, name, **kwargs)
                        assert shell.wait(timeout=5) == 0, shell.stderr.read()
                    finally:
                        if shell.poll() is None:
                            shell.kill()
                wait_node_idle(process, log, offset)
                # The listener banner precedes terminal detection and the centered notice.
                banner, probe, rest = text.partition(b'\x1b[0c')
                assert probe and b'Copyright ' in rest, text
                for line in (b'Synchronet BBS for ', b'SSH connection from: 127.0.0.1'):
                    assert banner.count(line) == int(enabled), banner
                assert banner.count(b'Loading configuration...') == int(enabled and first), banner
                assert b'Resolving hostname...' not in banner and b'Resolving identity...' not in banner

            check_ssh(option == 'SSH_FULL_LOGIN', first=True)
            check_ssh(option == 'SSH_FULL_LOGIN', name=b'SSH Sysop')
            if option == 'SSH_FULL_LOGIN':
                check_ssh(True, name=b'!SSH Sysop')
                offset = log.stat().st_size
                sftp_version(command + ['-l', 'SSH Test', '-s', '127.0.0.1', 'sftp'])
                wait_node_idle(process, log, offset)

            def check_rlogin(term, enabled, name=b'SSH Test', **kwargs):
                offset = log.stat().st_size
                with socket.create_connection(('127.0.0.1', rport), timeout=10) as client:
                    client.sendall(b'\0TESTPASS\0' + name.lower() + b'\0' + term + b'\0')
                    text = check_output(client, client.sendall, enabled, name, **kwargs)
                    assert text.count(b'RLogin connection from: 127.0.0.1') == 1, text
                wait_node_idle(process, log, offset)

            check_rlogin(b'ansi', option == 'RLOGIN_FULL_LOGIN')
            check_rlogin(b'ansi', option == 'RLOGIN_FULL_LOGIN', name=b'SSH Sysop')
            if option == 'SSH_FULL_LOGIN':
                # The matrix shows a check mark instead of the ! prefix when fast logon is enabled.
                login = wrapper.read_text()
                wrapper.write_text('load(system.exec_dir + "matrix.js");')
                options = root / 'ctrl/modopts.ini'
                options.write_text('[logon]\nfast_logon=true\n')
                check_ssh(True, name=b'!SSH Sysop', menu=b'isconnect',
                          entered=(b'H\xfb', b'HSSH Sysop', b'H********'))
                options.unlink()
                wrapper.write_text(login)
            if option == 'RLOGIN_FULL_LOGIN':
                check_rlogin(b'xtrn=game', False, name=b'SSH Sysop')
                trusted = root / 'ctrl/rlogin.cfg'
                trusted.write_text('127.0.0.1\n')
                # rlogin.cfg supplies the user identity. The module still checks the system password.
                check_rlogin(b'ansi', True, name=b'!SSH Sysop')
                trusted.unlink()
                # The login matrix: its last item (without its command key), then Existing User Account
                wrapper.write_text('load(system.exec_dir + "matrix.js");')
                # (whose login form is drawn first, then filled in)
                check_rlogin(b'ansi', True, name=b'!SSH Sysop', menu=b'isconnect',
                             entered=(b'H!SSH Sysop', b'H********'))
                wrapper.unlink()
                if baja:
                    source = root / 'mods/login.src'
                    source.write_text('!include sbbsdefs.inc\n'
                                      'print "Login: "\ncopy str _AUTO_LOGIN_NAME\nprintstr\ncrlf\n'
                                      'login "PW: "\nif_true\n\tlogon\n\tend_if\n')
                    subprocess.run([baja, '-i' + str(ROOT / 'exec'), '-o' + str(root / 'mods'), source],
                                   check=True, cwd=root)
                    check_rlogin(b'ansi', True, name=b'!SSH Sysop',
                                 entered=(b'Login: !SSH Sysop', b'PW: ********'))
                    (root / 'mods/login.bin').unlink()


def exercise(root, sbbs, port, baja=None):
    base = ['ssh', '-F', '/dev/null', '-oIdentitiesOnly=yes', '-oGlobalKnownHostsFile=/dev/null',
            '-p', str(port)]
    new_client = base + ['-oUserKnownHostsFile=' + str(root / 'known-ed')]
    base += ['-oUserKnownHostsFile=' + str(root / 'known')]
    identity = ['-oBatchMode=yes', '-i', str(root / 'userkey')]
    auth = identity + ['-l', 'SSH Test']
    sftp = ['-s', '127.0.0.1', 'sftp']
    ctrl = root / 'ctrl'
    active = ctrl / 'ssh_host_rsa.pem'
    ed = ctrl / 'ssh_host_ed25519.pem'
    archive = ctrl / 'cryptlib.key.cryptlib'
    main = ctrl / 'main.ini'
    original = main.read_bytes()
    main.write_bytes(original.replace(b'password=TestSystem', b'password=WrongPassword', 1))
    with listener(root, sbbs, port, ready=False) as (process, log):
        wait_log(process, log, f'Cannot migrate SSH host key from {ctrl}/cryptlib.key to {active}')
        assert (ctrl / 'cryptlib.key').read_bytes() == LEGACY.read_bytes()
        assert not active.exists() and not archive.exists() and not ed.exists()
    main.write_bytes(original)
    with socket.socket() as sock:
        sock.bind(('127.0.0.1', 0))
        telnet_port = sock.getsockname()[1]
    with listener(root, sbbs, port, telnet_port=telnet_port) as (process, log):
        offset = log.stat().st_size
        with socket.create_connection(('127.0.0.1', telnet_port), timeout=10) as client:
            banner = bytearray()
            while b'Synchronet' not in banner:
                chunk = client.recv(4096)
                assert chunk and len(banner) < 65536, 'Missing Telnet banner'
                banner.extend(chunk)
            wait_log(process, log, 'Attaching to Node 1', offset)
        wait_node_idle(process, log, offset)
        check_identification(process, log, port, b'SSH-2.0-OpenSSH-keyscan\r\n',
                             'peer software version contains a prohibited hyphen')
        check_identification(process, log, port, b'SSH-2.0-OldClient\n',
                             'bare LF in a peer identification or preamble line')

        assert archive.read_bytes() == LEGACY.read_bytes()
        assert not (ctrl / 'cryptlib.key').exists()
        assert active.stat().st_mode & 0o077 == 0
        assert ed.stat().st_mode & 0o077 == 0
        ed_pem = ed.read_bytes()
        assert ed_pem.startswith(b'-----BEGIN ENCRYPTED PRIVATE KEY-----')
        pub = subprocess.check_output(['openssl', 'pkey', '-in', active, '-passin', 'pass:TestSystem',
                                       '-pubout', '-outform', 'DER'])
        assert hashlib.sha256(pub).hexdigest() == SPKI_SHA256
        offset = log.stat().st_size
        sftp_version(new_client + auth + ['-c', 'aes256-gcm@openssh.com', '-oStrictHostKeyChecking=accept-new'] + sftp)
        wait_log(process, log, 'DeuceSSH: Handshake complete:', offset)
        wait_node_idle(process, log, offset)
        assert (root / 'known-ed').read_text().split()[1] == 'ssh-ed25519'
        other = root / 'otherkey'
        subprocess.run(['ssh-keygen', '-q', '-t', 'ed25519', '-N', '', '-f', other], check=True)
        offset = log.stat().st_size
        sftp_version(base + ['-c', 'aes256-ctr', '-i', str(other)] + auth
                     + ['-oStrictHostKeyChecking=accept-new', '-oHostKeyAlgorithms=rsa-sha2-512'] + sftp)
        wait_log(process, log, "SSH public key offer for 'SSH Test': declined", offset)
        wait_node_idle(process, log, offset)
        assert (root / 'known').read_text().split()[1] == 'ssh-rsa'

        client_kex = subprocess.check_output(['ssh', '-Q', 'kex'], text=True).splitlines()
        for kex in ('mlkem768x25519-sha256', 'sntrup761x25519-sha512',
                    'curve25519-sha256', 'diffie-hellman-group14-sha256'):
            if kex in client_kex:
                offset = log.stat().st_size
                sftp_version(base + auth + ['-oStrictHostKeyChecking=yes', '-oKexAlgorithms=' + kex] + sftp)
                wait_log(process, log, f'SSH negotiated key exchange {kex}, host key rsa-sha2-', offset)
                wait_node_idle(process, log, offset)

        # An unused alias and a signed key lead to interactive registration.
        offset = log.stat().st_size
        signup = base + ['-oBatchMode=yes', '-i', str(other), '-l', 'New Caller', '-tt', '127.0.0.1']
        with subprocess.Popen(signup, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              env=dict(os.environ, TERM='xterm')) as shell:
            try:
                wait_log(process, log, "'New Caller', starting new user sign-up", offset)
            finally:
                shell.terminate()
                shell.wait(timeout=8)
        wait_node_idle(process, log, offset)

        # A real BBS shell and two successive SFTP channels share one SSH session.
        mux = base + auth + ['-S', str(root / 'mux'), '-oStrictHostKeyChecking=yes',
                             '-oHostKeyAlgorithms=rsa-sha2-256']

        def expect_open_refusal(_channel):
            second = subprocess.run(mux + sftp, input=b'', capture_output=True, timeout=8,
                                    env=dict(os.environ, LC_ALL='C'))
            assert second.returncode and b'Session open refused by peer' in second.stderr, second.stderr

        offset = log.stat().st_size
        with subprocess.Popen(mux + ['-M', '-tt', '127.0.0.1'], env=dict(os.environ, TERM='xterm'),
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as shell:
            try:
                assert select.select([shell.stdout], [], [], 10)[0] and shell.stdout.read(1)
                sftp_version(mux + sftp, after_version=expect_open_refusal)
                sftp_version(mux + sftp)
            finally:
                shell.terminate()
                shell.wait(timeout=8)
        wait_node_idle(process, log, offset)

        # With SFTP as the primary channel, refuse another session at open.
        # The REALPATH in sftp_version then verifies the first channel still works.
        offset = log.stat().st_size
        sftp_version(mux + ['-M'] + sftp, after_version=expect_open_refusal)
        wait_node_idle(process, log, offset)

        # Authenticate without requesting a terminal channel.
        offset = log.stat().st_size
        subprocess.run(base + auth + ['-N', '127.0.0.1'], stdin=subprocess.DEVNULL,
                       capture_output=True, timeout=15)
        wait_log(process, log, 'SSH [127.0.0.1] TIMEOUT waiting for channel type', offset)
        wait_node_idle(process, log, offset)

        ask = root / 'askpass'
        ask.write_text('#!/bin/sh\nsleep "${TEST_PASSWORD_DELAY:-0}"\n'
                       'if [ -f "$FIRST_PASSWORD" ]; then\n'
                       '    rm "$FIRST_PASSWORD"\n    echo wrong\nelse\n    echo "$TEST_PASSWORD"\nfi\n')
        ask.chmod(0o700)
        env = dict(os.environ, DISPLAY=':test', SSH_ASKPASS=str(ask), SSH_ASKPASS_REQUIRE='force',
                   TEST_PASSWORD='testpass')
        password = base + ['-oStrictHostKeyChecking=yes', '-oNumberOfPasswordPrompts=1',
                           '-oPreferredAuthentications=password']
        for name, error in [('SSH Test', b'Permission denied'), ('Unknown test', b'subsystem request failed')]:
            offset = log.stat().st_size
            denied = subprocess.run(password + ['-l', name] + sftp, input=b'', capture_output=True,
                                    env=dict(env, TEST_PASSWORD='wrong'), timeout=12)
            assert denied.returncode and error in denied.stderr, denied.stderr
            wait_node_idle(process, log, offset)

    (root / 'text/menu').mkdir(exist_ok=True)
    (root / 'text/menu/logoff.asc').write_text('Goodbye\r\n')
    (root / 'data/user/0001.plan').write_bytes(b'beforeafter')
    main.write_bytes(original.replace(b'logon=logon', b'logon=testlogoff.js').replace(b'cmd=?logonlist -m', b'cmd='))
    full_login(root, sbbs, port, base + identity, baja)
    (root / 'mods/testlogoff.js').write_text(
        'log(LOG_INFO, "ready for SSH logoff");\n'
        'if (console.getkey() === "F") bbs.hangup(true); else bbs.logoff(false);\n')
    with listener(root, sbbs, port, bbs_settings='MaxSFTPInactivity=3s\n') as (process, log):
        with multiplexed_shell(root, mux) as shell:
            wait_log(process, log, 'ready for SSH logoff')
            sftp_version(mux + sftp, after_version=lambda channel: download_across_logoff(channel, shell))
            wait_node_idle(process, log)

        # Fast logoff keeps an idle subsystem only until the SFTP inactivity limit.
        offset = log.stat().st_size
        with multiplexed_shell(root, mux) as shell:
            wait_log(process, log, 'ready for SSH logoff', offset)
            with subprocess.Popen(mux + sftp, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE) as idle:
                try:
                    idle.stdin.write(struct.pack('>IBI', 5, 1, 3))
                    idle.stdin.flush()
                    wait_log(process, log, 'SFTP initialized', offset)
                    shell.stdin.write(b'F')
                    shell.stdin.flush()
                    assert shell.wait(timeout=10) == 0, shell.stderr.read()
                    wait_log(process, log, 'maximum socket inactivity exceeded: 3 seconds', offset)
                    wait_node_idle(process, log, offset)
                finally:
                    if idle.poll() is None:
                        idle.kill()
    main.write_bytes(original)

    legacy_transport(root, sbbs, port, base + auth, sftp)

    timers = 'MaxDumbTermInactivity=2s\nMaxLoginInactivity=9s\nMaxSFTPInactivity=3s\n'
    with listener(root, sbbs, port, bbs_settings=timers) as (process, log):
        # Two six-second prompts exceed both the handshake and login timeouts in total.
        # The first password request resets the login deadline for the second prompt.
        first = root / 'first-password'
        first.touch()
        retry = base + ['-oStrictHostKeyChecking=yes', '-oPreferredAuthentications=password',
                        '-oNumberOfPasswordPrompts=2', '-l', 'SSH Test'] + sftp
        offset = log.stat().st_size
        sftp_version(retry, dict(env, FIRST_PASSWORD=str(first), TEST_PASSWORD_DELAY='6'), login_timeout=20)
        wait_node_idle(process, log, offset)

        offset = log.stat().st_size
        idle = subprocess.run(password + ['-l', 'SSH Test'] + sftp, input=b'', capture_output=True,
                              env=dict(env, TEST_PASSWORD_DELAY='12'), timeout=20)
        assert idle.returncode, 'idle authentication succeeded'
        wait_log(process, log, 'SSH session establishment failed:', offset)
        wait_node_idle(process, log, offset)

        offset = log.stat().st_size
        with subprocess.Popen(base + auth + sftp, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE) as idle_sftp:
            try:
                wait_log(process, log, 'maximum socket inactivity exceeded: 3 seconds', offset)
            finally:
                idle_sftp.kill()
        wait_node_idle(process, log, offset)

    hybrids = ('mlkem768x25519-sha256', 'sntrup761x25519-sha512', 'sntrup761x25519-sha512@openssh.com')
    curves = ('curve25519-sha256', 'curve25519-sha256@libssh.org')
    group14 = 'diffie-hellman-group14-sha256'
    for options, allowed in [('NO_SSH_GROUP14 | SSH_LEGACY_SHA1', hybrids + curves),
                             ('SSH_PQ_KEX_ONLY | SSH_LEGACY_SHA1', hybrids),
                             ('NO_SSH_GROUP14 | SSH_PQ_KEX_ONLY', hybrids)]:
        with listener(root, sbbs, port, ssh_options=options) as (process, log):
            for kex in hybrids + curves + (group14, 'diffie-hellman-group14-sha1'):
                if kex not in client_kex:
                    continue
                offset = log.stat().st_size
                command = new_client + auth + ['-oStrictHostKeyChecking=yes', '-oKexAlgorithms=' + kex] + sftp
                if kex in allowed:
                    sftp_version(command)
                    wait_log(process, log, f'SSH negotiated key exchange {kex}, host key ssh-ed25519', offset)
                else:
                    denied = subprocess.run(command, input=b'', capture_output=True, timeout=12,
                                            env=dict(os.environ, LC_ALL='C'))
                    assert denied.returncode and b'no matching key exchange method' in denied.stderr, denied.stderr
                wait_node_idle(process, log, offset)

    with listener(root, sbbs, port, ssh_options='NO_SSH_HMAC | SSH_LEGACY_SHA1') as (process, log):
        # Line handling depends only on SSH_LEGACY_SHA1, even when HMAC is disabled.
        check_identification(process, log, port, b'SSH-2.0-OldClient\n')
        check_identification(process, log, port, b'SSH-2.0-OldClient\rX\n',
                             'CR not followed by LF in a peer identification or preamble line')
        # The 255-byte limit includes the normalized CRLF.
        check_identification(process, log, port, b'SSH-2.0-' + b'x' * 245 + b'\n')
        check_identification(process, log, port, b'SSH-2.0-' + b'x' * 246 + b'\n',
                             'peer identification exceeds 255 bytes including CRLF')

        trace = root / 'gcm-client.log'
        command = new_client + auth + ['-oStrictHostKeyChecking=yes']
        offset = log.stat().st_size
        sftp_version(command + ['-vv', '-E', str(trace), '-c', 'aes256-gcm@openssh.com'] + sftp)
        wait_node_idle(process, log, offset)
        proposal = trace.read_text().split('peer server KEXINIT proposal', 1)[1].splitlines()
        for direction in ('ctos', 'stoc'):
            assert f'debug2: ciphers {direction}: AEAD_AES_256_GCM,aes256-gcm@openssh.com' in proposal, proposal
            assert f'debug2: MACs {direction}: AEAD_AES_256_GCM' in proposal, proposal
        denied = subprocess.run(command + ['-c', 'aes256-ctr', '-oMACs=hmac-sha2-256'] + sftp,
                                input=b'', capture_output=True, timeout=12, env=dict(os.environ, LC_ALL='C'))
        assert denied.returncode and b'no matching cipher' in denied.stderr, denied.stderr

    # An unauthenticated shell runs the fixture login module and hangs up
    # immediately after queuing its last line. Delay reading the OpenSSH pipe.
    (root / 'text/menu').mkdir(exist_ok=True)
    (root / 'text/answer.asc').write_text('Test node\r\n')
    main.write_text(main.read_text(encoding='latin1').replace('login=login', 'login=testdrain.js'), encoding='latin1')
    (root / 'mods/testdrain.js').write_text(
        'log(LOG_INFO, "writing SSH drain fixture");\n'
        'console.write("begin SSH output");\n'
        'var block = Array(257).join("0123456789abcdef");\n'
        'for (var i = 0; i < 1536; ++i) console.write(block);\n'
        'console.write("final SSH output"); bbs.hangup();\n')
    with listener(root, sbbs, port, anyauth=True) as (process, log):
        assert ed.read_bytes() == ed_pem
        denied = subprocess.run(new_client + ['-oHostKeyAlgorithms=ssh-ed25519',
                                '-oPreferredAuthentications=none', '-oStrictHostKeyChecking=yes',
                                '-l', 'SSH Test'] + sftp, capture_output=True, input=b'', timeout=12)
        assert denied.returncode and b'subsystem request failed' in denied.stderr, denied.stderr
        wait_node_idle(process, log)
        offset = log.stat().st_size
        with subprocess.Popen(base + ['-oPreferredAuthentications=none', '-T', '127.0.0.1'],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as shell:
            try:
                wait_log(process, log, 'writing SSH drain fixture')
                # Let the 6 MiB payload fill the SSH channel window and send queue.
                time.sleep(4)
                output = bytearray()
                while select.select([shell.stdout], [], [], 15)[0]:
                    chunk = os.read(shell.stdout.fileno(), 65536)
                    if not chunk:
                        break
                    output.extend(chunk)
                expected = b"begin SSH output" + b"0123456789abcdef" * (256 * 1536) + b"final SSH output"
                assert expected in output, (len(output), output[-160:])
                assert shell.wait(timeout=5) == 0, shell.stderr.read()
            finally:
                if shell.poll() is None:
                    shell.kill()
        wait_node_idle(process, log, offset)
        session_log = log.read_bytes()[offset:]
        assert b"!Short socket send" not in session_log and b", 0 short)" in session_log
    ed.write_bytes(b'damaged host key')
    with listener(root, sbbs, port, ready=False) as (process, log):
        wait_log(process, log, f'Cannot load SSH host key {ed}')
        assert ed.read_bytes() == b'damaged host key'
    ed.write_bytes(ed_pem)
    # An older host sharing ctrl can recreate the legacy key after migration.
    old_key = ctrl / 'cryptlib.key'
    old_key.write_bytes(LEGACY.read_bytes())
    active.unlink()
    old_known = (root / 'known').read_bytes()
    (root / 'known').unlink()
    with listener(root, sbbs, port) as (process, log):
        wait_log(process, log, 'SSH RSA host key: 3072 bits')
        assert archive.read_bytes() == LEGACY.read_bytes() and ed.read_bytes() == ed_pem
        sftp_version(base + auth + ['-oStrictHostKeyChecking=accept-new', '-oHostKeyAlgorithms=rsa-sha2-512'] + sftp)
        assert (root / 'known').read_bytes().split()[2] != old_known.split()[2]
        assert old_key.read_bytes() == LEGACY.read_bytes()

    # The active RSA PEM remains authoritative even without a migration archive.
    archive.unlink()
    rsa_client = base + auth + ['-oStrictHostKeyChecking=yes', '-oHostKeyAlgorithms=rsa-sha2-512'] + sftp
    with listener(root, sbbs, port):
        sftp_version(rsa_client)
        assert old_key.read_bytes() == LEGACY.read_bytes() and not archive.exists()

    # With only Ed25519 installed, a first RSA migration preserves both identities.
    active.unlink()
    (root / 'known').write_bytes(old_known)
    with listener(root, sbbs, port):
        sftp_version(rsa_client)
        assert ed.read_bytes() == ed_pem and archive.read_bytes() == LEGACY.read_bytes()
        assert not old_key.exists()

    # Start with the 3DES-protected 1024-bit host key from Cryptlib 3.4.2.
    active.unlink()
    ed.unlink()
    legacy_342 = ROOT / 'src/xptls/testdata/ssh-rsa-342.p15'
    archive.unlink()
    intact = legacy_342.read_bytes()
    main.write_bytes(original.replace(b'password=TestSystem', b'password=test', 1))
    (root / 'known').unlink()
    # Byte 249 is the first octet of this fixture's content-encryption IV.
    damaged = bytearray(intact)
    damaged[249] ^= 1
    old_key.write_bytes(damaged)
    with listener(root, sbbs, port, ready=False) as (process, log):
        wait_log(process, log, f'Cannot migrate SSH host key from {old_key} to {active}: verification failed')
        assert old_key.read_bytes() == damaged and not active.exists() and not archive.exists()
    old_key.write_bytes(intact)
    with (ctrl / 'ssh_host_rsa.pem.lock').open('a+b') as key_lock:
        if sys.platform.startswith('linux'):
            fcntl.lockf(key_lock, fcntl.LOCK_EX, 1, 0)
        else:
            fcntl.flock(key_lock, fcntl.LOCK_EX)
        with listener(root, sbbs, port, key_lock=key_lock) as (process, log):
            wait_log(process, log, 'SSH RSA host key is 1024 bits')
            assert not old_key.exists() and archive.read_bytes() == intact
            pub = subprocess.check_output(['openssl', 'pkey', '-in', active, '-passin', 'pass:test',
                                           '-pubout', '-outform', 'DER'])
            assert hashlib.sha256(pub).hexdigest() == '02bde2ba15c9eca82a6083110952489f0fcfcf27416811030aa827d053e06536'
            for algo in ('rsa-sha2-256', 'rsa-sha2-512'):
                offset = log.stat().st_size
                sftp_version(base + auth + ['-oStrictHostKeyChecking=accept-new', '-oHostKeyAlgorithms=' + algo] + sftp)
                wait_node_idle(process, log, offset)

    # With only the migration archive left, startup creates both identities.
    active.unlink()
    ed.unlink()
    with listener(root, sbbs, port) as (process, log):
        wait_log(process, log, 'SSH RSA host key: 3072 bits')
        wait_log(process, log, 'SSH Ed25519 host key loaded')
        assert active.is_file() and ed.is_file() and archive.read_bytes() == intact
    archive.unlink()
    for existing, missing in ((ed, active), (active, ed)):
        saved = existing.read_bytes()
        missing.unlink()
        existing.write_bytes(b'damaged host key')
        with listener(root, sbbs, port, ready=False) as (process, log):
            wait_log(process, log, f'Cannot load SSH host key {existing}')
            assert not missing.exists()
        existing.write_bytes(saved)
        with listener(root, sbbs, port) as (process, log):
            wait_log(process, log, 'SSH Ed25519 host key loaded')
            assert existing.read_bytes() == saved and missing.is_file()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sbbs', required=True, type=Path)
    parser.add_argument('--jsexec', required=True, type=Path)
    parser.add_argument('--baja', type=Path, help='Also compile and test a Baja login module')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='sbbs-ssh-') as directory:
        root = Path(directory).resolve()
        create_bbs(root, args.jsexec.resolve())
        with socket.socket() as sock:
            sock.bind(('127.0.0.1', 0))
            port = sock.getsockname()[1]
        exercise(root, args.sbbs.resolve(), port, args.baja.resolve() if args.baja else None)
    print('SSH host-key migration, authentication, shell and SFTP checks passed.')
