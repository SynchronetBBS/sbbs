#!/usr/bin/env python3
"""Check SMTP submission authorization with a private, loopback-only mail server."""
import argparse
from contextlib import contextmanager, ExitStack
import os
from pathlib import Path
import smtplib
import socket
import ssl
import subprocess
import tempfile
import time

from server_fixture import create_ctrl

RULES = """
[SubmissionSenders]
@branch.example = USER = 2
alerts@other.example = USER = 2
@local.example = USER = 2
@restricted.example = USER = 4
@visitor.example = USER = 5
@quota.example = USER = 6
@team.example = (USER = 2 OR USER = 3) AND !GUEST
@unfinished.example = USER = 2 OR
@missing.example = USER = 2 AND
@null.example = $0
@nested.example = (USER = 2 OR ())
@unbalanced.example = (USER = 2
@invalid.example = ()
@bad.example = |
@empty.example =
"""
LOCAL = 'courier@local.example'
REMOTE = 'test@branch.example'
ALERT = 'alerts@other.example'


@contextmanager
def listener(root, sbbs, jsexec, rules, options=''):
    ctrl = create_ctrl(root)
    script = """
        load("userdefs.js");
        ["Admin", "Courier", "Reader", "Restricted", "Visitor", "Limited"].forEach(function(name, i) {
            var u = system.new_user(name);
            if (!u || u.number !== i + 1) throw new Error("fixture user " + name);
            u.security.level = name === "Limited" ? 1 : 50;
            u.security.restrictions = name === "Restricted" ? UREST_SEND_NETMAIL :
                name === "Visitor" ? UREST_EDIT_DEFAULTS : 0;
            u.security.exemptions = 0;
            u.security.password = "TESTPASS";
        });
    """
    subprocess.run([jsexec, '-n', '-c', ctrl, '-r', script], check=True, cwd=root)
    if rules:
        (ctrl / 'mailproc.ini').write_text(
            '[Processor]\nCommand=record.js\nTo=process@local.example\nPassThru=false\n'
            '[Rewrite]\nCommand=rewrite.js\nTo=courier@local.example\nPassThru=true\n')
        (root / 'mods/record.js').write_text('file_touch(system.data_dir + "processed");')
        (root / 'mods/rewrite.js').write_text(
            'var f = new File(new_message_text_filename); f.open("w");'
            'f.writeln("From: user@elsewhere.example"); f.writeln(""); f.writeln("Body"); f.close();')
    with ExitStack() as stack:
        ports = []
        for _ in range(3):
            s = stack.enter_context(socket.socket())
            s.bind(('127.0.0.1', 0))
            ports.append(s.getsockname()[1])
    transfer, submission, implicit = ports
    ini = ctrl / 'sbbs.ini'
    ini.write_text(f'[Global]\nCtrlDirectory={ctrl}\nTempDirectory={root}/temp\n'
                   'Interface=127.0.0.1\nBindRetryCount=0\nSemFileCheckFrequency=1\n'
                   '[Mail]\nHostName=local.example\nMXRelayHosts=\n'
                   f'SMTPPort={transfer}\nSubmissionPort={submission}\nTLSSubmissionPort={implicit}\n'
                   'Options=NO_SENDMAIL | NO_HOST_LOOKUP | USE_SUBMISSION_PORT | TLS_SUBMISSION'
                   + options + '\n' + rules)
    log = root / 'server.log'
    with log.open('wb') as out:
        proc = subprocess.Popen([sbbs, 'nd', 'm!', ini], cwd=root, stdin=subprocess.PIPE,
                                stdout=out, stderr=subprocess.STDOUT,
                                env=dict(os.environ, SBBSCTRL=str(ctrl)))
        try:
            deadline = time.monotonic() + 15
            while True:
                try:
                    with smtplib.SMTP('127.0.0.1', submission, 'localhost', timeout=8):
                        break
                except ConnectionRefusedError:
                    if proc.poll() is not None or time.monotonic() > deadline:
                        raise
                    time.sleep(.1)
            yield ports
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


def connect(port, user='Courier', tls='starttls'):
    # Each temporary BBS creates its own self-signed certificate.
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.check_hostname = False
    ctx.verify_mode = ssl.CERT_NONE
    if tls == 'implicit':
        smtp = smtplib.SMTP_SSL('127.0.0.1', port, 'localhost', timeout=12, context=ctx)
    else:
        smtp = smtplib.SMTP('127.0.0.1', port, 'localhost', timeout=12)
        if tls:
            smtp.starttls(context=ctx)
    smtp.ehlo()
    if user:
        smtp.user, smtp.password = user, 'TESTPASS'
        if tls == 'implicit':
            smtp.auth('PLAIN', smtp.auth_plain)
        else:
            smtp.auth('LOGIN', smtp.auth_login, initial_response_ok=False)
    return smtp


