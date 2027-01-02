# What's New in Synchronet Version 3.22a

## General

- The **Text Directory** is now one system-wide setting (`[dir] text` in
  `ctrl/main.ini`, SCFG System → Advanced Options) instead of a per-node
  one. Until it is set there, every program uses node 1's Text Directory,
  as the servers and utilities always did
- Only Terminal Server nodes read a `node.ini` now: the other servers,
  JSexec and the utilities no longer act as node 1, so their transfers,
  posts and e-mail no longer count in node 1's statistics, and JSexec no
  longer fails when `node1/node.ini` is missing
- New **Dated Log Files** archiving and removal: the daily log files in
  `data/logs/` (`MMDDYY.log`, `MMDDYY.lol`, `http-*.log` and the Control
  Panel's `TS`/`WS`/`MS`/`FS` logs), which nothing removed, are archived
  (compressed in `gz`, `zip`, `7z`, `tgz` or `tbz` format and/or moved to
  an archive directory) and removed by age, per file name pattern,
  during daily maintenance (#1464). `update.js` adds the stock patterns
  with no ages set, so nothing changes until they are set in SCFG
  (patterns are relative to the log files directory, e.g. `logs/http-*.log`)
- Undated log files (e.g. `error.log`) can now be rotated by size to
  timestamped names (`error.<date>T<time>.log`) instead of numbered ones
  (SCFG Log Files->Maximum Undated File Size), so a Dated Files pattern
  (`*.????????T??????.log`) can archive and remove them (#1469)
- Fix: a failure finishing an archive (e.g. a full disk), when creating a
  QWK or REP packet, a SBBSecho bundle or with `Archive.create()`, wasn't
  detected
- Fix: since v3.21c, the FTP, Mail, Web and Services servers, SBBSecho and
  the utilities ran without any message, file, external program or chat
  areas when `msgs.ini`, `file.ini`, `xtrn.ini` or `chat.ini` could not be
  read; they again fail to load instead
- Fix: files shared by Windows hosts and hosts using the install over NFS
  (e.g. macOS), such as `dsts.ini` and node messages, could be changed by
  both at once: a file on a network drive that is opened exclusively on
  Windows is now also locked, which every host can see (#1583)
- Fix: an `.ini` file could be emptied when writing it failed, e.g. because
  another host had it locked (#1583)
- Fix: a user whose alias was "DELETED USER" was taken for a deleted
  account when looked up by user number, e.g. mail to `<number>@host` was
  refused (#1500)
- A configuration string value (in `ctrl/*.ini`, including the server
  settings in `sbbs.ini`) longer than the field that holds it was
  silently cut at load time; it is now logged as a warning naming the
  key, the limit and the value, since values reach those files by many
  paths (SCFG, scripts, hand editing)
- New `@SOUND:`, `@MUSIC:`, `@MUSICVOL:`, `@MUSICOFF@`, `@SOUNDOFF@` and
  `@CACHE_AUDIO:` @-codes play sound effects and background music in the
  user's terminal, from files in `text/sound` or elsewhere (see the README
  there).
  Terminals that cannot decode audio are detected when the user connects
  and are sent nothing at all, nor is a user who has turned ANSI off.
  Bounded by `max_sound_file_size` and
  `max_cache_file_size` in `ctrl/main.ini`
- New `@NOSCROLL@` @-code (and `P_NOSCROLL` mode for scripts) stops displaying
  a file at the bottom right corner of the screen, without a pause or
  scrolling, e.g. for art as tall as the screen or taller
- New `@PLAY:notes@` @-code plays a tune (e.g. `@PLAY:MBT140O2L8CDEFG4@`)
  as ANSI music on CTerm-based terminals (e.g. SyncTERM), or sounds a bell
  on others. The birthday greeting at logon now plays "Happy Birthday" with
  it
- New `@FADEIN@` and `@FADEOUT@` @-codes (optionally `:milliseconds`, 500
  by default) fade a display file's screen in from black or out to black,
  by changing the palette of terminals that allow it (e.g. SyncTERM,
  xterm): `@FADEIN@` blacks out the colors and fades them in once the rest
  of the file is displayed. `@FADEOUT@` doesn't pause (precede it with
  `@PAUSE@` for that), nor does a clear screen after it. The user's own
  colors are read at logon and restored at the next clear screen or prompt.
  A pending fade-in finishes first at a `@FADEOUT@` or `@DELAY:n@`, so
  `@FADEIN@`...`@DELAY:30@@FADEOUT@` shows a screen for 3 seconds
- New `@PULSE:<color>@` @-code (optionally `:milliseconds`, 1500 by
  default) pulses the brightness of one color, given as in `attr.ini` (e.g.
  `@PULSE:HM@` for bright magenta), while waiting for a key, on the same
  terminals; every character in that color pulses. A clear screen or
  `@PULSE:OFF@` stops it
- `@PULSE@` alone pulses the text that follows, in the current color, up
  to the next color change, without pulsing anything else on the screen.
  On 256-color terminals (e.g. SyncTERM) the text gets a spare palette
  entry that looks like the current color; on others, the text switches to
  the first color in the new `pulse` list in `ctrl/attr.ini` that isn't on
  the screen (bright colors first by default); `@PULSE::ms@` sets how long
  each pulse takes (1500 milliseconds by default). The stock `[Hit a key]`
  and `[Continue? Yes/no]` pause prompts use `@PULSE::3000@`
- `@PULSE:UNUSED@` switches to a color from that list and pulses it (a
  spare palette entry that looks like the first color in the list, on
  256-color terminals)
- `@PULSE:NEXT@` does the same, but starts after the color it picked last,
  so successive prompts rotate through them
- `@PULSE:UNUSED:ms@` and `@PULSE:NEXT:ms@` set how long each pulse takes
- New marquee: text scrolls right to left through a field of the screen
  while waiting for a key, on ANSI and PETSCII terminals (9600 bps and
  up). `@MARQ:width[:step-ms[:hold-ms]]@text@MARQ@` scrolls text from a
  display file (`@MARQ:0@` for a field to the end of the line), pausing 1
  second (by default) each time the text starts over, and the new `M`
  format modifier scrolls any @-code's value (e.g. `@OPTEXT|M60@`).
  `@BOUNCE:...@text@BOUNCE@` and the `B` modifier slide the text back and
  forth between its start and its end instead. Text shorter than its
  field loops through it too, or bounces between its edges (`ML`, `BC`
  and the like keep short text still, aligned); with the `B` modifier, a
  value more than twice the field's width scrolls instead of bouncing.
  `@TICKER:...@text@TICKER@` and the `K` modifier scroll the text out of
  the field before it comes back in at the right, like a sign. Also `console.marquee()`
  for scripts. A clear screen, scrolling off the screen, or other text
  drawn over a marquee stops it
- New glint: a highlight sweeps across text every few seconds while
  waiting for a key. `@GLINT@text@GLINT@` or the `G` format modifier
  (e.g. `@ALIAS|G@`) apply it to any text; the selected command of a
  mnemonics prompt lightbar glints in the `glint` color of `attr.ini`
  (blank for none), and the stock `[Hit a key]` and `[Continue? Yes/no]`
  pause prompts glint
- New sparkle: now and then, at random times, a glint sweeps across the
  text from right to left, while waiting for a key.
  `@SPARKLE@text@SPARKLE@` or the `S` format modifier (e.g. `@BBS|S@`)
  apply it to any text, highlighted in the `sparkle` color of `attr.ini`.
  On dots (and other star-like characters) or blanks, a star twinkles at
  one of them instead. In the stock `head.msg`, stars twinkle at two
  corners of the logo, and the BBS name bounces
- New `A` (animate) format modifier: keeps an @-code's value up to date on
  the screen while waiting for a key (e.g. `@TLEFT|A@` or `@TIME|AL8@`),
  checking it every second and redrawing it when it has changed.
  `@TCALLS|A:30R7@` checks every 30 seconds: a colon and number right after
  a modifier letter are that letter's argument, not the field's width
  (fractions of a second round up). The time in the stock command shells'
  prompts (every 5 seconds), and the date, time, uptime and call counts in
  the stock `head.msg`, now stay current (issue #1581)
- New user setting (Terminal settings in the user defaults menu) to
  suppress BBS-initiated sound, covering both the terminal bell and the
  new audio @-codes
- The Spinning Cursor user setting is now Animation, in Terminal
  Settings: Off turns off the marquees, glints, pulses and fades (text is
  shown still) as well as the spinning cursor; On keeps them, with the
  spinning cursor at pause prompts, or at every prompt. Users who had
  turned the spinning cursor off have Animation off
- Screen Pause moved from the user settings menu to Terminal Settings
- The user settings menu's Shell item is now [S] (K still works)
- SCFG's "Spinning Cursor at Pause Prompts" toggle is now "Terminal
  Animations": No turns off animation for all users, spinning cursors
  included, and hides the users' own Animation setting. A new
  Animation toggle in the new user default toggle options sets it for
  new users. New installs have Terminal Animations on (the stock
  `ctrl/main.ini` had turned the spinning cursor off)
- Spinning cursor styles (text.dat `SpinningCursor0`-`9`) may use Unicode
  characters, as `@U+code@` (optionally with a CP437 fallback, as in
  display files) or UTF-8, and a leading `@SPINDELAY:ms[:fallback_ms]@`
  sets a style's speed; a style a user's terminal can't show is skipped, and
  a blank one is never used. Five stock styles now use braille, arc,
  quadrant and circle characters on UTF-8 terminals
- New `SOUND` and `MOUSE` ARS keywords: `SOUND` is true when the user's
  terminal can play the audio @-codes and the user has not turned sound
  or ANSI off, `MOUSE` when the terminal supports mouse hot-spots (issue
  #1292)
- The `GUEST` ARS keyword now also matches a not-logged-in user (e.g. an
  unauthenticated web request), so `NOT GUEST` requires a login
- New `SUBOP` and `DIROP` ARS keywords: true when the user is a sub-board
  or file directory operator (sysops included) of the current sub or
  directory, so a menu can show operator-only commands to sub-ops (#1474)
- New `SIXEL`, `JXL` and `MIDI` ARS keywords: `SIXEL` is true when the
  user's terminal reported Sixel graphics support at logon, for any
  Sixel-capable terminal (e.g. xterm), not just SyncTERM; `JXL` when it
  can display JPEG XL images; `MIDI` when it can play MIDI files and the
  user has not turned sound off, asking SyncTERM the first time it's
  checked (#1406)
- New `DUMB` ARS keyword: true when the user's terminal can't move the
  cursor (neither ANSI nor PETSCII), e.g. `@IF:!DUMB@` to show content
  meant only for lightbar menus
- New `CTERM` ARS keyword: the CTerm version detected at logon
  (major * 1000 + minor), e.g. `CTERM 1332` for 1.332 or later (#1520)
- The new `COLOR` ARS keyword checks whether terminal color is enabled.
  The stock Lightbar shell now requires `COLS 80 AND ANSI AND COLOR` (#1622).

- Optional **internal MQTT 5.0 broker** built into Synchronet (no
  external libmosquitto dependency)
- Optional **internal MQTT 5.0 client**, used as a fallback when
  libmosquitto is not installed
- IPv6 CIDR notation supported in `ip.can`, `ip-silent.can`, and
  `host.can` filter files (issue #1145)
- Trash filter (`*.can` files): expired entries are pruned before
  any new entry is added, and an already-filtered IP is no longer
  re-added
- Per-IP `login_attempts/<IP>` and `max_concurrent/<IP>` retained
  topics are now published over MQTT from every server
- New MQTT `clear` topic (per-host and per-server scope) tells the
  server(s) to clear their in-memory login-attempts list; matching
  `ctrl/clear` and `ctrl/clear.<svc>` semaphore files also added
- Fix: a node's MQTT status (`node/<N>`) no longer names the previously
  run external program when a door starts
- Windows: libmosquitto updated to 2.1.4 and built with OpenSSL 3, so
  MQTT over TLS (CA, mTLS and PSK) now works on Windows; the install
  adds `libssl-3.dll`
- Windows: the current Microsoft Visual C++ x86 Redistributable is now
  required (for `VCRUNTIME140_THREADS.DLL`); an older one must be updated:
  https://aka.ms/vc14/vc_redist.x86.exe
- `getHostNameByAddr()` now supports IPv6
- Windows: `system.name_servers` now includes the system's IPv6 name servers —
  on a host with IPv6-only DNS the list was empty, which broke `dns.js` (and
  so `ircd.js`, which won't start without it)
- Stability and resource-leak fixes across all servers from a
  thorough Coverity scan
- Unix-like systems: copying a file (the JavaScript `file_copy()`
  and Synchronet's internal file copies) now preserves the source
  file's permissions. Previously the copy was created with default
  permissions, so copying an executable produced a file that could
  not be run — a long-standing bug, present in v3.21 and earlier
  (issue #1202)
- Windows: `sbbs.exe`, `sbbsNTsvcs.exe`, `jsexec.exe`, and
  `sbbsctrl.exe` are now large-address-aware, so they can use up to
  ~4GB (rather than 2GB) of address space on 64-bit Windows
- Message base data storage limit raised from 2GB to 4GB. A base's
  `.sdt` (data) file could not previously grow beyond 2GB; once it
  reached that size, every new message was rejected with
  `!ERROR -120 (smb_fallocdat invalid data offset: ...)`. Applies to
  both fast-allocation and self-packing message bases. A base that
  reaches the new 4GB limit is now refused cleanly, rather than
  storing a message at an offset the base cannot address
- Fix: a new message could be stored on top of an existing one when
  the message base's allocation file read short or empty, as it can
  over a stalled network share, overwriting that message's text. New
  messages are now placed only in blocks the allocation file records
  as free, or after the end of the data and header files
- Fix: looking up a message could fail with `!ERROR -203 (smb_getmsgidx
  reading index at offset ...)` when it coincided with the daily e-mail
  purge, which shrinks the mail base index (seen in the Mail Server's
  SendMail and POP3 logs)
- Fix: a `ctrl/*.ini` value written in the `key : value` (C string) form,
  or a line of a filter file, that ended in a lone backslash was read past
  its end, which could garble what followed it
- The system-wide message and file totals (`@TMSG@`, `@TFILE@`,
  `system.stats.total_messages`, `system.stats.total_files`) are now
  counted at most once per new `totals_interval` (default 10 minutes)
  and shared process-wide, instead of being re-counted for every
  request. Obtaining them means examining every message base and file
  directory, which on a system with many bases — especially one whose
  data directory is on a network share, where each check is a separate
  round-trip — could take seconds. Posts and file additions or
  removals made by the same instance refresh the affected total
  immediately
- Counting the system's users no longer takes a shared byte-range lock
  on every user record: `data/user/user.tab` is now read sequentially
  in bulk. With ~1,400 user slots and the data directory on an SMB
  share, this removed ~2,900 lock round-trips per count
- On Unix-like systems, a `$`, back-tick, `"` or `\` in a filename (or
  user/sysop name) substituted into an external program's command line
  is now escaped within its double-quotes, so a command shell can no
  longer run a command embedded in a filename, wherever the file came
  from (an upload, a TIC import, an old CD-ROM collection)
- Filenames (and `%a` / `%o` values) substituted into an external
  program's command line are now quoted when they contain any character
  a command shell would interpret, not just a space
- A command-line argument containing a directory specifier (`%g`, `%j`,
  `%k`, `%n`, `%z`, `%!`, `%@`) is now quoted when that directory's path
  has a space (or other shell character), e.g. `/PATH=%n`. Use the
  uppercase form (e.g. `%N`) to opt out; arguments already containing a
  double-quote are left as-is
- New DOVE-Net conferences in the stock message area configuration:
  AI Discussion, AI Playground, and Health (diet, fitness, medications,
  illness)
- **Allow Forwarding to NetMail** (SCFG Message Options) can now be set to
  `Both`: e-mail is forwarded and a copy is also kept in the user's mailbox
  (issues #140, #593). Not for e-mail the sender forwards from the terminal
- **Max Messages Waiting** now also stops e-mail sent to a full Inbox
  from the terminal, bulk mail and WebMail, not only SMTP (FidoNet, QWK
  and system mail are still delivered), and moved from the Mail Server
  settings to SCFG Message Options as **Maximum E-mail Messages Waiting**
  (`jsexec update` carries a changed value over). A sysop is told that
  the mailbox is full and may write to it anyway, and a user whose
  mailbox is full is told so at logon
- **Mailbox Quota (per user)** now counts the user's Inbox (spam included)
  as well as their folders, Sent copies and Trash, and e-mail for a user
  who has reached it is refused like e-mail to a full Inbox (SMTP: try
  again later). The `W` exemption lifts the quota too
- `exec/unixstub.sh`, which runs a host's own build of a native program
  from an install directory shared by *nix hosts of different OSes or CPU
  architectures, now looks first in an `<os>-<arch>` sub-directory beside
  the program (e.g. `exec/linux-x64/`, `exec/darwin-arm64/`; run the stub
  directly to see a host's), the one the game-door lobbies use, before the
  compiler output directories. It works as a symlink named for the program
  (e.g. `exec/sexyz -> unixstub.sh`), handles spaces in paths and arguments,
  and reports a missing build instead of silently doing nothing. A game
  door's `deploy.js` installs into that sub-directory when the door's
  program is a stub
- The `install` and `symlinks` make targets (`src/sbbs3`) no longer replace
  a program's link to `unixstub.sh` with this host's build, which broke that
  program on every other host sharing the exec directory: they install into
  `exec/<os>-<arch>/` instead. With `UNIXSTUB=1`, they put every program
  there, behind a link to `unixstub.sh`; that's needed only once, since a
  program new to the exec directory then gets a link too
- `make` in `src/sbbs3` (*nix) now builds with CMake (3.22 or later), with
  the same targets, options and output directories as before, except that
  `STATIC=1` is no longer supported (issue #1576)
- `build.bat` and `release.bat` in `src/sbbs3` (Windows) now build with CMake
  too, with the same MSBuild arguments and output directories (issue #1576)
- Fix: most menu items and buttons did nothing in `gtkmonitor`, `gtkuseredit`
  and `gtkuserlist` when built with GTK 3 on Linux

## Servers

- Fix: with login by user number enabled, a number beyond the 32-bit
  range was accepted as another user's number (e.g. `4294967297` as user
  #1); the user's password was still required (issue #1365)
- Fix: a login by user number while the user base couldn't be read was
  rejected, and counted, as a failed login; it now gets the same temporary
  failure as a login by name
- All servers (mail, FTP, services, web) now share a common
  request-rate-limit auto-filter, automatically adding repeated
  offenders to `ip.can` or `ip-silent.can` for a configurable
  duration
- The auto-filter aggregates by IPv4/IPv6 subnet, so abuse spread
  thinly across a provider's range is bucketed and filtered as a
  single CIDR. Default IPv6 prefix is `/64`. An optional subnet
  threshold avoids collateral filtering on single abusers
- All servers now de-duplicate repeated identical error log
  messages, so a single sustained fault no longer floods
  `error.log`
- All servers, on any platform (including Windows), can now forward
  their log messages to a remote syslog server over UDP (`[Global]
  SyslogHost` and related keys in `sbbs.ini`, SCFG Servers->Global
  Settings->Syslog Forwarding) (issue #725)
- `[Mail] POP3Interface` and `[Web] TLSInterface` now default to their
  own server's `Interface` rather than `[Global] Interface`, so adding
  (for example) `::` to `[Mail] Interface` now enables IPv6 for POP3 too
- The terminal, mail, FTP, and web servers now close their listening
  sockets as soon as a shutdown or recycle begins, so new connections
  are refused right away instead of hanging until active clients leave
- Any server can now log an error (and so notify the sysop, per the
  error notification level) when it starts refusing connections at
  capacity (`MaxClientsError`, SCFG "Log Error When Full", off by
  default): once per episode, then a logged summary once 5 minutes
  pass with no connection refused
- Fix: a filter file (`ip.can`, `host.can`, `ipfilter_exempt.cfg`,
  `spamblock.cfg`, ...) that changed but could not be read was treated as
  empty until it next changed; it now keeps its previous contents. A
  deleted filter file no longer stays in effect, and one restored with an
  older date is now re-read
- Fix: a TLS connection that failed on reading and sending at the same
  moment could corrupt the heap while the error was logged, crashing the
  server (issue #1456)
- Fix: a server logged "listening on socket" for an interface before
  binding it, so the line appeared even when the bind then failed (e.g.
  port 22 already in use by OpenSSH). It is now logged only once the
  socket is listening, and each bind error names the address and port,
  IPv6 included (issue #1449)
- A port that can't be bound (e.g. already taken by another program) no
  longer holds up a server's other ports: the Terminal, Mail, FTP and Web
  servers start accepting on the ports that did bind and retry the others
  between connections (`BindRetryCount` times, `BindRetryDelay` apart),
  instead of waiting minutes for every retry first (issue #1451)
- Removed the `DONT_BLAME_SYNCHRONET` *nix build option, which kept root
  credentials in the servers so they could re-bind ports below 1024 when
  recycled. To recycle those as a non-root user, give the `sbbs` binary
  the port-binding capability instead (on Linux: build with `libcap-dev`
  installed, then run `make setcap`)
- New `CODESIGN_IDENTITY` macOS build option signs `sbbs` and `jsexec` with
  a keychain code-signing identity after linking, so privacy grants such
  as Full Disk Access (needed for network volumes) survive rebuilds

## Terminal Server

- New **boolean text-search engine** with PCBoard / Wildcat-style
  `AND` / `OR` / `NOT` operators (symbol or keyword form),
  parenthesised grouping, and `"quoted phrase"` whole-word match
  (issue #1139)
  - Available for the five "Text to search for" prompts:
    message-base scan / F)ind, mail search, file-list search, the
    file pager, and the sysop user editor's T)ext search
  - `?` at any search prompt shows quick-reference help
  - Bare-word queries keep their substring behavior, so existing
    usage is unaffected
- File pager (`P_SEEK` mode) gains a `less`-style search: `/` to
  search forward, `n` / `N` next / previous match, `?` for help
  - Pager no longer exits silently at end-of-file; a final prompt
    allows scroll-back, re-search, or quit
- Single-file transfers now report how long they took, e.g.
  `AP180701.ZIP (1,568,203 bytes) sent in 0:01:42 (15,374 cps).`
  (new `FileSentIn` and `FileReceivedIn` text strings; batch and SFTP
  transfers keep the old message) (#1158)
- Fixed: sending a path with wildcards (e.g. the sysop `;GET` command)
  through a protocol driver that expands them itself, such as DSZ,
  reported the pattern as one file of -1 bytes and added -1 to the
  download stats. Each matching file is now reported and counted with
  its own size, and a DSZ log is checked file by file (#250)
- `printfile()` now handles files of 2 GiB or larger
- A `?script` command line with a relative path (e.g. `?tests/test.js`)
  that isn't found relative to the `ctrl` directory is now also searched
  for in the external program's startup directory, `mods` and `exec`, as
  bare script names already were
- New user name prompts now say why a name was rejected (e.g. a real name
  without a last name, a name already in use) instead of only
  "duplicate or invalid" (new text strings)
- Telnet STATUS option (RFC 859): a client can ask for the server's view
  of the negotiated options (ECHO, BINARY, etc.); with Telnet command
  debugging on, the client's view is requested and logged too (#1530)
- Fix: a Telnet client's refusal of an option the server doesn't support
  (e.g. NEW-ENVIRON) wasn't recorded, so the server still treated it as on
- Fix: the Terminal Server agreed to any Telnet option a client asked it
  to perform (e.g. TERMINAL-TYPE, LOGOUT), including ones it doesn't
  support, and answered only the first TIMING-MARK of a session (#1535)
- Fix: a Telnet session was usually left in binary mode after a file
  transfer, instead of returning to the mode it was in before (#1534)
- Fix: a Terminal Server without an events thread (`NO_EVENTS`) didn't
  know when events last ran, so after a forced timed event's time it cut
  every non-sysop's time to nothing ("Time's up") until the next day
- Fix: a new user handle containing "255" was rejected as invalid
- Fix: the new user "HIT your BACKSPACE" prompt no longer takes an Enter
  typed after the previous answer as the key, ignores Enter, and gives up
  (keeping the default) after three unsupported keys instead of asking
  whether to continue registration after each one
- Fix: an unsupported key at the "HIT your BACKSPACE" prompt in the user's
  terminal settings no longer turns off the swapped Delete and Backspace keys
- Saving a message to a file (the sysop `S` command while reading) now
  asks whether to append to or overwrite an existing file, and reports
  the full path saved to; the saved header's field labels are now
  configurable (new text strings)
- New auto-filter for clients repeatedly hitting the per-IP
  unauthenticated concurrent-connection cap (effective against
  bots that tie up nodes idling at the login prompt) — optional
  silent variant (issue #1140)
- Inactivity timer is reset after a login-failure delay or accept
  throttle, so users with tight inactivity limits aren't kicked
  mid-retry (issue #1124)
- The `NO_EXASCII` flag is no longer permanently saved to a
  user's record when a single dumb-terminal session triggers
  auto-detection (issue #1106)
- Progress percentages no longer exceed "100%" during long
  operations like `finduserstr`
- New-user duplicate searches read the user base in bulk instead of
  locking every record (no more sign-up stalls when the data directory
  is on a network share); the "Searching for duplicates" and "Loading
  message pointers" meters now appear only when the operation is slow
- Sysop user editor: the `~`, `+`, `*`, `$` and `/` prompts no
  longer run on the same line as the "User edit" command prompt
- More than 255 QWK network hubs are now supported
- Minimum supported terminal width lowered from 40 to 32 columns
  (e.g. Tandy Color Computer 1/2)
- Removed unnecessary terminal color-change codes (regression
  from v3.21)
- Batch uploads: the duplicate-file scan reads each directory's file
  index once per batch instead of once per uploaded file, and each file
  is named as its post-processing (upload testers, hashing, duplicate
  scan) starts (issue #1132)
- New-file scans, filename searches and text searches no longer run the
  List Files loadable module for directories with no new or matching
  files, making them faster (issue #1359); likewise the View File Info
  module, when looking for a file to download or view across directories
- Filename searches across directories open only each directory's index
  file, making them 2 to 3 times faster when the data directory is on a
  network drive
- A loadable module that takes the place of a built-in feature (e.g. Read
  Mail, List Files, Set Password) whose file doesn't exist now logs an
  error and runs the built-in feature, instead of failing
- File listings: new operator command `F` (Fix description) at the
  batch flagging prompt edits the one-line description of the chosen
  file(s) in place
- The "Sub-board, Group, or All" and "Directory, Library, or All" scan and
  search prompts now default to All (Enter, or the highlighted lightbar
  choice); the Quit key aborts, as Enter used to
- File listings: operators can now Move or Remove a file from the extended
  file information prompt (e.g. after a search with extended info), not
  just from the batch flagging prompt (issue #164)
- Fix: editing a file's description from the file information prompts
  wrote back the file's whole record as it was when listed, undoing
  changes another node made in the meantime (e.g. a download count) and
  possibly corrupting the file's extended description
- New-message scans no longer run the Scan Msgs loadable module for
  sub-boards with no new messages (issue #1438)
- Fix: a long `@TYPE:` or `@INCLUDE:` @-code argument could overflow a
  stack buffer (issue #1191); over-long command lines are now also
  logged when truncated
- Fix: terminal commands embedded in message text (APC strings, e.g.
  SyncTERM's file-store command, which could plant a file in every
  reader's SyncTERM cache) are stripped when a message is displayed;
  display files are unaffected (issue #1254)
- Fix: the `DOOR.SYS` drop file's "caller alarm" field now honors
  `ctrl/sound.mute` (and whether an answer sound is configured), as
  `PCBOARD.SYS` already did, instead of always saying Y (issue #1251)
- Fix: after a failed QWK packet download, reading a sub-board on-line
  resumed at the last packed message instead of where the user left
  off (issue #1261)
- Fix: the message reader's title search (`>` and `<`, in sub-boards
  and in mail) could jump to an unrelated message whose title merely
  shared a 16-bit CRC with the current one; the titles are now
  compared (issue #1208)
- Fixed double-counting of terminal columns for Unicode output on
  UTF-8 terminals, which made word-wrap, right-margin truncation
  and centering wrap early (regression from v3.21, issue #1200)
- Terminal detection now asks the terminal whether it supports mouse
  reporting: where it says no, mouse reporting isn't used even if the
  user enabled it, and the user isn't asked about it; the question is
  now "Enable mouse support" (`MouseTerminalQ`)
- The mouse can now be used before login (e.g. to choose from the login
  matrix), where the terminal says it supports mouse reporting. To turn that
  off until the user has logged in, put `@MOUSE:OFF@` in the answer screen
  (`text/answer.msg`) or set `mouse = false` in `modopts.ini` `[login]` (or
  in `ctrl/modopts/matrix.ini`, for only the matrix)
- New `@MOUSE:OFF@` code: a display file can turn off the mouse until the
  screen is next cleared (before login: until the user has logged in), e.g. for
  text that users may want to select and copy. `@MOUSE:ON@` ends that early,
  but doesn't override the user's own setting
- Terminal detection now finds terminals that support 256 or 24-bit
  colors (SyncTERM's extended palette, a terminal's report of its color
  state, or a terminal type name such as `xterm-256color`), passed on to
  doors as `TERM_COLORS` in `DOORDROP.INI` (and, for a 24-bit terminal,
  `COLORTERM=truecolor` in a native Unix door's environment)
- Fix: the `[Hit a key]` pause prompt couldn't be clicked when other mouse
  hot-spots were on the screen (e.g. a node message received at a menu)
- Fix: telegrams and node messages waiting when a user typed N or Q at a
  pause were discarded without being displayed
- Fix: PETSCII (`.seq`) files displayed line by line (e.g. by `;LIST`) lost
  line breaks, running lines together or overwriting text
- Fix: prompts couldn't always be clicked after a door, file transfer or
  Telnet gateway session: the terminal is now asked for its cursor position
- UTF-8 terminal detection now probes with U+2060 (Word Joiner)
  instead of the obsolete U+FEFF, which a terminal may draw as a
  wide "unsupported character" glyph and so go undetected
  (issue #1284); U+2060 in text is now also measured as zero-width
  and dropped, not shown as `¿`, on CP437 terminals
- The internal message editor accepts Unicode (UTF-8) text from
  UTF-8 terminals, as the subject prompt already did: characters with
  no CP437 equivalent are no longer silently dropped, word-wrap and
  the cursor work in columns rather than bytes, and the message is
  saved with a UTF-8 charset header (issue #1317)
- Internal message editor usability (issue #1473):
  - Up/Down-arrow keep the screen in sync and the cursor column;
    Ctrl-R redraws the screen, below the tab line
  - Enter splits a line at the cursor; Backspace at the start of a line
    joins it to the line above
  - Typing past the right margin within a paragraph re-wraps the rest of
    the paragraph when the cursor leaves the line, rather than leaving a
    short line
  - Quoted or restored text is shown without a `[Hit a key]` pause, only
    as much as fits the screen (on terminals that can move the cursor)
  - New `/J` (join), `/W` (re-wrap), and `/R/old/new/` (replace)
    commands; `/I` inserts until a line with just `.`; `/L` takes a range
  - A reminder of `/?` after every two blank lines in a row; `/` alone
    shows the menu
  - Commands may also begin with the `EditorCommandPrefix` text string
    (e.g. `.` where `/` is hard to type); the hint and menu show it
  - The `/?` menu fits 40-column terminals
  - Quitting the `/UPLOAD` protocol menu no longer reports "File NOT
    RECEIVED"
- New `/Q[x]` message editor command quotes (more) lines of the message
  being replied to, at the end or before line x (issue #1011)
- Fix: quoting a list such as `1,3-4` of the original message quoted
  lines 1 through 4
- Fix: quoted lines lost their last few characters (most of a line, in
  UTF-8 text); the internal editor's quotes are now wrapped to fit after
  the " > " prefix
- Fix: after typing a multi-byte (e.g. emoji) character into a UTF-8
  input field, the cursor jumped back to the start of the field, so
  text typed next overwrote it on screen
- Fix: ANSI music did not play on UTF-8 terminals; the music string's
  terminating Ctrl-N was sent as a "♫" character (issue #1344)
- Fix: on UTF-8 terminals, CP437 `ß`, `Γ`, `µ`, `Θ` and `|` are sent as
  the standard Unicode characters (were `β`, `γ`, `μ`, `θ` and `¦`), and
  typed `ß`, `µ`, `¥` and `τ` are no longer dropped or mistranslated
- Goodbye messages and pre-login banners no longer log noisy
  "send failed" warnings when the client disconnects mid-message
- Fix line-wrap divide-by-zero crash when an SFTP-only client
  connects (no terminal dimensions negotiated, issue #1120)
- SSH: out-of-range terminal width/height reported by the client is
  now ignored, as for Telnet (issue #1368)
- Fix: the PETSCII ports use the screen size a Telnet client reports
  (e.g. 80x24 for SyncTERM with its status line), else 25 rows; they
  always used the 24-row default (#1474)
- Fix: an over-long SSH terminal type could overwrite a node's
  inactivity timeout, letting a client tie up nodes indefinitely
  (CVE-2026-133646, affects v3.20b through v3.21e)
- Fix: a caller could choose their own security level, by sending a TAB in an
  RLogin password or Telnet location at new user sign-up, or in a SEXPOTS
  caller ID at logon. Control characters are no longer stored in user records
  (#1615, affects v3.20b through v3.21e)
- Fix: new users signing up at the same time could get the same user record
  (losing one of the accounts) or the same alias, and undeleting a user
  could duplicate an alias taken since (#1616)
- Fix: a security problem with the filenames of e-mail attachments, in the
  Terminal Server and SBBSecho (#1625, affects v3.19b through v3.21e)
- Fix: an emulated baud rate set by a message (or other output) is
  now restored when the display ends or is aborted
- Fix: displaying a RIP menu cleared text that hadn't been read yet, without
  a pause; the RIP Message Scan Configuration menu (`maincfg.rip`) had the
  wrong commands
- Fix: aborting a pause prompt with the spinning cursor enabled left
  the prompt's first character (`[`) on screen
- Fix: resetting to the terminal's default background color sent
  the wrong code (regression from v3.21)
- Fix: clear-to-end-of-screen (Ctrl-A `J`, `@CLR2EOS@`) threw off
  the tracked cursor position, delaying the next auto-pause
  (issue #1314)
- VT320 status-line control (`DECSSDT` / `DECSASD`) — the BBS can
  now write to the bottom status row of a terminal that supports
  it
- Doors are no longer told the caller has no ANSI when the caller
  uses an ANSI terminal in monochrome mode: line 20 of `DOOR.SYS`
  now reports "GR" whenever ANSI is supported (issue #1218)
- New **"Untranslated" external I/O mode** lets a door, external
  message editor, sysop page program, or global hot-key program
  emit output already encoded for the remote terminal (its own
  UTF-8 or raw graphics), with no CP437-to-UTF-8 translation or
  bare-LF-to-CRLF expansion applied by the BBS
- A door's TAB and form-feed (Ctrl-L) characters now reach a CP437
  terminal as sent, rather than as spaces and a clear-screen
  sequence; they're translated only for terminals that need it
  (issue #1513)
- New option to **clear the screen before running** a door or a
  Logon/New User fixed event, pausing first if the user may not
  have seen text still on the screen (e.g. for a logon program
  that clears the screen itself, issue #1243)
- Windows: DOS doors (via `sbbsexec.dll`) can now run concurrently on
  the same node number from two BBS instances on one system (e.g.
  two Synchronet installs, or another BBS package that uses the
  Synchronet FOSSIL/UART driver), without requiring distinct node
  number ranges; an updated `sbbsexec.dll` is needed on the second
  instance
- A JavaScript door that turns off `js.auto_terminate` or
  `js.terminate_on_disconnect` for its own run (e.g. dorkit-based
  doors such as LORD) no longer leaves them off for the rest of the
  session: a later script could then keep a node busy for hours
  after its caller disconnected, and ignore recycle requests
- WWIV `CHAIN.TXT` drop file: the time-of-call and time-used fields
  (lines 24 and 25) are now populated rather than always zero
- `PCBOARD.SYS` drop file: the download-allowance, conference and
  language-extension fields are now populated
- New `DOORDROP.INI` drop file type (see `docs/doordrop_ini.md`):
  named `KEY=value` session details (user, terminal capabilities,
  time left, preferences) passed to the door via the `DOORDROP_INI`
  environment variable and `%F`
- The node's `terminal.ini` now also records the terminal capabilities
  detected at logon (`cterm` as in the drop files, e.g. `1.332`, plus
  `audio_files`, `sixel`, `ppm`, `jxl`, `colors`, `palette`), for node spy
  and monitoring programs (and doors) to read
- Configuration changes now reach new callers without waiting for
  every node to disconnect: when a recycle is signaled (the
  `ctrl/recycle` semaphore, an MQTT recycle, `SIGHUP` /
  `systemctl reload`, or a console recycle command), active nodes
  are flagged to re-read their configuration on their next logon
  (the full server recycle still waits until all nodes are idle),
  even when Terminal Server recycling is disabled (`NO_RECYCLE`)
- Server recycling on Unix-like systems is no longer disabled when
  `User` is set in the `[UNIX]` section of `sbbs.ini` but `sbbs` was
  not started as root (e.g. by systemd, as that same user)
- Fix: the Terminal Server could miss a `ctrl/shutdown` or `ctrl/clear`
  request if a recycle semaphore or watched file (e.g. `text.dat`) was
  touched at about the same time
- Fix: after timed events were added or removed, callers could be
  disconnected ("Time's up") for a forced event that already ran that day
- Mail and message listings keep their columns aligned when a
  sender, recipient, or subject contains non-ASCII characters —
  field widths are now measured in screen columns rather than
  bytes (issue #1204)
- Users with the `G` (Multiple Nodes) exemption may again log on
  to more than one node at a time, rather than being disconnected
  with "You can't possibly be in two places at the same time"
  (regression from v3.21e, issue #1234)
- QWK network nodes are no longer asked "Messages to you only"
  when configuring new-scan for a whole group of sub-boards
- Failed file transfers (issue #1638):
  - Users who chose to hang up after the transfer are no longer
    disconnected when it fails (unless the only files of a batch that
    weren't sent are ones that the terminal skipped)
  - A failed download is followed by the reason: canceled, never started,
    skipped or failed (new `Transfer...` text strings). With sexyz's new
    `Reasons` setting, the reason is more specific and is logged too
  - Failed batch, QWK packet and attachment downloads are now logged
  - Fix: screen pauses could stay off for the rest of the call
- Batch downloads of more than one file from directories with "Free Download
  Time" now give the user that time back
- QWK packet downloads no longer skip messages when the transfer would
  exceed the user's time left, and no longer resend a stale packet after
  a failed transfer
- A translated Quit word no longer disables a command with the same first
  letter: each prompt resolves the Quit key against its own command keys
  (the translated letter, else Q, else no letter, leaving Ctrl-C), and
  shows the key it accepts, e.g. "(Q)Salir" (issue #1242)
- New-scan date/time entry: the hour field now shows its am/pm (e.g.
  "1 pm") and accepts "1 am", "1 pm", or a 24-hour hour of 0 or 13-23,
  re-prompting for an ambiguous hour of 1-12 without am/pm, instead of
  asking a separate "pm?"/"am?" question (issue #1265)
- QWK packet creation and REP import no longer run only on the event
  thread: the FTP and Web servers, Services, `jsexec` and scripts can run
  them directly, and the event thread's sweeps use the same code
- A QWK download or REP upload at a node while another session (FTP, Web,
  a script or another host) is packing or importing for the same user is
  refused with a message, before any transfer, instead of running
  concurrently
- A QWK packing or import lock left behind by a crashed process is taken
  over after an hour (a QWKnet hub's lock after 12 hours); a job refused by
  a lock held over 5 minutes is logged as a notice, naming the holder
- `NO_QWK_EVENTS` no longer keeps QWK packing off an instance: the FTP and
  Web servers there now pack and import QWK/REP packets themselves
- QWKnet: the event thread now holds a per-hub lock across the REP pack and
  the call-out, so a script packing that hub meanwhile cannot lose
  messages. Use `system.qwk_pack()`/`system.qwk_unpack()` with a hub ID
  only after every instance that processes that hub runs this version
  (older versions do not lock the hub)
- Fix: QWK control messages (ADD, DROP, RESET) in REP packets imported
  off-line (FTP, Web or the event thread) are now applied; they were
  discarded
- Fix: QWK packets packed off-line now include `NEWFILES.DAT` for users
  with that option
- Fix: QWK packets now include every file listed in the subject of a
  file-attach message. Files with an unsafe name, or the name of a packet
  file (e.g. `HEADERS.DAT`), are left out and logged (#1626)
- Fix: failed user REP imports (`.bad` files) are pruned to the newest 10;
  the old pattern never matched, so they accumulated
- Fix: empty inbound QWKnet packets in `data/` are removed after a minute
  instead of being re-checked on every pass
- Fix: an anonymous post imported from a REP packet or a QWKnet hub (on an
  anonymous-only sub-board) no longer sends its recipient a telegram naming
  the poster; as with anonymous posts made on-line, no telegram is sent
- `?script` archiver commands are not supported for packets created
  outside a terminal session (FTP, Web, scripts and the event thread's
  sweeps); use a native archiver or a built-in format
- Fix: the Telnet/RLogin gateway (`bbs.telnet_gate()`, `bbs.rlogin_gate()`,
  `?rlogin`) no longer drops output from the remote host when the user's
  connection is slower than the host's output (e.g. a door sending Sixel
  graphics); it now paces its reads to the output buffer (issue #1325)
- Fix: the RLogin gateway (and a Telnet gateway with `TG_NOLF`) dropped a
  caller's line feed whenever it was the last byte read, e.g. joining two
  lines of a file listing; now only the LF of a CRLF is dropped (#1528)
- Fix: the Telnet/RLogin gateway corrupted 8-bit data containing byte 255
  (0xFF), e.g. failing ZMODEM transfers with CRC errors, when the user or the
  remote host was connected via Telnet; `TG_PASSTHRU` is now ignored unless
  both are
- Fix: a Telnet client's window size of 255, 511 or 767 columns was received
  with the wrong number of rows, and the Telnet gateway sent a malformed
  window size to the remote host for that many columns or rows (#1608)
- Fix: SEXPOTS callers were always reported as connected at 30000 bps instead
  of the speed that SEXPOTS sent, e.g. in node listings, `bbs.connection` and
  the `@CONN@` @-code (#1606)
- Fix: SEXPOTS sent the previous caller's speed for a call whose speed the
  modem didn't report; it now sends the configured `TermSpeed`
- Fix: a Telnet client that reported a terminal speed below 10 bps could crash
  the Terminal Server at logon, if the user had files in their batch download
  queue
- Fix: a caller's IP address received as a Telnet terminal location number
  (e.g. from fTelnet) was misread if it contained 255, and one reported as
  unknown (0.0.0.0) or cut short is now ignored
- Fix: the Telnet/RLogin gateway lost the rest of a caller's input when
  the remote host's connection accepted only part of it (#1529)
- Fix: the RLogin gateway passed a Telnet client's CR NUL Enter key (e.g.
  BSD or macOS `telnet`) to the remote host as CR and a NUL keystroke
- Fix: choosing Disconnect from the Telnet/RLogin gateway's Ctrl-] menu
  logged a false `!TELGATE ERROR` and closed the connection's socket twice,
  which could close another session's (issue #1570)
- Fix: the Ctrl-] that opens the gateway's menu was also sent to the remote
  host, e.g. opening the menu of a gateway there too (issue #1571)
- Fix: with `TG_CTRLKEYS`, a control key handled by the gateway (e.g. Ctrl-U)
  was also sent to the remote host or, with `TG_LINEMODE`, acted on twice
  (issue #52); arrow and function keys now reach the remote host intact,
  and the Control Key Pass-through setting is honored
- Fix: a gateway with `TG_LINEMODE` (e.g. `mudgate.js`) lost all but the
  first character of text that arrived at once, such as a paste
- Fix: starting a gateway took 3 seconds longer than it should for callers
  whose Telnet client doesn't answer a request to turn off binary mode when
  it's already off, as the standard allows (issue #1574)
- Fix: a Telnet client's refusal of an option is no longer answered, and
  `console.telnet_cmd()` returns when the client refuses instead of waiting
  for the whole timeout (issue #1574)
- Fix: turning a Telnet option on and off again before the client answered
  (e.g. binary mode, for a file transfer that failed at once on a slow
  connection) could start an endless exchange of Telnet commands
- Fix: a Telnet command sent to a client while other output was being sent
  could garble both (most likely in a file transfer), or stop the caller's
  input from being read while the client wasn't accepting output (issue #1536)
- Fix: some output of an external program could be dropped, and a Telnet
  client sent a bogus command, if the output buffer filled up at the wrong
  moment ("output buffer overflow" in the log) (issue #1569)
- Fix: on Linux and other Unix-like systems, the last output of an external
  program could be lost if it exited right after sending it
- Fix: an external program set to use WWIV color codes could crash the
  Terminal Server by sending a lot of them at once
- Fix: a timed event's script that ran a program with redirected I/O
  (`EX_STDIO`) could block the event thread if the program sent a lot of output
- Fix: on Windows, keys typed while a program with redirected I/O was being
  sent an Enter key could be lost
- New optional `SSH_FULL_LOGIN` and `RLOGIN_FULL_LOGIN` flags in the
  `[BBS]` Options in `sbbs.ini` (SCFG: **SSH Support → Full Login** and
  **RLogin Support → Full Login**) show the answer screen and run the login
  module for authenticated terminal callers. SSH also displays the initial
  connection banner and status messages once the terminal channel opens.
  The stock login modules (`login.js` and `matrix.js`) display the
  alias and a masked password. If a system password is required, the
  login module prompts for it immediately afterward, just as for Telnet,
  even for clients listed in `rlogin.cfg`. Fast logons (`!alias`) follow
  the same login sequence. QWK logins and direct RLogin door requests skip
  the login module.
  Custom modules can pass `bbs.pending_login.alias` to the first `bbs.login()`
  call and omit the user password. To include the `!` prefix for fast logons,
  use `supplied_login_name()` from `login_lib.js`. In Baja, pass
  `_AUTO_LOGIN_NAME` to `LOGIN`. This string includes the prefix.
  `bbs.pending_login` is a `User` object, or `null` (the Baja string is empty)
  when no automatic login is pending.
- New `TELNET_USERNAME` option (SCFG: **Telnet Support → Request Username**,
  off by default) enters a user name sent by a Telnet client (the `USER`
  variable of the NEW-ENVIRON option, e.g. PuTTY's "Auto-login username" or
  `telnet -l name`) at the login prompt for the caller, who still has to enter
  the password; a name with no account here is ignored (issue #1573)
- Fix: a Telnet sub-negotiation too long to be stored was taken in part as
  the caller's typing (issue #1573)
- Fix: some log messages (gateway, reduced time, leech detection, external
  program hang-up) included the node number twice (issue #1575)
- An idle Telnet/RLogin gateway checks the node file once a second instead
  of hundreds of times a second (less load with `node.dab` on a network share)
- New `NO_EVENT_LOG_FILE` option (SCFG: **Events Thread → Log File**) stops
  writing `data/events*.log` while leaving event output in the server log;
  setting `EventLogLevel` to 0 for this purpose silenced both
- Fix: a recycle or shutdown no longer aborts a running timed event or
  daily maintenance; the server waits for it to finish (up to a minute on
  shutdown, ten minutes on recycle, refusing new connections meanwhile),
  then stops it, including a native program it runs (issue #1527)
- Fix: on an instance with the events thread disabled (`NO_EVENTS`), the
  node daily event now runs when a node's session ends; the node's
  "event pending" flag ([E]) was otherwise never cleared
- Fix: the `%~` command-line specifier (Windows) passed a filename
  containing spaces unquoted when the file has no 8.3 short name
- Fix: e-mail attachments sent "inline" with a filename (e.g. a photo sent
  from an iPhone) are now offered for download when reading the message;
  they were ignored (issue #485)
- A Yes/No prompt aborted with Ctrl-C now shows "Aborted" instead of "No"
  (new `AbortedAnswer` text string) (issue #1386)
- Fix (Windows): the `;SHELL` sysop command now has working line editing
  (backspace, command history), Ctrl-C, and programs like `more` and `pause`,
  using `cioxtrn.exe`, now included (issue #1173)
- Fix (Windows): a WWIV-color external program whose output read was only
  a color code could send the user stray bytes from memory
- The stock DOSEMU launch files now target dosemu2: `ctrl/dosemu.ini`,
  `ctrl/external.bat` and `ctrl/dosemu.conf` map the node, xtrn, ctrl, data
  and exec directories to drives D: through H: on the dosemu2 command line,
  and load dosemu2's own FOSSIL driver; the default `DOSemuPath` is now
  `/usr/libexec/dosemu2/dosemu2.bin` (issue #433). dosemu 1.x still works
  with 1.x launch files: existing copies keep working, and the stock 1.x
  versions are in `install/dosemu1/`
- `dosemu.ini` and `external.bat` moved from `exec/` to `ctrl/`, so a sysop's
  edits survive an update; `update.js` moves existing copies, and `exec/` is
  still checked if they are not in `ctrl/` (issue #1454)
- Mnemonic prompts are lightbars on ANSI/PETSCII terminals: the Left and
  Right arrow keys highlight a command word and Enter chooses it (as if
  its command key were typed); a `[bracketed]` word, what Enter does, is
  highlighted first (`MnemonicDefaultDelimiters` in text.dat); typing a
  command key works as before
- Fix: the N key now works at the file download "Quit or [Next]" prompt
- Command prompts (including the stock shells' main and file prompts), yes/no
  questions and many status messages now word-wrap: a word that won't fit on
  the line starts the next one, instead of the line breaking mid-word on a
  narrow (e.g. 40-column) terminal; the fixed line breaks they had for
  terminals narrower than 80 columns are removed (text.dat), and long group,
  sub-board, library and directory names in the shell prompts now wrap
  rather than being cut off
- Better layouts on a terminal narrower than 80 columns (#1474):
  - Message and mail lists show the subject on a second line, and `T`
    (list the next ten) lists only as many as fit on the screen
  - The user list, new-scan status lines, message search results and
    the file list header box have narrow forms
  - Sub-board, directory and system information wrap long values under
    their first column, and System Information centers the version and
    copyright lines
  - The connect banner shows the version and copyright on two centered
    lines when the client has reported its screen size (e.g. Telnet
    NAWS)
  - Yes/No questions wrap under the question's first word
- The screen-full pause waits for more output, so a listing that ends on
  the last line no longer pauses; its prompt starts a new line when the
  last line reaches the right edge, instead of wrapping
- Fix: a file displayed both word-wrapped and centered (e.g. the
  auto-message, with `center_automsg`) showed a blank line after its
  first line
- Fix: centered text (e.g. the auto-message, with `center_automsg`) is
  measured by what it prints: @-codes count as their values, UTF-8
  characters as their columns, and ANSI sequences as nothing (issue #1505)
- Fix: on a terminal wider than 80 columns, message text with no recorded
  line width (e.g. from FidoNet or QWK) is no longer re-joined, which ran
  rules and table rows together
- Fix: a rule line (`-----`, `=====`, a line-drawing rule) in a message is
  no longer joined to the text around it when the message is re-wrapped,
  and one wider than the terminal is shortened rather than split
- Guest logons now use the auto-detected terminal type, as new users do, so
  turning off the Guest "Use automatic terminal type detection?" question
  (`autoterm = false` in `[logon:guest_prompts]` of `modopts.ini`) no longer
  brings up the "Does your terminal support ANSI?" question instead
- Fix: the stock `modopts.ini` listed the new user IBM extended ASCII
  (CP437) question's option as `exascii` in `[newuser_prompts]`, a key that
  no release has read; it is now `charset`, so `charset = false` turns the
  question off
- An unknown user name typed at the `Login:` prompt is offered for new user
  registration ("Create a new account with the login ID '...'?", default
  No), unless Always Prompt for Password is set or the system is closed to
  new users; `offer_newuser = false` in `[login]` of `modopts.ini` turns it
  off
- New `netmail_type` option in `[user_info_prompts]` of `modopts.ini`:
  `supported` accepts only NetMail address formats the system supports,
  `internet` only Internet e-mail addresses, wherever a user enters their
  network mail address (default `any`: any kind of address, but no longer
  text that is not an address at all, e.g. a date)
- The new user gender question is answered with Enter, like the questions
  around it, so the Enter typed after the letter can't answer the next
  question; `gender_hotkey = true` in `[user_info_prompts]` of
  `modopts.ini` restores the single-key answer
- Fix: a new user who left their location empty (when no comma is
  required) or entered an incomplete birthday was asked again with no
  explanation and no way to cancel; both now say what's wrong and offer
  to cancel registration as the other prompts do. An empty answer or
  Ctrl-C at a required prompt now says "An answer is required." (an empty
  name or handle said "That name is too short.")
- Fix: Quit at the new user language list chose the default language; it now
  offers to cancel registration, then shows the list again
- Fix: the new user validation feedback message showed an age of 0 and
  blank fields for questions the system doesn't ask (issue #1572). The top
  of the message now comes from a template with @-codes,
  `text/newuser_val_hdr.msg` (or `mods/text`), and a line whose @-codes are
  all blank is left out. This replaces the `NewUserFeedbackHdr` text.dat
  string
- The logon questions (read your mail, search all groups for new messages
  or messages to you) are set off from what precedes them by one blank line,
  with no blank lines between them
- Fix: a new user name offered from the `Login:` prompt (or supplied by the
  SSH or RLogin client) kept its case when accepted, even with Force
  Upper/Lower Case enabled; it is now converted (e.g. "the surgeon general"
  becomes "The Surgeon General")
- Fix: setting your real name to your own alias, or your alias to your own
  real name (or changing only its case), in your personal info was refused
  as a name already in use
- Fix: log-off now clears the shared Guest account's e-mail address and
  location (as it already did the name), so a Guest's answers are no longer
  shown for later Guests who skip or aren't asked those questions
- Guest logons no longer get the birthday greeting or run birthday events
- Fix: a new user (or a user whose password expired) who chose to enter a
  different password couldn't change their mind; an empty answer now keeps
  the generated password, and an empty answer at the password verification
  asks again whether to enter a different one. A rejected password now says
  why ("Too simple: ..." or "Too easy to guess: ...") instead of "You call
  that a password?" or "That password is too obvious!"
- Fix: a word-wrapped (`@WORDWRAP@`) display file measured each @-code by
  its name rather than what it prints, so a line with e.g. `@BBS@` could
  run past the edge of the screen and split a word; and a file printed a
  line at a time (e.g. from a text section) word-wrapped only its first line,
  or when paged (e.g. with `;LIST`) wrapped each screen-wide piece of a long
  line on its own and could scroll lines off the screen before the prompt
- A new or changed password is masked as it's typed, except for the last
  character typed, which is shown until the next key or a one-second pause
  (it was shown in full before)
- A generated password no longer uses characters easily mistaken for others
  (0, O, 1, I or L)
- Fix: a user with no handle (chat name) couldn't change their password:
  every password was rejected as too easy to guess
- A password is no longer "too easy to guess" for containing a 1- or
  2-character alias, handle, name, ZIP code, BBS name, sysop name or QWK ID
  (e.g. any password with an A in it, for a user whose alias is "A")
- Fix: a caller disconnected for sending nothing for too long (e.g.
  `MaxLoginInactivity`) is now shown the "inactive too long" message first;
  it was lost in the disconnection
- Fix: a user who disconnected right after changing an expired password
  (e.g. at the pause after "Password changed") kept the old password, but
  with its change date updated, so they weren't asked to change it again
  until it next expired. A wrong confirmation at expiry now also shows
  "Incorrect, try again" (not "Wrong!") and the fourth one disconnects, as
  at sign-up
- New Set Password loadable module (SCFG System->Loadable Modules), run in
  place of the password step at sign-up and when a password expires; the
  stock `setpassword.js` has `[setpassword]` options in `modopts.ini`
  (`offer_change`, `require_choice`, `confirm`, `regenerate`, `length`).
  It is used by default; remove it in SCFG to use the built-in prompts
- Every loadable module except Login, Logon, New User Prompts, Email
  Section and User Configuration can now be removed in SCFG (saved as a
  blank value in `main.ini`; a missing key still means the stock module).
  An operation with a built-in function (e.g. Set Password, List Nodes)
  then uses it, shown as `<built-in>`; any other (e.g. New User Created,
  Chat Section, QWK Section) runs nothing, shown as `<none>`. Before, a
  blank value meant the stock module, and the section modules could not
  be removed. A missing module file now also falls back to the built-in
  List Logons, List Users, Scan Subs, Scan Dirs and Scan Config
- A menu command whose section module is removed or that the user can't
  access (Email, Text, Chat, Xtrn, QWK, Batch and Temp Transfer, Auto
  Message, User Configuration) now says so (new `ModuleNotAvailable`
  text string) instead of doing nothing or showing "Directory does not
  exist"
- Fix: with high quality passwords and a high minimum password length, new
  user sign-up could hang generating a password that met the rules; a
  longer password is now generated when needed, and if none can be, the
  user is asked to enter one
- Fix: changing your password in your user settings didn't restart its
  expiration period (so you could be asked to change it again right away)
  and accepted your current password as the new one
- Fix: deleting a message from the Read prompt showed just "Deleted"
  instead of the flashing red notice; it now shows "Message Deleted" (new
  `MsgDeleted` text string), as does deleting an e-mail with `D`
- Fix: batch downloads ignored a user's free downloads (`D` exemption or
  library/directory exemption requirements) when checking credits, so a
  second file could not be queued, nor the queue downloaded, without
  enough credits (issue #1593)
- Fix: `D` (Download) in a file listing started the batch download even
  when the chosen file could not be queued, sending (and charging for)
  whatever was queued before (issue #1593)
- Fix: `@BPS:<rate>@` codes and `console.output_rate` printed a stray `r` on
  terminals that can't change their output rate (e.g. old DOS terminals);
  they now have no effect there (issue #1591)
- Fix: displaying a string could read a few bytes past its end when checking
  it for @-codes (issue #1607)

## Web Server

- Fix: a directory beside the web root whose name begins with the root's
  name (e.g. `html2` or `html.bak` beside `html`) could be served with a
  request such as `/../html2/file`; requests are now confined to the root
  itself (issue #1355)
- Fix: an uncaught error in a server-side script is now logged only
  and the request fails with a 500 response; the error text (which
  could echo request data) and the script's path are no longer sent
  to the client (issue #1203)
- Fix: the `503 Service Unavailable` and `429 Too Many Requests`
  responses sent to clients refused at connect time lacked the
  `HTTP/1.x` version, so strict HTTP clients (including
  `http.js`) could not parse them; over TLS, the 503 response's
  header block also ended early (issue #1443)
- Fix: when no error page file exists for a status code, the built-in
  error page was sent after a `Content-Length: 0` header, so clients
  discarded it; it is now sent with no length (the connection's close
  ends it) and with a `Content-Type` (issue #1445)
- Fix: the error page sent when a server-side script or CGI program
  fails now has a `Content-Type` and `Content-Length`; a CGI program
  that timed out partway through its headers no longer has those
  headers (cookies included) sent with the error (issue #1447)
- Fix: the stock error directories now include `413.html` and
  `503.html` pages, so those errors no longer show a built-in page
  asking the visitor to notify the sysop (issue #1446)
- Fix: with virtual hosts enabled and `ONE_HTTP_LOG` off, a client
  could create a new access log file by sending a made-up `Host:`
  header. Only hosts with their own directory in the web root now
  get an `http-<host>-<date>.log` file; requests for any other host
  name, the server's own included, go to `http-<date>.log` (issue
  #1465)
- New **subnet-aggregated connection rate limiter**, in addition
  to the per-request rate limiter from v3.21c, enforced at accept
  time (counts even aborted TLS handshakes that never produce a
  request)
- Connection and request rate limiters share the common
  auto-filter (see Servers)
- New limits on HTTP keep-alive connections: `KeepAliveTimeout` (idle
  time allowed between requests, default 15 seconds; previously
  `MaxInactivity`, 2 minutes), `MaxKeepAliveRequests` (default 1000) and
  `MaxConnectionDuration` (default 1 hour). A connection that reaches
  either limit is closed after its response, so a persistent client
  reconnects and is filtered again (issue #1154)
- Web access log lines for unauthenticated requests now include
  protocol, IP, requested URL, and ARS
- TLS log lines (e.g. "No data was read because the remote system
  closed the connection") now include the protocol and client IP
  address (issue #1453)
- Anonymous (no-auth) sessions skip the user-database lookup
  (small startup latency improvement)
- Fix: downloads via the file-area virtual path
  (`FileVPathPrefix`) ignored file credit costs entirely — for
  authenticated users as well as anonymous ones — while still
  charging the account after the transfer, so a user could go
  credit-negative and the internet at large downloaded costed
  files for free. Costs are now enforced as they are by the FTP
  server, and an unauthenticated request for a costed file is
  answered with `401 Unauthorized` (issue #1192)
- Fix: a user's free credits (renewed daily) now count toward
  file download costs, as they already did on the Terminal and
  FTP servers — the web server checked regular credits only,
  though free credits were spent first when charging
- Fix: the default `Authentication` list no longer advertises
  `TLS-PSK`, which the server has never been able to perform — a
  location configured to require it could not be authenticated by
  anyone. A warning is now logged at startup if the configured
  list still names it (issue #1206)
- Fix: the web interface's System Info sidebar evaluated each
  statistic twice — once to decide whether the row was worth showing
  and again to render it — doubling the work behind the front page
- `qwk.ssjs` now packs QWK packets and imports REP packets itself instead
  of waiting on the Terminal Server's event thread; a pending REP no longer
  blocks a new upload (the 409 reply is gone). It still works unchanged on
  older binaries
- Fix: webv4 new user registration ignored the SCFG new user questions.
  Signups now must supply the fields set to Yes there, such as real name,
  location, gender and birthdate, may omit e-mail where it is disabled, and
  are refused an invalid birthdate
- Fix: ecwebv3 new user registration never checked the e-mail address,
  even when SCFG requires one
- Fix: the webv4 mail page could take minutes to load on a large mail base;
  it now reads the mail index once instead of looking up every message number
- Fix: webv4 forum unread counts could take minutes to compute, and were
  recomputed every minute for each logged-in viewer; they now come from one
  index read per sub, and unchanged subs are not recounted
- webv4 forum thread lists and thread views are cached per sub in
  `data/webv4/threads/` and rebuilt only when the sub changes, instead of
  reading every message header in the sub on each page view
- Fix: webv4 revealed anonymous senders: the forum gave out their user
  number and avatar, and the newest-post summary, the inbox and replies
  their name. Now only the sysop and sub-board operators see the sender,
  and only the sysop can reply to anonymous mail, as in the Terminal Server
- New `[dir]` section in `ctrl/web_alias.ini` serves a directory outside
  the web root at a request path (e.g. `/webmail/ = ../webmail/root/`),
  without a link or a copy; requests stay confined to that directory and
  its own `webctrl.ini` files apply
- New `DynamicContent=false` key in `webctrl.ini` refuses (403) every
  server-side script, CGI or FastCGI request in that directory and below,
  for every user, e.g. in a directory others can upload to; files with a
  `web_handler.ini` handler (`.xjs`, `.asc`, ...) are sent as they are,
  and a `[pattern]` section can set it per file (issue #1462)
- New **WebMail** client (`webmail/`): users read, search, star, file and
  delete their mail, and write, reply and forward with attachments, in a
  browser on a desktop or a phone, with contacts, signatures, mail
  forwarding, a Spam folder and blocked remote images. Off until the
  sysop adds `/webmail/ = ../webmail/root/` to the `[dir]` section of
  `ctrl/web_alias.ini` (an upgrade does not add it); HTTPS only by
  default; options in `ctrl/modopts/webmail.ini`
- New **Mail Signature** item in the terminal's user settings: a signature for
  e-mail only (UTF-8, shared with WebMail), used instead of the general one
  when e-mail is written from the terminal
- New **per-user mailbox** behind WebMail: the Inbox is the
  system's mail base, and each user's own folders, Sent copies and Trash
  are kept in a private mail base in `data/user/<number>/`, limited by the
  new Trash age and mailbox quota settings (see SCFG)
- Fix: over HTTPS, a kept-alive connection was closed as soon as the
  server went back to wait for the next request, so a browser that reused
  it after a pause lost that request (issue #1370)
- Fix: a request whose body stopped arriving held its connection, and a
  client slot, for as long as the client stayed connected; it is now
  closed after `MaxInactivity` and its script is not run
- Files downloaded from the file areas (the `FileVPathPrefix` path) are
  now sent with `X-Content-Type-Options: nosniff` and, except PDFs,
  `Content-Security-Policy: sandbox`, so an uploaded HTML or SVG file
  opens as an isolated document and not as a page of the site
- File area listings (`FileVPathPrefix`) can be browsed without logging in:
  a visitor is shown the libraries and directories open to everyone, and a
  "Log in to see more" link when there are others, where one restricted
  directory used to make the whole list ask for a password. Adding `?login`
  to a listing's URL asks for the password; restricted directories and
  downloads still do too (issue #1399)
- The web file index (`webfileindex.ssjs`) has been rewritten: pages work
  without JavaScript and on phones, columns sort by clicking their headings,
  and large directories are split into pages. New: a search, a list of new
  files, a details page for each file (hashes, dates, downloads), and a site's
  own header, footer and style sheet (`webfileindex_header.html`,
  `webfileindex_footer.html` and `webfileindex.css` in the web root, or in a
  virtual host's directory there for that host only). Options are in
  `ctrl/modopts/webfileindex.ini` (issue #1400)
- Web file index: an image that costs credits is no longer shown (and
  charged for) just by viewing its page; there's a download link instead
- Fix (JS): `FileBase.get()` and `get_list()` left out the `anon` property of
  an anonymously uploaded file, except at the maximum level of detail
- Fix: on a kept-alive connection, a script run for an unauthenticated
  request could see the `user` of an earlier, authenticated one
- New `ctrl/web_block.ini` refuses requests (403) by request-header
  pattern, e.g. a scraper's User-Agent, or by host name (`!` patterns make
  an allowlist); edits take effect without a recycle, and a section's
  `FilterThreshold` adds a persistent client to `ip.can` (issue #1375)
- Behind a reverse proxy or CDN (e.g. Cloudflare): the new `TrustedProxies`
  setting lists the proxy addresses whose `RemoteIPHeader` is believed (left
  blank, any client's is, with a warning logged at startup); an
  `X-Forwarded-For` list now yields its right-most untrusted address; both
  settings are in SCFG (Web Server > Reverse Proxy) (issue #1283)
- The PROXY protocol (`HAPROXY_PROTO`, Web and Terminal Servers) is now
  believed only from `TrustedProxies` (`[Web]` and `[BBS]`); other clients
  connect directly, so they can share the port. Left blank, every client must
  send the header, as before, with a warning logged at startup. It is set in
  SCFG under each server's Reverse Proxy menu (issues #1391, #1392)
- Fix: with the PROXY protocol, temporary bans for failed logins now apply to
  the client's own address; they were checked against the proxy's, and so
  never applied
- Fix: behind a reverse proxy, the request rate limiter, `ip.can`, and
  failed-login counting and temporary bans now act on the forwarded client
  address instead of the proxy's, and a kept-alive connection's later
  requests no longer reuse an earlier request's forwarded address (issue
  #1389). In `CustomLogFormat`, `%a` is now the forwarded address; the new
  `%{c}a` is the connecting address, as in Apache
- Fix: a login with an unknown user name, or to a deleted or inactive
  account, now counts as a failed login attempt (toward temporary bans and
  auto-filtering), as on the other servers (issue #1390)
- Fix: HTTP authentication (Basic and Digest) accepted the right password
  for a deleted or inactive account
- Fix: the connection rate limiter (Limit Rate of Connections) now skips
  clients listed in `ipfilter_exempt.cfg`, such as a reverse proxy
- Fix: HTTP Digest rejected a client configured with the password in
  uppercase when the stored password contained lowercase letters
  (issue #1594)
- Fix: the original web interface's password change page (`web/root/members`)
  changed the password even if the old password entered was wrong, and
  accepted a blank new password; it also now allows passwords of more than 8
  characters
- Fix: pages from scripts that set `http_reply.fast` (e.g. the original web
  interface) were cut short for HTTP/1.0 and `Connection: close` requests, and
  `HEAD` requests for any script page could report the wrong length
  (issue #1596)

## FTP Server

- Adopt the shared rate-limit auto-filter (see Servers)
- Fix file-descriptor leak in directory and index handlers that,
  under heavy listing load, could exhaust descriptors and trigger
  `EMFILE` floods (leak present since 2007)
- Fix delete permissions in `MLST` / `MLSD`: the `R` and `D`
  restrictions are no longer conflated; non-`R`-restricted users
  can again delete their own uploads
- Fix `PASV` response byte order for sysops who explicitly set
  the FTP server's public IP for IPv4
- When a maintenance script locks a filebase via the new
  FileBase JS lock method, the FTP server now refuses concurrent
  client writes to it — avoids `!DATA ERROR -202 adding file`
  races
- Fix silent setsockopt failures on some platforms (issue #1137)
- QWK packets are now created and REP packets imported directly by the FTP
  server, with no wait on the Terminal Server's event thread; different
  users are handled in parallel (up to 4 per process)
- `QwkTimeout` now bounds how long a QWK download waits for a free packing
  slot on a busy server
- Fix: a failed QWK packet creation is now answered with `451` instead of
  possibly reading as "no new messages"
- TLS log lines now include the client IP address (issue #1453)

## Mail Server

- Additional domains moved from `ctrl/domains.cfg` to `[domain:]` sections
  of `ctrl/msgs.ini`, edited in SCFG (Networks -> Internet E-mail ->
  Additional Domains), where a domain can also be offered to users as a
  sender address (**Allow Send From**, with access requirements).
  `jsexec update.js` converts the old file, which is read until then.
  The file is left in place for older servers sharing the `ctrl`
  directory: delete it once every host runs v3.22. Scripts that read
  `ctrl/domains.cfg` should use `system.inet_domain_list` instead
- Adopt the shared rate-limit auto-filter (see Servers)
- Much faster POP3 downloads and SMTP sends on Windows: the default
  `LinesPerYield` is now 0 (no pauses while sending message text). Set
  it to 0 in the `[Mail]` section of an existing `ctrl/sbbs.ini`
- A reply sent by an authenticated user from an outside mail client (e.g.
  Thunderbird over POP3) now marks the original message "Replied" in the
  user's Inbox or WebMail mailbox, matched by its `In-Reply-To` header,
  as replying from the Terminal Server or WebMail already does
- Fix: POP3 passwords and SMTP AUTH credentials no longer appear in
  the mail server log (with the receive/response debug options on)
  unless the "Echo Passwords Locally" system option is set (issue
  #1267); sysops who ran with `DEBUG_RX_RSP` should treat their old
  mail logs as sensitive
- New **DKIM signing of outbound mail** (RFC 6376, relaxed/relaxed,
  rsa-sha256): the SendMail thread can sign each outgoing message
  with a `DKIM-Signature` header so receivers can authenticate it as
  coming from your domain (issue #215). Enable with the `[Mail]`
  `DKIMSign` / `DKIMDomain` / `DKIMSelector` keys (or in SCFG); the
  RSA private key is read from `ctrl/dkim_<selector>.pem` and the
  matching public key is published in DNS. Supported on both *nix and
  Windows builds (signing uses OpenSSL libcrypto; it is a no-op stub if
  OpenSSL is unavailable at build time)
- **Message submission (RFC 6409) on ports 587/465**: the submission
  ports are no longer handled identically to port 25. They now always
  require SMTP authentication (a `530` reply otherwise) — point any
  unauthenticated clients at port 25 instead. An authenticated user
  sending to an external recipient via a submission port is now treated
  as a submission rather than a relay, so it no longer requires the
  `ALLOW_RELAY` option; that option continues to govern port 25
  (issue #1221)
- New **sender-address verification** on the submission ports: an
  authenticated user's `MAIL FROM` and `From:` address at one of your
  domains must resolve to that same user, using the same lookup that
  decides which account an incoming message is delivered to. Any address
  that reaches a user therefore works as a sender address for them —
  their alias, real name, `alias.cfg` entry, sub-address tag or user
  number — and nothing else does, so mail can no longer be submitted
  with a forged sender at one of your domains. The transfer
  port (25) does not verify sender addresses.
- **Submission sender grants** let an account submit mail from a specific
  external mailbox or domain. For example, a BBS can use another Synchronet
  mail server as its outgoing smarthost. On the receiving server, leave
  `ALLOW_RELAY` off and add a section like this to the active `sbbs.ini`.

  ```ini
  [SubmissionSenders]
  alerts@example.org = USER = 42
  @branch.example = USER = 43
  ```

  Account 42 can submit as `alerts@example.org`. Account 43 can submit
  as any mailbox at `branch.example`, excluding subdomains. Domain names
  are case-insensitive. Mailbox local parts match literally. Each value
  is a Synchronet access requirement string (ARS, up to 40 characters).
  **Use `USER = 42` for an exact match.** `USER 42` includes every higher
  user number. The server logs and skips rules with blank requirements,
  empty groups, unmatched parentheses or missing conditions after `AND`
  or `OR`. Any matching rule grants the identity. The rules leave incoming
  routing and local mailbox ownership unchanged.

  Use SMTP AUTH over STARTTLS on port 587 or implicit TLS on port 465.
  When submitting to Synchronet with CRAM-MD5, configure the client
  with the lowercase form of the BBS password.
  The account must be active, non-guest and allowed to send netmail.
  Normal recipient and daily limits still apply. For accounts with grants,
  the server checks the envelope sender (except the null bounce path),
  every `From` address and the optional `Sender` address. A multi-author
  message requires a single `Sender`. Use plain addresses like
  `name@example.org` or `Display Name <name@example.org>`. Quoted local
  parts and address comments are unsupported. `Reply-To` is independent.

  Without grants, external sender addresses still require `ALLOW_RELAY`.
  Enabling that option retains the broader relay permission and the server
  ignores the grant list. The list never grants port 25 relay access.
- New **MX Relay Hosts** setting (SCFG->Servers->Mail Server, or
  `MXRelayHosts` in the `[Mail]` section of `sbbs.ini`): hosts (IP
  addresses, CIDR blocks and/or hostnames, comma-separated) that act
  as an MX relay for your domain and so cannot authenticate. Their
  unauthenticated sessions on a submission port are handled as port-25
  transfers (local recipients only) instead of getting a `530`, which
  keeps mail relayed to a BBS on an alternate port (for ISPs that block
  inbound port 25) arriving. A hostname matches every address it resolves
  to. The default, when the key is absent, is `mail.synchro.net`; set the
  key blank to trust no host (issue #1476)
- POP3: `USER` / `PASS` issued on an already-authenticated
  session now get a plain `-ERR` response rather than
  `!UNSUPPORTED COMMAND`, matching Dovecot / Courier behavior
  (issue #1123)
- The bundled SpamAssassin mail processor (`spamc.js`) now tells
  SpamAssassin which host actually delivered each message, so
  sender IP-based checks (DNSBLs such as Spamhaus, SPF, etc.) are
  evaluated instead of being skipped with `NO_RELAYS` — noticeably
  improving inbound spam detection. The added relay info is used
  only for scoring and is not duplicated into the delivered message
- New **`spamlearn.js`** mail processor trains SpamAssassin's Bayes
  classifier from e-mail: redirect (resend) spam to a `spamlearn`
  address and misclassified good mail to a `hamlearn` address and it
  feeds each message to `spamd` (which must be started with
  `--allow-tell`). Configure the addresses in `mailproc.ini`, gated to
  the sysop (`AccessRequirements = user equal 1`) so the learn
  addresses can't be used to poison Bayes
- `spamlearn.js` also has a `block` option for **honeypot / spam-trap**
  addresses: mail to such an address is learned as spam *and* the
  sender's IP is filtered (blocked), then the message is dropped. Use it
  in place of a `spambait.cfg` entry (which blocks but can't train Bayes)
  to get both blocking and Bayes training from trap hits
- Fixed `system.filter_ip()` ignoring a duration argument that followed
  the filename (its documented position), which had produced permanent
  (never-expiring) filter entries instead of timed ones
- Auto-detected DNS server addresses are now restricted to IPv4, since
  the MX look-up only speaks IPv4
- Hostname patterns in `spamblock.cfg` (e.g. `*.mail.example`) block
  SMTP sessions again: since v3.18 only the client's IP address had been
  compared against that file, so hostname entries (which the stock
  file's comments have always described) silently never matched. Needs
  the Mail Server's hostname look-ups enabled, like `host.can`
- Fix: a MIME-encoded header (Subject, To, From name, CC, Reply-To or
  Organization) whose RFC 2047 'Q' encoded-word ended in a lone `=`
  could make the decoder read past the end of its buffer; any received
  message could trigger it (issue #1414)
- Fix: a MIME-encoded header containing an encoded-word with no encoded
  text (e.g. `=??q?=`) wrote one byte before the decoder's stack buffer;
  any received message could trigger it
- Fix: with `DNSBL_CHKRECVHDRS` enabled, a loopback or private address
  (e.g. `127.0.0.2`) in a `Received` header is no longer looked up on
  the DNS blacklists, which had flagged legitimate mail as spam since
  `127.0.0.2` is the test entry every DNSBL reports as listed
  (issue #1367)
- Deprecated: **Relay Authentication via IP** (`SMTP_AUTH_VIA_IP`); the mail
  server logs a warning when it is enabled. Use SMTP authentication on the
  submission port instead (issue #1489)
- Fix: POP3 APOP and SMTP CRAM-MD5 logins only worked if the client was
  configured with the password in lowercase; the password as stored and in
  uppercase are now accepted too (issue #1512)
- Fix: a POP3 APOP login changed the user's stored password to lowercase
  (issue #1512)
- Fix: `uedit` and `gtkuseredit` stored a changed password as typed instead
  of in uppercase, like the terminal and Windows user editors (issue #1512)
- Fix: mail to FidoNet addresses now follows the same rules as NetMail sent
  from the terminal: the M restriction, no guests, and FidoNet's "Allow Users
  to Send NetMail" setting (#1625)
- Mail with an illegal attachment filename is refused and recorded in the
  hack log
- Fix: receiving a message with a very large number of attachments could
  delay other incoming mail (#1627)

## Services

- Adopt the shared rate-limit auto-filter (see Servers)
- Fix: NNTP readers saw the real name of anonymous posters; now only the
  sysop and sub-board operators do, and a reply posted over NNTP to an
  anonymous post is no longer addressed to its poster by name
- Fix: IMAP clients saw the real name and user number of anonymous
  senders; now only the sysop and sub-board operators do
- Fix: shutdown no longer waits for a service script's blocking
  socket read to time out (an idle NNTP session could hold it for five
  minutes, past systemd's stop timeout): `Socket.recvline()` and
  `recv()` return early when the script is terminated, and while
  clients are still connected the log names which services hold them
  (issue #1255)
- Rate-limited connections now log a `NOTICE` before being
  dropped, matching the other servers (previously dropped
  silently)
- Finger: numeric requests outside the valid user-number
  range no longer throw a JavaScript error
- Finger: forwarded requests (`user@host@target`) no longer
  answer with the wrong user (the name was being truncated by
  one character)
- NNTP and IMAP: message text is no longer advertised as
  `format=flowed` unless the message says it is, so a reader no
  longer re-wraps hard-wrapped text or reflows its quoted blocks
- Fix: NNTP no longer writes users' passwords to the log; the argument
  of `AUTHINFO PASS` is masked unless *Display/Log Passwords Locally* is
  enabled in SCFG
- Fix: IMAP run with `-d` or `-r` (debug logging) no longer writes
  users' passwords to the log; the arguments of `LOGIN` are masked unless
  *Display/Log Passwords Locally* is enabled in SCFG
- Fix: IMAP now includes a FidoNet message's tosser ID (`X-FTN-TID`) with
  its other `X-FTN-*` header fields
- Fix: IMAP `SEARCH` with `FROM`, `OR` or `NOT` no longer goes
  unanswered, `UID SEARCH` is no longer limited to three words of
  criteria, and invalid search criteria get a `BAD` reply instead of none
- Fix: IMAP `SEARCH CHARSET` accepts the keyword and `US-ASCII` in any
  letter case
- NNTP: `XOVER`/`XHDR` read only the messages in the requested range
  instead of looking up every article number in it (far faster on
  sparsely numbered groups and the mail group), and `XHDR` now accepts
  an open-ended range (`N-`)
- IMAP: a folder's message list is read with one index read rather than
  one per message, and a UID range is matched against the folder's
  messages instead of iterating every number in it (a client's
  `UID FETCH 1:4294967295` could keep the service busy indefinitely)
- Gopher: a message area is listed 100 messages at a time, newest first,
  with a link to older messages, instead of reading and listing every
  message in the area at once; `-maxmsgs=N` sets the page size (0 = all)
- A `format=` parameter on a part of a multi-part MIME message is
  now honored (previously only a single-part message's was)
- `websocketservice.js`: the file it writes beside each relayed
  connection now names the authenticated web session's user, not
  just the client's IP address, so the service behind the relay
  can tell who is connected
- `websocketservice.js`: that file moved from `temp/` to `data/`
  and is now named for the connection's address as well as its
  port, so a relay and its service can be on different hosts of a
  shared install
- `websocketservice.js`: new `-auth` option refuses to relay a
  connection it could not describe in that file, and new `-login`
  option refuses one with no logged-in web session
- Fix: `websocketservice.js` sent a malformed PROXY protocol header
  to a Terminal Server with `HAPROXY_PROTO` (ports as text, address
  family from the wrong socket), which broke RLogin auto-login and
  logged an IPv6 client under a bogus IPv4 address; `X-Forwarded-For`
  is now believed only from a `[BBS] TrustedProxies` peer, and a
  connection with no `X-Forwarded-For` is relayed instead of refused
  (issue #1439)

## SBBSecho

- FSP-1030 `UCSFROM`/`UCSTO`/`UCSSUBJ` control lines: exported UTF-8
  messages carry the full To, From, or Subject when it does not fit the
  packet header, and imported ones restore it; twit/subject filtering and
  local recipient matching use the full fields

- Helpful error message when passed a directory instead of a
  config or `.ini` file on the command line

- Fix: importing a netmail message from a packet wrote a stored-message
  (`*.msg`) header over the start of the packet file, corrupting any
  messages that followed it in the same packet ("Grunged message", bad
  packet); regression in SBBSecho 3.37 (v3.21c)

- Fix: netmail messages imported into the mail base (including SBBSecho's
  own notifications, e.g. "FAILED Area Management Request") had no
  Message-ID, which chksmb reports; one is now generated as it always
  was for imported echomail (issue #1167)

- Fix: exported UTF-8 messages could have a To, From, or Subject field
  cut to the packet's field length in the middle of a multi-byte
  character; the cut now falls on a character boundary, and for ASCII-only
  sub-boards the field is converted before it is shortened (issue #1276)

- The default outbound packet type is now Type-2e (FSC-0039) instead of
  Type-2+ (FSC-0048): Squish misreads Type-2+ packets sent by a point
  (as from net 65535, so the packet password doesn't match). Explicit
  `DefaultPacketType` and node `PacketType` settings are unchanged; a
  node section with no `PacketType` now uses `DefaultPacketType`
  (issue #1433)

- Fix: a packed message whose DateTime field was not exactly 19
  characters plus a NUL (e.g. 20 characters with no NUL, as sent by CNet
  and PyGate) was rejected as a "Grunged message" along with the rest of
  the packet; pktdump reported the same messages as corrupted
  (issue #1431)

- Fix: message dates with a 3-digit (CNet) or 4-digit year, or a day of
  the month without a leading zero, were imported with the wrong time
  or date

- Fix: outbound packed messages carried local-only attribute bits (e.g.
  Local, Kill/Sent, Hold); only the bits FTS-0001 allows in packets are
  now sent (issue #1432)

- Fix: the Type-2+ packet header capability word check now ignores bit 15,
  per FSC-0039.004 (issue #1434)

- Fix: NetMail not addressed to this system is no longer forwarded from one
  FTN network (domain) into another (issue #1004)

- Fix: file attachments of NetMail in transit through this system are no
  longer forwarded (issue #1436)

- Fix: a NetMail message with a missing file attachment no longer stops
  SBBSecho from packing the rest of the outbound NetMail (issue #1437)

- Fix: pktdump's `-good=ext` option printed the usage instead of setting
  the extension of recovered packets

- Fix: exported anonymous posts carried the poster's real name in the From
  field; it is now the `Anonymous` text string ("ANONYMOUS"), as in QWK
  network exports

## BinkIT

- BinkP encryption settings now apply only to BinkP. If you enabled
  `FTS1Fallback` or `IMIFallback` in `[BinkP]`, links requiring TLS or
  BinkP encryption now inherit those defaults too. Set both options to
  `false` in a node's section to keep it BinkP-only. See
  [BinkIT outbound fallback](fts1mailer.md#binkit-outbound-fallback).
- `data/binkstats.ini` no longer logs successful binkp/1.1 callouts
  (and inbound sessions) as failures — a closing-handshake quirk
  caused most sessions with binkp/1.1 peers (Synchronet, binkd) to
  be recorded as "callout failure" even though mail was delivered.
  Sessions with binkp/1.0 peers (e.g. Mystic) were unaffected

## SCFG

- New **Confirm Prompt** and **Deny Prompt** loadable modules (System →
  Loadable Modules): the Yes/No and No/Yes question prompts, formerly
  chosen by the `YesNoQuestion` and `NoYesQuestion` text strings
  (`@EXEC:yesnobar@`); with access requirements, a prompt can differ by
  user (e.g. by terminal). `update.js` sets them to `yesnobar` and
  `noyesbar`, or from a `text.ini` override of those strings. A module
  is passed the default answer and exits with the answer (`CONFIRM_YES` or
  `CONFIRM_NO` in `sbbsdefs.js`), so one script can serve both; stuffing
  the answer key still works
- New **Cast Ballot** loadable module (System → Loadable Modules, none by
  default): how a user chooses the answers to vote for in a poll. The stock
  `votepoll.js` marks them with the arrow keys, Space, numbers or the mouse,
  without redisplaying the list, and wraps long answers. Options:
  `modopts.ini` `[votepoll]`
- New **Message Avatar** and **File Avatar** loadable modules (default
  `showmsgavatar` and `showfileavatar`): the avatars displayed after
  message and file headers, formerly run by `@EXEC:` in the
  `MsgHdrBodySeparator` and `FileHdrDescSeparator` text strings
- New **Show Telegrams** and **Show Node Msgs** loadable modules (none by
  default): replace the display of a user's waiting telegrams and notices,
  and of messages received from other nodes. The stock `showimsgs.js` and
  `shownodemsgs.js` show them in boxes, telegrams with the date and time in
  the top or bottom border (options in `modopts.ini` `[showimsgs]` and
  `[shownodemsgs]`); access requirements (e.g. `SHELL DEFAULT`) can limit
  them to certain command shells. `viewimsgs.js` can show past messages in
  the same box (`box = true` in `[viewimsgs]`)
- **Text Directory** moved from each node's configuration to System →
  Advanced Options
- New **Log Files** sub-menu (System → Log Files), holding the logs
  **Directory** and **Maximum Undated File Size** (formerly **Maximum Log
  File Size**, both moved from Advanced Options) and the new **Dated Files**
  (file name patterns with the days after which matching log files in
  `logs/` are archived and removed, and the archive format) and
  **Archive Directory**
- Fix: editing a directory (e.g. **Data Directory**) in System →
  Advanced Options could crash SCFG
- Fix: saving a configuration file removed it until the new one was
  completely written, so a server or SBBSecho loading the configuration
  during a save ran without it; the file is now rewritten in place while
  locked, so a program loading the configuration waits for the save
- New **Purge Mailbox Trash by Age** (default 30 days) and **Mailbox
  Quota (per user)** (default 1 GB) options under Message Options, for
  WebMail's per-user mailbox
- New **Ctrl-F option search**: type a substring at the main
  Configure menu and see every matching option label, with its
  menu path rendered as a CP437 box-drawing tree
- New per-server **Rate Limiting...** submenus under Web Server,
  FTP Server, Mail Server, and Services
- New **Web Server → Keep-Alive Connections...** submenu (idle timeout,
  maximum requests and duration of a connection)
- New **DKIM Signing / Domain / Selector** options under Mail Server
  → SendMail Support, for outbound DKIM message signing
- New **Terminal Server → Max Concurrent Connections...**
  submenu (threshold, duration, silent variant)
- New **Terminal Server → Events Thread...** submenu, holding the event
  options formerly in the Terminal Server menu and a new **New Day
  Events** option (`NO_NEWDAY_EVENTS`), to leave daily maintenance and the
  system daily event to another instance
- `sbbs.ini` settings that SCFG could not edit before: **Terminal Server →
  Default Terminal Size**, **FTP Server → FTPS (TLS) Support**, **Mail
  Server → Relay Authentication via IP**, and **SendMail Support → Ignore
  In-Transit Attribute** and **DNS Lookups via TCP**
- New `DOORDROP.INI` **BBS Drop File Type** for online programs and
  external editors (`BBSDEV.DRP` is now offered for editors too), with a
  **Support UTF-8 Encoding** option for online programs that use it
- New **Message/File Total Interval** option under System → Advanced
  Options, setting how long the system-wide message and file totals
  are re-used before being counted again (default `10m`, `0` to count
  them for every request)
- **Internal MQTT Broker** toggle under Networks → MQTT, which
  auto-configures broker address, port, TLS, and protocol-version
  fields when enabled
- New import/export of message sub-board configurations via
  `subs.ini` and file directories via `dirs.ini`, the preferred
  formats going forward (legacy `subs.txt` import/export remains
  available) (issue #1128)
- Creating a new sub-board no longer copies the FidoNet area tag
  or Usenet newsgroup name from the previous sub (issue #1105)
- Only one sub-board per message group can be the template for new
  subs: enabling the option on one sub-board disables it on the others,
  and a pasted copy of the template sub-board no longer adds a second
  template (issue #1280)
- Help-text updates for the sub-board Semaphore File and Pointer
  Index options, and the Parent Directory import prompt
- File directory and sub-board configuration windows widen to fit
  their longest line on terminals wider than 80 columns, so long
  Actual File Paths are readable at a glance (issue #1327)
- Pressing Enter on a blank Actual File Path now shows the derived
  path in the input box, where it can be scrolled; leaving it as-is
  keeps the setting blank (derived) (issue #1327)
- Help text for the Actual File Path, FidoNet Area Tag, and Newsgroup
  Name options now explains that a `[bracketed]` value is derived,
  not stored
- Expanded inline help for the Servers → \* → JavaScript Settings
  menu (Heap Size, Time Limit, GC Interval, Yield Interval, Load
  Path) — corrects the wrong "ticks" wording (these are
  SpiderMonkey operation callbacks, not wall-clock time)
- New **"Translate Character Set"** prompt in the external program
  **I/O Method** dialog (`Yes` by default; `No` runs the program
  *Untranslated*, shown in the option summary) — applies to doors,
  external editors, and sysop page programs, and global hot keys
  gained their own **I/O Method** option
- New **Console** choice in the **I/O Method** dialog (native programs): on
  Windows, runs a program that wasn't written for a BBS in a hidden console,
  using `cioxtrn.exe`; the same as `Standard` elsewhere (issue #1173)
- Fix: changing a DOS program's **I/O Method** from `FOSSIL Only` to
  `Standard` had no effect
- Online program **Pause After Execution** option is replaced by
  **Terminal Control** (`Clear` before and/or `Pause` after
  execution), also offered for Logon and New User fixed events
- New **Logoff** fixed event list, run when a user chooses to log off
  (before disconnection); New User, Logon, Logoff and Logout fixed
  events each have their own **Access Requirements**
- Viewable File Types, Testable File Types and Download Events accept
  a comma-separated list of file extensions (e.g. `jpg,jpeg,png`), so
  one entry can cover every type a command handles
- New User Prompts: Real Name, Email/NetMail Address, Gender, Birth Date,
  Address and Zip Code, Location and Phone Number can each be set to `No`,
  `Required` or `Optional`. An optional question is marked "(optional)",
  may be left blank, and isn't asked again at logon; the terminal, webv4
  and legacy web registration all honor it (#1331)
- New User Prompts: new **Birth Date Precision** option asks for the full
  date, the year and month, or the year only. Ages round down when the day
  or month is unknown; a required birth date that is less precise than the
  setting is asked for again at logon (#326)

## Customization

- Configuration files now support a `<name>.local.<ext>` variation, preferred
  over the distributed `<name>.<ext>` wherever `file_cfgname()` is used - a
  place to keep your version of a file Synchronet distributes, separate from
  ours (and safe from the upgrade that refreshes the `exec`, `text` and `xtrn`
  directories). A per-host (`<name>.<hostname>.<ext>`) or per-platform
  variation still wins over it where one exists.
- New `textdat2ini.js` script moves the strings you've customized in
  `ctrl/text.dat` to `ctrl/text.ini`, where upgrades don't overwrite them.
  It recognizes the stock strings of previous versions, so your `text.dat`
  can be from any of them. Run `jsexec textdat2ini.js` to see the result
  first, and add `-w` to write it.
- New `@UPLOADCHAR@`, `@DOWNLOADCHAR@`, `@CONFIGURECHAR@`, `@SELECTCHAR@`,
  and `@POINTERSCHAR@` command-key @-codes (the first letters of the new
  command-word text strings); the QWK menu files and `qwk_sec.js` use them,
  so the QWK menu's command keys follow translations (#1242)
- New `@MOD:<key>[:<arg>...]@` @-code: run a loadable module by its
  `main.ini` `[module]` key, with optional arguments (e.g.
  `@MOD:msgavatar@` in a custom `msghdr.asc`)
- New `D` @-code format modifier (`@CODE|D@` or `@CODE-D@`): lower-case the
  expanded value, the counterpart of `U`
- The wrap @-code format modifier (`@CODE->@` or `@CODE|>@`) now wraps the
  expanded value at word boundaries. The stock yes/no prompts use
  `@QUESTION|I>@`; a custom `prompt` in the `[yesnobar]` section of
  `modopts.ini` should use it (or `@QUESTION->@`) too, or long questions are
  cut off at the screen edge
- New `@XFER_TIME@`, `@XFER_CPS@` and `@XFER_PROT@` @-codes: the duration,
  rate and protocol of the most recent file transfer (#1158)
- `@CPS@` and `@FREESPACE@` now accept a byte-count format, e.g. `@CPS:V@`
  (`15.2K`) or `@FREESPACE:V@` (`27.8G`)
- New `W` byte-count format (e.g. `@UPB:W@`): an estimate and the exact count,
  e.g. `1.5M (1572864)`; with the `T` modifier (`@UPB:W|T@`),
  `1.5M (1,572,864)`
- The `T` @-code format modifier (`@CODE|T@` or `@CODE-T@`) now separates the
  thousands of the last whole number in the expanded value, not the first
- Fix: a size, duration or message age just under the next unit was
  shown as a full count of the smaller unit (`1024.0K`, `60m`, `24h`,
  `365d`, "60 minutes ago") instead of one of the larger (`1.0M`, `1h`,
  `1d`, `1y`, 1 hour), e.g. in `@UPB:V@`, `@FILE_SIZE@`, `@TLEFT:C@`,
  `@MSG_AGE@`, the batch/temp transfer menus and message ages in msglist
- Fix: the external programs menu's "recent" stats failed for a program
  last run one to twelve months ago
- Fix: on Linux and other Unix-like systems, `@FREESPACEG@`, `@FREESPACET@`
  and the JavaScript `disk_free()`/`disk_size()` with a large unit reported 0,
  and kibibyte/mebibyte free space figures were rounded down to the
  filesystem block size
- Fix: a random menu file (e.g. `@MENU:../banner*@` in `answer.msg`) was
  never displayed when the `text/menu` directory is a symbolic link
- New `E` duration format (e.g. `@XFER_TIME:E@`, `@TLEFT:E@`): words down to
  the second, e.g. "1 minute 42 seconds"
- New `H` duration format (e.g. `@TPERD:H@`): like `D`, but in hours at
  most, e.g. "24 hours" rather than "1 day"
- New `@INACTIVITY@` (with any duration format) shows how long a user may be
  idle at a prompt before being disconnected, e.g. "15 minutes"
- New `@CLEAR_NOPAUSE@` clears the screen without the automatic pause
  that `@CLS@` and `@CLEAR@` do when there is unread output on the screen
- New `@RAINBOW:DEFAULT@` restores the configured rainbow colors after a
  `@RAINBOW:<list>@`
- New PCBoard @-code aliases (issue #940):
  - `CARRIER` (= `CONN`)
  - `PROLTR` (= `PROT`)
  - `PRODESC` (= `PROTNAME` / `PROTOCOL`)
  - `CONFNAME` (= `CONF`)
  - `CURMSGNUM` (= `MSG_NUM`)
  - `WAIT` (= `ENTER`)
- New Wildcat! @-code aliases (issue #941):
  - `ACCBAL` (= `CREDITS`)
  - `USERID` (= `USERNUM`)
  - `CALLID` (= `CID`)
  - `CONNECT` (= `CONN`)
  - `ID` (= `QWKID`)
  - `ENTER` (like `PAUSE`, but the displayed file can't be aborted there)
- `@MORE@` now displays the screen-full pause's prompt (`MorePrompt`), as in
  PCBoard, rather than `[Hit a key]`
- Typing N or Q at a `@PAUSE@` or `@MORE@` now aborts the displayed file
  wherever the code is in it, unless the file can't be aborted (it was
  ignored on the file's first line, or on any line of a file displayed line
  by line)
- Typing N or Q at the pause before a clear-screen (`@CLS@`, `@CLEAR@`,
  Ctrl-A L, a form feed, or a PETSCII clear code on a non-PETSCII terminal)
  stops the displayed file, unless nothing visible of it was displayed yet
  (e.g. a menu file that starts with a clear-screen), in which case it is
  displayed
- New conditional display @-codes: `@IF:ars@` / `@ELSEIF:ars@` /
  `@ELSE@` / `@ENDIF@`, with `@IFSEC=ars@` as the Wildcat!-compatible
  alias of `@IF:ars@` (issues #941, #1491)
- New `@IFSET:code@` ... `@ELSE@` ... `@ENDIF@` conditional block: shown
  only when `@code@` expands to something besides spaces and color codes,
  e.g. to leave out the line of an empty message header field
- New `I` @-code format modifier (`@CODE|I@` or `@CODE-I@`): word-wrap the
  value as `>` does, starting each continued line at the column where the
  value began (a hanging indent); `@CODE|I>@` wraps on older versions too
- The date and time @-codes (`@DATE@`, `@TIME@`, `@DATETIME@`,
  `@LASTON@`, `@MSG_DATE@`, `@FILE_DATE@` and the rest) accept a format
  letter, like the duration and byte-count codes: `F` (full), `A`
  (full, or short if it won't fit), `S` (short), `D` (date), `T`
  (time), `R` (relative, e.g. "2.5 days ago"), `I` (ISO 8601) and `U`
  (Unix time), e.g. `@LASTON:R@`; any other parameter is a `strftime()`
  format, now for every one of these codes
- `AGE` and `GENDER` (`SEX`) are now blank when the user's birth date or
  gender is unknown, instead of `0` and a space or `?`
- `FILE_NAME` and `FILE_WEB_PATH` now expand to `<sys_id>.QWK` by
  default (issue #1133)
- New text.dat strings:
  - `SeekHelp` (less-style pager help text)
  - `FindStringNotFound`
  - `InvalidSearchExpression` (boolean-search parse errors)
  - `UeditARSearchPrompt` (user editor's `/` AR-string search prompt)
  - `Upload`, `Download`, `Configure`, `Select`, `Pointers` (translatable
    command words)
  - `Search`, `View`, `Chat`, `Reply`, `Send`, `Read`, `Delete`, `Edit`,
    `Change`, `Toggle`, `Find`, `Scan`, `Forward`, `PostVerb`, `New`
    (translatable words for menus and prompts)
  - `ProcessingUploadedFile` (names each file as its upload
    post-processing starts)
  - `Main`, `Text`, `Sysop`, `Transfer`, `Area`, `Logoff`, `Section`, `Node`
    (more translatable words for menus and prompts)
  - `FileNoun`, `FilesNoun`, `MessageNoun`, `MessagesNoun`, `MenuNoun`,
    `MailNoun`, `UserNoun`, `UsersNoun` (translatable nouns: "File", etc.)
  - `QWKTransferInProgress` (QWK download or REP upload refused while
    another session packs or imports for the same user)
  - `FileSentIn`, `FileReceivedIn` (single-file transfer times)
  - `MailboxFull`, `YourMailboxIsFull` (full-mailbox notices to the
    sender and, at logon, the recipient)
  - `AbortedAnswer` (Yes/No prompt aborted with Ctrl-C)
  - `NameTooShort`, `NameHasInvalidChars`, `NameHasExtraSpaces`,
    `NameMustBeginWithLetter`, `RealNameNeedsSpace`, `NameNotAllowed`,
    `NameAlreadyInUse` (why a new user name was rejected)
  - `MnemonicDefaultDelimiters` (the two characters around a mnemonic
    prompt's default, Enter, word: `[]`; blank for none)
  - `MnemonicKeyDelimiters`, `MnemonicStrictKeyDelimiters` (the two
    characters around a mnemonic command key on a terminal without color:
    `()` and `[]`; blank for none)
  - `EditorMenuHint` (the message editor's "Type /? ..." hint, now split
    out of `EnterMsgNow`)
  - `TextReplaced` (count reported by the message editor's `/R`)
  - `EditorCommandPrefix` (the message editor's command prefix, `/`)
  - `NoMessageToQuote` (the message editor's `/Q` with no message to quote)
  - `MorePrompt` (the screen-full pause's prompt: Continue? Yes/no;
    blank: `Pause`)
  - `MailWaitingLstNarrowFmt`, `MsgLstNarrowHdr`, `SubMsgLstNarrowFmt`,
    `NScanStatusNarrowFmt`, `SearchSubNarrowFmt`, `UserListNarrowFmt`,
    `BoxHdrLibNarrow`, `BoxHdrDirNarrow`, `BoxHdrFilesNarrow` (used
    instead of their 80-column counterparts on a narrower screen)
  - `MsgDeleted` (notice shown after deleting a message or e-mail)
- The stock menu files display their most common command words and nouns
  from the text strings (e.g. `@List@ files in dir`), so a word translated
  in `text.<lang>.ini` appears in every menu and a language needs few or no
  menu files of its own; rows keep their columns with `@POS@` and are
  clipped at the margin with `@TRUNCATE@` when a translation is too long
- Stock Spanish, French and German text: the single-word strings are
  translated (command words, nouns, month and weekday abbreviations) and
  several wrong entries corrected
- `@HOT@` mouse hot-spots now include text displayed by an @-code in the
  hot-spot color (the QWK and mail menu command keys are clickable again)
- New lightbar @-codes for display files: `@BAR:cmd@` ... `@BAR@` (or the
  shorthand `@[text]cmd@`) marks a selectable, clickable menu item and
  `@BARATTR:attr[:key-attr]@` sets the highlight and command-key colors,
  `@BARDEFAULT:cmd@` names the item highlighted first
- New lightbar hint @-codes: an `@HINT:cmd@text` line gives the item with
  that command a hint, and `@HINTHERE@` marks where the highlighted item's
  hint is shown (e.g. `@HINTHERE|L40@` for a 40-column field in a box)
- New layout @-codes for display files: `@WIDTH:n@` (most columns of text),
  `@MARGIN:left[,right]@`, `@ALIGN:LEFT|CENTER|RIGHT|JUSTIFY@` and
  `@BLOCK:CENTER@` or `@BLOCK:RIGHT@` (center or right-align the text, or a
  box, as a block); put them before `@WORDWRAP@` to wrap to the narrower
  column (issue #1506)
- New `@BOX[:style[:padding[:inside]]]@` ... `@BOX:OFF@` draws a border
  around display-file text, sized to the text and the terminal (or always as
  wide as the terminal: `@BOX:FULL@`, `@BOX:FULL:DOUBLE@`, etc.); styles
  `SINGLE`, `DOUBLE`, `VDOUBLE`, `HDOUBLE`, `SHADOW`, `CROSSES`, `CORNERS`,
  `ORNATE`, `CAPS`, `BLOCK`, `CHESS`, `BATTERY`, `KITTY`, `KATTY`, `ROUND`,
  `BEVEL`, `SUNKEN`, `FILM`, `LADDER`, `BRACKET`, `FRAME`, `TESLA`, the
  patterns `CHECKER`, `SHADE`, `NOISE`, `BRICK` and `RUBBLE`, `NONE`,
  `RANDOM`, and `ALTERNATE` or `SCATTER` with your own characters; the
  border takes the color set before the code, the inside the color given as
  *inside* or set right after the code (issue #1507)
- New `@BOX:HEAD[:align[:ends]]@text` and `@BOX:FOOT[:align[:ends]]@text`
  on the lines after a `@BOX@` code (the foot may follow the box's text
  instead): display text in the box's top and bottom borders, at the `LEFT`
  (default for the head), `CENTER` or `RIGHT` (default for the foot),
  between the two *ends* characters (e.g. `\xD9\xC0`; empty for none; by
  default, ones that suit the style)
- `@CLEAR@` also drops the line break that follows codes which display
  nothing after it on the same line (e.g. `@BARATTR@`, Ctrl-A codes)
- New `mnebar` color in `ctrl/attr.ini`: a selected mnemonic command word
  (blank: the word's own colors, reversed)
- Fix: the `progress_complete` color in `ctrl/attr.ini` had no effect
- A user may enable iCE (bright background) colors on a BBS with default
  blink fonts; the setting then takes the place of those fonts
- Fix: a Ctrl-A color code no longer cancels a preceding Ctrl-AE (bright
  background) code
- New Ctrl-A `|` code: a hanging indent at the cursor's column, where lines
  the rest of the string continues (with `\1\` or word wrap) begin; the new
  user prompts use it to line up on narrow (e.g. 40-column) screens
- Stock Spanish and French `Quit` translations changed to "Salir" and
  "Quitter"
- Dates and times (weekday and month names, am/pm, "Never") and node
  status/activity text now follow the user's language (`text.<lang>.ini`)
  instead of always using the system's default text; am/pm now come from
  the `AM`/`PM` text strings
- Changed text.dat strings:
  - `YesNoQuestion` and `NoYesQuestion` are plain prompts again (as
    through v2.20, with `@QUESTION|I>@`; a `%s` override still works),
    displayed when no Confirm/Deny Prompt module is run
  - `MsgHdrBodySeparator` and `FileHdrDescSeparator` run the Message and
    File Avatar modules (`@MOD:`) instead of their scripts (`@EXEC:`)
  - `NScanAmQ`/`NScanPmQ` renamed to `AM`/`PM` (now used wherever a time
    is shown or entered); the old names are still accepted in `text.ini`
    files and by scripts
  - `SeekPrompt` restyled to `<filename> (?=Help)` form (the key
    list moved into `SeekHelp`)
  - `SearchStringPrompt` now hints at the `?=help` binding
  - No space before `@ELLIPSIS@` in the 16 strings that use it (e.g.
    `LoggingOn`, `Saving`), which looked wrong as a UTF-8 `…`
    (issue #1288)
  - `EnterMsgNow` no longer includes the "Type /? ..." hint (now
    `EditorMenuHint`); remove it from a customized `EnterMsgNow`, or it
    is shown twice
  - Many strings that began with `\r\n` begin with a conditional blank
    line (`\1?`) or continue on the next line only on a narrow screen
    (`\1\`), so they don't leave extra blank lines or break mid-word
- 23 unused text.dat strings are retired (renamed `UnusedNNN`, e.g.
  `UserDefaultsPause`, `UserDefaultsCursor`, `UserDefaultsRows`,
  `SpinningCursorOnPauseQ`, `WithLineNumbersQ`); a `text.ini` override of
  an old name now logs a "text ID not recognized" warning
- `text/menu/allmail.msg` (the Reading All Mail menu) replaces
  `allmail.asc` and fits a 40-column terminal
- New display file: `text/menu/textsrch.msg` — boolean-search
  quick reference, displayed when `?` is entered at a search
  prompt
- New display file: `text/menu/version.msg` — the verbose version
  information (Info → Version, `bbs.ver()`), now in a box; remove it
  for the built-in display
- New `@CRYPT_LIB@`, `@SSH_LIB@`, `@ARCHIVE_LIB@` and `@MQTT_LIB@` @-codes: the
  active crypto backend, SSH, libarchive and MQTT library versions
- Fixed: a `mods/text` override file was shadowed by a same-named
  stock `text/` file using a higher-priority filename extension
  for the caller's terminal type (e.g. `mods/text/answer.asc`
  ignored in favor of stock `text/answer.msg`); the mods dir is
  now searched across all extensions before the stock dir, and
  mods width-variant files (e.g. `.40col.ans`) no longer require
  a plain same-extension mods file to exist (issue #1182)
- Fixed: `@POS:n@` printed a near-endless run of spaces when the cursor
  was already past column n (64-bit *nix builds, since v3.21c)
- Fixed: the Unicode @-codes (`@U+XXXX@`, `@CHECKMARK@`,
  `@ELLIPSIS@`, `@COPY@`, `@SOUNDCOPY@`, `@REGISTERED@`,
  `@TRADEMARK@`, `@DEGREE_C@`, `@DEGREE_F@`, `@WIDE:text@`) now
  expand to a value instead of printing immediately, so format
  modifiers (alignment, width, truncation) work on them and
  `bbs.atcode()` / `bbs.expand_atcodes()` return them rather
  than emitting stray output (issue #1198)
- Fixed: `@TUSED@` and `@TLEFT@` dropped the first digit of the hours once
  a time reached 10 hours (e.g. 14 hours shown as `4:44:30`) (issue #1336)

## Stock Modules

- The display files shown to a new user before the password prompt
  (`sbbs`, `system` and `newuser`) and their order are now set by `files`
  in `[newuser_info]` of `modopts.ini`; empty shows none
- Fix: `newslink.js` exported anonymous posts with the poster's real name
  in the From header; it is now the `Anonymous` text string
  ("ANONYMOUS"), as in QWK network exports
- Fix: `listserver.js` sent anonymous posts to list subscribers with the
  poster's name, user number, IP address and host name; they are now sent
  from the `Anonymous` text string with none of those
- Fix: `mqtt_spy.js` passed the spied node's terminal queries (such as the
  logon's terminal detection) to the spying terminal; run with `jsexec`, the
  unread replies piled up until Ctrl-C no longer worked and then spilled
  into the shell. Queries are now dropped from the spied output (issue
  #1461)
- `mailauth.js` now also requires SMTP authentication of an outside
  sender claiming the system's Internet address, as it did for the host
  name and the additional domains
- Fix: the first `avatars import` on a system (as after `jsexec update.js`
  installs the Avatars feature) imported every avatar message in the
  sub twice; it now reads only the last 30 days (`first_import_days` in
  `[avatars]` of `modopts.ini`, `0` for all), each message once
- New users can be shown their avatar and offered the Avatar Chooser:
  `avatar_prompt` in `[newuser]` of `modopts.ini`, on for new installs,
  where the chooser no longer runs unasked as a new user event
- Fix: the `[logon]` `set_avatar` prompt never appeared with
  `auto_identicon` enabled (the default); it now shows the user their
  generated avatar and offers to change it, and answering No keeps it
- Fix: `msgutils.js` `getMessageThreads()` with a message limit threw an
  error on a missing message number and otherwise returned a single
  message; it now threads the newest messages up to the limit
- Fix: `msglist.js` deleted an e-mail's attached file when anyone (e.g.
  the sender) downloaded it, not only its recipient
- Fix: `msglist.js` dropped the space after a MIME-encoded word in a
  message subject or name (e.g. `Re: café is open` shown as
  `Re: caféis open`)
- `msglist.js`: `[` and `]` cycle the list's column formats; the Left and
  Right arrow keys now select the prompt's command words
- `msglist.js`: `preview_percent` (`[msglist]` of `modopts.ini`) sets the
  preview pane's share of the screen; the area name on the top row is now
  indented one column, as in `listfiles.js`
- Fix: `msglist.js` labeled the Kill Sent attribute with the `attr_sent`
  option; it now has its own, `attr_killsent` (default `KS`)
- `install-xtrn.js` can now install file viewers, testers, extractors and
  compressors (`[viewer:]`, `[tester:]`, `[extractor:]` and `[compressor:]`
  sections of `install-xtrn.ini`), placed ahead of any existing one that
  would otherwise handle the same file types
- Fix: `dyndns.js` sent a command-line password as the IP address when a
  password was also set in the `[dyndns]` section of `modopts.ini`; the
  `modopts.ini` password now overrides the command-line one again, and
  only a valid IPv4 address is used as the IP address
- New: **LLM-backed Guru** — optional JavaScript chat engine
  (`chat_llm.js`) that backs a Guru, or an IRC bot
  (`chat_llm_irc.js`), with a local or hosted LLM: tool calling,
  BM25 retrieval (RAG) over your own message/file bases, and
  per-caller memory. Enabled per-Guru via the SCFG **Module**
  field; configured in `ctrl/chat_llm.ini`
- New: **SynChess** — graphical chess game with JXL piece
  artwork
- New: **ZZT** — game port for Synchronet (`xtrn/zzt`)
- **UTOPIA** (`xtrn/utopia`) plays background music, on terminals that can
  play audio files. The Windows packages do not include it: installing the
  game downloads it. If the game was already installed, run
  `jsexec ../xtrn/utopia/get-music.js`
- New: **SyncDOOM** — multiplayer DOOM as a door
  (`xtrn/syncdoom`), rendered over the terminal: JXL graphics
  (SyncTERM 1.4+), sixel (xterm, foot, WezTerm, Windows
  Terminal, …), or color-block ANSI/UTF-8 text, auto-selected
  per client. Co-op and deathmatch across the BBS (same host or
  a shared-install LAN) via a JavaScript lobby that browses,
  creates, and joins games. Needs a DOOM or Freedoom IWAD
- Installing one of the graphical game doors (SyncDOOM, SyncDuke, SyncRetro,
  the ScummVM games, etc.) on Windows downloads its executable, which is
  not included in the Synchronet package
- SyncDOOM and SyncDuke play the game's music in their lobbies, and
  SyncRetro lobbies can play a file you supply: new `[lobby]` `music`
  and `music_volume` keys in each door's `.ini` file
- New: **SyncRetro** — legacy game consoles and arcade cabinets
  as a door, by hosting a libretro core (FreeIntv for
  Intellivision, FCEUmm for NES, MAME 2003-Plus for arcade) and
  rendering it over the terminal as sixel or color-block text
  graphics, with the game's audio streamed to SyncTERM. Builds
  and runs on both Linux and Windows (Win32). The core and the
  BIOS/ROMs are sysop-supplied content, not shipped
- New: **SyncArcade** (`xtrn/syncarcade`) — arcade classics via
  MAME 2003-Plus, with high scores shared by every caller the
  way a real cabinet's are
- New: **Test Drive** (`xtrn/syncdrive`) — Accolade's 1987
  sports-car racing classic as a door, rendered over the terminal
  as sixel graphics with PC-speaker sound and high scores shared
  by every caller. Builds and runs on both Linux and Windows
  (Win32). The original DOS game data is sysop-supplied, not
  shipped
- **Sea-Battle** (`xtrn/seabattle`), Matt Johnson's multi-node
  Battleship with chat, runs again: it now uses the JSON service
  (one server can host the game for several BBS hosts), has an
  installer, and supports the mouse
- **JS Chess** (`xtrn/chess`), Matt Johnson's multi-node chess with
  chat and Elo ratings, also runs again on the JSON service, with an
  installer
- New: **Universal Viewer** (`xtrn/univiewer`, formerly SixelView) — a
  file library and viewer for SyncTERM in pure JavaScript: PDF, EPUB and
  HTML pages, pictures, ANSI art, text (with coloring for INI, JSON, XML,
  YAML, TOML and Markdown), and music. Archives (ZIP, RAR, 7Z, TAR, ISO,
  CAB and more) and FAT disk images are browsed in place, and text can be
  searched in the reader and in PDF, HTML and EPUB files. File names
  and descriptions can be searched across the libraries (`/`), from plain
  text index files that `univiewer_index.js` builds, by default every
  night from a timed event that `install-xtrn.js` offers to add
- Universal Viewer plays more music types: MIDI (`.mid`, `.midi`, `.kar`,
  `.rmi`) and tracker modules (`.mod`, `.s3m`, `.xm`) are sent to SyncTERM
  2.0 and later as they are and played by the terminal (it uses the
  `console.midi` / `MIDI` ARS check, so the terminal isn't queried), with
  a JavaScript synthesizer as the fallback for other terminals; `.voc`
  and `.8svx` sounds play too. Karaoke words (`.kar`, MIDI Lyric events)
  follow the song. The viewer menus all use one style, `/` or `Ctrl-F`
  searches the libraries from the viewers, and a search started in a
  folder looks only in that folder and below. `Esc` goes back or quits on
  every screen, and typing in a list finds a name letter by letter
- Universal Viewer's music player can show album covers (`albumart = yes`
  in `settings.ini`, or per library): the picture in the file's tags, or
  one from the Cover Art Archive, Deezer or iTunes (no key needed), drawn
  as a sixel image in proportion for the terminal's pixel shape and kept
  in a cache with a size limit and an expiry time. The player also shows
  the title, artist, album and year tags, and has no search
- New: **Avatar Chat** — avatar-first conversations with
  optional ANSI-art send/view and MOTD support
- New: `typemd.js` and `load/md2asc.js` — Markdown viewer that
  converts to plain text with optional Ctrl-A attributes
- New: `fileinfo.js` — viewer that identifies audio, video and image
  files by content and displays format, length and tag details (and
  any SAUCE record) without reading the whole file
- New: `txt_handler.js` — DOS LIST-style HTML viewer for `.txt`
  files served by the Web server
- New: `md_handler.js` — Markdown-to-HTML web content handler
  (with `?raw` for the original `.md` as `text/plain`)
- New: `uselect_rip.js` — RIP-capable "Select Item" loadable
  module; `RIPScrollbar` gains a horizontal mode
- `uselect.js` pages lists longer than the screen and supports
  arrow-key, Home/End and PgUp/PgDn navigation, repainting only what
  changed (new `more_fmt` modopt). The stock `ctrl/modopts.ini` marks the
  default item with `->` and a highlighted name; an existing
  `modopts.ini` keeps the v3.21 look (`*`). For a reverse-video bar, set
  `[uselect]` `selected_item_fmt` to
  `"\x01U->\x01v%*s(\x01V%d\x01v) \x01n\x017\x01k%s\x01n \x01U<-"`
- New: `qwk_sec.js`: the QWK message packet menu is now a loadable
  module (SCFG->System->Loadable Modules->QWK Section), replacing the
  built-in menu
- `tdfiglet.js` gains 167 more TheDraw fonts (`ctrl/tdfonts/`),
  from the roysac.com collection
- DD File Lister gains a full RIP user interface for RIP-
  capable terminals
- DD Message Reader gains per-subboard message-attribute toggles
  for the various BBS-software color codes. Sub-board color
  settings are no longer misapplied when reading personal email
  (issue #1107)
- `ircd.js`: WEBIRC support — trusted webchat gateways can
  announce the real operator's IP/hostname so `/whois` and
  K-lines target the real user instead of the gateway. CTCP
  request and reply handling fixed
- New: `ircd_conf2ini.js` — converts a legacy `ctrl/ircd.conf`
  to the `ircd.ini` format, keeping the original as a backup and
  verifying that nothing was lost in translation
- IRCd config-file writing (`ircdcfg.js` "Save") no longer drops
  bans, `/RESTART` and `/DIE` operator privileges, hubs without a
  server link, or `[Allow]` passwords
- IRCd `[Class]` sections honor `Maximum=0` (unlimited) again
  instead of silently substituting a limit of 100
- An IRCd `[Operator]` section using the `S` flag (authenticate
  with the BBS system password) no longer needs a placeholder
  `Password=` value in order to load
- An operator's `/CONNECT` no longer bypasses the IRCd's
  one-outbound-link-at-a-time guard, which allowed a scheduled
  auto-connect to dial a second server at the same time
- When a remote server refuses a link, its `ERROR` reply is now
  logged and reported to opers with the reason, rather than being
  answered with "You have not registered"
- The IRCd reports itself as `SynchronetIRCd-2.1` in `/VERSION`,
  `/TRACE` and on connect, covering the changes made during the
  3.22 cycle — notably the TS-bearing JOIN burst announced by the
  `TSJOIN` capability
- The IRCd refuses a server link that uses its own server name, and
  reports (rather than dials) a `[Server]` section naming itself.
  Such a link exhausted the JavaScript stack and terminated the
  IRCd the moment it dropped
- The IRCd no longer disconnects every link when the daemon itself
  was what stopped responding: a blocked file operation, a
  suspended machine or a very long garbage collection freezes all
  of its timers at once, and every connection was then closed for
  "Ping Timeout" on the way back. A stall is now detected and
  logged (and reported to opers), and each connection gets one
  more ping round to answer before it's closed
- The IRCd checks the `ctrl/ircd.rehash` semaphore every 15
  seconds rather than every second, and backs off further (up to
  5 minutes) while `ctrl` is slow to answer. A `ctrl` directory on
  a network share that stopped responding used to block the whole
  daemon once a second, splitting every server off the network
- `ircd.ini` supports the same `SYSTEM_HOST_NAME`, `SYSTEM_NAME`,
  `SYSTEM_QWKID` and `VERSION_NOTICE` macros as `ircd.conf`, and
  `ircd_conf2ini.js` and `ircdcfg.js` preserve them. Previously a
  conversion or a save replaced them with the running host's
  values, renaming the server on any host that sets its own with
  `jsexec -h`
- The stock `ctrl/ircd.ini` no longer ships with active server
  links to vert and cvs, which made a fresh install dial out to
  both every few minutes with a placeholder password. Its
  `[Allow]` example now shows the catch-all mask last, where
  first-match ordering requires it
- SlyEdit: messages uploaded via `/UPLOAD` (or `/UL`) are used
  as-is, with no attribute-code interpretation. Guest users get
  default settings; per-user settings are no longer saved for
  guests
- The DOS Shell (SDOS) is now JavaScript (`sdos.js`) and acts much more
  like MS-DOS 5 COMMAND.COM: programs run by name or by relative/absolute
  path, with or without `.COM`/`.EXE`; `PATH`, `PROMPT`, `SET`, `ECHO`,
  `DATE`/`TIME`, nested `COMMAND`, `HELP` and `/?`; `DIR` switches
  (`/W /B /S /O /L /P`) with MM-DD-YY dates; doors appear as
  `C:\DOORS\<section>\<program>.EXE`
- Baja modules in `exec/` are no longer built during installation: the
  makefiles there are gone, as is the `baja` step of the Linux installer.
  No stock Baja modules are left
- The login matrix, a login module with a lightbar menu (existing user, new
  user, guest, disconnect), is now JavaScript (`matrix.js`). Its items, their
  keys, text, hints and access requirements, the colors and the box are set in
  `ctrl/modopts/matrix.ini`, as are items of your own; a display file
  (`text/menu/matrix.*`; `matrixexample.msg` is a start) can replace the whole
  menu, leaving out items that aren't available
  (`@IFSET:JS:matrix_newuser@` ... `@ENDIF@`), and a picture (`background`: a
  `.rip` file or a `.sixel` image where supported, or a `.bin`, `.ans` or
  `.msg` file) can be displayed behind it and the login box. Any option can differ for some callers, in a section named
  for an ARS (e.g. `[RIP]`), and RIP terminals can be set to 25 or 43 rows of
  text (`text_rows`) and have buttons to click (`buttons`), in a choice of
  styles (`button_style`). The menu and
  login box can be placed in any corner (`align`, `row`, `margin`), within
  the first 80 columns of a wider screen (`cols80`), with the items' text at
  the left, center or right of the box (`item_align`), their hints on a row
  of your choice (`hint_row`) and the terminal's colors adjusted to match the
  picture (`palette`), and can fade in and out (`fade_in`, `fade_out`),
  with background music or sounds (`music`) on terminals that can play them.
  The cursor is hidden while the menu waits (`hide_cursor`).
  The login ID and password are entered in a box too (`form = false` for the
  usual prompts), with a "Fast logon" checkbox when `fast_logon` is enabled
  in `[logon]`. To use it, set SCFG->System->Loadable Modules->Login to
  `matrix`. If `modopts.ini` already has a `[matrix]` section, move its
  settings to the new file: the section isn't read while that file exists
- The Baja FTP client (`ftp.src`/`ftp.bin`) has been ported to JavaScript
  as `ftpclient.js` (the new name avoids shadowing the `load/ftp.js`
  library for scripts that `require('ftp.js')`); sysops with an external
  program or command that ran `?ftp` should change it to `?ftpclient`
- The `SIMPLE` shell is now JavaScript (`simple.js`, with the same
  `text/menu/simple/*` menus and typed commands), completing the port of
  the stock command shells from Baja; a customized `mods/simple.bin` still
  runs in its place, but a customized `mods/sdos.bin` is no longer used,
  since a shell's `.js` in `exec/` takes precedence over a `.bin` in `mods/`
- `shell_lib.send_email()` / `send_netmail()` accept a `to` /
  `address` argument; the email-menu **A**ttachment command
  works again (regression from a v3.21 refactor)
- New `ctrl/modopts.ini` options act upon entering a BBS section:
  `[shell]` `main_sound`/`file_sound` play a sound file,
  `main_music`/`file_music` play looping background music and
  `main_enter`/`file_enter` run a JavaScript expression (shells built on
  `shell_lib.js`); `[xtrn_sec]` `enter_sound`, `enter_music` and
  `eval_first` do the same for the external programs section
- Message group/sub-board and file library/directory selection (`J`
  in shells built on `shell_lib.js`) supports arrow-key, Home/End and
  PgUp/PgDn navigation and pages lists longer than the screen. New
  `ctrl/modopts.ini` `[shell]` options: `selected_item_prefix` and
  `unselected_item_prefix` replace the `*` marker, `selected_item_attr`
  highlights the default area's name, in attribute letters as in
  `attr.ini` (e.g. `V`, or `K7` for a reverse-video bar), and
  `more_fmt` formats the `[x-y of n]` indicator. The stock `modopts.ini` uses `->` and a
  highlighted name; an existing one keeps the v3.21 look (`*`)
- New `load/select_item.js` library: the numbered-list selector (paging,
  arrow keys, in-place repainting) behind `uselect.js`, `text_sec.js`,
  `xtrn_sec.js` and the area selection lists
- The text file section and file lists (`text_sec.js`) page lists longer
  than the screen and support arrow-key, Home/End and PgUp/PgDn
  navigation; new `modopts.ini` `[text_sec]` options
  `selected_item_prefix`, `unselected_item_prefix`, `selected_item_attr`
  and `more_fmt` mark and highlight the default item, as for the area
  selection lists. The stock `modopts.ini` uses `->` and a highlighted
  name; an existing one keeps the v3.21 look
- Reading a text file no longer makes the next file the default (what
  Enter reads) unless the section's `data/text/<code>.ini` sets
  `auto_advance = true`
- Text files can be displayed at a set speed: `bps = <rate>` in the section's
  `data/text/<code>.ini`, for the section or for one file (terminals that
  can change their output rate, e.g. SyncTERM). `line_delay = <ms>` pauses
  after each line instead, when `bps` isn't set or the terminal can't do it
- The external program section and program lists (`xtrn_sec.js`) get the
  same paging, navigation (plus Left/Right between two columns) and
  `modopts.ini` `[xtrn_sec]` options, plus `highlight_line` to
  highlight the whole item as a lightbar
- The custom external program menus (`xtrnmenu.js`): the arrow keys repaint
  only the two items the highlight moves between, not the whole menu; Home
  and End, mouse hover, the lightbar glint and sounds are supported; a
  one-column menu uses the `singlecolumn_fmt` options, so long names aren't
  cut off
- Fix: `xtrnmenu.js` displayed "undefined" for the Quit and Return items
  without a `modopts.d/xtrnmenu.ini`, reopened the main menu when a section
  with the code `MAIN` was chosen, failed when passed a section code, and
  couldn't run item 100 or higher
- The User Settings, Terminal Settings and Personal Information menus
  (`user_settings.js`, `user_terminal.js`, `user_personal.js`) are lightbars:
  arrow keys move the highlight (the first item at first), Enter
  chooses, Tab moves to the prompt's Quit key, and `highlight = false` in
  their `modopts.ini` sections starts with nothing highlighted, so Enter quits
- The Main Info and File Info menus (`shell_lib.js`), and the Message Scan
  and File Configuration menus (`msgscancfg.js`,
  `filescancfg.js`) and the chat menu are lightbars, as is the e-mail menu
- Each command of the Message Scan and File Configuration (`&`), e-mail,
  chat, private message, batch transfer, temp archive, Main Info and File
  Info menus can be turned off with a `modopts.ini` option (e.g. `save =
  false` in `[msgscancfg]`); the options are listed at the top of each module
  (`msgscancfg.js`, `filescancfg.js`, `email_sec.js`, `chat_sec.js`,
  `privatemsg.js`, `batchxfer.js`, `tempxfer.js`, and `[shell]` in
  `load/shell_lib.js`)
- Fix: `tempxfer.js` never read its `download_archive_only` option
  (`[tempxfer]` of `modopts.ini`)
- The QWK menu, QWK settings list, batch file transfer menu and the Classic shell main and file transfer menus are lightbars too (the arrow keys move the highlight; `[ ]` and `{ }` still change the group and sub-board)
- New Synchronet (Novice) shell (`novice.js`, shell code `NOVICE`, menus in `text/menu/novice/`) replaces `SIMPLE` in the stock configuration; `update.js` adds it to an existing configuration (renaming a stock-named `SIMPLE` to "Synchronet (Simple)"), and users stay on `SIMPLE` until moved. It is a lightbar shell: arrow keys, Tab and Enter, or a highlighted letter that acts at once, with no `Command:` prompt; its menus show the BBS name, and `;` opens a prompt for string commands (typed command words such as `CHAT` and `BYE` are gone)
- The User Settings, Terminal Settings and Personal Information menus and the Synchronet (Novice) shell's menus show a hint for the highlighted item (an on/off setting's hint is its yes/no question), and the "Remember Sub" setting is now "Remember Area"
- The user settings menu (`user_settings.js`), its Terminal Settings and Personal Information screens and the QWK settings menu fit a 40-column terminal: option names are shorter (edit the `UserDefaults*` strings in `ctrl/text.dat`), long prompts word-wrap, and an on/off setting asks a yes/no question (defaulting to the current setting) instead of flipping at once
- Lightbars click when the highlight moves and make a "kerchunk" sound when an item is chosen (with Enter, a mouse click or its own key), on terminals that can play audio files (e.g. SyncTERM); the sounds (`text/sound/lightbar_*.wav`) are set by the new `LightbarMoveSound`, `LightbarHoverSound`, `LightbarChooseSound` and `LightbarHotKeySound` text strings, and the new `InputAcceptedSound` string (empty by default) is played when a line of input is ended with Enter (issue #1585). Turned on in the stock `main.ini`; an existing system turns them on in SCFG->System->Toggle Options->Terminal Lightbar Sounds (issue #1515)
- Moving the mouse pointer onto a lightbar item, a command word of a mnemonic prompt, or the Yes or No of the Yes/No bar (`yesnobar.js`) selects it, where the terminal reports mouse movement (e.g. SyncTERM); clicking still chooses
- Lightbar menus can be turned off in `ctrl/modopts.ini`: `[menubar] lightbar = false` for all command shells, or `<shell code>_lightbar = false` for one (the menus then work as plain hot-key prompts)
- The Renegade Clone shell's menus (`text/menu/renegade/`) are lightbars too, with stars that twinkle at two corners of the title box and a title that bounces inside it; while a menu is displayed, the arrow keys move the highlight instead of changing the message or file area
- The Oblivion/2 Clone shell's menus (`text/menu/obv-2/`) are lightbars too, with stars that twinkle around the logo; commands listed in its menus that did nothing or something else (message menu `N`, `+`, `J` and `Z`, file menu `C`, `D` and `/D`, e-mail menu `F`) work again, the file menu's `S` can search descriptions again and its `!` shows the sysop menu, and `<` and `>` (or `[` and `]`) change the file library as well as the message group; new message menu commands: `F` finds text in messages and `L` lists messages
- On a terminal that can't move the cursor (`DUMB`), the lightbar menus are plain hot-key prompts
- A menu file displayed in place of one of those lists (e.g. `xtrn_sec`,
  `xtrn<n>`, `text_sec`) is a lightbar menu when it has `@BAR` items
- Find in those lists (area selection, `uselect.js`, `text_sec.js`,
  `xtrn_sec.js`): `F` or `/` prompts for a boolean search expression,
  then `N` and `P` find the next and previous match (issue #1345);
  until a search, `N` and `P` page the list like PgDn and PgUp
- In those lists, Backspace backs out like the quit key; in a
  single-column list (or lightbar menu file) so does Left arrow, and
  Right arrow chooses the selected item like Enter
- New: `scancfg.js`: the message scan configuration and new-scan
  pointer lists are now a loadable module (SCFG->System->Loadable
  Modules->Scan Config) with the same paging, navigation, Find and
  `modopts.ini` `[scancfg]` options (issue #1350). Set by the stock
  `main.ini`; an existing system keeps the built-in lists until its
  sysop sets it
- New: `listfiles.js`: a List Files loadable module (SCFG->System->
  Loadable Modules->List Files) that looks like the built-in file lister
  by default and is customizable without code changes: header and footer
  menu files per directory, per library or for all, an @-code template
  for each file's line, and options in `ctrl/modopts/listfiles.ini` (issue
  #1353). With batch flagging on an ANSI or PETSCII terminal, the listing
  is interactive: a lightbar that scrolls, PgUp/PgDn, Space or a
  double-click to tag files, and command keys that Left/Right/Enter
  select (`@BAR` items); `style = lightbar` lays it out like
  msglist.js, with a preview pane of the current file's information and
  key tips (Left/Right/Enter select one, `[Next]` first).
  What a file search found is highlighted in the descriptions.
  Move the settings of an existing `[listfiles]` section in `modopts.ini` to
  the new file: the section isn't read while that file exists
- New: `extfileinfo.js`: an Ext File Info loadable module (SCFG->System->
  Loadable Modules->Ext File Info) that shows a file's extended
  information as the built-in display does, with what a file search found
  highlighted in its descriptions (issue #1421). Set by the stock
  `main.ini`; an existing system keeps the built-in display until its
  sysop sets it
- More strings in stock modules route through `gettext()` for
  `ctrl/text.ini` `[JS]`-section customization
- Good Time Trivia gains a `useDoveNetSyncData` option that
  auto-finds the Dove-Net data sub-board (issue #1101)
- `chksetup.js` checks the DOVE-Net (VERT) QWK hub settings, reporting
  when HEADERS.DAT or VOTING.DAT isn't included, kludge lines are
  redundantly included, or Ctrl-A codes aren't left in
- `chksetup.js` warns when an FSEditor or SlyEdit message editor isn't
  configured to Record Terminal Width, so its messages lack the Columns
  header field used to re-word-wrap text for other terminal widths
- `chksetup.js` warns when a `ctrl/modopts/*.ini` file masks a section of
  `ctrl/modopts.ini`
- `delfiles.js` locks the file base during deletion to prevent
  FTP-upload contention
- `delfiles.js` treats a file already missing from disk as deleted and
  removes its file base entry, instead of aborting the whole run (and
  leaving every later file unpurged) on a stale entry
- Stock JS modules updated for SpiderMonkey 128 compatibility
  (in preparation for v3.30): `for each` replaced with
  `for...in`, E4X removed from `funclib.js`, top-level `const`
  changed to `var`. v3.22 itself still runs SpiderMonkey 1.8.5
- Door game-data downloads fall back to a Synchronet-hosted
  mirror when a game's own publisher can't be reached, so an
  installer no longer fails because a download site moved,
  renamed a release, or went away
- Every archive a door installer downloads is now verified
  against a checksum built into the installer, from either
  source: one that doesn't match is refused rather than
  installed. Affects the game-data fetchers for SyncDOOM,
  SyncDuke, SyncAlert, SyncDawn, SyncNES and the ScummVM-based
  doors, several of which previously checked nothing
- Web file index (`webfileindex.ssjs`): an archive's listing is
  stored with the file record and re-served instead of re-opening
  the archive on every view, and the viewer now covers ARC, ARJ and
  ZOO (via `lsar`, when installed) and self-extracting `.exe`
- `dns.js`: `resolve()`, `resolveIPv4()` and `resolveIPv6()` return the
  resolved addresses again when used in synchronous mode
- HatchIT (`hatchit.js`) now exits with a meaningful status (0 =
  success, 1 = error), so a script or timed event can tell
  whether a hatch worked. Previously every run — successful
  hatch, cancelled menu, or missing option — ended in an error
  and exit status 1
- HatchIT reports unrecognized and incomplete command-line
  options instead of crashing, and its `-replace` option now
  writes a usable TIC `Replaces` line: the hatched file's own
  name, or an explicit mask with the new `-replace=<mask>` form
  (it previously wrote the literal text `Replaces true`, which
  matched nothing)
- `login.js`: the "confirm your Internet e-mail address" prompt (shown
  when a user asks for their forgotten password to be e-mailed) now
  accepts a full-length address on any terminal width. Input was cut
  off at the end of the prompt's screen line (18 characters at 64
  columns, 34 at 80), so longer addresses were always rejected as
  incorrect
- Fix: Ham Radio License Test (`xtrn/hamtest`) questions that showed
  stray accented letters in place of quotes, apostrophes and spaces
  (Windows-1252 characters) now display as plain ASCII
- Stock JavaScript files are now all ASCII or valid UTF-8: the raw
  CP437 characters in DrugLord, Milliways Casino and two LORD IGMs are
  now escape sequences, with unchanged output (issue #1341)
- Fix: the logon list (`logon.jsonl`) records each logon's own time and
  logon number, instead of the time and system logon total when the
  logon module reached the list (after the logon screens), which could
  include later logons on other nodes
- `logon.js`: new `[logon]` options in `modopts.ini` let a Guest skip the
  name, e-mail, location and "Where did you hear about this BBS?" prompts by
  just hitting Enter (`guest_name_optional`, `guest_email_optional`,
  `guest_location_optional`, `guest_referral_optional`); `guest_skip_hint`
  sets the "(or Enter to skip)" text added to those prompts
- The auto-message (`automsg.js`, `logon.js`) is saved without its
  heading, with the author and date in `data/msgs/automsg.ini`, and the
  heading is drawn to fit the screen (or by a `text/menu/automsghdr`
  display file); new `logon.js` option `center_automsg_heading`
- The Message Scan Config and File List Config menus have new toggles
  (auto new-file scan, clear screen between messages, new and your scan
  at logon) with hints, and those settings leave the Default Settings
  menu unless its new `[user_settings]` `show_*` options are set
- The Synchronet (Novice) shell's (`novice.js`) main, reading, sending
  and file listing menus are boxed menus at 40 and 80 columns, with new
  commands: text search, auto-message, file listing configuration and the
  new-scan date/time
- A program's `[xtrn:<code>]` section of `modopts.ini` may set `music`
  (and `music_volume`): a sound file played while the program runs
- `nodelist.js`, `listfiles.js`, `mqtt_spy.js`, the logoff screen and
  the system list at logoff fit a 40-column terminal
- The `yesnobar` prompt wraps a long question under its first word and
  puts the Yes/No bar that won't fit after it below the question
- Fix: the system list displayed at logoff (`sbbslist-logoff.js`) kept
  going after the user answered No at a pause
- The HTML system list (`sbbslist.js html`) is now a searchable gallery of
  the systems' login screens, with filters, sorting, a full-size viewer and
  a layout for phones
- `allusers.js` has a new `/S<code>` edit rule that sets the command
  shell, e.g. `jsexec allusers.js "SHELL SIMPLE" /SNOVICE`
- Fix: `allusers.js` never matched or edited the last user record
- User Settings shows the Shell item only when the user has access to
  more than one command shell, unless `[user_settings]` `show_shell` is
  set in `modopts.ini`
- Fix: the IRC bot's `IDENT` and `PASS` commands rejected every spelling of
  a password that was stored with lowercase letters (issue #1594)
- Fix: the IRC bot's `IDENT` command, used in a channel, could blank another
  user's password; it no longer changes any password
- Fix: the IRC bot's `PASS` command let a user identified as someone else set
  the password of an account with a blank one (e.g. after `RESETPASS`)
- Fix: the IRC bot kept a nick identified after its user quit or changed
  nicks, so whoever used that nick next had the user's access
- Fix: a DCC chat request stopped the IRC bot; DCC chat now works

## JavaScript

- New `system.newuser_questions_optional` property: the new user questions
  (`UQ_*` bits) that may be left unanswered
- New `system.birthdate_precision` property (`"full"`, `"month"` or
  `"year"`) and `system.format_birthdate()` method;
  `system.check_birthdate()` accepts a partial birth date and an optional
  precision to require (#326)
- `user.birthmonth` and `user.birthday` are `undefined` when that part of
  the user's birth date is unknown, and `user.birthyear` when no birth date
  is set (#326)
- New `system.newuser_gender_options` property: the gender choices offered
  to users (e.g. `MFX`)
- New `system.random_password([length] [,user])` method: a password of the
  kind given to new users (with a `User` object, one that user could choose),
  or `null` if no password the system's password rules accept can be
  generated
- `system.new_user()` now sets the new user's chat handle to their alias
  (truncated to 8 characters), as a terminal sign-up does; it was left empty
- New `CON_PASSWORD_PEEK` flag for `console.status`: with `CON_PASSWORD`,
  `console.getstr()` shows the last character typed until the next key or a
  one-second pause
- New `bbs.check_name()` and `bbs.check_realname()` methods: like their
  `system` counterparts, but display why a name is rejected
- New global `bool_search(expression [,text] [,...])` function: the
  boolean search engine of the BBS's text searches (`AND`/`OR`/`NOT`,
  parentheses, phrases and quoted whole words); throws on a syntax error
- New global `file_islink(path)` and `file_realpath(path)` functions: detect a
  symbolic link (not followed) and resolve a path through all links to its
  canonical form (`null` if it does not exist)
- New **`SQLite` JavaScript class** — first-class SQLite bindings,
  available wherever Synchronet runs JavaScript (Terminal, Mail,
  and Web servers, Services, `jsexec`, `jsdoor`, and background
  JS threads). Supports parameterized queries (positional `?`
  and named `:name` placeholders), `run` / `query` / `exec` /
  `prepare` one-shots, streaming via `SQLiteStmt.step()`,
  transactions via `db.transaction(fn)`, typed-column access via
  `SQLiteValue`, table and record abstractions for schema-less
  use, WAL journal mode, configurable busy timeout, and
  foreign-key enforcement. See `exec/examples/sqlite_example.js`
  for a complete reference and the `exec/tests/sqlite/` test
  suite for usage patterns
- `MsgBase.get_all_msg_headers()` fix: `*_NULL` fields
  (`to_ext`, `from_ext`, `replyto`, `replyto_ext`,
  `replyto_list`, `to_list`, `cc_list`, `summary`, `tags`,
  `from_org`, ...) no longer return `undefined` when the same
  header object's first read of that field happened to be NULL
- Fix: `new CryptCert()` with a certificate that failed to import crashed
  the process (double free) when the object was garbage collected
- Fix: a successful `CryptCert.get_attribute_time()` call left the script
  hanging when it ended
- Windows: scripts using socket callbacks (`Socket.on()`,
  e.g. the IRC daemon) no longer stop accepting new connections
  once the process reaches 64 open sockets
- Non-blocking TLS `Socket`: `send()` no longer stalls the script
  for 5 seconds or more at a time when the peer is not reading;
  output the peer has not yet taken is sent on by the event loop
  (for sockets with a `read` callback)
- `Socket` log output (`debug` traces, TLS errors, listening-socket
  bind failures) now goes to the log of the server or program running
  the script (Mail, Web, Services, `jsexec`) instead of always the
  Terminal Server's
- `system.popen()` now works on Windows too (it previously
  required the calling process to have a console of its own)
- `system.username()` accepts an optional second argument,
  `empty_if_deleted`: when `true`, a deleted user's record returns an
  empty string instead of "DELETED USER" (#1500)
- `File.popen()` now works on Windows too, and its bidirectional
  (`'r+'`) mode — which glibc's `popen()` rejects — now works on
  Linux; `close()` waits for the command to exit
- Windows: `system.exec()` no longer flashes a console window
  onto the desktop when run from a server or `sbbsctrl.exe`
- Windows: `Socket.error_str` now reports the actual error for
  errors with a long description (e.g. a connection timeout),
  rather than "Error 122 getting error description"
- `Socket.connect()` with a callback: a failed resolve or connect
  now reaches the callback with `is_connected` false and `error` /
  `error_str` set, instead of appearing connected (the IRC daemon
  sent its server handshake into dead links to unreachable hubs)
- `Socket.connect()` with a callback no longer leaves the socket in
  nonblocking mode regardless of its `nonblocking` setting
- `Socket.connect()` with a callback no longer leaks a descriptor when
  the script ends with the connect still in progress
- Callbacks passed to `js.setTimeout()` / `setInterval()` /
  `setImmediate()` / `addEventListener()`, `Socket.on()` / `once()` /
  `connect()` and `console.on()` / `once()` are now GC-rooted and
  keep their closure scope; a closure capturing a variable crashed
  when invoked
- Windows: a script whose only pending events are timers (no
  sockets) no longer exits with "poll() returned with error 22"
- New methods: `FileBase.lock()` and `FileBase.unlock()` for
  maintenance scripts that want to keep external writers (e.g.
  the FTP server) out during a lengthy operation
- `new MsgBase(path, true)` / `new FileBase(path, true)` (the
  ad-hoc path-based form) now initializes status correctly for
  fresh file bases
- Fix crash in `savemsg` / `votemsg` for ad-hoc path-based
  MsgBases when the message addressed a real local user
- `system.get_telegram(0)` now returns `null` (was previously
  returning telegrams for user #1)
- `console.telnet_mode` is now read-only: a script that changed it could only
  corrupt the session's input and output (issue #1568)
- New `bbs.gateway` property: the type of system (Telnet, RLogin or raw
  TCP) that the user is connected to through the gateway, e.g. for a node
  listing module that runs from the gateway's Ctrl-] menu (issue #1568)
- A script can no longer change the `SS_SSH` and `SS_RLOGIN` flags of
  `bbs.sys_status`; the rest of an assigned value is used (issue #1568)
- `console.gotoxy()` validates its arguments more carefully and
  reports errors usefully (issue #1107)
- `conio.init()` now recognizes the mode names longer than six
  characters: `CURSES_IBM` and `CURSES_ASCII` were silently
  starting plain `CURSES` instead, and `CONIO_FULLSCREEN` and
  `SDL_FULLSCREEN` were rejected outright
- `html_encode()` now supports the Ctrl-AU and Ctrl-AV
  (sysop-defined high / low attribute) codes added in v3.21c,
  and ignores Ctrl-AE (iCE colors) sequences instead of breaking
  the encode
- TraceMonkey JIT is disabled by default — addresses
  intermittent crashes (issue #1143)
- New `js.terminate_on_disconnect` property (default `true`)
  controls auto-termination of a script when its client
  disconnects — in the Terminal, Web, and Services servers —
  decoupled from `js.auto_terminate` (which now governs only
  server shutdown/recycle). The Web and Services servers gained
  this disconnect check; a script that intentionally keeps working
  past disconnect (e.g. binkit) opts out with
  `js.terminate_on_disconnect=false`. Scripts/doors that
  previously set `js.auto_terminate=false` to survive a disconnect
  should now also clear this flag
- `jsexec` and `jsdoor` now ship with auto-generated object/API
  documentation; `jsexec`-only globals no longer leak into
  `jsobjs.html`
- `jsobjs.html` now gives every method argument's type and says
  which methods match their arguments by type instead of position
- Fixed `console.clearOn()` (removed only `once()` callbacks) and
  `console.once()` (failed when no `on()` callback was installed)
- Fixed the arguments of `bbs.login()` (`undefined` was taken as
  text, the password prompt was required), `conio.setfont()`,
  `console.editfile()`, `console.getstr()` and `console.printtail()`
- `File.iniGetAllObjects()` is much faster on a file with many
  sections — it no longer re-scans the whole file once per
  section (30x faster on a 4700-section `.ini`)
- New `strings` argument for `File.iniGetObject()` and
  `File.iniGetAllObjects()`: returns values exactly as written,
  without conversion to numbers or Booleans
- New `file_area.protocol_list[]` and `file_area.compressor_list[]`:
  the configured file transfer protocols and compressible file types
- `File.md5_base64` fix: was encoding 20 bytes instead of 16 (a
  28-character result with 4 bytes of uninitialized memory appended)
  since v3.19
- `File.position` fix: was limited to 32 bits, so a script could not
  seek beyond 4GB in a larger file
- New SHA-256 support: `sha256_calc()` global and `File.sha256_hex`
  / `File.sha256_base64` properties, matching the existing MD5 and
  SHA-1 equivalents (the `File` properties stream the file, so
  large archives are never held in memory)
- New `load("sha256.js")` library provides `sha256_of_file()`, and
  back-fills `File.sha256_hex` (via cryptlib) on pre-3.22 builds
- New `bbs.qwk_download()`, `bbs.qwk_upload()`, and
  `bbs.get_archive_formats()` methods
- New `bbs.batch_add_file()`, `bbs.view_file_info()`,
  `bbs.remove_file()` and `bbs.move_file()` methods, for one file in a
  directory; `bbs.expand_atcodes()` expands the `@FILE_*@` codes for a
  `FileBase` file object
- New optional last argument to `bbs.expand_atcodes()`, `measure`: when
  `true`, @-codes that act rather than print (e.g. `@CLS@`, `@PAUSE@`,
  `@EXEC:...@`) are skipped, returning only the text the string would print
- New `bbs.exec_mod()` method: run a loadable module by its `main.ini`
  `[module]` key, with optional arguments
- New `bbs.logon_number` property: the system logon number of the
  current logon (0 when the logon is not counted)
- New `console.upload_key`, `download_key`, `configure_key`, `select_key`,
  and `pointers_key` properties; all `console.*_key` properties now return
  an uppercase key
- New `console.putmsg_boxed(text [,style] [,padding] [,mode] [,alignment]
  [,text_alignment])`: display text in a box, as the `@BOX@` display-file
  code draws it; the box placed `LEFT`, `CENTER` or `RIGHT`, its text
  aligned `LEFT`, `CENTER`, `RIGHT` or `JUSTIFY`. Or pass the options as an
  object: `{style, full, padding, mode, align, text_align, head,
  head_align, head_ends, foot, foot_align, foot_ends}`, the head and foot
  being displayed in the top and bottom borders
- New `console.cmd_keys` property: a script declares its menu's command
  keys so `console.quit_key` (and `@QUITCHAR@`) avoid them
- `console.print()` now supports the `P_WORDWRAP` mode flag (start a word
  that won't fit on the current line on the next one), and
  `console.mnemonics()` prompts always word-wrap
- New `P_NOAPC` mode flag for `console.putmsg()` and friends: strip
  APC strings (terminal commands) from untrusted text; the message
  readers set it for message text
- Fix: `bbs.qwk_download()` and `bbs.qwk_upload()` work when called
  from outside the QWK section (a custom shell or module): they do the
  section's own per-user setup, and the download clears the node's
  temporary directory instead of leaving the packet's component files
  behind (issue #1260)
- Fix: `bbs.get_archive_formats()` throws on an allocation failure
  instead of returning a partial list (issue #1262)
- New `console.play_notes()` plays a tune as ANSI music on CTerm-based
  terminals (e.g. SyncTERM), as the `@PLAY:` @-code does
- `playtone.js` can play a `.ton` file, or notes on its command line, on the
  user's terminal as ANSI music, with its new `-r` option (the default is
  still the BBS computer's speaker)
- `playmidi.js` reads most MIDI files correctly (many played nothing) and, with
  its new `-r` option, plays them on the user's terminal: SyncTERM v2.0 plays
  the whole file, other CTerm-based terminals its melody, as ANSI music
- New `console.play_sound()`, `play_music()`, `cache_sound()`,
  `music_volume()`, `stop_music()` and `stop_sound()` methods: the
  terminal audio @-codes' features, for scripts
- New `console.bars`, `console.bar_attr`, `console.bar_hot_attr` and
  `console.bar_default` properties and `load/menubar.js` library:
  arrow-key navigation of a
  display file's lightbar (`@BAR`) items
- `@BAR:=<code>@` takes a lightbar item's command from an @-code (e.g.
  `@BAR:=QUITCHAR@`), for menus whose command keys are translatable
- New `MenuBar.item()` and `MenuBar.show()` (`load/menubar.js`) make a
  lightbar of items a script displays itself, and `MenuBar.getkeys()` reads a
  mnemonics prompt below it
- New `console.hints`, `console.hint_field`, `console.add_hint()` and
  `console.show_hint()`, a `hint` property of `console.bars` items, and a
  hint argument to `MenuBar.item()` (placed by `MenuBar.hint_align` and
  `hint_attr`), for lightbar hints
- New `console.box_styles`: the names of the `@BOX@` styles that `RANDOM`
  chooses from
- New `console.mouse_detected`: the terminal's reply at logon about mouse
  reporting support (`1` yes, `0` no, `-1` no reply)
- New `console.login_mouse`: set to `false` to not use the mouse until the
  user has logged in
- New `console.colors`: the number of colors the terminal was detected to
  support (`16`, `256` or `16777216`)
- New `console.palette`, `console.fade_in()`, `console.fade_out()` and
  `console.pulse()`: fade the screen or pulse a color by changing the
  terminal's palette, where it can be changed; `console.pulse()` without a
  color pulses the text that follows, as `@PULSE@` does (and
  `console.pulse("unused")` and `console.pulse("next")` as
  `@PULSE:UNUSED@` and `@PULSE:NEXT@` do)
- New `console.screen_colors`: which of the 16 colors are on the screen
  (a bit for each attribute color)
- New `console.key_clicked`: the last key read was put in the input by a
  mouse click on a hot-spot
- New `console.can_move`: the terminal can position the cursor (e.g. ANSI
  or PETSCII); the stock scripts that redraw in place check it, instead of
  the `USER_ANSI` and `USER_PETSCII` bits
- New `system.lightbar_sounds`: the sysop has turned on lightbar sounds
- New `console.get_hover()` and `KEY_HOVER` (`load/key_defs.js`): while
  any-event mouse tracking (`MOUSE_MODE_ANY`) is on, moving the pointer
  onto a hot-spot is input (`KEY_HOVER`), and `get_hover()` returns the
  hot-spot's command; `MenuBar.getkey()` and `getkeys()` select the item
  it is over
- `console.getstr()` with `K_LEFTEXIT` or `K_RIGHTEXIT` returns on Ctrl-R,
  setting the new `CON_REDRAW` flag in `console.status`, for the caller to
  redraw its lines
- `console.getstr()` has a new optional third number argument: the width of the
  input field. Input that's longer than that, or than the rest of the line
  without it, scrolls sideways within the field
- `console.getstr()` sets the new `CON_TAB` flag in `console.status` when Tab
  ended the input, rather than Enter, and with both `K_LEFTEXIT` and `K_TAB`,
  returns when Esc is hit, setting the new `CON_ESC` flag
- `bbs.login()` no longer prompts for a password supplied to it when the user
  name is unknown
- New `K_LIGHTBAR` mode for `console.getkey()` and `console.inkey()`:
  Left/Right/Enter select a command word of the last `console.mnemonics()`
  prompt; Tab acts as Right unless Ctrl-I is set in `console.ctrlkey_passthru`
  (in `console.getkeys()`, Tab first moves the focus from the caller's list to
  the command words; Left, Right and Tab then select among them)
- New `console.cterm_fork` property: the third component of a
  forked CTerm's (e.g. TERMinator's) version report, also written to the
  `BBSDEV.DRP` drop file; `console.cterm_version` still holds the
  CTerm version the fork was based on
- New `console.sixel`, `console.ppm`, `console.jxl` and `console.midi`
  properties: the terminal's Sixel, PPM and JPEG XL image support, as
  detected at logon, and MIDI playback, asked of SyncTERM the first time
  it's read; `cterm_lib.js` `supports_sixel()` and `supports_jpegxl()`
  use them
- New `system.qwk_pack()` and `system.qwk_unpack()` methods create or
  import a QWK/REP packet for a user (by number) or a QWKnet hub (by ID)
- `console.ansi()` renamed `console.attrstr()` (`ansi()` remains as an
  alias): it returns the sequence for the user's terminal type (e.g.
  PETSCII), not only ANSI
- `console.getnum()` gains an optional third `navkeys` argument: when
  `true`, an arrow, Home/End or PgUp/PgDn key hit before any digits is
  returned as a `KEY_*` string
- New `MsgBase` methods: `copy_msg()` and `move_msg()` between open
  bases, `save_msg_from_file()` (body read from a file),
  `get_msg_parts()` / `save_msg_part()` (a message's MIME parts, one
  saved to a file) and `purge()` (frees deleted messages of a base opened
  by path); `new MsgBase(path, true, true)` opens or creates an
  e-mail-type base by path
- `MsgBase.save_msg()` `rcpt_list` entries may carry their own `netattr`
- New `User.can_send_mail()` method (the terminal server's sending
  rules), `msg_area.fido_netmail_cost` / `inet_netmail_cost` and
  `system.max_trash_age` / `mailbox_quota` properties
- New `User.mailbox_full()` method (why new mail for the user is refused:
  `1` Maximum E-mail Messages Waiting, `2` the mailbox quota, `0` it is
  not) and `system.max_msgs_waiting` property
- New `User.mailbox_bytes()` method: the size of the user's mail as
  counted against the mailbox quota (issue #22)
- New `User.can_send_from_domain()` method and `system.inet_domain_list`
  property (the system's Internet address, then the additional domains)
- New `system.shell` and `system.shell_list` properties: the configured
  command shells (`code`, `name`, `ars`, `settings`) by internal code and
  in configuration order (issue #46)
- New read-only `server.max_inactivity` property: the server's idle
  limit in seconds (the terminal server's session limit; 0 for Services)
- Fix: `MsgBase.save_msg()` and `save_msg_from_file()` given a recipient
  list (`rcpt_list`) left no "sent you e-mail" short message for a local
  recipient and did not touch the FidoNet netmail semaphore, as saving to
  a single recipient does. Scripts that mail a list of recipients
  (`bulkmail.js`, `sendmail.js`, `listserver.js` among them) now leave
  each local recipient that short message: a bulk mailing to every user
  notifies every user
- Fix: a message's `id` (Message-ID) of 256 characters or more was read
  past its end; it is now returned in full (QWK packets and replies use a
  safely shortened copy)
- `MsgBase.save_msg()` now stores the header properties `mime_version`
  and `content_type` (previously ignored), unless its `field_list`
  already has `MIME-Version:` / `Content-Type:` lines
- Removed 26 obsolete constants from `exec/load/sbbsdefs.js`: the DOS-era
  `NM_*` node settings (`NM_ANSALARM`, `NM_WFCSCRN`, ...), the legacy
  `LEN_*` user.dat sizes (`LEN_COMP`, `LEN_OLDPASS`, `LEN_MODEM`,
  `LEN_FCDT`, `LEN_MAIN_CMD`, `LEN_SCAN_CMD`), `FILE_EXTDESC`,
  `FILE_ANON`, `CON_R_ECHOX`, `CON_L_ECHOX`, `XTRN_IO_INTS`, `EX_OUTR`
  and `EX_INR`, plus `NODE_LAST_STATUS` from `nodedefs.js`. No stock
  script used them; a third-party script that does must define its own
- Fix: a script that recursed through native code (e.g. a script that
  `load()`s itself, or a sort comparator that sorts) crashed the server
  or `jsexec` with a stack overflow; it now gets an `InternalError: too
  much recursion` exception, like ordinary recursion
- Fix: `console.mouse_mode` always read 0 (as did the mouse mode in the
  node's `terminal.ini` and MQTT `terminal` topic); it now returns the
  terminal's mouse reporting mode
- `word_wrap()` takes a new last argument: the number of columns to indent
  each paragraph's continued lines
- Fix: `new ConnectedSocket()` or `new ListeningSocket()` with `undefined`
  or `null` for its options object crashed; that now means no options
- Fix: `word_wrap()` with a line length of 0 or less (or `null`) never
  returned, using memory without limit; it now wraps at 79 columns
- Fix: an optional argument passed as `undefined` or `null` now means the
  argument was left out (as `console.term_supports()` already does) in
  many methods and functions of `console`, `bbs`, `Socket`, `File`,
  `COM`, `uifc`, `js`, SQLite and the global functions. Before, it often
  became 0, `NaN` or the string "undefined", e.g. `console.clear(null)`
  set black on black, `bbs.logoff(undefined)` hung up without asking and
  `js.setInterval(f, null)` fired constantly
- Fix: `console.newline()`, `backspace()` and `linefeed()` with a negative
  count looped about 4 billion times
- Fix: `Socket.recvfrom(true, 8)` overflowed a 4-byte buffer

## JSexec

- New `-T` option prefixes each log and status message with the date
  and time (to the millisecond)
- Can now forward its log messages to a remote syslog server over UDP
  (`SyslogHost` and related keys in `jsexec.ini`, global or per module,
  e.g. `[ircd]`)
- Restored the "SBBSCTRL environment variable missing" startup
  warning
- Fix `SBBSCTRL` environment clobber when running large
  `addfiles.js` invocations
- Unread input (e.g. a terminal's replies to queries in a script's output)
  is discarded at exit instead of being read by the shell as typed
  (issue #1461)

## chksmb / fixsmb / smbutil

- Fix: `smbutil r` (read messages) with its input redirected (a script,
  a cron job, no terminal) spun forever reprinting its prompt; it now
  stops at end of input (issue #1256)
- Fix: `smbutil L` (lock message base) left no lock file behind, so
  the base was never actually locked (regression from v3.21e)
- Small (1-2 record) `.sid` / `.shd` index-vs-status divergences
  are now auto-repaired when adding messages, instead of
  hard-failing with `SMB_ERR_FILE_LEN` (-206) and producing a
  silent mail outage. Larger mismatches still fail safely; use
  `fixsmb` to repair them
- `smbutil` no longer leaks memory or leaves the message base
  locked on Ctrl-C/break abort
- `smbutil p` (pack) is now error-safe. A message whose data cannot
  be read is logged with its message number and skipped; previously
  the pack aborted silently at that point, leaving the message base
  with no `.shd` file at all. Any failure after the original files
  are moved aside now restores them, and the packed replacements are
  written and verified before they replace the originals
- `smbutil p` no longer discards messages larger than 16MB. That
  limit was arbitrary and the message was dropped from the base
  rather than merely left uncompacted; the bound is now the message
  base format's own, so a message carrying a large attachment
  survives a pack. MIME attachments are stored base64-encoded, so
  the old limit discarded attachments larger than about 12MB
- Message data blocks are now reference-counted over the message's
  whole data, matching how they are allocated. Previously the block a
  signature (message tail) spilled into was never freed on delete,
  and after `fixsmb` or `smbutil p`, deleting a message could free
  blocks still in use, which a new message could then overwrite.
  `chksmb` now reports such blocks as "Misallocated Active Data
  Blocks", which `fixsmb` repairs; check self-packing bases (the mail
  base in particular) with `chksmb` after upgrading (issue #1253)
- `chksmb` now reports data blocks whose reference count does not
  match the messages using them ("Data Block Reference Mismatches"):
  blocks shared by two messages (one overwrote the other) and blocks
  allocated to no message (leaked space)

## node

- New `wait` action waits until the given nodes (default: all) are not
  in use, a caller at the logon prompt included, e.g. before stopping
  the BBS from a script: `node wait 1-4`
- Node numbers may be given as ranges (e.g. `node list 11-15`); an
  invalid node number or range is now reported instead of misread

## sexyz (X/Y/ZMODEM file transfer)

- Much faster ZMODEM streaming sends. The send path now buffers
  its output instead of feeding the transmit ring one byte at a
  time, roughly a 10x throughput increase on fast/local links
  (and far less CPU) with no change to slower/real-world links,
  where the connection speed dominates either way. Windowed
  (`-w`) and segmented (`-s`) sends are unchanged
- New `-F` option (or `Reasons=true` in the `[DSZLOG]` section of
  `sexyz.ini`): adds the reason for a failed transfer to its DSZLOG entry,
  e.g. `E:canceled` (issue #1638). The new stock `ctrl/sexyz.ini` enables
  it: if you have your own `sexyz.ini` in `exec`, add the setting to that
- `sexyz.ini` can now be in the `ctrl` directory (`SBBSCTRL`). One in the
  executable's directory is used instead, if there is one. On a *nix install
  with sexyz in e.g. `exec/linux-x64/`, move your `exec/sexyz.ini` to `ctrl`
- Fixed a hang on windowed (`-w`) ZMODEM sends of files larger
  than 2 GB — the transmit-window and ACK positions were signed
  32-bit and went negative past 2 GB (issue #1196). Validated to
  2.36 GB; 4 GB remains a hard ZMODEM protocol limit
- Fixed a crash (divide-by-zero) at the start of any send where
  the transmit window is smaller than four times the block size,
  e.g. `-8 -w8192` or a comparable `MaxWindowSize` in
  `sexyz.ini` (issue #1197)
- `-w` (transmit window) now reduces the block size to a quarter of
  the window when needed, the way `lsz`/`sz` do, so a window at or
  below the block size no longer stalls the transfer (issue #1197)
- Fixed: windowed (`-w` or `MaxWindowSize`) ZMODEM sends paused for up
  to a second after each window of data on links with enough latency
  to fill the window, and could hang after a transmission error
- The progress display of a windowed ZMODEM send now counts the bytes
  the receiver has acknowledged, not those sent, so its speed and time
  remaining are realistic; the time remaining of a resumed transfer is
  no longer overestimated
- The time remaining shown between files of a batch send is now based
  on the speed of the whole batch, not only that of the last file
- Fixed: ZMODEM sends over slow links could time out at the end of
  the file and resend data, or fail, while the receiver was still
  catching up
- Fixed: ZMODEM sends of empty files failed, as did any send whose
  end-of-file (ZEOF) frame was lost in transmission
- ZMODEM send-path speedups (table-driven byte classification,
  slicing-by-4 CRC-32, buffered whole-file CRC), shared with
  SyncTERM's built-in transfers
- Much faster ZMODEM receives. The receive path now takes whole
  runs of unescaped bytes at a time instead of one byte per call,
  roughly 4x the throughput at a quarter of the CPU on fast/local
  links. As with sends, slower/real-world links are unchanged —
  the connection speed dominates
- The shared ZMODEM engine's own receive path is faster for every
  caller, including SyncTERM's built-in transfers, whether or not
  the caller adopts the new bulk-receive path
- Fixed: a ZMODEM receive aborted after the tenth error in a file
  however cleanly each one was recovered, since the error count
  was never reset on progress. Any link with a non-zero error
  rate therefore had a file size beyond which a receive could not
  succeed. The count now resets whenever the transfer advances,
  so only repeated failures at the same position exhaust it
- New: the ZMODEM file-management option sent with each file can
  now be selected, telling the receiver what to do when the file
  already exists at its end — `SendManagement` in `sexyz.ini`
  (`crc`, the default, or `clobber`, `protect`, `newer`), or the
  `-y`, `-p` and `-n` command-line options. `-y` keeps its
  existing meaning when receiving (overwrite a file here) and
  gains the matching one when sending (tell the receiver to
  overwrite its own), as in `lsz`/`lrz`
- Fixed: ZMODEM control-character escaping (`EscapeCtrlChars`, and
  the new `-e`) did not work in either direction. Sending, control
  characters were escaped but carriage returns were not, so a
  receiver that had asked for escaping discarded them as line
  noise and no file could be transferred at all. Receiving, the
  CR/LF ending each hex header was itself discarded, so the
  transfer's data arrived but the session could not be closed and
  ended in a 100-second timeout. Both are long-standing. Escaped
  transfers now interoperate with `lrzsz` in both directions, and
  put the same bytes on the wire it does
- Removed: the `Escape8thBit` key in `sexyz.ini`, and with it any
  advertisement of ZMODEM's ESC8 option. It asked a remote sender to
  escape every byte with the high bit set, which sexyz could not then
  decode — so setting it broke transfers with any sender that honored
  the request, and did nothing with any that did not. It had never
  worked in either direction since being added in 2005. There is also
  no encoding to implement: the ZMODEM specification names ESC8 once
  and never says how such a byte is escaped, and the two programs that
  do implement it disagree — Omen's DSZ prefixes with 0x0E and clears
  bit 7, zmtx/zmrx 2.04 sends ZDLE and the byte XOR 0x40 (issue #1229)
- New: `-e` requests ZMODEM control-character escaping, the
  command-line equivalent of `sexyz.ini`'s `EscapeCtrlChars`, for
  links that do not pass control characters intact. It applies
  when receiving; when sending, the receiver's own request
  governs
- Fixed: a YMODEM-G or XMODEM-G receive now falls back to
  (non-streaming) CRC mode when the sender does not answer the
  request for G, as DSZ does, instead of failing the upload. An
  XMODEM-G receive also no longer gives up after 3 seconds when
  the sender is slow to start (issue #1232)
- Fixed: a ZMODEM receive treated the sender's optional ZSINIT
  frame (sent by `lsz -e` and DSZ `sz -e`) as an error, logging a
  warning and repeating its ZRINIT. It is now accepted as Forsberg's
  `rz` and lrzsz's `lrz` accept it, including the sender's request
  for control-character escaping. Shared with SyncTERM's built-in
  transfers (issue #1230)
- File sizes are logged the same way in every message, as an estimate and
  the exact byte count (e.g. `3.3M (3,456,789) bytes`), instead of a mix of
  rounded-down kilobytes ("0 KB" for a small file) and raw byte counts
- Fixed: receiving into a directory named without a trailing slash (e.g.
  `sexyz rz /tmp/in`) saved files with the directory name prefixed to their
  names (`/tmp/infoo.zip`)
- Fixed: when a ZMODEM receiver (e.g. SyncTERM) skipped the last or only
  file sent, an unneeded abort header was sent as the session ended, and
  the caller saw it as stray text (`**B0700000000...`)

## SFTP Server

The Synchronet SFTP server now advertises several extensions
that SFTP clients (notably SyncTERM) can use for a richer
filebase browsing experience:

- `pubdir@syncterm.net` — advertises `/files` as the public
  filebase root, so clients land there by default
- `sha1s@syncterm.net` / `md5s@syncterm.net` — per-file digest
  carried as a file-attribute extension, enabling hash-verified
  compare instead of size+mtime
- `descs@syncterm.net` — on-demand query that returns a file's
  extended description from the filebase

## MQTT Broker

Synchronet can now run its own internal MQTT 5.0 broker, with
no libmosquitto dependency. With the broker enabled, all
servers can publish and subscribe via direct in-process calls —
no TCP, no separate broker daemon.

- In multi-host BBS setups, only the host whose name matches
  `broker_addr` actually starts the broker; the rest connect
  to it as TCP clients
- External clients (qtmonitor, jsexec, `mqtt_pub.js`,
  `mqtt_sub.js`) connect using TLS-PSK (with the sysop user
  list as the PSK table), plain TLS, cert, or mTLS
- `$SYS/broker/version`, `$SYS/broker/log/<level>`, retained-
  message expiry, will messages, session resume, keep-alive
  timeout, and QoS 0/1/2 are all supported
- The stock JS broker (`broker.js`) had several wire-protocol
  fixes (PUBLISH framing, subscription-ID handling for
  forwarded messages, subscriber registration for existing
  topics) and memory-leak fixes
- New `broker.js` service scripts for systemd, FreeBSD rc.d,
  and Linux init.d (broker starts before sbbs)

## qtmonitor

A new Qt6 native GUI monitor app at `src/sbbs3/qtmonitor`,
intended as a cross-platform (Linux/macOS/Windows) replacement
for the Windows-only Borland `sbbsctrl.exe`. Connects to the
BBS over MQTT 5.0 (TLS-PSK, TLS+CA, or mTLS).

| Pane               | What it shows                                |
|--------------------|----------------------------------------------|
| Per-server logs    | Per-level filter, incremental text filter    |
| Nodes              | Status with verbose descriptions, Set Status |
| Clients            | Connected clients (from retained topics)     |
| Failed Logins      | Per-IP and per-server clear controls         |
| Max Concurrent     | Color-coded strike counts                    |
| Statistics         | From `mqtt_stats.js` retained topics         |
| Activity           | Login/post/exec/upload/page/error feed       |
| Broker             | `$SYS/broker/#` subscription                 |

- Server control (recycle / pause / resume / clear) per server,
  per host, or across all hosts; force timed event; force
  network callout
- Multi-host auto-discovery from MQTT topics, with host-selector
  dropdown
- Sysop-page alert via taskbar flash and beep
- Configurable max log lines per pane (default 2M),
  configurable publish QoS, dark/light theme toggle with live
  recolor
- Persistent window and layout settings
- Auto-builds the Qt MQTT module from source when not packaged
  by the distro

## Synchronet Control Panel (sbbsctrl.exe) for Windows

- New "Log to Disk" option for the Terminal and Web servers —
  daily `TS<mmddyy>.LOG` / `WS<mmddyy>.LOG` files in
  `data/logs/` (issue #1108). Default off on the two new
  servers, so existing installs don't silently start writing
  additional log files after upgrade
- Disk-log files are now flushed after each line, so log
  tailing tools see output without waiting for sbbsctrl to exit
  or the date to roll over (issue #1146)
- The shutdown-summary log line ("#### thread terminated, NN
  clients served") is now captured in the disk logs
  (issue #1146)
- BBS → View → Today's / Yesterday's / Another Day's Log
  restored to the consolidated user-session daily log (no
  prefix); the new Terminal → View submenu uses the `ts`
  prefix for the per-server log
- Restored the "SBBSCTRL environment variable missing" startup
  warning
- Server configuration dialogs now cover settings that were only
  in SCFG: rate limits, reverse proxy, Terminal Server inactivity
  limits, PETSCII ports, event logging and default terminal size,
  Mail DKIM signing and MX relay hosts, Web file base, HTTPS-only,
  keep-alive limits and a single access log for all virtual hosts,
  FTP upload size limits, login requirements (per server and in
  Properties → Security), and
  (Properties → Network) the outgoing IPv4 address, bind retries
  and syslog forwarding (issue #1458)
- Host-specific semaphore files (`ctrl/shutdown.<host>`,
  `ctrl/recycle.<host>.ctrl`, etc.) are now honored; previously only
  the plain names worked, signaling every sbbsctrl sharing that
  `ctrl` directory (issue #1482)
- Fix: after OK'ing File->Properties, the semaphore file check ran
  every few milliseconds instead of every few seconds

## Synchronet Virtual DOS Modem (svdm.exe) for Windows

- v0.7: no longer consumes a full CPU core while waiting for a call or
  connected (issue #1176); `SocketSelectTimeout` now defaults to 1 (ms),
  set it to 0 to restore the previous spin-wait while online
- v0.8: `Hunt=true` in `svdm.ini` lets multiple nodes (one `svdm` process
  each) share one listening TCP port: incoming calls roll over to an idle
  node, callers get the `BusyNotice` when none is free, and the port survives
  the exit of the process that bound it (issue #1175)
- `ATZ` no longer adopts another node's number from a `Node=` key in a shared
  `svdm.ini` (its responses went to that node's mailslot)
- A caller reaching an off-hook node (e.g. during a local logon) now gets the
  `BusyNotice` and is disconnected instead of being held on a silent
  connection that never rings
- A new incoming call rings immediately; it used to wait out the remainder of
  the 6-second ring interval left over from the previous call
