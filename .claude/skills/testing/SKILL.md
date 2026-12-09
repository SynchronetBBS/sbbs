---
name: testing
description: Use when testing a Synchronet change END TO END through a real caller session, by script, against a running BBS (Terminal Server over Telnet or RLogin): running a door/external program, checking what a user sees at logon, at a prompt or in a menu, or confirming a C++/JS/text change works for a caller rather than only compiling or passing a unit test. Covers the fastest routes into a session (RLogin straight into a door with terminal type `xtrn=<code>`, fast logon with `!name`, the sysop `;XTRN` command, the External Programs menu), the prompts that stall a scripted caller, getting the test account's credentials without printing them, where to look for the result (error.log, node log), and a ready-made driver script, scripts/bbs_session.py. Trigger on "test this door", "log on and check", "drive a telnet session", "does the change work for a caller", "run the door as a user", "fast login", or "rlogin into the BBS". For unit tests in exec/tests/ see the javascript skill; for running JS without a session see jsexec.
---

# Testing through a caller session

A compile, or a jsexec probe, does not exercise what a caller gets: logon
modules, menus, text strings, door launching (drop files, DOSEMU/FOSSIL, I/O
redirection) all run only inside a Terminal Server session. This skill is
about scripting such a session.

**Use a BBS you may disturb.** A scripted caller logs on, appears in the
node list and the logon list, counts calls, and (when a prompt is mis-driven)
records failed logins. Prefer a test install or a scratch server on its
own ports and its own copy of `ctrl/`; on a production BBS, at least use a
dedicated test account.

**A copy of a live install keeps its symlinks.** On an install whose files
are symlinked into a git checkout (e.g. `text/menu/` as a whole, `ctrl/text.dat`),
`cp -a` copies the links, so a file written into the "copy" lands in the
live tree. Run `find <copy> -type l` and replace any link you will write
through with a real copy (`cp -rL`). `ls -l` on a file *inside* a linked
directory shows a regular file; check the directory with `ls -ld`.

## Fastest route into a door: RLogin with `xtrn=<code>`

With the stock `ctrl/modopts.ini` (`[logon] rlogin_auto_xtrn = true`) an
RLogin session whose **terminal type** is `xtrn=<internal code>` skips the
logon screens and menus, runs that external program, and hangs up when it
exits (`exec/logon.js`). Needs RLogin enabled in the Terminal Server
(`ALLOW_RLOGIN` in `[BBS] Options` of `sbbs.ini`, `RLoginPort`, default 513).

The RLogin handshake is `\0<client-user>\0<server-user>\0<terminal>/<speed>\0`,
and Synchronet reads them **crosswise** from what the names suggest
(`src/sbbs3/answer.cpp`): the **password** comes from *client-user* and the
**login name** from *server-user*. Swapping them gives an "UNKNOWN USER"
logon failure. Hosts listed in `ctrl/rlogin.cfg` skip the password check.

```bash
python3 scripts/bbs_session.py --xtrn LORDDOS --until "Your choice" out.ans
```

## Fast logon: `!name`

Typing `!` before the user name at the login prompt (or in the RLogin/SSH
name) sets fast logon (`SS_FASTLOGON`). With `[logon] fast_logon = true`
(stock) and a user meeting `fast_logon_requirements` (stock: empty = anyone),
`exec/logon.js` skips the logon screens (`logon*`, `random*`) **and the
logon events** (`bbs.user_event(EVENT_LOGON)`). So a door configured to run
at logon does *not* run on a fast logon; launch it from a menu or with RLogin
instead. With `fast_logon = false` a `!` logon is an ordinary one. (`*name`
is the similar prefix for a QWK-only logon.)

Fast logon does not skip everything: the logon list, the auto-message and
the avatar are still shown, and the stock shell still asks
**"Search all groups for new messages? [Yes]"** before the main menu.

## Other ways to start a door

