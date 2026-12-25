# Synchronet FTS-0001/EMSI mailer

`fts1mailer.js` accepts raw TCP connections as a Synchronet JavaScript
service and makes one outbound call per `jsexec -a` invocation. It supports
EMSI with raw ifcico or SEAlink, YooHoo with SEAlink, and classic FTS-0001
with XMODEM and MODEM7. Both ends must use a compatible mailer protocol.
A BinkP listener uses a different protocol.

All changes to an existing installation are opt-in. For a public FidoNet
node, also follow the [Policy 4.07 checklist](#fidonet-policy-407-checklist).

## Interactive setup

**Keep an up-to-date nodelist for each FTN.** BinkIT needs that network's
list for calling restrictions and every fallback method, including raw IFC,
binary Telnet (ITN), IMI email and modem calls. Incoming IMI also checks
the sender against a nodelist. Ordinary configured BinkP links can operate
without one. If a network has no maintained list, leave fallback off.

Run `jsexec init-fidonet.js` for normal network setup. You can also pass a
zone number, for example `jsexec init-fidonet.js 885`, or select a listed
network in `ftn-setup.js` from the BBS. After saving `sbbsecho.ini` and
the BinkIT installation prompt, every network offers advanced mailer
setup. The default is No. The final save prompt covers only the advanced
settings. Earlier changes to the base network configuration are separate.

For an existing link, run `jsexec init-fidonet.js -mailer 1:999/2` with
your hub's address. Omit the address to be prompted. Include the FTN
domain if the zone has no mapping in `sbbsecho.ini`, for example
`jsexec init-fidonet.js -mailer 885:123/2@bbsdev`. Setup prefers a local
address in the hub's zone, then another address in the same FTN. It skips
registration, downloads, messages and automatic recycling. Recycle
affected servers after saving.

For the example above, configure `[domain:bbsdev]` with `Zones=885` and
its own `NodeList` file. The suggested path is
`../fido/nodelist/bbsdev/NODELIST`. Use the area tag and filename patterns
supplied by that network's hub. You can prepare the feed before the first
list arrives. Check the age shown by setup against the latest published
edition before relying on it. A configured path alone does not establish
freshness. Stale lists normally trigger a warning. Step T can also block
modem calls on stale lists.

* Select a maintained, uncompressed nodelist. If your hub distributes
  updates via a TIC file area, configure TickIT for full archives (the
  default) or [incremental NODEDIFF updates](#incremental-nodediff-updates).
  Enter the subscribed area tag, incoming filename pattern, uncompressed
  filename pattern and archive directory. The wizard adds a missing TICKIT event
  and leaves existing handlers intact. New feeds require the selected
  hub's From address and secure inbound. Confirm your TIC password,
  subscription and archive unpacker separately. Monitor the event log
  and list date before enabling dialing.
* If the selected hub lists `MN`, it cannot automatically process compressed
  mail. The wizard offers to change a configured archiver to `Archive=None`
  for that link. Decline to keep an existing agreement. An omitted archive
  already means uncompressed packets. BinkP stream compression is independent.
* For FidoNet zones 1 through 4, check the suggested UTC period against
  the coordinator's schedule. A local `MailOnlyUTC` schedule affects the
  whole mailer. For destinations on other FTNs, BinkIT uses advertised
  availability flags such as `CM`, `ICM` or explicit calling periods.
  The nodelist calling checks,
  Internet fallback and modem permissions apply to the selected hub.
  The modem transport and dial command are shared. When creating a
  `[Modem]` section, the wizard copies both high-cost deny lists from
  `ctrl/fts1.ini.example` even if you skip step T. If that file is
  missing, the wizard warns you and has no defaults to copy. It
  preserves existing modem settings unless you edit them.
* Choose the raw service port and explicitly enable the listener if
  desired. Unknown delivery is a separate choice. New FTS peer entries
  use a separate password and disable file requests. The wizard does
  not change BinkP encryption requirements. It can configure BinkIT to
  use the SEXPOTS callout ports. Choose step S for the other end of
  the connection.

The optional steps prompt accepts multiple letters. Press Enter to skip
them. For example, enter `REPTSN` to visit every step. R, E and T
require a configured nodelist path. Check the proposed settings before
confirming the save. Back up your configuration before running the wizard.
It updates files individually, so an I/O failure can leave earlier changes
in place.

* **R** offers nodelist checks and IFC / binary Telnet fallback as
  defaults across all nodelisted domains. Per-link overrides take
  precedence. This leaves routing agreements and paid calling unchanged.
* **E** sets up [IMI email](#outbound-internet-mail) globally or just
  for the selected link. Incoming SMTP is a separate choice. If enabled,
  saving reserves the dedicated local name in `text/name.can` and adds
  the address handler to `ctrl/mailproc.ini`. Use an unused mailbox
  on a domain your server already receives. The wizard stops on
  conflicting recipients and custom IMI handlers. Check the server's
  SMTP setup and size limits separately. A bare IEM never selects IMI.
* **P** offers BinkP PLZ and CRC, transit PING reports and strict TickIT
  validation. FidoNet setup also offers inbound netmail verification and
  remote zone mail-hour overrides. These are system-wide choices. Check
  legacy links before requiring every TIC field.
* **T** sets the stale-list warning threshold, optional stale-list modem
  inhibition, country filters and a daily call budget. Press Enter to
  keep a displayed list or enter `-` to clear it.
  For VoIP.ms, store the dedicated API password
  separately in the protected `[VoIPms]` section of `ctrl/fts1.ini`.
  The wizard makes no rate queries or calls.
* **S** updates an existing `sexpots.ini` or `sexpots.host.ini` for the
  selected line. Configure the physical modem or SIP account separately.
  Choose the SEXPOTS transport in the earlier modem step to offer matching
  loopback callout ports. Answering is independent. Set the JSexec path,
  choose the detection time and review public reception. Restart SEXPOTS
  with the correct `SBBSCTRL`. Only use the answer hook on a nodelisted
  FTN line. Normal Telnet, SSH and RLogin access stays unchanged.
* **N** customizes the proposed nodelist entry after saving. Choose the
  public host, forwarded TCP ports, whether to publish a tested incoming
  modem line, your actual availability and public name and location. These
  answers affect only the draft. They never change the listener or send
  a message to the coordinator.

Review the final checklist and test delivery after the recycle. Use the
manual settings below to add other links or adjust an existing setup.

### Proposed nodelist entry

The initializer reports suggested flags and, for an assigned member node
with sufficient details, a draft entry. For example, an always available
system accepting standard BinkP and public raw IFC on TCP 60000 might use

    ,42,Example_BBS,Example_City,Alex_Sysop,-Unpublished-,300,CM,INA:mail.example.org,IBN,IFC:60000

The leading comma is intentional. The coordinator supplies the net context.
Temporary addresses, points and coordinator addresses get flags only.
The automatic draft uses the system Internet address and configured ports.
It recognizes enabled BinkIT and raw FTS listeners, with public delivery
enabled for IFC, and the dedicated incoming IMI handler. The draft omits
IMI if the selected FTN's list is missing, unreadable or empty. It also
omits IMI if the estimated edition date is unknown, in the future or
older than the configured age limit. It never infers
continuous availability, a public telephone number or an ITN mailer from
a BBS Telnet listener. Confirm reachability from another system, particularly
when using forwarding or custom services. Give the corrected entry to
your coordinator.

## Full nodelist updates

For a full FTS-5000 feed, enable `"verify":true` in the TickIT nodelist
handler's JSON argument. The wizard enables it for new full feeds. TickIT
checks the edition header, CRC and parsed entries before replacing the
installed list through a neighboring `.new` file. Source-restricted feeds
with a recognizable header also get CRC checks. Use explicit verification
to reject a missing or malformed header. Existing headerless custom lists
can still be installed without that option.

For full verified lists and differences, TickIT rejects older editions.
It compares the issue year and day when both headers include years.
Otherwise it assumes the nearest edition across the year boundary. Check
the edition manually when recovering after more than six months.

## Incremental NODEDIFF updates

Use this option when your hub sends changes between editions. Start with
the exact full nodelist for that feed. For example, set `NodeList` in
`[domain:fidonet]` of `ctrl/sbbsecho.ini` to `../fido/nodelist/NODELIST`
and put the uncompressed file there. A daily list and a weekly list
may have different contents even on the same date.

Choose incremental updates in the wizard or add the following area to
`ctrl/tickit.ini`. Substitute the subscribed tag and hub address. Create
the archive directory separately from the active list. For example, Zone 1
advertises weekly ZIP files in `DIFFZIP` and ARC files in `NODEDIFF`.
Confirm the tag and compression format with your hub.

    [DIFFZIP]
    Path=../fido/nodelist/archive/
    Handler=tickit/nodelist_handler.js
    HandlerArg={"domain":"fidonet","source":"1:999/2","nodediff":true,"match":"NODEDIFF.Z*","nlmatch":"NODEDIFF.???"}

* TickIT requires the configured `source` to match the TIC `From` address
  and the payload to arrive in separate secure inbound. Check `TicFilePwd`
  for the hub. The nodelist CRC detects damage and cannot authenticate a feed.
* `match` selects the incoming file. `nlmatch` selects a plain difference
  file or exactly one file inside an archive. Check the SBBSecho unpacker
  for the archive format. TickIT keeps the original payload for normal
  storage and forwarding.
* The processor matches the previous edition's header, checks the base
  CRC, then applies add, copy and delete commands in order. Each count must be 1 through 32767. It checks the
  new CRC and parses the resulting list before replacing `NodeList`.
  Keep the list directory writable. A neighboring `.new` file protects
  an update in progress.
* Check the TICKIT event log for `Applied NODEDIFF` and verify the edition.
  A missing or mismatched base, an invalid edit or a failed CRC leaves the
  current list in place. Differences must arrive in sequence. If you miss
  one, obtain a current full list from the same feed before resuming.
  Disable automatic dialing while the list is stale.

## Configure SBBSecho

1. Configure your FTN addresses in SCFG. Enable `BinkleyStyleOutbound` in
   `ctrl/sbbsecho.ini` and check the inbound, secure inbound and outbound
   directories. Use separate inbound directories for known and unknown peers.
2. Copy [ctrl/fts1.ini.example](../ctrl/fts1.ini.example) to `ctrl/fts1.ini`. Replace the example
   addresses, host and password. You can omit `Addresses` to advertise the
   addresses from SCFG. Add one `[node:zone:net/node.point@domain]` section
   per peer. The point and domain are optional. Set `Host` for callouts.
   `Password` is a case-insensitive session password of 1 to 8 printable
   ASCII characters without spaces. It travels in clear text.
3. Run the probe and check the reported paths and primary zone.

       jsexec fts1mailer.js -P

4. To accept raw TCP calls, find `[FTS1-Mailer]` in [ctrl/services.ini](../ctrl/services.ini).
   If upgrading an older installation, copy that section into your existing
   file. Check the interface and port, set `Enabled=true`, and recycle
   Synchronet Services. Use a trusted network or a protected tunnel.
5. To call a configured peer, run the command below manually or from a
   timed event. Use `-c filename` to select another mailer configuration.

       jsexec fts1mailer.js -a 1:999/2@fidonet

The command prints a JSON session summary on success and exits nonzero on
failure. An address without a domain can select a unique qualified entry.
Unknown callers are refused by default. `AllowUnknown=true` permits delivery
to nonsecure inbound only. Unknown peers never pick up queued mail.
`AllowUnknownFreq` and the per-node `AllowFreq` govern file requests.

Use `Protocol=auto` for EMSI with YooHoo fallback, or explicitly select
`emsi`, `yoohoo` or `fts1`. Classic FTS-0001 sends a packet before the
answering peer identifies itself. For this reason, calling a classic-only
peer requires explicit `Protocol=fts1`. Configure
the same SBBSecho `PacketPwd` at both ends. If unset, the mailer uses the
session password in a separate greeting packet. EMSI and YooHoo leave
SBBSecho's packet passwords independent of the session password.

In FTS-0001 session mode the receiver identifies the peer from the first
packet. A Type-2.2 (FSC-0045) header supplies the point and up to eight
bytes of domain name. This lets two peers with identical numeric addresses
use separate domain-qualified node entries. Type-2, Type-2+ and Type-2.2
packets with no origin domain use the existing numeric lookup rules.
The mailer sends queued packets unchanged. When it generates an empty
greeting, both the caller and the answering system use their own
`PacketType` setting for the peer in `sbbsecho.ini`. The answering system
only sends a return packet when it has traffic for pickup. It does not
mirror the caller's packet type.

Set `PacketType` to `2`, `2e`, `2+` or `2.2` in EchoCfg or the node section.
For example, to send a domain-qualified greeting to a peer, use

    [node:1:999/2@fidonet]
    PacketType = 2.2

Generated greetings use the root `DefaultPacketType` when the node has
no setting, then the original Type-2+ format if neither is set. Type-2
cannot represent points. Type-2.2 uses explicit address domains or the
configured zone mappings. Each domain must fit in eight bytes.

An explicit classic call sends the CR/space wakeup, waits for a sign-on
and quiet line, then repeats TSYNC at two-second intervals until the peer
polls for XMODEM. Allow several seconds for this exchange in the SEXPOTS
answer window. After the first packet the caller uses MODEM7 filenames
and checksummed TeLink headers. Two negative header replies select plain
XMODEM. Without the header the receiver cannot distinguish final SUB
padding from file data.

## Incoming raw TCP and modem calls

The `[FTS1-Mailer]` service is disabled by default. When enabled, it uses
TCP port 60179 and inherits the Services interface from `sbbs.ini`.
Override `Interface` or `Port` in the service section as needed. Advertise
`INA:mail.example.org,IFC:60000` if you choose 60000. Raw TCP describes
the connection. The mailers can negotiate the ifcico `TCP` transfer
protocol over EMSI on that connection, or select a supported legacy
protocol. A single listener handles these choices. Configure the service
independently of BinkP and the interactive Telnet server.

For a shared telephone line, add this optional section to `sexpots.ini`.

    [Answer]
    Enabled = true
    Program = /path/to/jsexec
    Script = fts1answer.js
    Timeout = 20

Use the absolute JSexec path and set `SBBSCTRL` in the SEXPOTS environment.
SEXPOTS keeps ownership of the modem. The script sends the EMSI greeting
before the BBS banner and accepts EMSI, YooHoo or TSYNC. Serial EMSI
negotiates SEAlink. The same mailer configuration, authentication and
SBBSecho queues apply to both listeners. The raw TCP service is optional
when receiving only modem calls.

Ordinary input returns to the SEXPOTS prompt or BBS with typeahead intact.
Silent callers wait for `[Mailer] AnswerTimeout` (8 seconds by default).
Keep the SEXPOTS decision timeout longer than this interval. Setting
`Enabled=false` restores the usual BBS-only path. No terminal server Answer or
Login module is required. See [SEXPOTS configuration](sexpots.txt)
for the script interface. To share the line with BinkIT, use the
[SEXPOTS callout interface](#sharing-a-sexpots-line). Direct serial
dialing needs a separate device from an active SEXPOTS listener.

## BinkP transfer options

When a BinkP peer requests `OPT NR` (FTS-1028), Synchronet acknowledges
the option once. For subsequent files it offers offset `-1` and waits
for the peer to request a starting offset, acknowledge an existing file
or defer delivery. Ordinary sessions keep their existing transfer mode.
BinkIT still skips conflicting inbound files. A custom BinkP receiver
can accept a matching partial file to resume at its current length.

Two independent options in `[BinkP]` of `ctrl/sbbsecho.ini` default to off.

* `PLZ=true` offers FTS-1029 zlib compression. When both peers advertise
  PLZ, BinkIT uses data frames up to 16,383 bytes and compresses a frame
  only when that saves space. A GET with NZ disables compression. The GZ
  and BZ2 file options advertised by some binkd builds use a different
  protocol and do not activate PLZ.
* `CRC=true` offers FTS-1030 file checksums. BinkIT includes the whole
  file's CRC-32 in offers to CRC peers. An incoming checksum mismatch
  triggers M_SKIP before import or acknowledgment. Offers without
  checksums still work. Checksums detect damage and do not authenticate
  a sender.

## BinkIT outbound fallback

BinkIT uses the uncompressed nodelist configured for the destination domain.
Point `NodeList` at the file your nodelist updater maintains. For example,
merge these settings into the corresponding sections in `ctrl/sbbsecho.ini`.

    [domain:fidonet]
    Zones = 1,2,3,4
    NodeList = ../fido/nodelist/NODELIST

    [BinkP]
    HonorNodeList = true
    FTS1Fallback = true

    [node:1:999/2]
    FTS1Modem = false

`HonorNodeList`, `FTS1Fallback` and `IMIFallback` default to false. You can
override each per node. Existing
`NodeList` settings alone keep BinkIT's original BinkP lookup, scheduling
and queue behavior. Enable `HonorNodeList` alone to apply the calling, hold
and file request rules while keeping BinkP as the only transport. Either fallback
setting also activates those rules. Set all three false to opt a link out.
Every fallback requires a matching nodelist entry.

`BinkpTLS` and `BinkpAllowPlainText` apply only to BinkP sessions.
For example, set `BinkpAllowPlainText = false` and `IMIFallback = true`
on a link to require encrypted BinkP and allow BinkIT to send email when
BinkP is unreachable. The email route uses the mail server's SMTP settings.

If you enable fallback in `[BinkP]`, those defaults also apply to nodes
that require BinkP encryption. To keep a particular link BinkP-only, set
both `FTS1Fallback = false` and `IMIFallback = false` in its node section.

With fallback enabled BinkIT checks the exact address, including point
and domain. It tries BinkP first when advertised or configured.
Repeated `INA` and `IBN` flags can supply multiple endpoints. BinkIT
tries each distinct eligible BinkP endpoint in order. Explicit link host
and port settings take precedence. Use brackets around an IPv6 literal
with a port, for example `IBN:[2001:db8::1]:24554`. With `INO4`, Internet
connections use IPv6 only. When no BinkP endpoint is available or all
connection attempts fail, BinkIT tries these alternatives in order.

1. Raw IFC (`IFC`, default TCP port 60179).
2. Binary Telnet (`ITN`, default TCP port 23). Both directions must accept
   binary mode.
3. Internet mail (`IMI`) if `IMIFallback` is enabled.
4. An explicitly enabled direct serial or SEXPOTS modem, using the listed phone number.

For example, `INA:mail.example.org,IBN,IFC:60000,ITN` selects raw port 60000
before Telnet port 23. A protocol flag can also specify its own host and
port. Generic IP flags and VMODEM (`IVM`) do not select a raw socket.
BinkIT stops trying other routes once the BinkP TCP connection succeeds
or a classic mailer session starts. A TLS negotiation failure, authentication
rejection or interrupted transfer leaves undelivered mail queued. BinkIT
keeps the BSO lock across attempts, includes the link's outbox, and reports
the resulting call in `data/binkstats.ini`.

### Outbound Internet mail

`FTS1Fallback` enables IFC and binary ITN. IMI has an independent switch.
To enable email for one link, merge the following into `ctrl/sbbsecho.ini`
and configure Synchronet's mail server to deliver outbound Internet mail.

    [BinkP]
    IMIAddress = ftn@example.org

    [node:1:999/2]
    IMIFallback = true
    IMISubject = FTNbundle

Use your own dedicated sender address. To enable email for all eligible
nodes, put `IMIFallback = true` in `[BinkP]`. The destination must list
`IMI:address` or both `IMI` and `IEM:address`. An `IEM` contact alone
does not advertise file transfer. The per-link subject defaults to
`FTNbundle`. Agree on the subject and attachment format with the other
sysop. This follows the [Husky EmailPKT sender](https://github.com/huskyproject/emailpkt/blob/1479413c501632a9cc02e2c2402951100021eacb/src/hesend.c#L211-L237)
convention of one named Base64 attachment per multipart message.
It does not implement SEAT or transmit a session password.

Each successful local save transfers that file from the BSO queue to
Synchronet's mail database. IMI success in BinkIT statistics means queued
locally. Monitor SendMail for delivery failures. An error leaves unsaved
files queued and stops the call without dialing. Email cannot poll or
pick up mail. Held files and file requests stay in the outbound. Each
attachment is limited to 8 MiB and a simple ASCII filename. Allow for
Base64 overhead when configuring SMTP message size limits.

### Receiving IMI by SMTP

Receiving is independent of outbound fallback and disabled by default.
Choose an unused local mailbox on a domain your Synchronet mail server
receives directly. For `ftn@example.org`, add a line containing just
`ftn` to `text/name.can` to reserve the name at registration. Check
existing accounts and aliases first. Set `[BinkP] IMIAddress` to the
full address as above and publish it as `IMI:ftn@example.org` in your
nodelist entry. Use separate directories for SBBSecho's `Inbound` and
`SecureInbound`.

Enable the following section in `ctrl/mailproc.ini`, substituting the
same full address, then recycle the mail server.

    [BinkIT-IMI]
    Command = binkit-imi.js %r
    To = ftn@example.org
    PassThru = false

Keep the `%r` argument. It supplies the current SMTP envelope sender
even when a connection carries multiple messages. The address must match
an active IMI entry in a configured nodelist. The dedicated address must
be the only envelope recipient. Use a multipart/mixed message with an
optional plain text part followed by one named application/octet-stream
Base64 attachment. The complete message may be up to 12 MiB, subject to
the server's own limits. The receiver ignores the subject.

SMTP senders can be forged. Received files always go to **nonsecure**
`Inbound`. Keep SBBSecho's packet and area checks enabled. The processor
stages each file, avoids overwriting duplicate names, and signals
`fidoin.now` or `tickit.now` for packets, bundles or TICs. Invalid messages
and unlisted senders receive SMTP 550. Missing configuration, an unavailable
nodelist, temporary I/O failures and `MailOnlyUTC` restrictions return 451
so the sender can retry.

### Calling hours

With nodelist routing enabled, BinkIT checks availability before the initial BinkP connection as well as
each fallback attempt. It defers calls to Down, Hold and Pvt entries. `LO` requires a
local address in the same nodelist. `CM` permits calls at any time, and
`ICM` permits Internet calls at any time. Otherwise the mailer checks UTC
`Txy` intervals, additional `#nn` and `!nn` mail periods, and the destination
FidoNet zone's mandatory mail hour. Zone 1 starts at 09:00 UTC, zone 2 at
02:30, zone 3 at 17:00 and zone 4 at 08:00. For example, `TuB` adds the
interval from 20:30 through 00:59 UTC. A closed window leaves the mail
queued for the next BinkIT run. The rule applies to fileboxes, scheduled
polls and explicit `-l` calls, including when fallback is disabled. Addresses
without a nodelist entry retain the normal BinkP configuration and lookup.

Within each outbound directory, BinkIT checks immediate, crash, direct and
normal queues in that order. Priority never overrides the destination's
calling hours or a live `.hld` file. SBBSecho determines routing and writes
the queue for the next hop. BinkIT checks that hop's nodelist entry.
Hold packets and flow lists stay queued on outbound sessions even when
other mail starts the call. They are available for inbound pickup. A node
with `Status=Hold` also keeps its filebox for pickup and skips automatic polls.

### Reviewing NetMail routes

For a `Pvt` or `Hold` link the wizard identifies a listed hub or host to
consult about routing. For `Hold` it can also identify a coordinator.
Confirm the agreement before setting `Route` in SBBSecho. The wizard leaves
routing unchanged. Never send or route mail to a `Down` destination.

SBBSecho selects the next hop when exporting NetMail, before it creates
the outbound packet. A mailer cannot reliably enforce the final address's
status on an already routed packet. Check existing routes, including wildcard
routes, when a node goes down.

### Credentials and spool

Classic FTS sessions transmit passwords in clear text. For a protected
peer, prefer a separate `Password` in its `ctrl/fts1.ini` node section. This also
lets you select `Protocol` and `AllowFreq`. Classic send-first operation
requires explicit `Protocol=fts1`. BinkIT always uses its own sorted SCFG
addresses and SBBSecho spool paths, and takes fallback endpoints from the
nodelist. The standalone driver's `Host` and `Port` settings apply only to
direct calls.

Without an FTS node section, BinkIT uses auto negotiation and disables
incoming file requests. It can reuse a compatible `SessionPwd` only when
plain authentication is already allowed. Passwordless calls require the
peer to identify as the exact destination and use nonsecure inbound.
Internet fallback can work without an `fts1.ini` file.

### Optional modem

Use the `[Modem]` section in `ctrl/fts1.ini.example` to configure outbound
dialing in `ctrl/fts1.ini`. Set `Enabled=true` there and `FTS1Modem=true` for
each permitted node in `sbbsecho.ini`. Check call charges and the local dial
plan first. The dial template must contain one `%s`, replaced with all
7 to 15 digits of the listed international number. Encoded IP numbers
beginning with `000-` are never dialed. Commands receive a trailing carriage
return automatically. The modem must return verbose `OK` and `CONNECT`
responses. A single `data/fts1-modem.bsy` lock covers dialing and the
entire session. Serial EMSI uses SEAlink.

With `Transport=serial` (the default), BinkIT opens `Device`, sets `Baud`
and sends `Init`. The modem must hang up when DTR drops. `Hangup` optionally
sends a command after the DTR pulse.

#### Sharing a SEXPOTS line

Use a SEXPOTS build supporting the [callout DRAIN command](sexpots-callout.md#data-and-release).
Enable `[Callout]` in `sexpots.ini` on 127.0.0.1. Use the same Synchronet
control directory and a nonempty system password in
`main.ini`. BinkIT reads it at call time. Both ports carry plaintext, so
BinkIT connects only to IPv4 loopback. For a remote line, forward both
ports over an encrypted tunnel.

Keep the deny lists in `ctrl/fts1.ini` and match the listener ports.
For example, with a registered D-Modem SIP account accepting international
digits directly, update these settings in the existing section.

    [Modem]
    Enabled = true
    Transport = sexpots
    StatusPort = 15200
    DataPort = 15201
    BusyTimeout = 0
    Dial = ATX3DT%s
    DialTimeout = 90

For a shared physical modem use its usual dial command, such as `ATDT%s`.
SEXPOTS handles initialization, auto-answer and hangup. BinkIT ignores
`Device`, `Baud`, `Init` and `Hangup` in this mode. It keeps the status
connection open to monitor carrier and uses the data connection for
dialing and binary mail traffic. At the end of a transfer BinkIT closes
the write side of the data socket and waits for `DRAIN` to confirm hangup.
This prevents hangup from overtaking the last SEAlink acknowledgment.
Cancellation uses immediate `HANGUP`. If the remote modem hangs up first,
SEXPOTS signals EOF on the data connection. BinkIT reports carrier loss
and leaves unacknowledged mail queued for retry.

A busy local line normally defers mail until the next run. Set
`BusyTimeout` to 1–600 seconds to retry acquisition on the same status
connection. BinkIT checks the calling window while waiting and again
before dialing. Local contention leaves mail queued, makes no toll
reservation and does not increment the failed callout counter. A busy
result from the destination after dialing counts as a call attempt.
Authentication errors and lost connections are failures.

### Outbound country restrictions

In `[Modem]`, use any of these lists independently of a rate lookup or
spending limit. BinkIT checks the international nodelist number before
contacting a rate provider, opening the modem or reserving funds.

    AllowCountryCodes = 1, 44, 358
    DenyCountryCodes = 44
    DenyNumberPrefixes = 1658, 1876

This example allows +1 and +358 except for Jamaica's two area codes.
Both deny lists take precedence over the allow list. An empty or omitted
allow list permits all destinations except those denied. With all three
lists empty, filtering is off. Blocked mail stays queued and Internet
routes remain available.

Separate entries with spaces or commas. A leading `+` is optional. Use
complete [E.164 calling codes](https://www.itu.int/dms_pub/itu-t/opb/sp/T-SP-E.164D-2016-PDF-E.pdf)
in the country lists. BinkIT checks code length without verifying current
assignments. For `DenyNumberPrefixes`, include the country code and at
least one more digit. BinkIT matches from the first digit, before adding
local dial prefixes. Omit international access digits and wildcards.
A malformed list prevents modem dialing.

#### Default high-cost restrictions

The shipped `ctrl/fts1.ini.example` enables both `DenyCountryCodes` and
`DenyNumberPrefixes`. These defaults apply with any carrier and need no
API credentials. Leave `AllowCountryCodes` commented unless you want to
restrict calls further. To apply the defaults to an existing `[Modem]`
section, copy both lines into it, merging any local restrictions.

The defaults use the December 2026 **High Cost Destinations** list for
new VoIP.ms accounts. They map 131 destination names to 123 whole calling codes
(including +7 for both Russia and Kazakhstan) and the following parts
of shared numbering plans.

* [North America](https://www.nanpa.com/resources/area-code-map/territories)
  includes Anguilla (+1 264), Jamaica (+1 658 and +1 876), Montserrat
  (+1 664) and Saint Lucia (+1 758). Other +1 destinations stay reachable.
* [Réunion](https://www.itu.int/dms_pub/itu-t/opb/sp/T-SP-OB.1331-2026-OAS-PDF-E.pdf#page=22)
  uses the ranges assigned specifically to the island under +262.
  Mayotte and the French Southern Territories remain outside the list.
* [Saint Helena](https://www.itu.int/dms_pub/itu-t/opb/sp/T-SP-OB.1339-2026-OAS-PDF-E.pdf#page=7)
  shares +290 with Tristan da Cunha. The defaults leave +290 8 reachable.
* [Norfolk Island](https://norfolkislandnationalpark.gov.au/plan/plan-your-trip/phone-internet/)
  uses +672 3. Other Australian external territories under +672 stay reachable.

This is a snapshot derived from destination names. Carrier routing and
prices can change. Check [VoIP.ms default destination locks](https://wiki.voip.ms/article/Getting_Started)
under **Portal Home → Allowed International Destinations → Some Areas Locked**
separately from your account's
[Allow Calls to Countries](https://wiki.voip.ms/article/Account_Settings)
settings.

### Optional outbound modem budget

Set these keys in the same `[Modem]` section to limit BinkIT's estimated
spending across all outbound modem calls sharing a data directory.

    RateProvider = fixed
    FixedRatePerMinute = 0.025
    BillingIncrement = 60
    MaxRatePerMinute = 0.025
    MaxCallSeconds = 600
    MaxDailyCost = 1.00

Use a fixed rate that covers every permitted destination. Monetary values
use the same currency and up to six decimal places. `BillingIncrement` is
in seconds (default 60). The example reserves 0.25 before dialing. A
70-second attempt costs 0.05 against the budget, releasing 0.20 for later
calls. BinkIT counts from the dial command through DTR drop, including
ringing and failed attempts, with a minimum of one billing increment.
It checks the duration limit during modem I/O, including dialing.

`MaxDailyCost` requires a rate and `MaxCallSeconds`. BinkIT defers the call
if the full reservation would exceed the remaining budget, the rate exceeds
`MaxRatePerMinute`, or the accounting file cannot be read or updated.
Mail stays queued. Internet routes and incoming calls are unaffected.
The entire call counts toward the local calendar day when dialing began.
The next day's first reservation starts a fresh total. A process crash
leaves the reservation in `data/fts1-tolls.json`. Preserve this file when
recovering a stale modem lock. A clock rollback to an earlier day blocks
dialing until the clock catches up or the record is corrected.

These are local estimates. Other applications, connection fees, taxes,
blocking operations and delayed hangups can affect the carrier bill.
Set independent provider limits where available. All limits default to off.

#### VoIP.ms rate lookup

For an outbound modem using a VoIP.ms trunk, set `RateProvider = voipms`
in `[Modem]` and keep the desired limits. Omit `FixedRatePerMinute` and
`BillingIncrement`. Add a separate section to `ctrl/fts1.ini`.

    [VoIPms]
    Username = user@example.com
    Password = replace-with-dedicated-api-password
    Route = 1

Enable the [VoIP.ms API](https://wiki.voip.ms/article/API_Overview), set a
dedicated API password, allow the calling system's public IP address and
restrict access to this file. Replace the example route ID with the
`getRoutes` value corresponding to the trunk's outbound routing. BinkIT
cannot select the carrier route or detect number rewriting by a PBX.
Use this only if the nodelist digits include the country code and reach
the same destination over the selected route.

Before opening the modem, BinkIT requests `getTerminationRates` over
HTTPS with system certificate verification. It queries the international
digits before any local dial prefix, selects the longest matching prefix
and uses the quoted per-minute rate and billing increment in seconds.
Each attempt uses a fresh lookup. A failed lookup, missing rate, route
mismatch or ambiguous quote defers dialing. Verify the numeric query
and billing increment against your account's portal before relying on
the estimates. BinkIT does not reconcile provider call records.

## FidoNet Policy 4.07 checklist

For an ordinary listed node, start with [Policy 4.07, especially §§2.1.8
through 2.1.14](https://fidopedia.fido.de/index.php?title=Policy407) and
confirm your zone and local events with your coordinator. The following
Zone 1 example reserves the daily hour on the local system. Add this key
to the top of `ctrl/sbbsecho.ini`, before the first section header.

    MailOnlyUTC = 09:00-10:00

Use comma-separated 24-hour UTC periods, for example
`09:00-10:00,23:30-00:15`. The start is included and the end excluded.
Leave the key absent to disable local restrictions. No daylight saving
adjustment is needed. Include any other periods for which these restrictions
apply. With nodelist checks and a local schedule enabled,
BinkIT also limits outbound sessions to netmail during the destination's
zone mail hour and dedicated `#nn` or `!nn` periods, even for a `CM` link.
Check the local `mailOnly` state with `jsexec fts1mailer.js -P`.

These optional settings also go at the top of `sbbsecho.ini`. Older
files with these settings under `[FidoNet]` still work. A top-level
setting takes precedence over the same key in the old section.

* `Zone2MailUTC=02:30-03:30` sets the remote zone 2 mail periods.
  Substitute the destination zone number and coordinator's UTC periods.
  This replaces the zone default. Explicit nodelist periods still apply.
* `NodeListMaxDays=14` is the default warning threshold for nodelist
  routing. BinkIT uses UTC publication dates, falling back to the file
  modification date to interpret missing dates. Monitor the update log
  because copying an undated list can make it appear new.
* `InhibitStaleModem=true` prevents BinkIT from dialing if the list
  exceeds the threshold or the date is unknown or in the future.
  Internet routes remain available.
* `VerifyMailOnly=true` checks inbound packets offered during an active
  mail-only window before acknowledging delivery. It accepts plain Type-2
  netmail and empty greeting packets. On other content BinkIT sends
  M_SKIP and the classic mailer withholds the final ACK. The sender
  retains its copy. This option is off by default.

1. **Keep classic reception available.** Run the advertised listener during
   the entire event. For a shared modem enable the SEXPOTS hook above and
   leave the device free for incoming calls. Allow sufficient handshake time.
   Set `AllowUnknown=true` and `AllowUnknownFreq=false` in the `[Mailer]`
   section of `ctrl/fts1.ini` for passwordless delivery from other systems.
   Keep the nonsecure inbound separate, configure SBBSecho to import it,
   and verify netmail reaches the sysop. Explicit node passwords still
   apply. Never give unknown callers access to secure inbound or pickup.
2. **Reserve nodelisted FidoNet lines.** On a shared modem the SEXPOTS
   answer script hangs up new non-mail calls during the configured
   periods. It cannot end an existing call. Clear any user session on
   that line before the event and allow for disconnect timeouts. Leave
   independent Telnet, SSH, RLogin, web and other BBS access running.
3. **Reserve transfers for netmail.** During these periods BinkIT and
   the FTS mailer start calls only for eligible BSO packets. They check
   each packed message in uncompressed Type-2 packets and leave mixed,
   unrecognized, file-attach and request packets queued. They also defer
   flow lists, fileboxes, bundles and file requests, including on pickup.
   Malformed packets need sysop attention. Use separate plain netmail
   packets in SBBSecho. Avoid starting long transfers just before the
   event. Sessions already transferring data are not interrupted.
   By default receivers check only the packet filename. Enable
   `VerifyMailOnly` to check the contents before import. Arrange netmail-only
   transfers with links and keep echo, file distribution and other jobs
   outside the event. Test actual delivery from an independent mailer.
4. **Keep the list current.** Schedule nodelist updates, verify them before
   replacing the configured file and monitor failed updates. Confirm the
   published phone number, flags, addresses, ports and call windows. BinkIT
   does not fetch or certify the list. Disable dialing if updates fail.
5. **Review operations.** Monitor failed deliveries, keep routing agreements
   and explain undeliverable agreed traffic to the originating sysop as
   required. Protect private transit mail. Check point and gateway traffic,
   including origin identification and a working return path. Review the
   current policy and local rules with the coordinator. These responsibilities
   depend on the operator and cannot be certified by a mailer setting.

## Returning undeliverable transit NetMail

For a route you agreed to provide, first establish that forwarding has
permanently failed. Verify the original entry node independently. Pause
SBBSecho packing and work on one unpacked transit `.msg` in the NetMail
directory. For example, if the message entered FidoNet at 1:999/2, run

    jsexec return-netmail.js ../fido/netmail/42.msg 1:999/2 "The destination link has closed."

The script requires a matching stored origin, a local node in that zone,
a configured FidoNet domain and a printable ASCII explanation. It saves
the original in `42.msg.unforwarded` and replaces `42.msg` with a private
message to the originating Sysop containing the explanation and a quoted
copy. Protect this backup as private mail. Verify the return route before
resuming packing. The tool never calls a peer.

Handle points of origin, attachments, requests, previous returns, gateways
and ambiguous addresses manually. For mail already packed, isolate and
unpack it before using the tool and take care not to resend the original.
A failed mailer call alone leaves the traffic queued for retry.

## TickIT control files

TickIT checks each Path address against local AKAs, including timestamped
lines. Set `StrictFTS5006=true` globally in `ctrl/tickit.ini` to require
Area, Origin, From, File, Crc, Path and Seenby. This checks addresses,
Path timestamps and eight-digit hexadecimal CRCs before processing the
payload. It also checks the file against its CRC. Keep the default off
for legacy feeds that omit required fields. Review rejected files in
inbound. CRC validation does not replace link authentication.

## Transit PING reporting

To enable FTS-4010 TRACE on a routing system, set **NetMail Settings >
Trace Transit PING** to **Yes** in EchoCfg or set `TraceTransitPing=true`
before the first section header in `ctrl/sbbsecho.ini`. The default is off.
EchoCfg moves this key out of the legacy `[FidoNet]` section on save.
SBBSecho replies to the sender after it has saved a transit PING for
forwarding. It quotes the Via lines, omits the message text and leaves
the forwarded message intact.
TRACE follows normal transit handling and never enables routing by itself.
It skips local endpoints and requests from a sender named PING. Check the
return path before advertising TRACE in the nodelist. Destination PING
handling is independent.

## SEAT email transfer

`seat.js` is a file-based FTS-1025.001 level-one encoder and decoder.
Use existing private directories for generated messages and incoming
files. To prepare an attachment for a separately configured mail agent,
run, for example,

    jsexec seat.js encode sysop@example.org link@example.net ../send/mail.pkt ../email 32768

The last argument sets the maximum raw segment size in bytes and defaults
to 32768. The command writes one `.eml` per segment, leaving the original
in place. Supply every message for one file in any order to decode it.

    jsexec seat.js decode ../review ../email/part1.eml ../email/part2.eml

The decoder recognizes the FTN Mail Transport subject, checks the
uuencoded segments and whole-file CRCs, and refuses duplicate parts and
existing target names. Use printable ASCII filenames and plain text
email. The tool buffers the file in memory. The email agent handles sending and retrieval. Manage BSO files separately.
MIME and acknowledgment extensions are outside this tool’s scope.
Treat decoded files as untrusted and check the source and contents before
moving them to nonsecure inbound.

## How the spool works

The mailer reads `Inbound`, `SecureInbound`, `Outbound`
and domain-specific `OutboundRoot` settings from `sbbsecho.ini`. A path set
in `[Mailer]` overrides the corresponding setting. An explicit `Outbound`
overrides all domain roots. Relative paths use the Synchronet control
directory under normal JSexec and service startup.

* Each session uses the peer's Binkley-style outbound (BSO) prefix, including
  hexadecimal zone suffixes and point subdirectories. The first SCFG
  address sets the primary zone. The first advertised address is the fallback.
* The mailer takes an exclusive `.bsy` lock. It sends `.out`, `.cut`,
  `.dut` and `.iut` packets with generated `.pkt` names and reads `.flo`,
  `.clo`, `.dlo` and `.ilo` attachment lists. Hold files (`.hut`, `.hlo`)
  are available on inbound pickup. Use lowercase BSO filenames. The standalone
  driver leaves per-node fileboxes and scheduling to BinkIT.
* Acknowledged flow entries are marked with `~`. Plain and `@` paths keep
  the source, `#` truncates it, and `^` or `-` deletes it. Lines starting
  with `~` or `!` are skipped. Unacknowledged entries stay queued.
  Completed lists and acknowledged packet files are removed.
* A received file is staged as `.part` beside its destination and installed
  before the final acknowledgment. Existing names get a numeric prefix.
  At session close, packets and bundles signal `data/fidoin.now`, and TIC
  files signal `data/tickit.now`. Configure the corresponding Synchronet
  events to process them. SBBSecho and TickIT handle the original bytes.
* With nodelist checks enabled, BinkIT uses the next hop's FTS-5001
  section 5.4 flags for BSO `.req` files. BinkP and negotiated FTS sessions
  use the WaZOO columns. Classic FTS-0001 uses the Bark columns. A listed
  peer with no request flag advertises no requests. Unlisted peers and
  standalone direct calls keep their existing session rules. A live refusal
  always wins. If any action needs an unsupported update, the entire file
  stays queued because acknowledgment removes the whole file.
* Outgoing WaZOO `.req` files are sent on calls to peers accepting requests.
  Classic calls leave these files queued unless the node section in
  `fts1.ini` explicitly enables `BarkRequests=true`. When the peer polls
  for Bark requests, the caller converts the BSO request file and waits
  for each response batch. Interrupted batches leave the whole file
  queued. Use trusted links because classic calls can send request
  passwords before the other system identifies itself. Bark supports
  12-character names, passwords up to eight characters and newer-than
  timestamps. A WaZOO negative cutoff or explicit `+0` stays queued on
  Bark calls because Bark uses zero for an ordinary request.
* Use `FILENAME [!password] [+timestamp|-timestamp]` in a WaZOO request.
  FreqIT compares the file modification time in Unix seconds. For example,
  `FILES.* +1700000000` selects strictly newer files. A minus sign selects
  files dated at or before the cutoff. The same checks apply to magic names.
  External SRIF processors receive the password and signed cutoff in the
  request list. The default EMSI identification includes `XA` only when
  accepting requests. Set `Flags` under `[Mailer]` to match a provider
  with different capabilities.
* Raw ifcico streams spool files in blocks.
  SEAlink buffers a file in memory and limits its header name to 16 bytes.
  Set `Overdrive=false` under `[Mailer]` in `fts1.ini` for links that
  require per-block acknowledgments. The sender honors FTS-0007 RESYNC.
  Set `SeaRestart=true` under `[Mailer]` to retain whole blocks from an
  interrupted SEAlink reception by an authenticated peer. Protect
  `StateDir/sealink/` (default `data/fts1mailer/sealink/`) as private
  mail. A new session resumes only with matching peer, filename, size and
  nonzero timestamp. Use this with peers that keep files immutable while
  queued. Remove obsolete partial files with the mailer stopped. Restart
  is off by default.

## Verification

To count advertised routes without contacting any nodes, run the offline
audit with an uncompressed FidoNet list. An optional second argument gives
the UTC time to evaluate, for example `2026-12-24T13:50:00Z`.

    jsexec fts1coverage.js /path/to/NODELIST.358

The report counts FTN addresses, including coordinators and hosts.
It separates Pvt, Hold and Down entries and counts one route per remaining
address in BinkP, IFC, ITN, IMI and modem preference order. A BinkP entry
without an explicit host counts under another listed route if possible.
Otherwise it appears under `IBN via DNS`. Time checks assume a listed
caller and suitable equipment. The audit does not resolve DNS names,
authenticate peers, inspect local link permissions or dial numbers.

`fileRequests` and `flags` count advertisements across the entire list.
`mailParents` counts the nearest listed parent by keyword for `Pvt` and
`Hold` entries. These counts cannot establish reachability or permission
to relay mail. The nodelist browser also shows request methods, PING,
TRACE and calling restrictions. The SyncTERM exporter skips mail-only
(`MO`), private, held and down entries before merging duplicate hosts.
A remaining address is still only a candidate for human calls.

From the repository root, set the executable paths and run the loopback
suite. It creates two disposable control directories, uses loopback
listeners and never reads the installed BBS configuration.

    JSEXEC=/path/to/jsexec SBBSECHO=/path/to/sbbsecho ECHOCFG=/path/to/echocfg SEXPOTS=/path/to/sexpots python3 exec/tests/fts1/loopback.py -v

Set `SBBS_TEST_EXE` to a local `sbbs` executable to include the IMI SMTP
round trip. It uses a private mail database, loopback listener and loopback
relay and checks two envelope senders on one SMTP connection.

To verify TickIT against published weekly updates, set `NODEDIFF_TEST_DIR`
to a directory containing one or more `NODEDIFF.Z??` archives and the
corresponding previous and new `NODELIST.Z??` archives from the same feed.
The [Zone 1 nodelist](https://fido-z1.darkrealms.ca/files/FIDONODE.HTM)
and [difference](https://fido-z1.darkrealms.ca/files/FIDODIFZ.HTM) areas
publish these files. The optional test uses `unzip` and compares the result
byte for byte with the published list. It makes no network requests.

Set `BINKD` to the absolute path of a local binkd executable to test
bidirectional transfers with `-nr` against the reference implementation.
The tests exercise binkd as both the caller and the inetd-mode receiver,
using loopback sockets and private configuration and spool directories.
The PLZ and CRC tests use Python zlib as an independent peer. They also
check that BinkIT falls back to normal framing with the reference mailer.

The tests also run BinkIT against local BinkP, raw and Telnet peers.
On systems with pseudo-terminals they simulate a Hayes modem without
dialing a phone number. Set `SEXPOTS` to a build with the optional answer
script to test incoming calls, ordinary callers, timeouts and failed mail.
With a D-Modem build, also set `SEXPOTS_SIP=1` to send a file through
two SEXPOTS instances using a direct loopback SIP call. This test
checks the final acknowledgment and reacquires the calling line without
a registrar or a paid call.

Use an `SBBSECHO` built from this tree for the transit TRACE test.
With `SBBSECHO` set, the packet test packs a local NetMail message on one
side and unpacks the received packet to a stored message on the other.
Without it the test generates a Type-2+ packet in JavaScript and checks its
received bytes. The standalone `exec/tests/fts1/*_test.js` scripts exercise
FTN packet handling, session authentication and transfer protocols. Run them
as a group with `jsexec tests/test.js fts1` or `jsdoor exec/tests/test.js fts1`
from the repository root.
