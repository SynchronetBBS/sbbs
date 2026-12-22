#!/usr/bin/env python3
"""Exercise certtool import, busy listener rotation, and split HTTPS reads."""
import argparse
import base64
import contextlib
import fcntl
import ftplib
import hashlib
import json
import os
from pathlib import Path
import signal
import socket
import ssl
import struct
import sys
import subprocess
import tempfile
import time

from server_fixture import ROOT, create_ctrl


def select_macos_openssl():
    # LibreSSL can use SHA-1 for PBKDF2 even when AES and a SHA-256 MAC are requested.
    path = os.environ.get('PATH', os.defpath)
    for directory in [*path.split(os.pathsep), '/opt/homebrew/opt/openssl@3/bin',
                      '/usr/local/opt/openssl@3/bin']:
        binary = Path(directory).resolve() / 'openssl'
        if binary.is_file() and os.access(binary, os.X_OK):
            version = subprocess.check_output([binary, 'version'])
            if version.startswith(b'OpenSSL 3.'):
                os.environ['PATH'] = str(binary.parent) + os.pathsep + path
                return
    raise SystemExit('The renewal test needs OpenSSL 3 on macOS. Add its bin directory to PATH.')


def port():
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


def check_renewal_settings(root, ctrl, js, check_served):
    # Use the shipped ACME order builder. Capture its payload at the transport
    # boundary and optionally issue a SAN-only certificate with the fixture CA.
    wrapper = root / 'acme.js'
    wrapper.write_text("""
require("acmev2.js", "ACMEv2");
if (argv.indexOf("--day-five") >= 0) {
    var future = time() + 5 * 86400;
    this.time = function() { return future; };
}
ACMEv2.prototype.create_new_account = function() { this.key_id = "local-test-account"; };
ACMEv2.prototype.get_directory = function() {
    this.ua.Post = order_response;
    this.last_nonce = "local-nonce";
    return {newOrder: "local-new-order", meta: {profiles: {tlsserver: "server", shortlived: "short"}}};
};
function order_response(url, body) {
    if (url !== "local-new-order") throw Error("unexpected ACME URL " + url);
    var message = JSON.parse(body);
    if (!message.signature) throw Error("unsigned order");
    var encoded = message.payload.replace(/-/g, "+").replace(/_/g, "/");
    while (encoded.length % 4) encoded += "=";
    var payload = JSON.parse(base64_decode(encoded));
    var file = new File(system.ctrl_dir + "order.json");
    if (!file.open("w") || !file.write(JSON.stringify(payload))) throw Error("writing order");
    file.close();
    this.response_code = 201;
    this.response_headers_parsed = {Location: ["local-order"]};
    return JSON.stringify({authorizations: ["localhost"],
        profile: file_exists(system.ctrl_dir + "ignore-profile") ? undefined : payload.profile});
}
ACMEv2.prototype.get_authorization = function() { return {status: "valid"}; };
ACMEv2.prototype.finalize_order = function(order, csr) {
    var file = new File(system.ctrl_dir + "test.csr");
    if (!file.open("wb") || !file.write(csr)) throw Error("writing CSR");
    file.close();
    if (!file_exists(system.ctrl_dir + "issue")) exit(0);
    if (system.exec("openssl x509 -req -inform DER -in ctrl/test.csr -subj / -CA ca.pem -CAkey ca.key " +
                    "-set_serial 10 -extfile ext -days 6 -out profile.pem")) throw Error("signing CSR");
    return {status: "valid"};
};
ACMEv2.prototype.get_cert = function() {
    return ["profile.pem", "ca.pem"].map(function(name) {
        var file = new File(system.ctrl_dir + "../" + name);
        if (!file.open("r")) throw Error("opening " + name);
        var pem = file.read();
        file.close();
        return pem;
    }).join("");
};
load("letsyncrypt.js");
""")
    config = ctrl / 'letsyncrypt.ini'
    csr = ctrl / 'test.csr'
    domain_hash = base64.b64encode(hashlib.md5(b'localhost/').digest()).decode()
    def configure(settings, state=''):
        config.write_text('Host=127.0.0.1\nTOSAgreed=true\n' + settings
                          + f'[State]\nHost=127.0.0.1\nDomainHash={domain_hash}\n' + state)

    def invoke(force=False, day_five=False, recover=False):
        args = [js, '-n', '-C', '-c', ctrl, wrapper]
        if force:
            args.append('--force')
        if day_five:
            args.append('--day-five')
        if recover:
            args.append('--recover')
        return subprocess.run(args, cwd=root, capture_output=True)

    def run(settings, force=False):
        configure(settings)
        return invoke(force)

    # The installed leaf is P-256. Matching explicit settings leave it alone.
    result = run('CertificateKeyType=ECDSA\nCertificateKeyBits=256\n')
    assert result.returncode == 0 and not csr.exists(), (result.stdout, result.stderr)
    for settings, bits, force in [('', 2048, True), ('CertificateKeyType=ECDSA\n', 384, False),
                                  ('CertificateKeyBits=3072\n', 3072, False),
                                  ('CertificateKeyType=RSA\nCertificateKeyBits=4096\n', 4096, False)]:
        result = run(settings, force)
        assert result.returncode == 0 and csr.exists(), (result.stdout, result.stderr)
        output = subprocess.check_output(['openssl', 'req', '-in', csr, '-inform', 'DER', '-text', '-noout'])
        assert f'({bits} bit)'.encode() in output
        csr.unlink()
        if force:
            # An older host recreates the legacy file after the first order.
            (ctrl / 'letsyncrypt.key').write_bytes(b'stale account keyset')
    result = run('CertificateKeyType=RSA\nCertificateKeyBits=1024\n')
    assert result.returncode != 0 and b'Invalid CertificateKey' in result.stderr and not csr.exists()

    order = ctrl / 'order.json'
    assert json.loads(order.read_text()) == {'identifiers': [{'type': 'dns', 'value': 'localhost'}]}
    order.unlink()
    active = ctrl / 'tls.keys'
    original = active.read_bytes()
    result = run('CertificateProfile=unknown\n')
    assert result.returncode and b'does not advertise' in result.stderr and not order.exists()
    (ctrl / 'ignore-profile').touch()
    result = run('CertificateProfile=shortlived\n')
    assert result.returncode and b'did not confirm' in result.stderr and not csr.exists()
    assert active.read_bytes() == original
    (ctrl / 'ignore-profile').unlink()

    (ctrl / 'issue').touch()
    for requested, previous in [('shortlived', ''), ('tlsserver', 'shortlived'), ('', 'tlsserver')]:
        configure(f'CertificateProfile={requested}\n', f'CertificateProfile={previous}\n')
        result = invoke()
        assert result.returncode == 0 and csr.exists(), (result.stdout, result.stderr)
        payload = json.loads(order.read_text())
        expected = {'identifiers': [{'type': 'dns', 'value': 'localhost'}]}
        if requested:
            expected['profile'] = requested
        assert payload == expected
        csr.unlink()
        order.unlink()
        # A successful install records the selected profile. A fresh six-day
        # certificate must not renew again on the following run.
        result = invoke()
        assert result.returncode == 0 and not order.exists(), (result.stdout, result.stderr)
        if requested == 'shortlived':
            check_served(ssl.PEM_cert_to_DER_cert((root / 'profile.pem').read_text()))
            result = invoke(day_five=True)
            assert result.returncode == 0 and json.loads(order.read_text())['profile'] == requested, result.stderr
            csr.unlink()
            order.unlink()

    damaged = b'damaged ACME TLS keyset'
    active.write_bytes(damaged)
    assert invoke(force=True).returncode and active.read_bytes() == damaged
    result = invoke(recover=True)
    assert result.returncode == 0, result.stderr
    assert (ctrl / 'tls.keys.before-recovery').read_bytes() == damaged
    check_served(ssl.PEM_cert_to_DER_cert((root / 'profile.pem').read_text()))