- **External Programs menu** in the stock shell: `X`, then the section
  number, then the program number (each in list order; the section prompt is
  skipped when there's only one section). Find the numbers with jsexec:
  ```bash
  jsexec -n -r 'for(var s in xtrn_area.sec_list){var S=xtrn_area.sec_list[s];
    for(var p in S.prog_list) print((+s+1)+" "+(+p+1)+" "+S.prog_list[p].code);}'
  ```
- **`;XTRN <code>`** (`exec/str_cmds.js`) runs an external program by code,
  but only for a **sysop**, and it asks for the **system password** first.
- A **logon event** (external program "Execute on Event: Logon") runs on a
  normal logon, not a fast one.

## Prompts that stall a scripted caller

An unanswered prompt ends in an inactivity hang-up: the session beeps
(`\x07`), prints "You've been inactive too long", and disconnects. The
transcript just stops. Watch for:

- `[Hit a key]` pauses (send `\r`; `bbs_session.py` answers them itself)
- yes/no prompts, shown as `Question? [Yes] No` with the default first
  (send `n` or `y`; no Enter needed). On a narrow terminal the `[Yes] No`
  bar can be on the line below the question.
- the bulletin list (`[(Q)uit]`) and other logon modules, on a normal logon
- the login prompt is `Login:` and the password prompt `Password:` in the
  stock `login.js` (older/custom ones use `NN:` and `PW:`)

A connection that closes **at the password prompt** is logged as a failed
login, as is a wrong password; enough of them trip the hack log and filter
for that address.

## Credentials without printing them

On the BBS host, read the test account's name and password from the user
base with jsexec and pass them straight into the session, never to the
terminal or a log:

```bash
jsexec -n -r 'write(new User(1).security.password)'
```

`bbs_session.py` does this by default (`--user N`), or takes `--name` plus
the password in `$BBS_PASSWORD`, and masks the password in its output.

## Telnet details

A Telnet client must answer option negotiation; the script refuses every
option (`DO` → `WONT`, `WILL` → `DONT`), which Synchronet accepts.

## Getting an ANSI terminal

At connect, over Telnet **and RLogin alike**, the Terminal Server probes the
terminal with cursor-position queries (`ESC[6n`). A client that doesn't
answer is a dumb 80x24 US-ASCII terminal, whatever RLogin terminal type
(e.g. `ansi-bbs`) it sent: it gets ASCII display files, no color, and
anything gated on cursor control (`console.term_supports(USER_ANSI)`, e.g.
`listfiles.js`'s interactive and lightbar styles) falls back to its plain
mode. Pass **`--ansi 24x80`** to answer the probes as an ANSI terminal of
that size. Prompts then carry color codes and CP437 characters (the stock
shell's `* Main *` becomes `■ Main ■`), so match loosely: `' Main .{0,60}: *$'`.
To see the screen a caller saw, feed the raw transcript to a terminal
emulator (e.g. Python's `pyte`) rather than reading stripped text.

The size must be within the Terminal Server's limits, **32 to 999
columns and 8 to 999 rows** (`TERM_COLS_MIN` etc. in `sbbsdefs.h`): a size
outside them is ignored and the terminal gets 80x24. So the narrowest
terminal you can test is 32 columns.

Give it enough rows for the logon screens to fit without a `[Hit a key]`
pause (e.g. `--ansi 50x32` for a narrow test). On a 24-row, 32-column
terminal the login screen paused, and the login name the script sent after
answering that pause was never echoed or taken (cause not found).

## Checking the result

- The transcript (`out.ans`, raw output): what the caller saw.
- `data/error.log`: `errormsg()` lines with file, line and path, e.g.
  `!ERROR 2 (No such file or directory) in xtrn.cpp line 1549 (external)
  reading ".../ctrl/external.bat"`.
- The node log `data/logs/MMDDYY.log`: logons (`++ (0001)  Name  Logon N`,
  or `Fast-Logon N` for a fast one), `X- Executing external program: <name>`
  (`... user event: <name>` for a logon event), hang-ups.
- Per-door evidence: e.g. for DOSEMU doors, `external.bat` and
  `dosemu_boot.log` in the node directory (the batch file's last line is the
  exact dosemu command line used).

## scripts/bbs_session.py

```
bbs_session.py [--host H] [--port P] [--user N | --name NAME] [--ctrl DIR]
               [--xtrn CODE] [--telnet] [--fast] [--answer-no] [--ansi RxC]
               [--step REGEX=KEYS ...] [--until REGEX] [--seconds S] out.ans
```

- RLogin by default (port 513); `--xtrn CODE` goes straight into a door.
- `--telnet` (port 23) answers the login and password prompts itself, then
  runs each `--step`: wait for `REGEX` in the new output, send `KEYS`
  (`\r`, `\x1b` etc. allowed). `--answer-no` answers yes/no prompts with N
  until the steps are done. `[Hit a key]` pauses are answered with Enter
  until then.
- `--host` defaults to 127.0.0.1, but the Terminal Server may listen only on
  specific addresses (its `Interface` setting): "Connection refused" means
  you should pass an address it listens on (`ss -ltn` lists them).
- `--ansi ROWSxCOLS` answers the terminal probes (see "Getting an ANSI
  terminal").
- Stops when `--until` matches, or `--seconds` after the last step.
- Run it on the BBS host (it calls jsexec for the credentials; `--ctrl`
  defaults to `$SBBSCTRL`).

Example: fast logon, then X → section 2 → program 1:

```bash
python3 scripts/bbs_session.py --telnet --fast --answer-no \
  --step '\* Main \*=x' \
  --step 'Games[\s\S]*[:?] *$=2\r' \
  --step '(?i)red dragon[\s\S]*[:?] *$=1\r' \
  --until 'Your choice' out.ans
```