def expect(response, code):
    assert response[0] == code, (response, code)


def message(smtp, envelope, headers, code=250, recipient='recipient@destination.example'):
    expect(smtp.mail(envelope), 250)
    expect(smtp.rcpt(recipient), 250)
    expect(smtp.data(headers + '\r\nSubject: Submission test\r\n\r\nBody'), code)
    expect(smtp.rset(), 250)


def check(root, transfer, submission, implicit):
    with connect(submission, user=None) as smtp:
        expect(smtp.mail(REMOTE), 530)
    with connect(submission, user=None) as smtp:
        # Synchronet uses the lowercase password for CRAM-MD5. Select it
        # explicitly so smtplib cannot fall back to another mechanism.
        smtp.user, smtp.password = 'Courier', 'testpass'
        expect(smtp.auth('CRAM-MD5', smtp.auth_cram_md5), 235)
        message(smtp, REMOTE, 'From: ' + REMOTE)
        expect(smtp.mail('user@elsewhere.example'), 550)
    with connect(submission, tls=False) as smtp:
        expect(smtp.mail(REMOTE), 550)
    with connect(submission, user='Reader') as smtp:
        expect(smtp.mail(REMOTE), 550)
        message(smtp, 'reader@local.example', 'From: reader@local.example')
        message(smtp, 'reader@team.example', 'From: reader@team.example')
    for user, domain in [('Restricted', 'restricted'), ('Visitor', 'visitor')]:
        with connect(submission, user=user) as smtp:
            expect(smtp.mail('user@' + domain + '.example'), 550)
    with connect(submission, user='Limited') as smtp:
        message(smtp, 'test@quota.example', 'From: test@quota.example')
        expect(smtp.mail('test@quota.example'), 250)
        expect(smtp.rcpt('recipient@destination.example'), 452)
    with connect(transfer) as smtp:
        expect(smtp.mail(REMOTE), 250)
        assert smtp.rcpt('recipient@destination.example')[0] in (550, 553)
    with connect(implicit, tls='implicit') as smtp:
        message(smtp, ALERT, 'From: ' + ALERT)
        expect(smtp.mail('Alerts@other.example'), 550)
    with connect(submission) as smtp:
        for addr in ('other@other.example', 'user@sub.branch.example', 'test@empty.example',
                     'user@invalid.example', 'user@bad.example', 'admin@local.example',
                     'test@branch.example.org', 'test@unfinished.example',
                     'test@missing.example', 'test@null.example',
                     'test@nested.example', 'test@unbalanced.example'):
            expect(smtp.mail(addr), 550)
        message(smtp, REMOTE, 'From: "Mailer, Example" <test@BRANCH.example>\r\nReply-To: user@elsewhere.example')
        message(smtp, '', 'From: ' + REMOTE)
        message(smtp, '', 'From: user@elsewhere.example', 550)
        message(smtp, REMOTE, 'From: ' + ALERT + '\r\nSender: ' + LOCAL)
        message(smtp, REMOTE, f'From: {REMOTE},\r\n {ALERT}\r\nSender: {LOCAL}')
        for headers in ('From: user@elsewhere.example', 'From: admin@local.example',
                        'From: ' + REMOTE + '\r\nSender: user@elsewhere.example',
                        f'From: {REMOTE},\r\n user@elsewhere.example\r\nSender: {LOCAL}',
                        f'From: {REMOTE}, {ALERT}', f'From: {REMOTE}\r\nFrom: {ALERT}',
                        'From: <>', 'To: recipient@destination.example'):
            message(smtp, REMOTE, headers, 550)
        message(smtp, LOCAL, 'From: ' + LOCAL)
        message(smtp, LOCAL, 'From: user@elsewhere.example', 550, 'process@local.example')
        assert not (root / 'data/processed').exists()
        message(smtp, REMOTE, 'From: ' + REMOTE, 250, 'process@local.example')
        assert (root / 'data/processed').exists()
        message(smtp, REMOTE, 'From: ' + REMOTE, 550, LOCAL)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sbbs', required=True, type=Path)
    parser.add_argument('--jsexec', required=True, type=Path)
    args = parser.parse_args()
    for rules, options in [(RULES, ''), ('', ''), ('', ' | ALLOW_RELAY'), (RULES, ' | ALLOW_RELAY')]:
        with tempfile.TemporaryDirectory() as directory, listener(
                Path(directory), args.sbbs.resolve(), args.jsexec.resolve(), rules, options) as ports:
            if rules and not options:
                check(Path(directory), *ports)
            else:
                with connect(ports[1]) as client:
                    if options:
                        message(client, 'outside@elsewhere.example', 'From: outside@elsewhere.example')
                    else:
                        expect(client.mail(REMOTE), 550)
                    message(client, LOCAL, 'From: ' + LOCAL)
    print('Submission sender checks passed')
