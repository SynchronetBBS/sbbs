#!/usr/bin/env python3
"""Exercise JS TLS defaults, host matching and overrides with private loopback peers."""
import argparse
from pathlib import Path
import select
import shutil
import socket
import ssl
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--jsexec', required=True, type=Path)
parser.add_argument('--ctrl', required=True, type=Path, help='Private /tmp BBS fixture')
parser.add_argument('--native-mqtt', action='store_true', help='Also test a build using the built-in MQTT client')
args = parser.parse_args()
assert args.ctrl.resolve().is_relative_to(Path('/tmp')), 'Use a private /tmp BBS fixture'
source = Path(__file__).resolve()
with tempfile.TemporaryDirectory(prefix='js-tls-policy-') as tmp:
    root = Path(tmp)
    ctrl = root / 'ctrl'
    shutil.copytree(args.ctrl, ctrl, ignore=shutil.ignore_patterns('sockopts*.ini', '*.keys*', '*.cert*'))
    ini = ctrl / 'sockopts.ini'
    ini.write_text("""[tls_client]
max_certificate_chain_size=81000
[tls_server]
max_certificate_chain_size=82000
server_cipher_preference=false
[tls_client:LOCALHOST]
max_version=102
max_certificate_chain_size=84000
[tls_client:loc?l*]
max_version=103
middlebox_compatibility=false
[tls_client:127.*]
min_version=103
[tls_client:unrelated.test]
unknown=ignored
""")
    key, cert = root / 'key.pem', root / 'cert.pem'
    subprocess.run(['openssl', 'req', '-new', '-x509', '-newkey', 'rsa:2048', '-nodes',
                    '-subj', '/CN=localhost', '-addext', 'subjectAltName=DNS:localhost', '-days', '1', '-keyout', key, '-out', cert],
                   check=True, stderr=subprocess.PIPE)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)
    command = [args.jsexec.resolve(), '-n', '-c', ctrl, '-i', source.parents[2] / 'load',
               source.with_suffix('.sjs')]
    modes = ['settings', 'redirect', 'override', 'async', 'chain']
    if args.native_mqtt:
        modes.append('mqtt')
    for mode in modes + ['invalid']:
        if mode == 'invalid':
            ini.write_text('[tls_client]\nrequire_ems=typo\n')
        with socket.socket() as listener:
            listener.bind(('127.0.0.1', 0))
            listener.listen()
            listener.settimeout(12)
            port = listener.getsockname()[1]
            with subprocess.Popen(command + [str(port), mode, cert], cwd=root, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True) as process:
                try:
                    for hop in range(0 if mode == 'invalid' else 2 if mode == 'redirect' else 1):
                        with listener.accept()[0] as raw:
                            raw.settimeout(6)
                            if mode == 'settings':
                                continue
                            try:
                                secure = context.wrap_socket(raw, server_side=True)
                            except ssl.SSLError:
                                if mode == 'chain':
                                    continue
                                raise
                            with secure:
                                assert mode != 'chain', 'oversize certificate accepted'
                                expected = 'TLSv1.3' if hop or mode == 'override' else 'TLSv1.2'
                                assert secure.version() == expected, (mode, hop, secure.version())
                                if mode == 'async':
                                    continue
                                if mode == 'mqtt':
                                    # The native client must also honor localhost's TLS 1.2 cap.
                                    assert secure.recv(1) == b'\x10', 'expected MQTT CONNECT'
                                    secure.sendall(b'\x20\x03\x00\x00\x00')  # MQTT 5 CONNACK
                                    continue
                                data = b''
                                while b'\r\n\r\n' not in data:
                                    part = secure.recv(4096)
                                    assert part, 'incomplete request'
                                    data += part
                                if mode == 'redirect' and not hop:
                                    secure.sendall(f'HTTP/1.0 302 Found\r\nLocation: https://127.0.0.1:{port}/next\r\nContent-Length: 0\r\n\r\n'.encode())
                                else:
                                    secure.sendall(b'HTTP/1.0 200 OK\r\nContent-Length: 2\r\n\r\nOK')
                    output, _ = process.communicate(timeout=10)
                    assert process.returncode == 0 and 'PASS ' + mode in output, output
                    print('PASS', mode, flush=True)
                except Exception:
                    process.kill()
                    print(process.communicate()[0])
                    raise

    # Issue 1601. Use a real TLS 1.2 peer that omits EMS. Older openssl
    # command line tools may not offer this fixture option.
    if b'-no_ems' in subprocess.run(['openssl', 's_server', '-help'], capture_output=True).stderr:
        with socket.socket() as reserve:
            reserve.bind(('127.0.0.1', 0))
            port = reserve.getsockname()[1]
        with subprocess.Popen(['openssl', 's_server', '-accept', f'127.0.0.1:{port}',
                               '-cert', cert, '-key', key, '-tls1_2', '-no_ems', '-www'],
                              cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as peer:
            try:
                banner = b''
                while b'ACCEPT' not in banner:
                    assert select.select([peer.stdout], [], [], 5)[0], 'TLS fixture start timed out'
                    data = peer.stdout.read1(4096)
                    assert data, 'TLS fixture failed to start'
                    banner += data
                strict = '[tls_client]\nrequire_ems=true\n'
                exception = '[tls_client:loc*]\nrequire_ems=false\n'
                for mode, settings in [('default', ''), ('ems', strict),
                                       ('host', strict + exception), ('strict', strict + exception)]:
                    ini.write_text(settings)
                    result = subprocess.run(command + [str(port), mode], cwd=root, capture_output=True,
                                            text=True, timeout=12)
                    assert result.returncode == 0 and 'PASS ' + mode in result.stdout, result.stdout + result.stderr
                    print('PASS', mode, flush=True)
            finally:
                peer.terminate()
