# SEXPOTS modem callout protocol

A mailer can borrow the modem between incoming calls without opening the
serial device or running a second SIP client. SEXPOTS serves two TCP ports
per modem. Keep the **status** connection open for the whole session. Use
the **data** connection for AT commands, modem results and binary traffic.

## Enable the listeners

Both ports are disabled by default. Add this section to `sexpots.ini` and
restart SEXPOTS. The address and ports shown are the defaults.

```ini
[Callout]
Enabled = true
Interface = 127.0.0.1
StatusPort = 15200
DataPort = 15201
CtrlDirectory = /sbbs/ctrl
```

Set `CtrlDirectory` to the Synchronet control directory or omit it to use
`SBBSCTRL`. SEXPOTS reads the root `Password` key in `main.ini` at startup
and on each status authentication. It requires a nonempty system password
of up to 40 bytes. Keep the password out of `sexpots.ini` and client logs.

**Both sockets carry plaintext**, including the system password and token.
Keep them on loopback. For access from another host, tunnel both ports
through a trusted encrypted connection. Both connections must reach
SEXPOTS from the same IPv4 address. `Interface` takes a numeric IPv4 address.
Use distinct ports in the range 1–65535 and a separate pair for each modem.

Use the normal serial or [D-Modem configuration](sexpots.txt). Enable
hangup, leave `IgnoreDCD` off and start without `-live`. A serial modem
should report carrier on DCD and hang up on DTR drop.

