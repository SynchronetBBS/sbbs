#!/usr/bin/env python3
"""Native IRCd TLS regressions. Requires Python cryptography and a private BBS
fixture (services-fixture.py); never use a production control directory.
Certificates, configurations and logs are kept in the printed /tmp directory.
"""
import argparse
from contextlib import ExitStack
from datetime import datetime, timedelta, timezone
from pathlib import Path
import select
import re
import shutil
import signal
import socket
import ssl
import subprocess
import tempfile
import threading
import time

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import rsa
from cryptography.x509.oid import ExtendedKeyUsageOID, NameOID

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--jsexec', type=Path, required=True)
parser.add_argument('--ctrl', type=Path, default=Path('/tmp/ircd-services-bbs-fixture/ctrl'))
parser.add_argument('--accept-only', action='store_true', help='Run native asynchronous TLS API regressions only')
parser.add_argument('--outbound-stall-only', action='store_true', help='Run only the slow outbound TLS regression')
parser.add_argument('--routes-only', action='store_true', help='Run the three-server route and services scenarios only')
args = parser.parse_args()
source = Path(__file__).resolve().parents[2]
assert args.ctrl.resolve().is_relative_to(Path('/tmp')), 'Use a private fixture under /tmp'
run = Path(tempfile.mkdtemp(prefix='ircd-tls-network-'))
ctrl = run / 'ctrl'
shutil.copytree(args.ctrl, ctrl, ignore=shutil.ignore_patterns('ssl.cert*', 'tls.keys*', 'csr.keys*', 'csr.cert*'))
# The route authority below is a.test; use a matching private BBS QWK ID.
main = ctrl / 'main.ini'
main.write_text(re.sub(r'(?m)^qwk_id=.*$', 'qwk_id=A', main.read_text(encoding='latin1')), encoding='latin1')
print('TLS test files:', run, flush=True)


def native(script, *arguments):
    return [str(args.jsexec), '-n', '-c', str(ctrl), '-i', str(source / 'load'), str(script), *map(str, arguments)]


