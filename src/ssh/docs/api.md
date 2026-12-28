# Session API

[DeuceSSH](../README.md) · [Authentication](authentication.md) · [Channels](channels.md) · [Modules](modules.md) · [Protocol notes](protocol-notes.md)

Start with the [client](../README.md#quick-start--client) or
[server](../README.md#quick-start--server) sequence. In a running application,
use [timeouts](#inactivity-timeout), [error handling](#error-handling),
[diagnostics](#structured-diagnostics) and [wire tracing](#wire-tracing)
to investigate a failed operation.

## Session lifecycle

1. **Configure the process.** Register [algorithms](#algorithm-registration),
   install the [transport callbacks](#io-callbacks) and prepare any global
   [host keys](authentication.md#key-management). A permitted first
   `dssh_session_init()` attempt freezes these settings even if allocation fails.
2. **Create one session per connection.** Use `dssh_session_init(true, 0)`
   for a client or `dssh_session_init(false, 0)` for a server. Check for NULL.
   Zero selects the default [packet buffer](protocol-notes.md#packet-buffer-size).
   Set per-session callback data, termination notification and any
   [algorithm filters](#per-session-algorithm-filters).
3. **Establish trust.** Clients must install a [host key verifier](authentication.md#host-key-verification).
   Call `dssh_transport_handshake()`, then [authenticate](authentication.md).
4. **Start the connection layer.** After successful authentication, call
   `dssh_session_start()` once. [Open or accept channels](channels.md) and
   use their handles for data and events.
5. **Shut down.** Coordinate [termination](#session-termination) with the
   application's workers. Stop and join them before `dssh_session_cleanup()`.
   Follow the [thread safety rules](#thread-safety) for callbacks and reservations.

## Public headers

| Header | Where to look |
| --- | --- |
| [deucessh.h](../deucessh.h) | Session lifecycle, transport, diagnostics and error codes |
| [deucessh-auth.h](../deucessh-auth.h) | Client methods and server callbacks |
| [deucessh-conn.h](../deucessh-conn.h) | Channels, parameters, readiness and events |
| [deucessh-algorithms.h](../deucessh-algorithms.h) | Built-in algorithm registration and keys |
| [deucessh-crypto.h](../deucessh-crypto.h) | Backend-independent primitives and fingerprints |
| [deucessh-lang.h](../deucessh-lang.h) | Directional language preferences |
| [deucessh-result.h](../deucessh-result.h) | Byte spans and release leases |
| [deucessh-portable.h](../deucessh-portable.h) and [deucessh-abi.h](../deucessh-abi.h) | Visibility and ABI bindings included by the public headers |

For provider interfaces, see the [module headers](modules.md#module-headers).

## Algorithm registration

Call `dssh_register_*()` functions before any session is created.
By default, authenticated encryption (AEAD) modules precede conventional
ciphers and MACs. Registration order determines preference within each
group. Each AEAD module lists its wire names in preference order.

```c
#include "deucessh-algorithms.h"

int example_register_key_exchanges(void)
{
    int ret = dssh_register_mlkem768x25519_sha256();
    if (ret == 0)
        ret = dssh_register_sntrup761x25519_sha512();
    if (ret == 0)
        ret = dssh_register_curve25519_sha256();
    if (ret == 0)
        ret = dssh_register_dh_gex_sha256();
    if (ret == 0)
        ret = dssh_register_dh_group16_sha512();
    if (ret == 0)
        ret = dssh_register_dh_group14_sha256();
    return ret;
}
```

Register host keys, ciphers, MACs and compression as well. See the
[built-in list](../README.md#built-in-algorithms) and [client example](../examples/client.c).
Call `dssh_register_aead_aes_256_gcm()` once to register both [GCM
spellings](protocol-notes.md#aes-256-gcm). If registration fails, neither
spelling is added. See [custom modules](modules.md) for descriptor lifetimes
and registration rules.

### Per-session algorithm filters

Use `dssh_session_set_kex_filter()`, `dssh_session_set_key_algo_filter()`,
`dssh_session_set_enc_filter()`, `dssh_session_set_mac_filter()` or
`dssh_session_set_comp_filter()` to select and order a subset of registered
algorithms for a connection. See [negotiation](protocol-notes.md#algorithm-negotiation)
for compatibility aliases and the interaction of cipher and MAC filters.

- Filter order = negotiation preference order.
- `count == 0` or `names == NULL` clears any prior filter (= use
  the default order described above).
- KEX filters select exact names. Listing only the official name excludes its
  alias. List both in the desired order to allow both spellings.
- Unavailable names are silently skipped.
- A name containing `,` returns `DSSH_ERROR_INVALID`.
- Must be called before `dssh_session_start()`; returns
  `DSSH_ERROR_TOOLATE` afterwards.
- Caller-owned input: the library copies the strings; the caller's
  array and strings need not outlive the call.

If a client called both `dssh_register_aes256_ctr()` and
`dssh_register_aes128_cbc()` at startup, apply the filter before the
handshake. Only enable CBC for a known legacy server that requires it.

```c
#include "deucessh.h"

int choose_cipher(dssh_session sess, bool legacy_server)
{
    const char *names[] = { legacy_server ? "aes128-cbc" : "aes256-ctr" };
    return dssh_session_set_enc_filter(sess, names, 1);
}
```

## SSH identification string

Customize the SSH identification string (RFC 4253 s4.2):

```c
dssh_transport_set_version("MyApp_1.0", "FreeBSD");
/* Produces: SSH-2.0-MyApp_1.0 FreeBSD\r\n */
```

Must be called before `dssh_session_init()`.  Pass NULL for
`software_version` to keep the library default; pass NULL for
`comment` to omit it.  The resulting line must fit in 255 bytes.
Software-version tokens must contain printable non-space US-ASCII and exclude
minus (`-`); peer tokens follow the same rule. The built-in token uses
`DeuceSSH_<version>`. Comments may contain spaces and minus signs.

## Language preferences

Include `deucessh-lang.h` to set and read the two KEXINIT language fields.
Each session has independent client-to-server and server-to-client lists.
The setters copy arrays of language tags, preserve their order and case, and
clear a field when the array is NULL or its count is zero.

Getters copy comma-separated, NUL-terminated strings into application buffers.
Their return value includes the NUL. A NULL buffer or zero capacity queries
the required size. An undersized buffer returns `DSSH_ERROR_TOOLONG` and
retains its previous contents. Peer reads return `DSSH_ERROR_INIT` until a
complete peer KEXINIT has been validated.

An application with known language preferences can configure them before its
handshake and read the peer's corresponding field afterward.

```c
#include "deucessh.h"
#include "deucessh-lang.h"

static int64_t
handshake_with_language_preferences(dssh_session sess, char *peer, size_t capacity)
{
	const char *names[] = {"en-US", "fr"};
	int ret = dssh_session_set_languages(sess, DSSH_SERVER_TO_CLIENT, names, 2);
	if (ret == 0)
		ret = dssh_transport_handshake(sess);
	if (ret < 0)
		return ret;
	return dssh_session_get_peer_languages(sess, DSSH_SERVER_TO_CLIENT,
	    peer, capacity);
}
```

`dssh_session_get_languages()` reads a configured local field. Setters can
update that configuration during a session. Both local fields are captured
together when an outgoing KEXINIT is built, and a later update applies to a
subsequent offer. Either list can grow between exchanges. The complete
KEXINIT must fit in one packet using the compression and keys already in
effect. If a later update makes that offer too large to send, rekey fails
and the session terminates. Peer getters report the latest validated peer KEXINIT,
including rekey updates. The application chooses how to use the preferences.

## I/O callbacks

Register `tx` and `rx` globally with `dssh_transport_set_callbacks()`.
The library delegates network I/O to the application. The optional
`rx_line` and `extra_line_cb` arguments handle the version exchange.

| Callback | Purpose |
|----------|---------|
| `tx` | Send exactly N bytes.  Block until done or `dssh_session_is_terminated(sess)`. |
| `rx` | Receive exactly N bytes.  Same contract as tx. |
| `rx_line` | Receive until CR-LF (version exchange only).  **Optional** — pass NULL to use a built-in default that calls `rx` one byte at a time. |

`tx`, `rx` and `rx_line` receive the session handle and a `cbdata` pointer.
Return zero on success and a negative error on failure. Configure callback
data with `dssh_session_set_cbdata()`.

For an orderly end of stream, `rx` may return `DSSH_ERROR_CLOSED` when
the peer closes before the first byte of the requested read. For example,
use it when the first successful `recv()` returns zero. A custom `rx_line`
may return it only before the first byte of a new line, with
`*bytes_received` set to zero. A line reader that calls `rx` one byte at a
time must translate EOF after any prefix of the line, including a lone CR,
to `DSSH_ERROR_TERMINATED`. The built-in reader does this automatically.

For a partial read, reset or local cancellation, keep returning
`DSSH_ERROR_TERMINATED` or another appropriate error. Only receive
callbacks use `DSSH_ERROR_CLOSED`. The library terminates the session and
maps that result to `DSSH_ERROR_TERMINATED` for the caller.

`extra_line_cb` receives the line, its length and callback data for each
non-SSH line preceding the peer's identification. Return zero to continue
or a negative error to abort.

Use `dssh_transport_set_tx_gather()` during global setup to send batches of
packets in one callback. The [transport header](../deucessh.h) defines the
buffer and return contracts.

**Unblock pending I/O on termination.** Once `dssh_session_is_terminated(sess)`
is true, return a negative error promptly. Otherwise cleanup can hang while
joining the receive or sender thread.

Transport I/O, line-receive, extra-line, and gather callbacks run with no
DeuceSSH mutex held.  While one of these callbacks is active, it may call only
`dssh_session_is_terminated()` on the session passed to it.  All other
`dssh_*` calls are forbidden and are rejected where the API has an error return.

For a POSIX socket, pass a pointer to the connection's descriptor as
termination callback data. Keep that storage alive until cleanup.

```c
#include <sys/socket.h>
#include "deucessh.h"

static void on_terminate(dssh_session sess, void *cbdata)
{
    (void)sess;
    int fd = *(const int *)cbdata;
    (void)shutdown(fd, SHUT_RDWR);
}

int install_termination_handler(dssh_session sess, int *fd)
{
    return dssh_session_set_terminate_cb(sess, on_terminate, fd);
}
```

The terminate callback fires exactly once (fatal error, peer disconnect,
or explicit `dssh_session_terminate()` call), from any thread, before
library condvar broadcasts.  It must not call any `dssh_*` function on
this session except `dssh_session_is_terminated()`.

## Negotiated algorithm queries

After a successful handshake, query the negotiated algorithms and both SSH
identification lines. Algorithm queries return NULL until negotiated.

```c
const char *local = dssh_transport_get_local_version(sess);
const char *peer = dssh_transport_get_remote_version(sess);
const char *kex  = dssh_transport_get_kex_name(sess);
const char *hk   = dssh_transport_get_hostkey_name(sess);
const char *enc  = dssh_transport_get_enc_name(sess, DSSH_CLIENT_TO_SERVER);
const char *mac  = dssh_transport_get_mac_name(sess, DSSH_SERVER_TO_CLIENT);
const char *comp = dssh_transport_get_comp_name(sess, DSSH_SERVER_TO_CLIENT);
```

Use `DSSH_CLIENT_TO_SERVER` or `DSSH_SERVER_TO_CLIENT` for each cipher,
MAC or compression query, regardless of the application's endpoint role.
The language field functions use the same `enum dssh_direction`.

Each call snapshots the latest negotiated selection. During rekey a selection
can be visible before its keys become active; separate calls are separate
snapshots. Algorithm names are borrowed from process-lifetime registered
definitions or the static KEX alias table. The session owns both identification
lines, including any comment and excluding CRLF. The local getter returns NULL until the line
has been sent successfully. The remote getter returns an empty string until
the peer's line arrives. Serialize identification queries with the handshake
and coordinate all handle use with session cleanup.

## Inactivity timeout

Internal waits for peer responses (channel open confirmation, channel
request replies, setup messages, rekey completion) use a configurable
timeout.  Set it after init, before start (returns `DSSH_ERROR_TOOLATE`
after start):

```c
dssh_session_set_timeout(sess, 10000);   /* 10 seconds */
```

The default is **75000 ms** (75 seconds), matching the standard BSD
TCP connect timeout.  Values <= 0 disable the timeout (wait
indefinitely). A timed-out channel reply yields `DSSH_ERROR_TIMEOUT` from
the [error-returning setup calls](channels.md#channel-setup-errors).
The channel timeout itself is recoverable. A rekey timeout terminates the
session. For time-based rekey policy, see [rekeying](protocol-notes.md#rekeying).

## Thread safety

**Global setup:** serialize registration, global setters and builtin key
replacement in the application, and finish before the first session-init attempt.
Before freeze, serialize key utilities with replacement; same-thread password
callback replacement remains allowed. First-session initialization must not be
nested inside mutable setup. A permitted session-init attempt permanently freezes
setup before allocation, even if it returns NULL. After setup, independent
sessions may be constructed concurrently. After freeze, builtin key reads/exports
may run concurrently using immutable keys; coordinate destination files.

**Each session before `dssh_session_start()`**: serialize its handshake and auth
calls. Different sessions are independent.

**After `dssh_session_start()`**: the demux thread handles all receiving.
The application calls `poll()` / `read()` / `write()` from any
thread.  Per-channel `buf_mtx` protects buffer access; `poll_cnd`
wakes waiters.  Transport sends use a short state mutex to hand off exclusive
packet-engine ownership; packet construction, cryptographic callbacks, and
application I/O callbacks run after that mutex is released.

During rekey, channel data stays queued until NEWKEYS completes. Direct ZC
callers reserve the session packet engine and send synchronously.

The library calls `abort()` if it cannot release a valid owned mutex,
join an owned demux or sender thread under the lifecycle preconditions,
or wake internal waiters during termination. Ordinary notification errors
terminate the session through this required wake path. Resource, I/O,
acquisition and timeout errors retain their documented handling.

**ZC callback restrictions:** The data callback and event callback
run on the demux thread.  They MUST NOT call any TX function
(`dssh_chan_write`, `dssh_chan_zc_getbuf`, `dssh_chan_close`, etc.)
— enforced at runtime via a thread-local guard.

## Session termination

```c
/* Graceful disconnect (sends SSH_MSG_DISCONNECT to peer): */
dssh_transport_disconnect(sess,
    DSSH_DISCONNECT_BY_APPLICATION, "goodbye");

/* Non-graceful (just sets terminate flag, no wire message): */
dssh_session_terminate(sess);

/* Query: */
if (dssh_session_is_terminated(sess)) { /* ... */ }
```

`dssh_transport_disconnect()` sends a disconnect message (best-effort)
and sets the terminate flag.  `dssh_session_terminate()` sets the flag
without sending anything.

After termination and before cleanup, query the peer's disconnect reason
even if no diagnostic callback was installed.

```c
uint32_t reason = dssh_session_get_disconnect_reason(sess);
if (reason != 0)
    fprintf(stderr, "Peer disconnect %" PRIu32 " (%s)\n",
        reason, dssh_disconnect_strerror(reason));
```

Only a valid incoming `SSH_MSG_DISCONNECT` sets the reason. Zero means no
such message has been received. Private codes are preserved.
`dssh_disconnect_strerror()` returns a static description of the numeric
code. The peer's own message and language remain available through the
diagnostic callback.

`dssh_session_stop()` requests termination, joins the demux and stream sender threads and
frees channel resources. `dssh_session_cleanup()` also stops the session
before freeing its transport state. First stop and join application threads
using the session or its channels, and serialize start, stop and cleanup calls.
The application's I/O callbacks must return promptly after termination.

Lifecycle calls made during a callback on the session or while the caller
owns its zero-copy TX reservation defer destruction; the owner must call
stop or cleanup again after that context ends. The restrictions on I/O,
logging and termination callbacks still apply.

## Error handling

Most operations return zero on success and a negative `DSSH_ERROR_*` code
on failure. Check each function's return contract in the public headers.
For example, channel reads and writes return byte counts, and client
authentication can return `DSSH_AUTH_PARTIAL` or `DSSH_AUTH_CONTINUE`.
Only `DSSH_AUTH_SUCCESS` completes authentication. Handle-returning
constructors such as `dssh_session_init()` return NULL on failure.

The transport layer sends `SSH_MSG_DISCONNECT` on
protocol errors (negotiation failure, MAC mismatch) before returning.
`dssh_strerror()` maps these codes to generic static strings; structured
diagnostics provide operation-specific context when enabled.

Received `SSH_MSG_DISCONNECT` from the peer returns
`DSSH_ERROR_TERMINATED`.  Transport messages (`IGNORE`, `DEBUG`,
`UNIMPLEMENTED`), global requests (`GLOBAL_REQUEST`), and peer-
initiated rekey (`KEXINIT`) are handled transparently by the library
and never returned to the caller.

See [deucessh.h](../deucessh.h) for the complete error list. The calling
context determines how to handle a negative result.

| Result | Typical next step |
| --- | --- |
| `DSSH_ERROR_NOMORE` | Wait for [readiness](channels.md#poll-events) on a stream or try accepting again when a channel arrives. |
| `DSSH_ERROR_REJECTED` | Inspect the requested operation. A peer can refuse a channel while the session remains usable. |
| `DSSH_ERROR_TIMEOUT` | Check the [deadline that expired](#inactivity-timeout) and the session state. |
| `DSSH_ERROR_TERMINATED` | Check the channel and session state. A closed channel can leave other channels usable. |
| `DSSH_ERROR_INVALID` | Check arguments and operation context. The same code can also describe invalid peer data. |

## Optional callbacks

Set these on the session after init, before start.  All return 0 on
success or `DSSH_ERROR_TOOLATE` if `dssh_session_start()` has already
been called:

```c
dssh_session_set_debug_cb(sess, my_debug_handler, my_context);
dssh_session_set_unimplemented_cb(sess, my_unimpl_handler, my_context);
dssh_session_set_banner_cb(sess, my_banner_handler, my_context);
dssh_session_set_global_request_cb(sess, my_global_req_handler, my_context);
dssh_session_set_terminate_cb(sess, my_terminate_handler, my_context);
```

### Structured diagnostics

The optional per-session log callback receives records at the selected
level and every more severe level. The default `DSSH_LOG_ERROR` includes
`DSSH_LOG_CRITICAL`. Select `DSSH_LOG_CRITICAL` alone to isolate confirmed
application mistakes.

| Level | Intended use |
| --- | --- |
| `DSSH_LOG_CRITICAL` | The application violated an API contract, such as starting the connection layer twice or returning an invalid callback status. |
| `DSSH_LOG_ERROR` | An operation failed unexpectedly. |
| `DSSH_LOG_WARNING` | The library handled an abnormal condition, such as a malformed channel message or a peer closing the transport with active channels. |
| `DSSH_LOG_DEBUG` | Normal activity, expected outcomes such as a request for another authentication method, and extra diagnostic context. |

The table lists the levels in severity order. Their numeric values preserve
the original ABI, so use the named constants when checking `record->level`.
For example, a positive return from a receive callback violates its contract
and produces CRITICAL. A negative `DSSH_ERROR_INVALID` from that callback
and a malformed peer identification can both produce ERROR. Use the API
return value to determine whether an operation succeeded. Some failures
produce several records and others only a return value.

A well-formed peer disconnect with reason `DSSH_DISCONNECT_BY_APPLICATION`
(11) produces a DEBUG record with the peer's reason, description and
language. Other peer disconnects and malformed disconnect packets produce
ERROR records. A peer ending the session during a required exchange can
still cause an operation error. The disconnect reason remains available
through `dssh_session_get_disconnect_reason()` at every log level.

An orderly transport EOF reported with `DSSH_ERROR_CLOSED` between
packets or before a new identification or preamble line produces a
library record with that code and no SSH disconnect reason. The level is
WARNING during handshake, authentication or rekey. It is also WARNING
if any channel is opening, open or waiting for a reciprocal close.
Otherwise it is DEBUG. The library checks both directions of the channel
close exchange even after the application releases the channel handle.
EOF within a line or packet, including before a packet body, tag or MAC,
remains an ERROR. A receive callback returning `DSSH_ERROR_TERMINATED`
on an active session still produces ERROR.

Termination summaries, including cleanup of an already terminated
session, use DEBUG. So does an intentional `DSSH_AUTH_DISCONNECT`
decision by a server authentication callback. An I/O timeout while sending
the disconnect still produces an ERROR. See the [log level audit](audit-log-levels.md)
for the affected paths and regression tests.

Use `dssh_session_set_log_level()` to change the threshold. This example
enables CRITICAL, ERROR and WARNING records.

```c
#include "deucessh.h"

/* Application sink. Copy any record data needed after the callback. */
void save_record(void *state, const struct dssh_log_record *record);

static dssh_log_action
my_log(const struct dssh_log_record *record, void *cbdata)
{
    /* message and language are length-delimited, callback-lifetime data. */
    save_record(cbdata, record);
    return DSSH_LOG_LOCAL_ONLY;
}

int install_logger(dssh_session sess, void *state)
{
	int ret = dssh_session_set_log_cb(sess, my_log, state);
	if (ret == 0)
		ret = dssh_session_set_log_level(sess, DSSH_LOG_WARNING);
	return ret;
}
```

Install the callback before calling `dssh_transport_handshake()` to capture
handshake failures. The message identifies the failed stage and, when
available, the specific cause. For example, a hyphen in the peer's software
version produces the following error at the default log level.

```text
SSH transport handshake failed during Protocol Version Exchange: peer software version contains a prohibited hyphen (Invalid value)
```

The record's `error_code` remains `DSSH_ERROR_INVALID` in this example.
Use the code for program logic and the message for diagnostics. Authentication
errors identify the method or service exchange, and connection dispatch
warnings identify the malformed SSH message. The library does not include
rejected identification lines, passwords, or other authentication data in
these messages.

The callback runs synchronously on the API caller, demux, or sender thread that
owns the event, with no library mutex held.  Calls for one session may
overlap, so applications retaining a shared list must synchronize their
own storage.  The callback must be quick, must copy retained strings, and
must not call a `dssh_*` function on the same session.

Returning `DSSH_LOG_SEND_DEBUG` or
`DSSH_LOG_SEND_DEBUG_ALWAYS_DISPLAY` requests best-effort forwarding of
a local record as `SSH_MSG_DEBUG`.  Forwarding is bounded and may be
silently skipped; peer-originated records are never echoed.  An actual
wire-send failure remains fatal to the transport.  Peer text is untrusted
and applications must filter control characters before displaying it.

When no callback is installed, diagnostic formatting, message copying,
queue allocation, and queue locking are skipped.  Suppressed warning and
debug records are gated before their formatting arguments are evaluated.

### Wire tracing

Build with `-DDSSH_TRACE_WIRE` (e.g.
`-DCMAKE_C_FLAGS=-DDSSH_TRACE_WIRE`) to deliver packet metadata through the
session's diagnostic callback at `DSSH_LOG_DEBUG`. Configure that callback and
debug level before traffic. Records are local, prefixed `[dssh-wire]`, and report `tx msg_type=N len=M` or `rx msg_type=N len=M`, where
N is the SSH message type number (RFC 4253 / 4254, e.g. 20
KEXINIT, 21 NEWKEYS, 91 CHANNEL_OPEN_CONFIRMATION, 93
CHANNEL_WINDOW_ADJUST, 94 CHANNEL_DATA, 95 CHANNEL_EXTENDED_DATA,
99 CHANNEL_SUCCESS) and M is the SSH-payload length.  Default
builds compile the macro to a no-op with no overhead.

## Secure memory

`dssh_cleanse()` scrubs a buffer to remove sensitive data (passwords,
keys).  It resists compiler dead-store optimization and does not
require the application to link against OpenSSL.

```c
char password[64];
/* ... fill password ... */
dssh_auth_password(sess, "user", password, NULL, NULL);
dssh_cleanse(password, sizeof(password));
```

Do not `realloc()` password buffers — the old allocation won't be
scrubbed.

## Library version

`<deucessh.h>` provides the header version as `DSSH_VERSION_STRING` and
as three integers for use in `#if` expressions, `DSSH_VERSION_MAJOR`,
`DSSH_VERSION_MINOR` and `DSSH_VERSION_PATCH`. Use
`#if DSSH_VERSION_AT_LEAST(1, 0, 0)` to compare the header version at
compile time.

```c
printf("DeuceSSH headers %s, linked library %s\n",
    DSSH_VERSION_STRING, dssh_version());
const char *runtime = dssh_crypto_backend_version();
printf("Crypto backend %s %s\n", dssh_crypto_backend(),
    runtime != NULL ? runtime : "(version unavailable)");
```

`dssh_version()` returns the linked library's version (for example, `"1.1.0"`).
It requires no initialization and returns a library-owned string with static
storage duration. Customizing the SSH identification string leaves it unchanged.

`dssh_crypto_backend()` identifies the built-in backend as `"Botan"` or
`"OpenSSL"`. `dssh_crypto_backend_version()` asks that backend for its runtime
version and returns NULL if unavailable. Both queries work before session
initialization and return borrowed strings for diagnostics.

## Building and linking

See [Building](../README.md#building) for the commands and installed targets.

CMake selects C17 when supported. On macOS x86 only, a compiler without
C17 mode may use C11 instead. Library targets, tests, and capability probes
use the same dialect. When `timespec_get()` / `TIME_UTC` are unavailable in the
build's feature namespace, a private POSIX shim uses
`clock_gettime(CLOCK_REALTIME)` instead (including on macOS 10.14). Atomics
remain required; selecting C11 does not supply missing SDK functions.

On ELF systems the build produces `libdeucessh.a` and `libdeucessh.so`.
The package version is 1.1.0 and the shared-library ABI major is 1.
Functions published in 1.0 retain the `DEUCESSH_1.0` symbol version on ELF and
the `_v1_0` suffix on macOS and Windows. AEAD registration, the channel open policy
setter and the four channel `_ex` functions use `DEUCESSH_1.1` and `_v1_1`. Ordinary C calls keep their
existing spelling through the public headers. Install `deucessh-abi.h` with
the other headers, and rebuild pre-1.0 consumers. Link DeuceSSH explicitly at
the final consumer link so its ABI requirements are recorded. See the
[ABI policy](audit-dsohowto.md#symbol-versioning-plan).
On MSVC the static archive is `deucessh-static.lib`; `deucessh.lib` is the DLL
import library. The CMake static/shared target names remain unchanged.

ELF shared builds apply `-z nodlopen` when the linker supports it. Link the
library as a program dependency; late loading with `dlopen` is unsupported in
that configuration. macOS and Windows do not use this ELF flag.