For BinkIT, set `Transport=sexpots` in the `[Modem]` section of `fts1.ini`.
See [Sharing a SEXPOTS line](fts1mailer.md#sharing-a-sexpots-line) for
the matching ports, busy timeout and dial command.

## Example session

The client sends the first line on each socket. The labels and angle
brackets below are for illustration only. End protocol lines with CRLF.

```text
status → AUTH <system password>
status ← OK <token>
status → STATUS
status ← OK STATE=RESERVED DCD=0 CTS=0 DSR=0 RI=0

data   → AUTH <token>
data   ← OK
data   → ATX3DTsip:test@127.0.0.1:5062\r
data   ← CONNECT 33600

status → DCD
status ← OK 1
status → STATUS
status ← OK STATE=ACTIVE DCD=1 CTS=0 DSR=0 RI=0
```

After the data socket's `OK\r\n`, send modem commands with a carriage
return (one byte, 0x0D). The example dials a local SIP peer using D-Modem.
For a serial modem use its usual dial command, such as `ATDT<number>\r`.
Handle echo, result codes and dial timeouts as you would on a serial port.
Once connected, exchange the mailer's protocol on the same data socket.
To finish normally, shut down the write side of **data**, send `DRAIN`
on **status**, wait for `OK`, then close both sockets. Use `HANGUP` for
immediate cancellation.

## Framing and authentication

* There is no greeting. Send uppercase commands, one per line. SEXPOTS
  accepts CRLF or LF and replies with CRLF. Limit each command to 127 bytes
  including its terminator. NUL is invalid. TCP reads may split or combine
  lines. Read exactly through the reply terminator and retain any extra bytes.
* Send `AUTH ` followed by the exact system password, including case and
  internal spaces, within 10 seconds of connecting to the status port.
  A successful login automatically tries to reserve the line.
* `OK <token>` reserves the modem for **15 seconds**. The token is 64
  lowercase hexadecimal characters. Open the data socket and send
  `AUTH <token>` within that window and within 10 seconds of connecting.
  The token works once and belongs to the issuing status connection.
* `BUSY` on status means authentication succeeded and the line is in use.
  Keep the status socket, query `STATUS` and retry `ACQUIRE` later. For a
  scheduled mail run, defer if the call window closes before acquisition.
* On data, wait for `OK` before dialing. SEXPOTS disables auto-answer
  with `ATS0=0` on a command-capable modem. An incoming ring or carrier
  can revoke an unused reservation. If activation fails, expect `BUSY`,
  `ERROR` or EOF. Close that data socket and obtain a fresh token.
* Invalid authentication, including an expired or reused token, returns
  `ERROR` and closes that socket. A malformed command or timeout can also
  close the connection. Treat unexpected EOF on either socket as a lost
  session and close the other socket.

## Status commands after authentication

| Command | Reply and effect |
| --- | --- |
| `STATUS` | `OK STATE=<state> DCD=<bit> CTS=<bit> DSR=<bit> RI=<bit>` |
| `DCD` | `OK 1` with carrier, `OK 0` without carrier |
| `ACQUIRE` | `OK <token>` if idle, otherwise `BUSY`. Use it after a busy login, expiry or release. |
| `DRAIN` | After data EOF, wait for transmit drain and hangup. Replies `OK` on completion or `ERROR` on failure. |
| `HANGUP` | `OK` requests release of this client's reservation or active call. Other clients receive `ERROR`. |
| `QUIT` | `OK`, then close status and release any line owned by this client. |

Unknown commands return `ERROR`. There are no unsolicited status messages.
Read the fields by name. Each signal is 0 or 1. A serial modem reports
carrier detect, clear to send, data set ready and ring indicator. D-Modem
reports carrier and sets the other three bits to 0.

| State | Meaning for this status connection |
| --- | --- |
| `IDLE` | The line appears free. Only a successful acquisition reserves it. |
| `RESERVED` | This client holds the reservation or is waiting for data handoff. |
| `ACTIVE` | This client owns the data channel, including while dialing or finishing a call. |
| `BUSY` | Another client owns the line, an incoming call is ringing or connected, or the modem is initializing or resetting. |

**DCD alone cannot tell you whether the modem is free.** A competing
client can see `STATE=BUSY DCD=0` during dialing. A client holding only a
reservation can lose it to an incoming call. Check the data socket's reply
before assuming ownership.

## Data and release

The data stream is raw and bidirectional after authentication. There is
no Telnet negotiation, escaping or additional framing. Bytes such as NUL
and 0xff pass through unchanged. While dialing with DCD low, read the
modem's result codes normally. Once carrier is established, a payload
can contain the text `NO CARRIER` without ending the session.

If carrier drops first, SEXPOTS forwards buffered bytes read with carrier
and calls `shutdown(data, SHUT_WR)`. Stop writing, read until EOF and
then close data. A `DCD` reply can arrive before the last data bytes,
so use EOF to detect the end of input even if DCD is already low.
SEXPOTS discards further client input and resets the modem even if the
client stalls. The authenticated status socket remains available for
`STATUS` and a new `ACQUIRE` after reset. A remote disconnect does not
confirm local delivery. A `DRAIN` for that interrupted call returns `ERROR`.

The two TCP streams have independent ordering. An immediate `HANGUP`
can overtake the final data bytes. For a normal end of session, use
this sequence after sending the last byte.

1. Call `shutdown(data, SHUT_WR)` (`SD_SEND` on Windows, or set
   `data.is_writable = false` in Synchronet JavaScript). Keep status open.
2. Send `DRAIN\r\n` on status. Wait for its single reply before sending
   another command. There are no unsolicited notifications.
3. On `OK`, the transmitter drained and the line hung up. On `ERROR`,
   timeout or loss of status, treat completion as unconfirmed. Close
   both sockets. Closing status during the wait cancels the drain.

The data EOF triggers the drain. The server retains its result for that
status connection even if EOF arrived before `DRAIN`. The result is
consumed once and a new reservation clears it. A normal data close
without a `DRAIN` request produces no status reply.

The ten-second timeout starts when SEXPOTS receives `DRAIN` or detects
data EOF, whichever comes first. It covers pending modem writes and the
final transmit drain. A timeout or carrier loss during the flush returns
`ERROR`. SEXPOTS still hangs up. Allow additional time for device I/O
and hangup, and enforce a client deadline.

For physical serial lines the flush covers the host serial driver.
For SIP the modem thread must have consumed all bytes written to D-Modem
and report no pending transmit data, including unacknowledged frames on
error-corrected links. Neither confirms that the remote application
processed a file. Use the mail protocol's own delivery acknowledgments.

For immediate release, including cancellation while dialing, close
status or issue `HANGUP`. Its `OK` only acknowledges the request.
SEXPOTS drops DTR or requests a D-Modem hangup and reinitializes for
incoming calls. Expect `BUSY` during reset, even after a successful drain.

A client that closes only data can reuse status for another `ACQUIRE`.
Status connections without a reservation or active call time out after
60 seconds of inactivity. Active calls have no protocol idle timeout.
Close both sockets in your client's error and shutdown paths.

## Loopback tests

[The Python test client](../src/sexpots/test_callout.py) uses temporary
credentials, a local SIP peer and a simulated BBS. With the D-Modem build
prerequisites installed, run this from the repository root.

```sh
gmake -C src/sexpots WITH_DMODEM=1 test-callout
```

On Unix with Python 3 and a linker supporting `--wrap` (GNU ld or LLD),
test stalled writes, carrier loss during flush and a delayed `DRAIN`
using a pseudo-terminal.

```sh
gmake -C src/sexpots test-callout-serial
```
