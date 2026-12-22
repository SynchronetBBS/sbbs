# SSH protocol notes

[DeuceSSH](../README.md) · [Session API](api.md) · [Authentication](authentication.md) · [Channels](channels.md) · [Modules](modules.md)

These notes cover [negotiation](#algorithm-negotiation), [rekeying](#rekeying),
[channel behavior](#channel-behavior) and [limits](#limits). See the
[built-in algorithms](../README.md#built-in-algorithms) for the available
implementations and the [session API](api.md) for configuration.

## Algorithm negotiation

Register algorithms in preference order, then use [per-session filters](api.md#per-session-algorithm-filters)
to choose which names to offer. The wire spelling matters even when two
names select the same implementation.

### AES-256-GCM

Call `dssh_register_aead_aes_256_gcm()` once before creating sessions.
The call registers both forms together or leaves the registry unchanged.
The RFC name precedes the OpenSSH spelling by default.

| Negotiated cipher | MAC query result | Selection rule |
|---|---|---|
| `AEAD_AES_256_GCM` | `AEAD_AES_256_GCM` | The first common cipher and first common MAC must both select this name. |
| `aes256-gcm@openssh.com` | `<implicit>` | Selecting this cipher skips MAC negotiation for that direction, even with empty or disjoint MAC lists. |

Both forms authenticate the cleartext packet length and use a 16-byte tag.
See [RFC 5647 §5.1](https://www.rfc-editor.org/rfc/rfc5647.html#section-5.1)
and [RFC 9212 §5](https://www.rfc-editor.org/rfc/rfc9212.html#section-5).

Explicit filters retain their order. Both the cipher and MAC filters must
allow the RFC name for it to appear in either list. Selecting it on only
one side of a cipher/MAC pair fails key exchange. The cipher filter alone
controls the OpenSSH spelling. To restrict a session to CTR and HMAC, set
the cipher filter to `aes256-ctr` as well as setting the MAC filter.

### Key exchange aliases

Registering either method below automatically offers its official name first,
followed immediately by its alias. Both names use the same implementation
and configuration, including across rekeys.

| Official name | Compatibility alias | Reference |
|---|---|---|
| `curve25519-sha256` | `curve25519-sha256@libssh.org` | [RFC 8731](../standards/rfc8731.txt) |
| `sntrup761x25519-sha512` | `sntrup761x25519-sha512@openssh.com` | [RFC 9941](../standards/rfc9941.txt) |

The peers must offer a common spelling. SSH uses the client's preference order.
`dssh_transport_get_kex_name()` and handshake logs report the negotiated spelling.
If a module explicitly registers the alias, its own implementation, configuration
and registration order apply to that name.

### DH group exchange

The built-in client requests a minimum of 2048, a preferred size of 4096 and
a maximum of 8192 bits, independent of the selected cipher. By default the
server selects from RFC 3526 groups 14–18 (2048–8192 bits) using that range.
A server can install a [custom group provider](modules.md#dh-group-provider).
Modulus size and hash choice both matter. Registration order expresses
application preference.

The fixed methods use RFC 3526 group16 (4096 bits, SHA-512) and group14
(2048 bits, SHA-256). They use the standard fixed-group DH exchange defined by
RFC 8268, without a DH-GEX group provider. Host-key fingerprints remain SHA-256
for both methods.

### Extension negotiation

DeuceSSH supports the base RFC 8308 exchange and `server-sig-algs`.
It does not advertise the optional delayed compression, flow-control
or elevation extensions.

## Rekeying

The library automatically performs key re-exchange (RFC 4253 s9) when
any of these thresholds is exceeded:

| Threshold | Default | Constant / source |
|-----------|---------|-------------------|
| Packets per key | 2^28 (~268M) | `DSSH_REKEY_SOFT_LIMIT` (RFC 4344 s3.1) |
| Bytes per key (per direction) | per-cipher | `dssh_enc_s::bytes_per_key` (RFC 4344 s3.2) |
| Time per key | disabled (opt-in) | [RFC 4253 §9](../standards/rfc4253.txt) suggests one hour |

Byte limits come from each `enc` module: 64 GiB (2^36) for 128-bit
block ciphers (AES-256-GCM, `aes128-cbc` and `aes256-ctr`, using RFC 4344
s3.2's 2^(L/4) blocks for L=128),
and `UINT64_MAX` for the `none` cipher (no key wear).  Each
direction's byte counter is compared independently against the
selected cipher's limit, so c2s and s2c use their own keys' budgets.

The demux handles incoming `SSH_MSG_KEXINIT` and checks rekey
thresholds as it receives traffic. If a send reaches the outbound
packet or byte threshold while the demux is waiting for input, the
packet-engine owner sends KEXINIT and the demux finishes the
exchange. The optional time threshold is checked as the demux
processes traffic.

For send-only sessions without a receive thread, a hard packet limit
(2^31) returns `DSSH_ERROR_REKEY_NEEDED`.

### Time-based rekey (off by default)

RFC 4253 §9 recommends hourly rekeying. Some peers, including
Cryptlib-based Mystic BBS servers, reject mid-session `SSH_MSG_KEXINIT`
with `CRYPT_ERROR_BADDATA` and drop the connection. DeuceSSH therefore
leaves the time threshold disabled by default.

Set the interval in seconds at any point in the session. For example, to
enable hourly rekeying, check the result of this call.

```c
int ret = dssh_session_set_rekey_seconds(sess, 3600);
```

Use `28800` for eight hours or `0` to disable the timer. The byte and
packet thresholds remain in effect.

## Channel behavior

DeuceSSH supports SSH session channels for shell, exec and subsystem requests.
The application interprets subsystem payloads and sets terminal policy.
See [opening a channel](channels.md#opening-a-channel) and
[server setup](channels.md#accepting-a-channel) for the application flow.

### Open sequence

`dssh_chan_open()` performs the full setup sequence internally:

1. Allocate I/O buffers
2. Send CHANNEL_OPEN "session" with `initial_window=0`
3. Wait for CHANNEL_OPEN_CONFIRMATION
4. Send env requests (from params)
5. Send pty-req (if enabled in params)
6. Send terminal request (shell/exec/subsystem per type)
7. Send WINDOW_ADJUST to open the window
8. Mark setup complete and return live channel

### Demux thread

`dssh_session_start()` launches a single demux thread that reads
all incoming packets and dispatches them to per-channel buffers.  The
demux thread also handles:

- Incoming CHANNEL_OPEN — queued for `dssh_chan_accept()`
- CHANNEL_EOF / CHANNEL_CLOSE — sets flags, wakes poll
- CHANNEL_REQUEST "signal", "exit-status", "exit-signal", "window-change" — delivered as events
- CHANNEL_REQUEST "break" — invokes the synchronous action handler; requested replies reflect its result
- Forbidden channel types (x11, forwarded-tcpip, direct-tcpip, session-from-server) — auto-rejected
- Data after peer EOF/CLOSE — discarded
- Rekeying, global requests, IGNORE/DEBUG/UNIMPLEMENTED — transparent

### Lifecycle enforcement

Send environment requests before the single shell, exec or subsystem request.
A second PTY request causes rejection and disconnect. After setup the demux
thread handles [control messages](channels.md#control-messages) and
[notifications](#notifications) according to the channel role.

### Terminal modes

The encoder appends TTY_OP_END (opcode zero). It emits opcodes 1–159
before 160–255. A receiver stops at END or a future opcode (160–255)
and leaves the remaining bytes uninterpreted. See [terminal configuration](channels.md#terminal-modes)
for the application settings, including IUTF8.

### Notifications

RFC 4254 notifications (`signal`, `window-change`, `exit-status`, `exit-signal`)
use `want_reply=false`. A reply-requested version is declined with CHANNEL_FAILURE
before event delivery. BREAK uses its dedicated synchronous action/reply contract.

### Inbound window enforcement

The library tracks the locally-advertised window on every channel and
**clips inbound CHANNEL_DATA / EXTENDED_DATA to the advertised window
before the data callback runs**.  A peer that ignores the window
cannot drive the library into unbounded buffering — bytes past the
window are silently dropped.  The data callback may therefore receive
`len == 0`, or a `len` smaller than the wire packet's payload; it
must handle that as a no-op.

`len == 0` is also legitimate when the peer sends an empty
CHANNEL_DATA message (RFC 4254 doesn't forbid it, and the library
itself sends one as part of the `DSSH_PARAM_ACCEPT_EARLY_DATA`
workaround).  In neither case does `len == 0` mean EOF: EOF is
delivered separately as a `DSSH_EVENT_EOF` event.

### Early channel data

Cryptlib-based SSH servers that don't wait for
`CRYPT_SESSINFO_SSH_CHANNEL_TYPE` to be set before sending (such as
Mystic BBS) begin emitting CHANNEL_DATA (banners, greetings, etc.)
immediately after CHANNEL_OPEN_CONFIRMATION, before the client has
had a chance to send its terminal request and open the window with
WINDOW_ADJUST.  By default those bytes are dropped (the window is
still 0).

Setting `DSSH_PARAM_ACCEPT_EARLY_DATA` on the channel params asks the
library to deliver pre-setup data anyway, bypassing the rx-window
clip until local channel setup completes. The workaround is limited to
`DSSH_CHAN_SHELL` and `DSSH_CHAN_EXEC`, in either stream or zero-copy mode.
It is **rejected with `DSSH_ERROR_INVALID` (NULL channel) on
`DSSH_CHAN_SUBSYSTEM`**. Subsystem channels retain normal zero-window setup;
their receive storage follows the selected stream or zero-copy API.

```c
#include "deucessh-conn.h"

dssh_channel example_open_early_shell(dssh_session sess)
{
	struct dssh_chan_params cp;
	int ret = dssh_chan_params_init(&cp, DSSH_CHAN_SHELL);
	if (ret != 0)
		return NULL;
	ret = dssh_chan_params_set_accept_early_data(&cp, true);
	dssh_channel ch = NULL;
	if (ret == 0)
		ch = dssh_chan_open(sess, &cp);
	dssh_chan_params_free(&cp);
	return ch;
}
```

The receiver sends no WINDOW_ADJUST for bytes delivered via the bypass.
Normal enforcement resumes when local setup completes.

Some of these servers also wait for client data before sending more output.
With this flag set, DeuceSSH sends an empty `SSH_MSG_CHANNEL_DATA` after
`WINDOW_ADJUST`. This lets the peer proceed without injecting a keystroke.
Enable the workaround only for affected servers.

## Packet buffer size

`dssh_session_init()` takes a `max_packet_size` parameter that
controls the per-session packet buffer allocation. Pass 0 for DeuceSSH's
default of 33,280 bytes, or a larger value to support bigger packets.
RFC 4253 requires receivers to process packets with an uncompressed payload
of at most 32,768 bytes and a total wire size of at most 35,000 bytes.
A sender may use smaller packets. [RFC 4253 §6.1](https://www.rfc-editor.org/rfc/rfc4253#section-6.1)

## Limits

| Limit | Value | Source | Description |
|-------|-------|--------|-------------|
| Identification line | 255 bytes | RFC 4253 s4.2 | Includes prefix and CRLF. |
| Algorithm name | 64 bytes | RFC 4251 s6 | Each individual name. |
| Complete negotiation lists | Session packet bound | Transport framing | No separate fixed 1024-byte list limit. |
| Locally sent disconnect description | 230 bytes | Implementation bound | Clamped to fit its control slot. |

## Supported standards

The repository includes [local copies of the standards](../standards/).
The following list identifies implemented protocols and extensions.

- [RFC 4251](../standards/rfc4251.txt) — SSH Protocol Architecture (data types)
- [RFC 4252](../standards/rfc4252.txt) — SSH Authentication Protocol
- [RFC 4253](../standards/rfc4253.txt) — SSH Transport Layer Protocol
- [RFC 4254](../standards/rfc4254.txt) — SSH Connection Protocol
- [RFC 4256](../standards/rfc4256.txt) — Generic Message Exchange Authentication (keyboard-interactive)
- [RFC 4335](../standards/rfc4335.txt) — SSH Session Channel Break Extension
- [RFC 4419](../standards/rfc4419.txt) — Diffie-Hellman Group Exchange
- [RFC 5647](../standards/rfc5647.txt) — AES-256-GCM authenticated encryption
- [RFC 6668](../standards/rfc6668.txt) — SHA-2 Data Integrity Verification
- [RFC 8160](../standards/rfc8160.txt) — IUTF8 Terminal Mode
- [RFC 8308](../standards/rfc8308.txt) — Base extension negotiation and `server-sig-algs`
- [RFC 8332](../standards/rfc8332.txt) — RSA SHA-256 and SHA-512 Signature Algorithms
- [RFC 8709](../standards/rfc8709.txt) — Ed25519 Host Key Algorithm
- [RFC 8731](../standards/rfc8731.txt) — curve25519-sha256 Key Exchange
- [RFC 8268](../standards/rfc8268.txt) — Fixed-group SHA-2 Diffie-Hellman Key Exchange
- [RFC 9941](../standards/rfc9941.txt) — sntrup761x25519-sha512 Key Exchange
- [RFC 10042](../standards/rfc10042.txt) — mlkem768x25519-sha256 Hybrid Key Exchange

## Conformance audits

These reports record reviews of earlier revisions. For present behavior
consult the [public headers](api.md#public-headers) and the topic guides.

- [RFC 4250 · Assigned numbers](audit-4250.md)
- [RFC 4251 · Architecture](audit-4251.md)
- [RFC 4252 · Authentication](audit-4252.md)
- [RFC 4253 · Transport](audit-4253.md)
- [RFC 4254 · Connection protocol](audit-4254.md)