def exercise(root, sbbs, js, no_recycle):
    ctrl = create_ctrl(root)
    # Recycle rebinds the same TCP ports while old connections are in TIME_WAIT.
    (ctrl / 'sockopts.ini').write_text('[tcp]\nREUSEADDR=true\n')
    def openssl(*args):
        subprocess.run(['openssl', *args], cwd=root, check=True, capture_output=True)

    def certtool(option, name, *flags, success=True):
        result = subprocess.run([js, '-n', '-c', ctrl, ROOT / 'exec/certtool.js', option, root / name, *flags],
                                cwd=root, capture_output=True)
        assert (result.returncode == 0) == success, (result.stdout, result.stderr)
        return result.stdout + result.stderr

    openssl('req', '-new', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '2',
            '-subj', '/CN=Test CA', '-keyout', 'ca.key', '-out', 'ca.pem',
            '-addext', 'basicConstraints=critical,CA:TRUE', '-addext', 'keyUsage=critical,keyCertSign')
    (root / 'ext').write_text('basicConstraints=critical,CA:FALSE\nsubjectAltName=critical,DNS:localhost\n'
                              'extendedKeyUsage=serverAuth\nkeyUsage=critical,digitalSignature\n')
    for name, subject in [('one', '/'), ('two', '/CN=localhost')]:
        openssl('ecparam', '-name', 'prime256v1', '-genkey', '-noout', '-out', name + '.key')
        openssl('req', '-new', '-key', name + '.key', '-subj', subject, '-out', 'leaf.csr')
        openssl('x509', '-req', '-in', 'leaf.csr', '-CA', 'ca.pem', '-CAkey', 'ca.key',
                '-set_serial', '1' if name == 'one' else '2', '-days', '2',
                '-extfile', 'ext', '-out', name + '.crt')
    # The encrypted PKCS#12 export must open with the literal INI password.
    main = ctrl / 'main.ini'
    settings = main.read_text(encoding='latin1')
    password = '00123456'
    for value in ('12345678', '0x12ab', 'true', password):
        main.write_text(settings.replace('password=TestSystem', 'password=' + value), encoding='latin1')
        shared = value == 'true'
        (ctrl / 'letsyncrypt.ini').write_text('GroupReadableKeyFile=' + str(shared).lower() + '\n')
        (root / 'combined.pem').write_bytes(b''.join((root / n).read_bytes() for n in ('one.key', 'one.crt', 'ca.pem')))
        certtool('--import', 'combined.pem')
        assert (ctrl / 'tls.keys').stat().st_mode & 0o777 == (0o640 if shared else 0o600)
        certtool('--export-pkcs12', 'verify.p12')
        openssl('pkcs12', '-in', 'verify.p12', '-passin', 'pass:' + value, '-noout')
        (root / 'verify.p12').unlink()
        (ctrl / 'tls.keys').unlink()
    # A certificate-only reply still uses the CSR key.
    assert b'private key for this certificate reply' in certtool('--import', 'one.crt', success=False)
    result = subprocess.run([js, '-n', '-c', ctrl, ROOT / 'exec/certtool.js', '--csr'],
                            cwd=root, capture_output=True, check=True)
    output = result.stdout + result.stderr
    csr = output[output.index(b'-----BEGIN CERTIFICATE REQUEST-----'):]
    (root / 'pending.csr').write_bytes(csr)
    openssl('x509', '-req', '-in', 'pending.csr', '-CA', 'ca.pem', '-CAkey', 'ca.key',
            '-set_serial', '3', '-days', '2', '-extfile', 'ext', '-out', 'reply.pem')
    with (root / 'reply.pem').open('ab') as chain:
        chain.write((root / 'ca.pem').read_bytes())
    certtool('--import', 'reply.pem')
    # A stale pending request or active certificate must not block a reply or renewal.
    (ctrl / 'csr.cert').write_bytes(b'stale pending keyset')
    (ctrl / 'ssl.cert').write_bytes(b'stale TLS keyset')
    certtool('--import', 'reply.pem')
    for options in (['-keypbe', 'AES-256-CBC', '-certpbe', 'AES-256-CBC', '-macalg', 'sha256'],
                    ['-keypbe', 'PBE-SHA1-3DES', '-certpbe', 'PBE-SHA1-3DES', '-nomaciter', '-noiter']):
        openssl('pkcs12', '-export', '-name', 'tls', '-in', 'one.crt', '-inkey', 'one.key',
                '-certfile', 'ca.pem', '-out', 'one.p12', '-passout', 'pass:' + password, *options)
        certtool('--import-pkcs12', 'one.p12')
    def combined(key, cert):
        (root / 'combined.pem').write_bytes(b''.join((root / n).read_bytes() for n in (key, cert, 'ca.pem')))
    active = ctrl / 'tls.keys'
    original = active.read_bytes()
    combined('one.key', 'two.crt')
    certtool('--import', 'combined.pem', success=False)
    assert active.read_bytes() == original
    damaged = b'damaged TLS keyset'
    active.write_bytes(damaged)
    active.chmod(0o640)
    certtool('--import', 'combined.pem', '--recover', success=False)
    backup = ctrl / 'tls.keys.before-recovery'
    assert active.read_bytes() == damaged and not backup.exists()
    openssl('pkcs8', '-topk8', '-in', 'one.key', '-out', 'one.pk8', '-passout', 'pass:' + password)
    combined('one.pk8', 'one.crt')
    certtool('--import', 'combined.pem', success=False)
    certtool('--import', 'combined.pem', '--recover')
    assert backup.read_bytes() == damaged and active.stat().st_mode & 0o777 == 0o640
    recovered = active.read_bytes()
    certtool('--import', 'combined.pem', '--recover', success=False)
    assert active.read_bytes() == recovered and backup.read_bytes() == damaged
    backup.unlink()
    certtool('--import', 'combined.pem')
    assert active.stat().st_mode & 0o777 == 0o640
    combined('two.key', 'two.crt')
    ports = set()
    while len(ports) < 8:
        ports.add(port())
    web, secure, service, plain, js_tls, smtp, smtps, ftp = ports
    (root / 'www').mkdir()
    (root / 'www/index.html').write_text('split HTTPS request succeeded\n')
    # Force nonblocking socket backpressure with a payload larger than the send buffer.
    payload = bytes(range(256)) * 16384
    (root / 'data/payload.bin').write_bytes(payload)
    (root / 'mods/echo.js').write_text(
        'var s = client.socket; var line = s.recvline(128, 30);\n'
        'if (line === "file") {\n'
        '    s.nonblocking = true;\n'
        '    if (!s.sendfile(system.data_dir + "payload.bin")) throw new Error("sendfile failed");\n'
        '} else if (line === "reset") {\n'
        '    js.terminate_on_disconnect = false; s.sendline("ready");\n'
        '    for (var i = 0; i < 500 && !file_exists(system.ctrl_dir + "send-now"); ++i) mswait(10);\n'
        '    s.nonblocking = true;\n'
        '    var ok = s.sendfile(system.data_dir + "payload.bin");\n'
        '    var status = s.last_error, result = new File(system.ctrl_dir + "send-result");\n'
        '    if (result.open("w")) { result.write(ok + " " + status); result.close(); }\n'
        '} else if (line && /^(recv|recvline|peek)-(close|reset)$/.test(line)) {\n'
        '    js.terminate_on_disconnect = false;\n'
        '    var method = line.split("-")[0]; s.nonblocking = true;\n'
        '    var timeout = s[method](8), status = s.last_error;\n'
        '    var connected = s.is_connected && s.ssl_session; s.nonblocking = false;\n'
        '    s.sendline("ready");\n'
        '    var peek = s.peek(8), data = s.recv(8); s.sendline("close");\n'
        '    var value = s[method](8);\n'
        '    var report = [timeout, status, connected, peek, data, value, s.last_error, s.is_connected, s.ssl_session];\n'
        '    var f = new File(system.ctrl_dir + line); if (!f.open("w")) throw Error("open result");\n'
        '    f.write(JSON.stringify(report)); f.close();\n'
        '} else if (line) s.sendline(line);\n')
    (root / 'mods/js-tls.js').write_text('client.socket.ssl_server = true; load("echo.js");\n')
    (ctrl / 'services.ini').write_text(f'[Test]\nPort={service}\nOptions=TLS|NO_HOST_LOOKUP\nCommand=echo.js\n'
                                       f'[Plain]\nPort={plain}\nOptions=NO_HOST_LOOKUP\nCommand=echo.js\n'
                                       f'[JSTLS]\nPort={js_tls}\nOptions=NO_HOST_LOOKUP\nCommand=js-tls.js\n')
    ini = ctrl / 'sbbs.ini'
    recycle_option = '|NO_RECYCLE' if no_recycle else ''
    ini.write_text(f'[Global]\nCtrlDirectory={ctrl}\nTempDirectory={root}/temp\nInterface=127.0.0.1\n'
                   f'LogLevel=Debug\nSemFileCheckFrequency=1\nBindRetryCount=0\n[Web]\nPort={web}\n'
                   f'TLSPort={secure}\nHostname=localhost\nRootDirectory={root}/www\nOptions=ALLOW_TLS|NO_HOST_LOOKUP|NO_CGI{recycle_option}\n'
                   f'[Mail]\nSMTPPort={smtp}\nTLSSubmissionPort={smtps}\nOptions=TLS_SUBMISSION|NO_SENDMAIL|NO_HOST_LOOKUP{recycle_option}\n'
                   f'[FTP]\nPort={ftp}\nOptions=NO_HOST_LOOKUP{recycle_option}\n'
                   f'[Services]\nOptions=NO_HOST_LOOKUP{recycle_option}\n')
    context = ssl.create_default_context(cafile=str(root / 'ca.pem'))
    def connect(port):
        if port == ftp:
            client = ftplib.FTP_TLS(context=context, timeout=5)
            client.connect('localhost', port)
            client.auth()
            return client.sock
        return context.wrap_socket(socket.create_connection(('127.0.0.1', port), timeout=5), server_hostname='localhost')
    def await_cert(port, expected):
        deadline = time.monotonic() + 12
        observed = 'no connection'
        while time.monotonic() < deadline:
            try:
                with connect(port) as client:
                    peer = client.getpeercert(binary_form=True)
                    if peer == expected:
                        return
                    observed = 'SHA-256 ' + hashlib.sha256(peer).hexdigest()
            except (ConnectionError, ssl.SSLError, ftplib.error_temp) as error:
                observed = repr(error)
            time.sleep(.15)
        raise AssertionError(f'listener {port} expected SHA-256 {hashlib.sha256(expected).hexdigest()}, '
                             f'last observed {observed}')

    first, second = [ssl.PEM_cert_to_DER_cert((root / name).read_text()) for name in ('one.crt', 'two.crt')]
    with contextlib.ExitStack() as stack:
        def stop(proc):
            if proc.poll() is None:
                proc.send_signal(signal.SIGINT)
                try:
                    proc.wait(12)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
            proc.stdin.close()
        # Simulate another first-use writer. Exercise both the eager listeners
        # and listeners that acquire credentials only when a client connects.
        held = stack.enter_context((ctrl / 'tls.keys.lock').open('a+b'))
        if sys.platform.startswith('linux'):
            fcntl.lockf(held, fcntl.LOCK_EX, 1, 0)
        else:
            fcntl.flock(held, fcntl.LOCK_EX)
        staged = ctrl / 'staged.keys'
        active.rename(staged)
        (ctrl / 'ssl.cert').unlink()
        for option in ('w!', 's!', 'm!', 'f!'):
            log = stack.enter_context((root / (option[0] + '.log')).open('wb'))
            proc = subprocess.Popen([sbbs, 'nd', option, ini], cwd=root, stdin=subprocess.PIPE,
                                    stdout=log, stderr=subprocess.STDOUT, env=dict(os.environ, SBBSCTRL=str(ctrl)))
            stack.callback(stop, proc)
        listeners = (secure, service, js_tls, smtps, ftp)
        for listener in listeners:
            deadline = time.monotonic() + 15
            while True:
                try:
                    with connect(listener):
                        raise AssertionError('TLS succeeded before credential publication')
                except ConnectionRefusedError:
                    if time.monotonic() >= deadline:
                        raise
                    time.sleep(.1)
                except (ssl.SSLError, ConnectionResetError, EOFError, ftplib.error_perm, ftplib.error_temp):
                    break
        staged.rename(active)
        held.close()
        for listener in listeners:
            await_cert(listener, first)
        for method in ('recv', 'recvline', 'peek'):
            for ending in ('close', 'reset'):
                name = method + '-' + ending
                with connect(service) as client:
                    client.sendall(name.encode() + b'\r\n')
                    with client.makefile('rb') as response:
                        assert response.readline() == b'ready\r\n'
                        client.sendall(b'12345678')
                        assert response.readline() == b'close\r\n'
                    if ending == 'reset':
                        client.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0))
                    else:
                        try:
                            client.unwrap().close()
                        except (ssl.SSLError, ConnectionError):
                            pass  # The service can close after reading close_notify.
                report = ctrl / name
                deadline = time.monotonic() + 5
                while not (report.exists() and report.stat().st_size) and time.monotonic() < deadline:
                    time.sleep(.05)
                timeout, status, connected, peek, data, value, error, live, tls = json.loads(report.read_text())
                assert timeout == (None if method == 'recvline' else '') and status == 1 and connected, name
                assert peek == data == '12345678' and value is None and error < 0 and not live and not tls, name
        for client in (lambda: connect(service), lambda: socket.create_connection(('127.0.0.1', plain), timeout=5)):
            with client() as receiver:
                receiver.sendall(b'file\r\n')
                time.sleep(.2)
                with receiver.makefile('rb') as received:
                    assert received.read(len(payload)) == payload
        with connect(service) as receiver:
            receiver.sendall(b'reset\r\n')
            with receiver.makefile('rb') as response:
                assert response.readline() == b'ready\r\n'
            receiver.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0))
        (ctrl / 'send-now').touch()
        result = ctrl / 'send-result'
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline and not (result.exists() and result.stat().st_size):
            time.sleep(.05)
        success, error = result.read_text().split()
        assert success == 'false' and int(error) < 0, (success, error)
        with contextlib.ExitStack() as clients:
            # Keep each server busy through a valid and an invalid replacement.
            web_clients = [clients.enter_context(connect(secure)) for _ in range(3)]
            for s in web_clients:
                s.sendall(b'GET /index.html HTTP/1.0\r\nHo')
            echo = clients.enter_context(connect(service))
            js_echo = clients.enter_context(connect(js_tls))
            mail_client = clients.enter_context(connect(smtps))
            ftp_client = clients.enter_context(connect(ftp))
            # Synchronet recycle semaphore timestamps have one-second resolution.
            time.sleep(1.1)
            certtool('--import', 'combined.pem')
            for listener in listeners:
                await_cert(listener, second)
            saved = active.read_bytes()
            active.write_bytes(b'invalid replacement')
            time.sleep(1.1)
            (ctrl / 'recycle').touch()
            time.sleep(2)
            for listener in listeners:
                await_cert(listener, second)
            for s in web_clients:
                s.sendall(b'st: localhost\r\n\r\n')
                with s.makefile('rb') as response:
                    assert response.readline().startswith(b'HTTP/1.1 200')
                    assert b'split HTTPS request succeeded' in response.read()
            for s in (echo, js_echo):
                s.sendall(b'old session\r\n')
                assert s.makefile('rb').readline() == b'old session\r\n'
            mail_client.sendall(b'QUIT\r\n')
            assert b'221 ' in mail_client.makefile('rb').read()
            ftp_client.sendall(b'NOOP\r\n')
            assert ftp_client.makefile('rb').readline().startswith(b'200 ')
        time.sleep(3)
        await_cert(secure, second)
        await_cert(service, second)
        active.write_bytes(saved)
        check_renewal_settings(root, ctrl, js, lambda der: await_cert(secure, der))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sbbs', required=True, type=Path)
    parser.add_argument('--jsexec', required=True, type=Path)
    parser.add_argument('--no-recycle', action='store_true')
    args = parser.parse_args()
    if sys.platform == 'darwin':
        select_macos_openssl()
    with tempfile.TemporaryDirectory(prefix='sbbs-tls-') as tmp:
        exercise(Path(tmp), args.sbbs.resolve(), args.jsexec.resolve(), args.no_recycle)
    print('ACME profile selection and renewal, certificate import, busy TLS rotation, and split HTTPS checks passed.')
