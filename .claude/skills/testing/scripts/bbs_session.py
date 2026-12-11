#!/usr/bin/env python3
"""Drive a scripted caller session against a running Synchronet BBS.

Two modes:

  RLogin straight into a door (no logon screens, no menus):
    bbs_session.py --xtrn LORDDOS --until "Your choice" out.ans

  Telnet, then a list of (wait-for-regex, keys-to-send) steps:
    bbs_session.py --telnet --fast --step '\\* Main \\*=x' --step 'Games.*[:?] *$=2\\r' out.ans

The session's raw output (ANSI and all) is written to the output file; the
plain text of its tail is printed. The password is never printed.

Credentials: by default the user's alias and password are read from the
user base with jsexec, so the script must run ON the BBS host (or point
--jsexec/--ctrl at a matching install). Or pass --name and set the password
in the BBS_PASSWORD environment variable.
"""
import argparse, os, re, socket, subprocess, sys, time

IAC, DONT, DO, WONT, WILL, SB, SE = 255, 254, 253, 252, 251, 250, 240
ANSI = re.compile(rb"\x1b\[[0-9;?]*[A-Za-z]")

ap = argparse.ArgumentParser(description=__doc__,
                             formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("out", help="file to write the session's raw output to")
ap.add_argument("--host", default="127.0.0.1")
ap.add_argument("--port", type=int, help="default: 513 (RLogin) or 23 (--telnet)")
ap.add_argument("--user", type=int, default=1, help="user number (default 1)")
ap.add_argument("--name", help="log on as this name instead of reading it")
ap.add_argument("--ctrl", default=os.environ.get("SBBSCTRL"),
                help="ctrl dir for jsexec (default: $SBBSCTRL)")
ap.add_argument("--jsexec", help="jsexec path (default: <ctrl>/../exec/jsexec)")
ap.add_argument("--xtrn", help="RLogin and run this external program code")
ap.add_argument("--telnet", action="store_true", help="telnet instead of RLogin")
ap.add_argument("--fast", action="store_true",
                help="fast logon ('!' before the name: skips logon screens AND logon events)")
ap.add_argument("--step", action="append", default=[],
                help="REGEX=KEYS: when REGEX matches new output, send KEYS (\\r, \\x1b allowed)")
ap.add_argument("--answer-no", action="store_true",
                help="answer any '? [Yes]'/'? [No]' prompt with N until the steps are done")
ap.add_argument("--ansi", metavar="ROWSxCOLS",
                help="answer the terminal-detection cursor-position queries (ESC[6n) as "
                     "an ANSI terminal of this size, e.g. 24x80; without it the session "
                     "is detected as a dumb terminal")
ap.add_argument("--until", help="stop once this regex appears in the output")
ap.add_argument("--seconds", type=float, default=60,
                help="stop this long after the last step (default 60)")
a = ap.parse_args()
cpr = None
if a.ansi:
    m = re.fullmatch(r"(\d+)x(\d+)", a.ansi)
    if not m:
        sys.exit("--ansi must be ROWSxCOLS, e.g. 24x80: " + a.ansi)
    cpr = b"\x1b[%s;%sR" % (m.group(1).encode(), m.group(2).encode())

def js(expr):
    exe = a.jsexec or (os.path.join(a.ctrl, "..", "exec", "jsexec") if a.ctrl else "jsexec")
    args = [exe, "-n"] + (["-c", a.ctrl] if a.ctrl else []) + ["-r", expr]
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("jsexec failed (%d): %s" % (r.returncode, r.stdout + r.stderr))
    return r.stdout.strip()

name = a.name or js("write(new User(%d).alias)" % a.user)
pw = os.environ.get("BBS_PASSWORD") or js("write(new User(%d).security.password)" % a.user)
login = ("!" if a.fast else "") + name

def unescape(keys):
    return keys.encode().decode("unicode_escape").encode("latin-1")

steps = []
for st in a.step:
    pat, sep, keys = st.rpartition("=")
    if not sep:
        sys.exit("--step must be REGEX=KEYS: " + st)
    steps.append((re.compile(pat.encode()), unescape(keys)))
if a.telnet:
    steps = [(re.compile(rb"Login:|NN:"), login.encode() + b"\r"),
             (re.compile(rb"Password:|PW:"), pw.encode() + b"\r")] + steps

port = a.port or (23 if a.telnet else 513)
s = socket.create_connection((a.host, port), timeout=1)
if not a.telnet:
    term = ("xtrn=" + a.xtrn) if a.xtrn else "ansi-bbs"
    # RLogin: \0 client-user \0 server-user \0 terminal/speed \0
    # Synchronet takes the PASSWORD from client-user and the NAME from server-user.
    s.sendall(b"\0" + pw.encode() + b"\0" + login.encode() + b"\0" + term.encode() + b"/38400\0")

def strip_telnet(data):
    res = bytearray()
    i = 0
    while i < len(data):
        b = data[i]
        if b == IAC and i + 1 < len(data):
            cmd = data[i + 1]
            if cmd in (DO, DONT, WILL, WONT) and i + 2 < len(data):
                if cmd == DO:
                    s.sendall(bytes([IAC, WONT, data[i + 2]]))
                elif cmd == WILL:
                    s.sendall(bytes([IAC, DONT, data[i + 2]]))
                i += 3
                continue
            if cmd == SB:
                j = data.find(bytes([IAC, SE]), i)
                i = len(data) if j < 0 else j + 2
                continue
            if cmd == IAC:
                res.append(IAC)
            i += 2
            continue
        res.append(b)
        i += 1
    return bytes(res)

log = buf = b""
step = 0
last_step = time.time()
until = re.compile(a.until.encode()) if a.until else None
while time.time() - last_step < a.seconds:
    try:
        data = s.recv(4096)
        if not data:
            break
    except socket.timeout:
        data = b""
    if a.telnet:
        data = strip_telnet(data)
    if cpr:
        for _ in range(data.count(b"\x1b[6n")):
            s.sendall(cpr)
    log += data
    buf += data
    text = ANSI.sub(b"", buf)
    if until and until.search(ANSI.sub(b"", log)):
        break
    if step < len(steps) and steps[step][0].search(text):
        s.sendall(steps[step][1])
        step += 1
        buf = b""
        last_step = time.time()
    elif a.answer_no and step < len(steps) and re.search(rb"\?\s+\[(Yes|No)\]", text):
        s.sendall(b"n")
        buf = b""
    elif step < len(steps) and re.search(rb"\[Hit a key\]", text):
        s.sendall(b"\r")
        buf = b""
s.close()
open(a.out, "wb").write(log)
plain = ANSI.sub(b"", log).decode("cp437", "replace")
if pw:
    plain = plain.replace(pw, "<pw>")
print("steps completed: %d of %d%s" % (step, len(steps),
      "; --until matched" if until and until.search(ANSI.sub(b"", log)) else ""))
print(plain[-2000:])