def certificate(name, issuer=None, ca=False, start=-1, end=2, dns='localhost', client_only=False, public_key=None, eku=True, dual_use=False, tls_key_usage=True):
    key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, name)])
    now = datetime.now(timezone.utc)
    builder = (x509.CertificateBuilder().subject_name(subject)
               .issuer_name(issuer[0].subject if issuer else subject)
               .public_key(public_key or key.public_key()).serial_number(x509.random_serial_number())
               .not_valid_before(now + timedelta(days=start)).not_valid_after(now + timedelta(days=end))
               .add_extension(x509.BasicConstraints(ca=ca, path_length=None), critical=True)
               .add_extension(x509.SubjectKeyIdentifier.from_public_key(public_key or key.public_key()), critical=False)
               .add_extension(x509.AuthorityKeyIdentifier.from_issuer_public_key((issuer[1] if issuer else key).public_key()), critical=False)
               .add_extension(x509.KeyUsage(digital_signature=tls_key_usage, content_commitment=not tls_key_usage, key_encipherment=tls_key_usage,
                                            data_encipherment=False, key_agreement=False, key_cert_sign=ca,
                                            crl_sign=ca, encipher_only=False, decipher_only=False), critical=True))
    if not ca or client_only:
        builder = builder.add_extension(x509.SubjectAlternativeName([x509.DNSName(dns)]), critical=False)
        if eku:
            usages = [ExtendedKeyUsageOID.CLIENT_AUTH if client_only else ExtendedKeyUsageOID.SERVER_AUTH]
            if isinstance(eku, x509.ObjectIdentifier):
                usages = [eku]
            if dual_use:
                usages.append(ExtendedKeyUsageOID.CLIENT_AUTH)
            builder = builder.add_extension(x509.ExtendedKeyUsage(usages), critical=False)
    cert = builder.sign(issuer[1] if issuer else key, hashes.SHA256())
    (run / (name + '.pem')).write_bytes(cert.public_bytes(serialization.Encoding.PEM))
    (run / (name + '.key')).write_bytes(key.private_bytes(serialization.Encoding.PEM,
                                                        serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    return cert, key


root = certificate('root', ca=True)
middle = certificate('intermediate', root, ca=True)
other_root = certificate('other-root', ca=True)
expired_middle = certificate('expired-middle', root, ca=True, start=-3, end=-2)
client_middle = certificate('client-middle', root, ca=True, client_only=True)
not_ca_middle = certificate('not-ca-middle', root)
for name, issuer, options in [
        ('valid', root, {}), ('intermediate-peer', middle, {}), ('untrusted', other_root, {}),
        ('no-eku', root, {'eku': False}),
        ('unknown-eku', root, {'eku': x509.ObjectIdentifier('1.3.6.1.4.1.55555.1')}),
        ('any-eku', root, {'eku': ExtendedKeyUsageOID.ANY_EXTENDED_KEY_USAGE}),
        ('any-eku-wrong-ku', root, {'eku': ExtendedKeyUsageOID.ANY_EXTENDED_KEY_USAGE, 'tls_key_usage': False}),
        ('expired-no-eku', root, {'eku': False, 'start': -3, 'end': -2}),
        ('untrusted-no-eku', other_root, {'eku': False}),
        ('self-signed', None, {}), ('expired', root, {'start': -3, 'end': -2}),
        ('future', root, {'start': 1, 'end': 2}), ('wrong-name', root, {'dns': 'wrong.test'}),
        ('client-only', root, {'client_only': True})]:
    certificate(name, issuer, **options)
certificate('expired-middle-peer', expired_middle)
certificate('not-ca-middle-peer', not_ca_middle)
certificate('client-middle-peer', client_middle)
(run / 'intermediate-chain.pem').write_bytes((run / 'intermediate-peer.pem').read_bytes() + (run / 'intermediate.pem').read_bytes())
(run / 'untrusted-chain.pem').write_bytes((run / 'untrusted.pem').read_bytes() + (run / 'other-root.pem').read_bytes())
for prefix in ['expired-middle', 'not-ca-middle', 'client-middle']:
    (run / (prefix + '-chain.pem')).write_bytes((run / (prefix + '-peer.pem')).read_bytes() + (run / (prefix + '.pem')).read_bytes())
(run / 'not-ca.pem').write_bytes((run / 'valid.pem').read_bytes())
(run / 'empty.pem').write_text('not a certificate\n')

# Provision a CA-issued native server certificate without copying live TLS keys.
certtool = source / 'certtool.js'
csr_pem = subprocess.check_output(native(certtool, '--csr', '--domain', 'localhost'), timeout=30)
csr = x509.load_pem_x509_csr(csr_pem)
server_cert, _ = certificate('native', root, public_key=csr.public_key(), dual_use=True)
(run / 'native.der').write_bytes(server_cert.public_bytes(serialization.Encoding.DER))
subprocess.run(native(certtool, '--import', run / 'native.der'), check=True, timeout=30)


class Peer:
    def __init__(self, cert, key, tls=True, handshake_reply=False):
        self.listener = socket.socket()
        self.listener.bind(('127.0.0.1', 0))
        self.listener.listen()
        self.listener.settimeout(15)
        self.port = self.listener.getsockname()[1]
        self.received = b''
        self.error = None
        self.connected = threading.Event()
        self.done = threading.Event()
        self.reply = handshake_reply
        self.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER) if tls else None
        if tls:
            self.context.load_cert_chain(run / cert, run / key)
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    def serve(self):
        try:
            connection, _ = self.listener.accept()
            connection.settimeout(10)
            with (self.context.wrap_socket(connection, server_side=True) if self.context else connection) as stream:
                self.connected.set()
                replied = False
                while True:
                    data = stream.recv(16384)
                    if not data:
                        break
                    self.received += data
                    if self.reply and not replied and b'\r\nSERVER ' in self.received:
                        stream.sendall(b'PASS tls-test-password :TS\r\nCAPAB TSJOIN TSMODE\r\nSERVER peer.test 1 :TLS test peer\r\n')
                        replied = True
        except (ssl.SSLError, OSError) as error:
            self.error = str(error)
        finally:
            self.listener.close()
            self.done.set()


cases = [
    ('trusted CA', 'valid.pem', 'valid.key', 'root.pem', True),
    ('trusted CA without optional EKU extension', 'no-eku.pem', 'no-eku.key', 'root.pem', True),
    ('unknown-only extended usage', 'unknown-eku.pem', 'unknown-eku.key', 'root.pem', False),
    ('anyExtendedKeyUsage', 'any-eku.pem', 'any-eku.key', 'root.pem', True),
    ('anyExtendedKeyUsage with incompatible key usage', 'any-eku-wrong-ku.pem', 'any-eku-wrong-ku.key', 'root.pem', False),
    ('expired certificate without optional EKU', 'expired-no-eku.pem', 'expired-no-eku.key', 'root.pem', False),
    ('untrusted issuer without optional EKU', 'untrusted-no-eku.pem', 'untrusted-no-eku.key', 'root.pem', False),
    ('intermediate chain, root omitted by peer', 'intermediate-chain.pem', 'intermediate-peer.key', 'root.pem', True),
    ('untrusted issuer', 'untrusted.pem', 'untrusted.key', 'root.pem', False),
    ('untrusted root supplied by peer', 'untrusted-chain.pem', 'untrusted.key', 'root.pem', False),
    ('self-signed certificate', 'self-signed.pem', 'self-signed.key', 'root.pem', False),
    ('expired certificate', 'expired.pem', 'expired.key', 'root.pem', False),
    ('future certificate', 'future.pem', 'future.key', 'root.pem', False),
    ('wrong hostname', 'wrong-name.pem', 'wrong-name.key', 'root.pem', False),
    ('client-only certificate', 'client-only.pem', 'client-only.key', 'root.pem', False),
    ('expired intermediate CA', 'expired-middle-chain.pem', 'expired-middle-peer.key', 'root.pem', False),
    ('issuer without CA constraints', 'not-ca-middle-chain.pem', 'not-ca-middle-peer.key', 'root.pem', False),
    ('client-only intermediate CA', 'client-middle-chain.pem', 'client-middle-peer.key', 'root.pem', False),
    ('missing CA bundle', 'valid.pem', 'valid.key', 'missing.pem', False),
    ('empty CA bundle', 'valid.pem', 'valid.key', 'empty.pem', False),
    ('non-CA in bundle', 'valid.pem', 'valid.key', 'not-ca.pem', False),
]
for name, cert, key, ca, accept in ([] if args.routes_only or args.accept_only or args.outbound_stall_only else cases):
    peer = Peer(cert, key)
    result = subprocess.run(native(source / 'tests/ircd/tls-worker.sjs', run / ca, 'localhost', peer.port,
                                   'accept' if accept else 'reject'), capture_output=True, text=True, errors='replace', timeout=30)
    assert result.returncode == 0, name + ': ' + result.stdout + result.stderr
    assert ('TLS_RESULT=' + ('accepted' if accept else 'rejected')) in result.stdout, name + ': missing TLS completion: ' + result.stdout + result.stderr
    peer.done.wait(16)
    assert peer.done.is_set(), name + ': peer thread did not finish'
    assert (b'PASS tls-test-password :TS\r\n' in peer.received) == accept, name + ': credential leak or missing handshake'
    print('PASS:', name, flush=True)


def free_port():
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


def receive_until(stream, marker, timeout=8):
    data = b''
    end = time.monotonic() + timeout
    while marker not in data and time.monotonic() < end:
        if select.select([stream], [], [], .2)[0]:
            part = stream.recv(16384)
            if not part:
                break
            data += part
    assert marker in data, repr(marker) + ' missing from ' + repr(data)
    return data


def accept_tls_api_test():
    modes = ['success', 'client-chain', 'blocking-client-chain', 'invalid', 'timeout', 'arguments', 'cancel', 'exit']
    openssl = shutil.which('openssl')
    if openssl:
        modes.extend(['psk12', 'psk13'])
    modes.extend(['socket-psk12', 'socket-psk13'])
    client_chain = run / 'presented-client-chain.pem'
    client_chain.write_bytes((run / 'client-only.pem').read_bytes() + (run / 'root.pem').read_bytes())
    for mode in modes:
        port = free_port()
        ready = run / ('accept-' + mode + '.ready')
        process = subprocess.Popen(native(source / 'tests/socket/accept-tls.sjs', port, mode.removeprefix('socket-'), ready),
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        try:
            deadline = time.monotonic() + 10
            while not ready.exists():
                assert process.poll() is None, process.communicate()[0]
                assert time.monotonic() < deadline, 'acceptTLS fixture did not start'
                time.sleep(.02)
            if mode.startswith('socket-'):
                client = subprocess.run(native(source / 'tests/socket/connect-tls.sjs', port, mode),
                                        capture_output=True, text=True, timeout=12)
                assert client.returncode == 0 and 'PASS: ' + mode in client.stdout, client.stdout + client.stderr
                output, _ = process.communicate(timeout=10)
            elif mode in ('psk12', 'psk13'):
                cmd = [openssl, 's_client', '-quiet', '-connect', f'127.0.0.1:{port}', '-psk_identity', 'node',
                       '-psk', (bytes([0, 255, 129, 1]) + b'abcdefghijklmno').hex()]
                cmd += (['-tls1_2', '-cipher', 'PSK-AES128-GCM-SHA256'] if mode == 'psk12'
                        else ['-tls1_3', '-ciphersuites', 'TLS_AES_128_GCM_SHA256'])
                peer = subprocess.run(cmd, input=b'', capture_output=True, timeout=10)
                assert b'TLS ready' in peer.stdout, peer.stderr
                output, _ = process.communicate(timeout=10)
            else:
                with socket.create_connection(('127.0.0.1', port), timeout=5) as raw:
                    if mode in ('success', 'client-chain', 'blocking-client-chain'):
                        context = ssl.create_default_context(cafile=run / 'root.pem')
                        if mode != 'success':
                            context.load_cert_chain(client_chain, run / 'client-only.key')
                        with context.wrap_socket(raw, server_hostname='localhost') as secure:
                            receive_until(secure, b'TLS ready', timeout=5)
                    elif mode == 'invalid':
                        raw.sendall(b'not a TLS record\r\n')
                        raw.shutdown(socket.SHUT_WR)
                    output, _ = process.communicate(timeout=10)
            assert process.returncode == 0 and 'PASS: ' + mode.removeprefix('socket-') in output, repr((mode, process.returncode, output))
            print('PASS: native acceptTLS', mode, flush=True)
        finally:
            if process.poll() is None:
                process.kill()
                process.communicate(timeout=5)


def connect_tls_trust_test():
    bundle = run / 'outbound-trust.pem'
    bundle.write_bytes((run / 'other-root.pem').read_bytes() + (run / 'root.pem').read_bytes())
    for trust, certificate, name_check, accept in [
            ('application', 'self-signed', True, True),
            ('application', 'wrong-name', True, False),
            ('application', 'wrong-name', False, True),
            ('application', 'expired', False, False),
            (bundle, 'valid', False, True),
            (run / 'root.pem', 'wrong-name', False, False),
            (run / 'root.pem', 'untrusted', False, False),
            ('system', 'valid', False, False)]:
        peer = Peer(certificate + '.pem', certificate + '.key')
        mode = 'success' if accept else 'reject'
        result = subprocess.run(native(source / 'tests/socket/connect-tls.sjs', peer.port, mode,
                                       trust, 'check-name' if name_check else ''),
                                capture_output=True, text=True, timeout=12)
        assert result.returncode == 0 and 'PASS: ' + mode in result.stdout, result.stdout + result.stderr
        assert peer.done.wait(12) and (b'TLS ready' in peer.received) == accept
        print('PASS: Socket trust', Path(trust).name, certificate, name_check, flush=True)


def connect_tls_api_test():
    connect_tls_trust_test()
    for mode in ['success', 'client-auth', 'invalid', 'timeout', 'arguments', 'cancel', 'exit']:
        listener = socket.socket()
        listener.bind(('127.0.0.1', 0))
        listener.listen()
        listener.settimeout(10)
        process = subprocess.Popen(native(source / 'tests/socket/connect-tls.sjs', listener.getsockname()[1], mode),
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        try:
            with listener.accept()[0] as raw:
                if mode in ('success', 'client-auth'):
                    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
                    context.load_cert_chain(run / 'valid.pem', run / 'valid.key')
                    if mode == 'client-auth':
                        context.load_verify_locations(run / 'root.pem')
                        context.verify_mode = ssl.CERT_REQUIRED
                    with context.wrap_socket(raw, server_side=True) as secure:
                        receive_until(secure, b'TLS ready', timeout=5)
                elif mode == 'invalid':
                    raw.sendall(b'not TLS\r\n')
                    raw.shutdown(socket.SHUT_WR)
                # Other modes intentionally leave the peer silent while JS timers run.
                output, _ = process.communicate(timeout=12)
                assert process.returncode == 0 and ('PASS: ' + mode) in output, output
                print('PASS: native connectTLS', mode, flush=True)
        finally:
            listener.close()
            if process.poll() is None:
                process.kill()
                process.wait(timeout=5)


def daemon_test(automatic):
    peer = Peer('valid.pem', 'valid.key', handshake_reply=True)
    plain, tls = free_port(), free_port()
    config = run / ('automatic.ini' if automatic else 'manual.ini')
    config.write_text(f'''[Info]
Servername=hub.test
Description=TLS regression
[TLS]
CAFile={run / 'root.pem'}
[Port:{plain}]
Default=true
[Port:{tls}]
TLS=true
[Class:1]
PingFrequency=120
ConnectFrequency=0
Maximum=100
SendQ=2000000
[Class:30]
PingFrequency=120
ConnectFrequency={1 if automatic else 0}
Maximum=100
SendQ=2000000
[Allow]
Mask=*@*
Class=1
[Operator:testop]
Nick=testop
Mask=*@*
Password=testpass
Flags=OD
Class=1
[Server:peer]
Servername=peer.test
Hostname=localhost
Password=tls-test-password
Port={peer.port}
TLS=true
Hub=true
Class=30
[Server:oldleaf]
Servername=leaf.test
Hostname=localhost
Password=leaf-test-password
Class=1
[Server:secured]
Servername=secured.test
Hostname=localhost
Password=tls-test-password
TLS=true
Class=1
''')
    logfile = run / (config.stem + '.log')
    process = None
    try:
        with logfile.open('w') as log:
            process = subprocess.Popen(native(source / 'ircd.js', '-f', config, '-a', '127.0.0.1'),
                                       stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
            end = time.monotonic() + 20
            while True:
                assert process.poll() is None, logfile.read_text()
                try:
                    client = socket.create_connection(('127.0.0.1', plain), timeout=.5)
                    break
                except OSError:
                    assert time.monotonic() < end, 'IRCd not ready: ' + logfile.read_text()
                    time.sleep(.1)
            with client:
                client.sendall(b'NICK testop\r\nUSER testop 0 * :TLS tests\r\n')
                receive_until(client, b' 376 ')
                client.sendall(b'OPER testop testpass\r\n')
                receive_until(client, b' 381 ')
                if not automatic:
                    client.sendall(f'CONNECT peer.test {peer.port}\r\n'.encode())
                end = time.monotonic() + 10
                while True:
                    client.sendall(b'LINKS\r\n')
                    links = receive_until(client, b' 365 ')
                    if b' 364 testop peer.test ' in links:
                        break
                    assert time.monotonic() < end, 'TLS link not registered: ' + logfile.read_text()
                    time.sleep(.1)
                assert b'PASS tls-test-password :TS\r\n' in peer.received
                with socket.create_connection(('127.0.0.1', plain), timeout=5) as insecure:
                    insecure.sendall(b'PASS tls-test-password :TS\r\nSERVER secured.test 1 :Downgrade\r\n')
                    receive_until(insecure, b'TLS is required for this server link.')
                # Slow TLS clients must not block existing IRC sockets or
                # unrelated TLS handshakes on the shared callback thread.
                with ExitStack() as pending:
                    for _ in range(4):
                        pending.enter_context(socket.create_connection(('127.0.0.1', tls), timeout=5))
                    client.sendall(b'PING :tls-pending-regression\r\n')
                    receive_until(client, b':tls-pending-regression', timeout=4)
                    context = ssl.create_default_context(cafile=run / 'root.pem')
                    # Private-key loading runs in the workers and can serialize
                    # on a cold cache. Bound TLS completion separately from the
                    # IRC responsiveness assertion above (native timeout: 10s).
                    with context.wrap_socket(socket.create_connection(('127.0.0.1', tls), timeout=8), server_hostname='localhost') as secure:
                        secure.sendall(b'NICK concurrentTLS\r\nUSER concurrentTLS 0 * :Concurrent TLS\r\n')
                        receive_until(secure, b' 001 ', timeout=2)
                    # A failed handshake must release its slot too.
                    with socket.create_connection(('127.0.0.1', tls), timeout=2) as invalid:
                        invalid.sendall(b'not a TLS handshake\r\n')
                    client.sendall(b'PING :tls-still-responsive\r\n')
                    receive_until(client, b':tls-still-responsive', timeout=4)
                print('PASS: pending and failed TLS handshakes preserve IRC responsiveness', flush=True)
                # Saturating the handshake limit rejects excess sockets while
                # the established client can still exchange IRC messages.
                with ExitStack() as pending:
                    probes = [pending.enter_context(socket.create_connection(('127.0.0.1', tls), timeout=5))
                              for _ in range(20)]
                    client.sendall(b'PING :tls-limit-regression\r\n')
                    receive_until(client, b':tls-limit-regression', timeout=4)
                    # At most 16 of these 20 silent handshakes can be retained.
                    # Earlier cancelled handshakes may still be completing, so
                    # count refusals in this batch rather than probing later.
                    waiting, refused = list(probes), []
                    deadline = time.monotonic() + 4
                    while len(refused) < 4 and time.monotonic() < deadline:
                        ready = select.select(waiting, [], [], max(0, deadline - time.monotonic()))[0]
                        for excess in ready:
                            waiting.remove(excess)
                            refused.append(excess)
                            try:
                                assert excess.recv(1) == b'', 'Plaintext leaked from TLS listener'
                            except ConnectionResetError:
                                pass
                    assert len(refused) >= 4, 'TLS handshake limit was not enforced'
                print('PASS: TLS handshake limit preserves established clients', flush=True)
                # TLS-only listener: no plaintext IRC banner or credentials.
                with socket.create_connection(('127.0.0.1', tls), timeout=5) as raw:
                    raw.sendall(b'PASS tls-test-password :TS\r\nSERVER peer.test 1 :Plaintext\r\n')
                    raw.shutdown(socket.SHUT_WR)
                    try:
                        response = raw.recv(16384)
                    except ConnectionResetError:
                        response = b''
                    assert b'NOTICE ' not in response and b'SERVER ' not in response
                # Existing plaintext port stays available to legacy leaves.
                with socket.create_connection(('127.0.0.1', plain), timeout=5) as leaf:
                    leaf.sendall(b'PASS leaf-test-password :TS\r\nSERVER leaf.test 1 :Legacy leaf\r\n')
                    receive_until(leaf, b'SERVER hub.test ')
                # Native TLS server role serves the installed BBS TLS identity.
                context = ssl.create_default_context(cafile=run / 'root.pem')
                deadline = time.monotonic() + 12  # configured 10s handshake timeout + drain margin
                while True:
                    raw = socket.create_connection(('127.0.0.1', tls), timeout=5)
                    try:
                        secure = context.wrap_socket(raw, server_hostname='localhost')
                        break
                    except (ssl.SSLEOFError, ConnectionResetError):
                        raw.close()
                        if time.monotonic() >= deadline:
                            raise
                        time.sleep(0.1)
                with secure:
                    secure.sendall(b'NICK tlsclient\r\nUSER tlsclient 0 * :TLS client\r\n')
                    receive_until(secure, b' 001 ')
                client.sendall(b'DIE\r\n')
                assert process.wait(timeout=10) == 0, 'IRCd shutdown failed: ' + logfile.read_text()
            print('PASS:', 'automatic' if automatic else 'manual CONNECT', 'TLS link and separate listeners', flush=True)
    finally:
        if process and process.poll() is None:
            process.send_signal(signal.SIGTERM)
            try:
                code = process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=5)
                raise AssertionError('IRCd did not shut down: ' + logfile.read_text())
            assert code in (0, -signal.SIGTERM), 'IRCd crashed: ' + logfile.read_text()
        assert process is None or process.returncode in (0, -signal.SIGTERM), 'IRCd crashed: ' + logfile.read_text()


def outbound_stall_test():
    """A silent configured TLS peer must not stall clients, REHASH or shutdown."""
    listener = socket.socket()
    listener.bind(('127.0.0.1', 0))
    listener.listen()
    listener.settimeout(20)
    tlsport, port = listener.getsockname()[1], free_port()
    config = run / 'outbound-stall.ini'
    config.write_text(f"""[Info]
Servername=stall.test
[TLS]
CAFile={run / 'root.pem'}
[Port:{port}]
Default=true
[Class:1]
PingFrequency=120
ConnectFrequency=0
Maximum=100
SendQ=2000000
[Allow]
Mask=*@*
Class=1
[Operator:testop]
Nick=testop
Mask=*@*
Password=testpass
Flags=OD
Class=1
[Server:slow]
Servername=slow.test
Hostname=localhost
Password=tls-test-password
Port={tlsport}
TLS=true
Hub=true
Class=1
""")
    logfile = run / 'outbound-stall.log'
    process = None
    with ExitStack() as peers:
        try:
            with logfile.open('w') as output:
                process = subprocess.Popen(native(source / 'ircd.js', '-f', config, '-a', '127.0.0.1'),
                                           stdin=subprocess.DEVNULL, stdout=output, stderr=subprocess.STDOUT)
            deadline = time.monotonic() + 15
            while True:
                try:
                    client = socket.create_connection(('127.0.0.1', port), timeout=.2)
                    break
                except OSError:
                    assert time.monotonic() < deadline and process.poll() is None, logfile.read_text()
                    time.sleep(.05)
            with client:
                client.sendall(b'NICK testop\r\nUSER testop 0 * :TLS stall regression\r\n')
                receive_until(client, b' 376 ')
                client.sendall(b'OPER testop testpass\r\n')
                receive_until(client, b' 381 ')
                client.sendall(b'MODE testop +n\r\n')
                receive_until(client, b'MODE testop')
                time.sleep(2.1)  # reset the operator command flood window

                observer = peers.enter_context(socket.create_connection(('127.0.0.1', port), timeout=2))
                observer.sendall(b'NICK observer\r\nUSER observer 0 * :Unrelated client\r\n')
                receive_until(observer, b' 376 ')

                def connect_silent_peer():
                    client.sendall(f'CONNECT slow.test {tlsport}\r\n'.encode())
                    peer = peers.enter_context(listener.accept()[0])
                    peer.settimeout(3)
                    hello = peer.recv(8192)
                    assert hello[:1] == b'\x16' and b'tls-test-password' not in hello, repr(hello)
                    began = time.monotonic()
                    observer.sendall(b'PING :outbound-responsive\r\n')
                    receive_until(observer, b'outbound-responsive', timeout=2)
                    assert time.monotonic() - began < 2, 'Outbound TLS blocked the callback loop'
                    return peer

                connect_silent_peer()
                time.sleep(2.1)  # allow the operator command flood window to reset
                # A failed reload must retain this attempt and the active policy.
                hidden = config.with_suffix('.hidden')
                config.rename(hidden)
                try:
                    client.sendall(b'REHASH\r\n')
                    receive_until(client, b'Configuration reload failed', timeout=2)
                finally:
                    hidden.rename(config)
                client.sendall(b'REHASH\r\n')
                receive_until(client, b' 382 ', timeout=2)
                # A successful reload cancels the old attempt and frees the slot.
                connect_silent_peer()
                receive_until(client, b'Failed to connect to slow.test', timeout=13)
                assert b'tls-test-password' not in logfile.read_bytes(), 'Password logged'
                connect_silent_peer()
                began = time.monotonic()
                client.sendall(b'DIE\r\n')
                assert process.wait(timeout=4) == 0, logfile.read_text()
                assert time.monotonic() - began < 4, 'Shutdown waited for outbound TLS timeout'
            print('PASS: silent outbound TLS preserves PING, reload, timeout and shutdown', flush=True)
        finally:
            listener.close()
            if process and process.poll() is None:
                process.send_signal(signal.SIGTERM)
                process.wait(timeout=10)


if args.outbound_stall_only:
    outbound_stall_test()
elif not args.routes_only:
    accept_tls_api_test()
    connect_tls_api_test()
    if not args.accept_only:
        daemon_test(True)
        daemon_test(False)
        outbound_stall_test()


def route_test():
    """Real three-hub routes, burst replay, legacy peers, and changed links."""
    nodes = {name: {'plain': free_port(), 'tls': free_port()} for name in ['a', 'b', 'c']}
    processes = []

    def start(name, encrypted=True):
        node = nodes[name]
        config = run / f'route-{name}.ini'
        text = f'''[Info]
Servername={name}.test
Description=TLS route regression
[TLS]
CAFile={run / 'root.pem'}
[Port:{node['plain']}]
Default=true
[Port:{node['tls']}]
TLS=true
[Class:1]
PingFrequency=120
ConnectFrequency=0
Maximum=100
SendQ=2000000
[Class:30]
PingFrequency=120
ConnectFrequency=1
Maximum=100
SendQ=2000000
[Allow]
Mask=*@*
Class=1
[Services:embedded]
Servername=127.0.0.1
[BBSServices]
NickServ=true
MemoServ=true
RequireTLS=true
[EmbeddedServices]
{'Enabled=true' if name == 'a' else '; Central authority stays disabled by default'}
Host=127.0.0.1
Database={run / 'route-services.sqlite'}
RequireTLS=true
'''
        adjacent = {'a': ['b', 'old', 'leaf'], 'b': ['a', 'c'], 'c': ['b']}[name]
        for other in adjacent:
            outbound = (name, other) in [('b', 'a'), ('c', 'b')]
            port = nodes[other]['tls' if encrypted else 'plain'] if outbound else 0
            text += f'''[Server:{other}]
Servername={other}.test
Hostname=localhost
Password=route-password
Port={port}
TLS={'true' if outbound and encrypted else 'false'}
Hub={'false' if other == 'leaf' else 'true'}
Class=30
'''
        config.write_text(text)
        logfile = run / f'route-{name}-{len(processes)}.log'
        with logfile.open('w') as log:
            process = subprocess.Popen(native(source / 'ircd.js', '-f', config, '-a', '127.0.0.1'),
                                       stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
        node['process'] = process
        node['log'] = logfile
        processes.append((process, logfile))
        with viewer(name, f'ready{name}'):
            pass

    def viewer(name, nick, encrypted=False):
        end = time.monotonic() + 20
        while True:
            assert nodes[name]['process'].poll() is None, nodes[name]['log'].read_text()
            try:
                stream = socket.create_connection(('127.0.0.1', nodes[name]['tls' if encrypted else 'plain']), timeout=3)
                if encrypted:
                    context = ssl.create_default_context(cafile=run / 'root.pem')
                    stream = context.wrap_socket(stream, server_hostname='localhost')
                break
            except OSError:
                assert time.monotonic() < end, nodes[name]['log'].read_text()
                time.sleep(.1)
        stream.sendall(f'NICK {nick}\r\nUSER viewer 0 * :Route viewer\r\n'.encode())
        # Native TLS setup can occupy a callback for its 10-second timeout.
        receive_until(stream, b' 376 ', timeout=20)
        return stream

    def whois(stream, nick, secure, server=''):
        end = time.monotonic() + 20
        while True:
            stream.sendall(f'WHOIS {server + " " if server else ""}{nick}\r\n'.encode())
            data = receive_until(stream, b' 318 ', timeout=20)
            if b'TLS path:' in data and (b' 671 ' in data) == secure:
                return data
            assert time.monotonic() < end, repr(data)
            time.sleep(.2)

    def service(stream, target, command, expected):
        time.sleep(1.1)  # Local service command rate limit.
        stream.sendall(f'PRIVMSG {target} :{command}\r\n'.encode())
        return receive_until(stream, expected.encode(), timeout=20)

    def route_reply(stream, target):
        marker = f'TLSROUTE END {target}: '.encode()
        stream.sendall(f'TLSROUTE {target}\r\n'.encode())
        data = b''
        end = time.monotonic() + 8
        while time.monotonic() < end:
            if select.select([stream], [], [], .2)[0]:
                part = stream.recv(16384)
                assert part, 'Route viewer disconnected: ' + repr(data)
                data += part
                if any(marker in line or b' 402 ' in line for line in data.split(b'\r\n')[:-1]):
                    return data
        raise AssertionError('Route reply missing: ' + repr(data))

    def route(stream, target, summary, timeout=12):
        end = time.monotonic() + timeout
        marker = f'TLSROUTE END {target}: '.encode()
        while True:
            data = route_reply(stream, target)
            if marker + summary.encode() in data:
                return data
            assert time.monotonic() < end, repr(data)
            time.sleep(.3)

    def stop(name):
        process = nodes[name]['process']
        process.send_signal(signal.SIGTERM)
        assert process.wait(timeout=10) in (0, -signal.SIGTERM), nodes[name]['log'].read_text()

    def wait_gone(stream, target):
        end = time.monotonic() + 20
        while True:
            data = route_reply(stream, target)
            if b' 402 ' in data:
                return
            assert time.monotonic() < end, repr(data)
            time.sleep(.3)

    def fake(name, capabilities):
        context = ssl.create_default_context(cafile=run / 'root.pem')
        stream = context.wrap_socket(socket.create_connection(('127.0.0.1', nodes['a']['tls']), timeout=5), server_hostname='localhost')
        stream.sendall(f'PASS route-password :TS\r\nCAPAB TSJOIN {capabilities}\r\nSERVER {name}.test 1 :Test peer\r\n'.encode())
        data = receive_until(stream, b'BURST 0\r\n')
        if not capabilities:
            assert not any(line.startswith(b':') and b' LINKSEC ' in line for line in data.splitlines()), repr(data)
        return stream

    try:
        for name in nodes:
            start(name)
        with viewer('a', 'routeview') as client:
            data = route(client, 'c.test', 'all network hops TLS; certificate validation verified')
            assert b'VERIFIED by b.test' in data and b'VERIFIED by c.test' in data, repr(data)
            with viewer('c', 'reverseview') as reverse:
                route(reverse, 'a.test', 'all network hops TLS; certificate validation verified')
            print('PASS: three native TLS hubs report both directions and burst observations', flush=True)

            with viewer('a', 'secureviewer', True) as secure, viewer('c', 'securetarget', True) as target:
                whois(secure, 'securetarget', True)
                whois(secure, 'securetarget', True, 'c.test')
                whois(client, 'securetarget', False)
                whois(secure, 'routeview', False)
                whois(target, 'NickServ', True)
                service(client, 'NickServ', 'HELP', 'IDENTIFY')
                service(client, 'NickServ', 'IDENTIFY Some.User TESTPASS', 'requires TLS')
                service(target, 'NickServ@a.test', 'IDENTIFY Some.User TESTPASS', 'Identified as Some.User+A')
                service(target, 'NickServ', 'REGISTER', 'Nickname registered')
                end = time.monotonic() + 10
                while b' 307 ' not in whois(target, 'securetarget', True):
                    assert time.monotonic() < end, 'Embedded identification did not reach the owning server'
                    time.sleep(.2)
                secure.sendall(b'JOIN #tls-only\r\n')
                receive_until(secure, b' 366 ')
                secure.sendall(b'MODE #tls-only +S\r\n')
                receive_until(secure, b'MODE #tls-only +S')
                target.sendall(b'JOIN #tls-only\r\n')
                receive_until(target, b' 366 ')
                client.sendall(b'JOIN #tls-only\r\n')
                receive_until(client, b' 489 ')
                target.sendall(b'JOIN #identified-policy\r\n')
                receive_until(target, b' 366 ')
                service(target, 'ChanServ', 'REGISTER #identified-policy Test policy', 'Channel registered')
                service(target, 'ChanServ', 'SET #identified-policy MLOCK +RMSj 2:10', 'Channel settings updated')
                target.sendall(b'MODE #identified-policy\r\n')
                modes = receive_until(target, b' 324 ')
                assert b'2:10' in modes and b'R' in modes and b'S' in modes, repr(modes)
                service(secure, 'NickServ@a.test', 'IDENTIFY Some.User TESTPASS', 'Identified as Some.User+A')
                service(secure, 'NickServ', 'REGISTER', 'Nickname registered')
                end = time.monotonic() + 10
                while b' 307 ' not in whois(secure, 'secureviewer', True):
                    assert time.monotonic() < end, 'Second registered nickname did not get identification'
                    time.sleep(.2)
                secure.sendall(b'JOIN #identified-policy\r\n')
                receive_until(secure, b' 366 ')
                service(client, 'NickServ', 'INFO securetarget', 'Registered network identity')
                service(target, 'MemoServ@a.test', 'STATUS', 'No telegrams')
                service(client, 'MemoServ', 'READ', 'requires TLS')
                service(target, 'NickServ', 'LOGOUT ALL', 'All BBS logins removed')
                end = time.monotonic() + 10
                while b' 307 ' in whois(target, 'securetarget', True):
                    assert time.monotonic() < end, 'Logout retained the services identification marker'
                    time.sleep(.2)
                target.sendall(b'PART #identified-policy\r\n')
                receive_until(target, b' PART ')
                target.sendall(b'JOIN #identified-policy\r\n')
                receive_until(target, b' 477 ')
                target.sendall(b'PRIVMSG #tls-only :policy checks complete\r\n')
                receive_until(secure, b'policy checks complete')
            print('PASS: embedded identity and extended mode locks cross native hops; S admits TLS and rejects plaintext clients', flush=True)
            print('PASS: WHOIS 671 and protected services work across native TLS hops; public commands remain available', flush=True)

            stop('c')
            # Wait for SQUIT before allowing reuse of the same server name.
            wait_gone(client, 'c.test')
            start('c', encrypted=False)
            route(client, 'c.test', 'plaintext present; certificate validation not applicable')
            with viewer('a', 'secureviewer', True) as secure, viewer('c', 'securetarget', True) as target:
                whois(secure, 'securetarget', False)
                service(target, 'NickServ@a.test', 'IDENTIFY Some.User TESTPASS', 'requires TLS')
            print('PASS: TLS clients cannot authenticate through a plaintext server hop', flush=True)
            stop('c')
            wait_gone(client, 'c.test')
            start('c')
            route(client, 'c.test', 'all network hops TLS; certificate validation verified')
            print('PASS: same-name native reconnect replaces TLS/plaintext/TLS observations', flush=True)

            with fake('old', '') as legacy:
                route(client, 'old.test', 'all network hops TLS; certificate validation unknown')
                legacy.sendall(f'NICK olduser 1 {int(time.time())} +i user localhost old.test 0 0 :Legacy client\r\n'.encode())
                with viewer('a', 'secureviewer', True) as secure:
                    assert b'is unknown' in whois(secure, 'olduser', False)
                legacy.sendall(b':olduser PRIVMSG NickServ :REGISTER\r\n')
                receive_until(legacy, b'requires TLS')
                legacy.sendall(b':old.test SERVER older.test 2 :Behind legacy hub\r\n')
                route(client, 'older.test', 'unknown; certificate validation unknown')
                with viewer('c', 'legacyview') as distant:
                    route(distant, 'older.test', 'unknown; certificate validation unknown')
            with fake('leaf', 'LINKSEC CLIENTTLS') as leaf:
                leaf.sendall(b':leaf.test LINKSEC a.test TLS OUT VERIFIED\r\n')
                route(client, 'leaf.test', 'all network hops TLS; certificate validation unknown')
                leaf.sendall(f'NICK leafuser 1 {int(time.time())} +i user localhost leaf.test 0 0 :Leaf client\r\n:leaf.test CLIENTTLS leafuser TLS\r\n'.encode())
                with viewer('a', 'secureviewer', True) as secure:
                    whois(secure, 'leafuser', True)
                with viewer('c', 'leafview') as distant:
                    route(distant, 'leaf.test', 'all network hops TLS; certificate validation unknown')
            print('PASS: legacy hub gaps and untrusted leaf certificate claims remain unknown', flush=True)
    finally:
        for process, logfile in processes:
            if process.poll() is None:
                process.send_signal(signal.SIGTERM)
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)
                    raise AssertionError('Route IRCd did not shut down: ' + logfile.read_text())
            assert process.returncode in (0, -signal.SIGTERM), 'Route IRCd crashed: ' + logfile.read_text()


if not args.accept_only and not args.outbound_stall_only:
    route_test()
print('All native TLS tests passed.', flush=True)
