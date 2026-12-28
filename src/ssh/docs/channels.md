# Channels

[DeuceSSH](../README.md) · [Session API](api.md) · [Authentication](authentication.md) · [Modules](modules.md) · [Protocol notes](protocol-notes.md)

After [session startup](api.md#session-lifecycle), open or accept a channel
for each shell, command or subsystem. The terminal request selects the
channel's purpose. The application selects the I/O model independently.
See [deucessh-conn.h](../deucessh-conn.h) for signatures and callback restrictions.

- **Setup** · [Open](#opening-a-channel) · [Setup errors](#channel-setup-errors) · [Accept](#accepting-a-channel)
- **Data** · [Stream I/O](#stream-io) · [Polling](#poll-events) · [Windowing](#windowing) · [Zero-copy I/O](#zero-copy-io)
- **Lifecycle** · [Events](#events) · [Controls](#control-messages) · [Half-close and close](#half-close-and-close)

## Opening a channel

A `dssh_session` and its `dssh_channel` handles are opaque. Open a stream
with `dssh_chan_open()` or choose [zero-copy I/O](#zero-copy-io) with
`dssh_chan_zc_open()`. Both have [error-returning variants](#channel-setup-errors).

### Building an exec channel

This helper expects an authenticated session whose demux worker is running.
The builder copies the command. Opening snapshots the parameters, so the caller
can free its builder after open returns. A successful returned handle belongs
to the caller until close or session shutdown.

```c
#include "deucessh-conn.h"

int example_open_exec(dssh_session session, const char *command, dssh_channel *out)
{
    if (out == NULL)
        return DSSH_ERROR_INVALID;
    *out = NULL;
    struct dssh_chan_params params;
    int ret = dssh_chan_params_init(&params, DSSH_CHAN_EXEC);
    if (ret != 0)
        return ret;
    ret = dssh_chan_params_set_command(&params, command);
    if (ret == 0)
        ret = dssh_chan_open_ex(session, &params, out);
    dssh_chan_params_free(&params);
    return ret;
}
```

Shell channels use `DSSH_CHAN_SHELL`; configure PTY, terminal size/modes and
environment through the builder before open. Subsystems use
`DSSH_CHAN_SUBSYSTEM` and `dssh_chan_params_set_subsystem()`.

### Channel setup errors

Use the `_ex` functions when the caller needs to distinguish a refusal, a
timeout or a local failure. Each takes the same inputs as its handle-returning
counterpart and a final `dssh_channel *out`. Pass a valid output pointer.
Success returns zero and stores the new channel. Failure returns a negative
error code and sets `*out` to NULL. Each concurrent open on the same
session gets its own status and handle. The original functions still
return NULL for every failure.

| Operation | Function |
| --- | --- |
| Open a stream | `dssh_chan_open_ex(sess, &params, &ch)` |
| Choose the initial TX buffer size | `dssh_chan_open_with_tx_buffer_ex(sess, &params, bytes, &ch)` |
| Open a zero-copy channel | `dssh_chan_zc_open_ex(sess, &params, cb, cbdata, &ch)` |
| Accept an incoming channel | `dssh_chan_accept_ex(sess, &cbs, timeout_ms, &ch)` |

An outgoing open returns `DSSH_ERROR_REJECTED` when the peer refuses the
channel or a required setup request. A reply timeout returns
`DSSH_ERROR_TIMEOUT`. Local failures include invalid arguments
(`DSSH_ERROR_INVALID`), an unstarted connection layer or failed initialization
(`DSSH_ERROR_INIT`), allocation failure (`DSSH_ERROR_ALLOC`) and exhaustion of
available channel IDs (`DSSH_ERROR_TOOMANY`). A terminated session reports
`DSSH_ERROR_TERMINATED`. Other transport and setup errors can propagate too.

### Channel parameters

Initialize a builder with `dssh_chan_params_init()`, check each setter and
release the builder after open, including on failure. This example
configures the terminal, window size and environment on an initialized
shell builder.

```c
#include "deucessh-conn.h"

int configure_shell(struct dssh_chan_params *params)
{
    int ret = dssh_chan_params_set_term(params, "xterm-256color");
    if (ret == 0)
        ret = dssh_chan_params_set_size(params, 80, 24, 0, 0);
    if (ret == 0)
        ret = dssh_chan_params_set_mode(params, 53, 1); /* ECHO */
    if (ret == 0)
        ret = dssh_chan_params_set_max_window(params, 4 * 1024 * 1024);
    if (ret == 0)
        ret = dssh_chan_params_add_env(params, "LANG", "en_US.UTF-8");
    return ret;
}
```

| Function | Purpose |
|----------|---------|
| `dssh_chan_params_init(p, type)` | Set type and defaults |
| `dssh_chan_params_free(p)` | Release heap storage |
| `dssh_chan_params_set_max_window(p, max)` | Local receive window in bytes (0 = 2 MiB default). See [Windowing](#windowing). |
| `dssh_chan_params_set_pty(p, enable)` | Enable/disable PTY |
| `dssh_chan_params_set_accept_early_data(p, enable)` | [Allow early data](protocol-notes.md#early-channel-data) for affected shell/exec servers |
| `dssh_chan_params_set_term(p, term)` | Terminal type string |
| `dssh_chan_params_set_size(p, cols, rows, wpx, hpx)` | Terminal dimensions |
| `dssh_chan_params_set_mode(p, opcode, value)` | Terminal mode (RFC 4254 s8) |
| `dssh_chan_params_set_command(p, cmd)` | Exec command (DSSH_CHAN_EXEC) |
| `dssh_chan_params_set_subsystem(p, name)` | Subsystem name (DSSH_CHAN_SUBSYSTEM) |
| `dssh_chan_params_add_env(p, name, value)` | Environment variable |

The builder defaults to `term="dumb"`, dimensions `0x0`, no terminal modes
and no environment variables. Only shell channels request a PTY by default.

Environment requests use `want_reply=false`. Channel opening does not wait for
environment acknowledgments or report whether the peer accepted a variable;
local allocation and send errors still fail the open.

See the [wire sequence](protocol-notes.md#open-sequence) for how the
initial zero receive window protects setup. Subsystem channels always use
this behavior, even in zero-copy mode.

### Terminal modes

`dssh_chan_params_set_mode()` accumulates opcode/value pairs. Replacing a
mode reuses its storage. Use nonzero opcodes. The encoder supplies
[TTY_OP_END and wire ordering](protocol-notes.md#terminal-modes).
Invalid metadata is rejected before channel allocation.

RFC 8160 assigns opcode 42 to IUTF8: value 0 disables it and value 1 enables
it. An application that knows its terminal's state should supply it before
opening a PTY. For example:

```c
#include "deucessh-conn.h"

int configure_terminal_utf8(struct dssh_chan_params *params, bool enabled)
{
    return dssh_chan_params_set_mode(params, 42, enabled ? 1 : 0);
}
```

Check that return value before opening the channel. The generic mode builder
preserves uint32 values; it does not enforce device-specific mode policy.
The library does not inspect or configure a local terminal, choose IUTF8 by
default, or decode channel bytes as text. A server may ignore unsupported modes;
its application interprets the accepted PTY parameters. The client example
leaves terminal modes unspecified because it does not query terminal state.

### Channel getters

After open or accept, use `dssh_chan_get_type(ch)` to distinguish shell,
exec and subsystem channels. `dssh_chan_get_command(ch)` returns the exec
command and `dssh_chan_get_subsystem(ch)` returns the subsystem name.
Each returns NULL for other channel types. Check `dssh_chan_has_pty(ch)`
before reading the retained parameters with `dssh_chan_get_pty(ch)`.

## Accepting a channel

`dssh_chan_accept()` receives incoming channels via callback-driven
setup.  The library drives the setup state machine and populates
a `struct dssh_chan_params` as requests arrive.

With `dssh_chan_accept_ex()`, a zero timeout and an empty incoming queue
return `DSSH_ERROR_NOMORE`. A positive timeout that expires returns
`DSSH_ERROR_TIMEOUT`. A negative timeout waits indefinitely for an open.
This timeout applies to each wait for an incoming open. Once setup begins,
the session timeout applies. A normal policy refusal or a cancelled setup
continues the accept loop in the same call.

### Refusing a channel before confirmation

To apply a connection-wide policy, register a `dssh_channel_open_cb` on
the server before `dssh_session_start()`. Pass NULL to clear it. By default,
eligible opens proceed directly to channel setup.

```c
static int
allow_channel(void *cbdata)
{
    const bool *accept_more = cbdata;
    return *accept_more ? 0 : DSSH_ERROR_REJECTED;
}
```

For a single acceptor, pass a pointer to a flag in the connection state
with `dssh_session_set_channel_open_cb(sess, allow_channel, &state.accept_more)`.
Keep the state alive for all accept calls. Synchronize access if other
threads share it.

The application must keep calling `dssh_chan_accept()` to service queued
opens. Its thread calls the policy without library locks before allocating
the channel or sending confirmation. Zero permits setup. A negative return
sends `SSH_MSG_CHANNEL_OPEN_FAILURE` with `SSH_OPEN_ADMINISTRATIVELY_PROHIBITED`
and continues waiting for another open in the same accept call. A positive
return is invalid and causes refusal followed by a NULL return from accept.
The `_ex` variant reports `DSSH_ERROR_INVALID` if that refusal succeeds.

For example, after accepting SFTP as the first channel, the application can
clear `accept_more` to refuse additional channels. If a shell is allowed a
second channel for SFTP, keep the flag set and check the subsystem name in
the terminal callback. The initial SSH `session` open carries no command
or subsystem name.

### Accept callbacks

```c
struct dssh_chan_accept_cbs cbs = {
    .pty_req = my_pty_cb,
    .env = my_env_cb,
    .shell = my_shell_cb,
    .exec = my_exec_cb,
    .subsystem = my_sub_cb,
    .cbdata = my_context,
};

dssh_channel ch = dssh_chan_accept(sess, &cbs, -1);
```

See [NULL callback behavior](#null-callback-behavior) for default decisions.
Setup callbacks (`pty_req`, `env`) receive the accumulated params
and return 0 to accept, negative to reject.  Terminal request
callbacks (`shell`, `exec`, `subsystem`) additionally receive a
`struct dssh_chan_accept_result` to set the I/O model:

```c
static int
my_shell_cb(dssh_channel ch,
    const struct dssh_chan_params *params,
    struct dssh_chan_accept_result *result, void *cbdata)
{
    /* Budget 4 KiB for each RX ring and 4 KiB of TX payload for this shell. */
    result->max_window = 4096;
    return 0;  /* accept */
}
```

Setup callbacks run on the accept caller thread with no library mutex held.
The channel and accumulated parameters are borrowed for that invocation;
getters on the callback handle show those parameters. Event/BREAK callback and limit
setters are available. Same-session channel I/O, polling, TX reservations and
nested open/accept are rejected. Independent sessions remain available.
Do not hand the handle to another thread before accept returns successfully.

Calling `dssh_chan_close(ch, exit_code)` in its setup callback records whole-channel
cancellation and returns 0; the exit code is unused before startup. Do not use the
handle again. After the callback returns, the acceptor sends the required
rejection/CLOSE, retires the channel and continues accepting. Cancellation takes
precedence over a nonnegative callback return. A negative PTY/env return without
cancellation rejects only that request; a negative terminal return rejects the
channel. Session termination, stop and cleanup retain their deferred lifecycle
behavior. Successful setup publishes owned parameters before normal callbacks
can run, including callbacks that run before accept returns.

### NULL callback behavior

| Callback | If NULL |
|----------|---------|
| `pty_req` | Auto-accept (benign) |
| `env` | Auto-reject (security: uncontrolled env vars) |
| `shell` | Auto-reject |
| `exec` | Auto-reject |
| `subsystem` | Auto-reject |

The minimal useful server sets one terminal callback:

```c
struct dssh_chan_accept_cbs cbs = { .shell = my_shell_cb };
dssh_channel ch = dssh_chan_accept(sess, &cbs, -1);
```

### ZC mode on accept

For zero-copy accept, set `zc_cb` in the result struct:

```c
#include "deucessh-conn.h"

/* Use the receive callback from the zero-copy example below. */
static uint32_t my_zc_cb(dssh_channel, int, const uint8_t *, size_t, void *);

static int
my_subsystem_cb(dssh_channel ch,
    const struct dssh_chan_params *params,
    struct dssh_chan_accept_result *result, void *cbdata)
{
    result->zc_cb = my_zc_cb;
    result->zc_cbdata = cbdata;
    return 0;
}
```

See the [request ordering rules](protocol-notes.md#lifecycle-enforcement)
for duplicate PTY requests and post-setup behavior.

## Stream I/O

Use stream 0 for standard input or output and stream 1 for standard error.
A successful read or write can be short. Check for a negative error before
converting a result to `size_t`.

| Operation | Call |
| --- | --- |
| Read stdout | `dssh_chan_read(ch, 0, buf, sizeof(buf))` |
| Read stderr | `dssh_chan_read(ch, 1, buf, sizeof(buf))` |
| Peek at available stdout bytes | `dssh_chan_read(ch, 0, NULL, 0)` |
| Write stdin or stdout | `dssh_chan_write(ch, 0, buf, len)` |
| Write stderr on the server | `dssh_chan_write(ch, 1, buf, len)` |

Return values follow non-blocking POSIX semantics:
- `> 0`: bytes read, or bytes accepted for asynchronous transmission
- `0`: read — EOF (peer sent `CHANNEL_EOF` / `CHANNEL_CLOSE`, or
  the session has terminated and the bytebuf is drained).
  Write — only when `bufsz == 0`.
- `DSSH_ERROR_NOMORE`: would block (analogous to POSIX
  `-1/EAGAIN`).  Read returns this when the bytebuf is empty but
  no EOF has arrived. Write returns it when the local TX queue is full.
  Other channels cannot consume the capacity reported by a writable poll.
  Writers and size changes on the same channel require application serialization
  when relying on that result.
- `< 0` (other): `DSSH_ERROR_*`

The peek form (`buf == NULL, bufsz == 0`) always returns the
non-negative byte count; it never returns `NOMORE`.

Once a read delivers bytes, it returns their count. If returning receive credit
then fails, the channel retains the first error. The next non-NULL read with
nonzero capacity on either stream reports that error once, without copying or
consuming data. Peeks preserve it. A subsequent positive-capacity read retries
queued credit, even when its stream buffer is empty, so recovery needs no new
application data send. A same-thread zero-copy reservation for another session
must be finished or canceled before reading data; availability peeks remain
available. A reservation on the same session is preserved, with credit queued
until its owner finishes or cancels it.

### Poll events

| Flag | Meaning |
|------|---------|
| `DSSH_POLL_READ` | stdout data, EOF, or a retained read error available |
| `DSSH_POLL_READEXT` | stderr data, EOF, or a retained read error available |
| `DSSH_POLL_WRITE` | a nonempty write on this thread can accept bytes or report an error other than `DSSH_ERROR_NOMORE` |
| `DSSH_POLL_CONTROL` | a signal, window-change, or BREAK can acquire the packet engine immediately or report an immediate error |
| `DSSH_POLL_DRAINED` | no local stream data or requested EOF remains to transmit |
| `DSSH_POLL_EVENT` | event ready (signal, window-change, etc.) |

`dssh_chan_poll(ch, events, timeout_ms)` waits for any flag in `events`.
Pass one flag or combine several with `|`. A positive timeout gives the
whole call one deadline in milliseconds, zero checks once, and a negative
timeout waits indefinitely. A positive result contains all requested flags
that are ready. Each bit is an independent choice from the same snapshot.
Performing one operation can change readiness for the others. For example,
when WRITE and CONTROL are both ready, a write can put data ahead of a
subsequent signal. Poll again after the write if the signal must avoid a wait.
Check for a negative error before testing the bits.

A timed poll returns zero if no requested flag is ready by the deadline.
If the clock cannot supply the deadline, the poll can still report flags
already ready. A pending receive-credit error makes the requested read
directions ready even if their buffers are empty.

If a nonempty write returns `DSSH_ERROR_NOMORE`, poll for `DSSH_POLL_WRITE`
to wait for room in the local TX queue. If the write would immediately
report another error, poll returns `DSSH_POLL_WRITE` even with a full queue.
The subsequent write reports the error. For example, a thread holding a
zero-copy TX reservation gets `DSSH_POLL_WRITE` because its own stream write
would return `DSSH_ERROR_INVALID`.

If the peer advertises a maximum channel packet size of zero, an open stream
channel reports `DSSH_POLL_WRITE` immediately. Every nonempty write exceeds
that fixed limit and returns `DSSH_ERROR_TOOLONG`. Reads and channel controls
remain available.

`DSSH_POLL_DRAINED` is ready when this channel has no data or requested EOF
left to send. Data waiting for peer credit is still pending. If the channel
closes or the session terminates, discarded output ceases to be pending.
A send already in flight stays pending until it returns. Both successful
transmission and discarding the last queued bytes can therefore make the
same flag ready.

For example, a poll for `DSSH_POLL_WRITE | DSSH_POLL_DRAINED` returns both
flags if the peer closes while all remaining output is queued. If a send is
still in flight, the same poll returns `DSSH_POLL_WRITE` immediately. The
caller can then poll for `DSSH_POLL_DRAINED` alone to wait for that send.

On session termination, each requested read or write flag becomes ready.
Reads report any retained error, deliver buffered bytes, then return zero
for EOF. A nonempty write returns a negative error. An event-only poll
returns `DSSH_POLL_EVENT` for a queued event or zero if none remains.

In a callback that permits polling on the demux thread, waiting delays
incoming window adjustments until the callback returns. An outstanding
zero-copy TX reservation keeps the session sender from transmitting queued
bytes until the owner sends or cancels it.

A local half-close wakes write pollers as soon as it seals the write side.
A peer CLOSE also wakes them. A nonempty write then returns
`DSSH_ERROR_TERMINATED` while the session can continue serving other channels.
Peer EOF alone leaves the local write side open.

### Windowing

`max_window` sets how many bytes the peer may send on this channel before
it needs more credit. Ordinary data and stderr share one receive window.
The peer sets its own receive window for data you send. Set the local window
with `dssh_chan_params_set_max_window()` when opening a channel or with
`result->max_window` in the server's terminal request callback. Zero selects
the 2 MiB default.

In stream mode, the peer can spend the entire window on either stream, so
DeuceSSH allocates two receive rings, each the size of the window. A 64 KiB
window costs 128 KiB of receive storage per channel. A larger window lets the
peer send more while a credit update is in transit and costs more memory
for every open stream channel.

As the application drains the rings, DeuceSSH sends `WINDOW_ADJUST` when
outstanding credit falls below half the target and both rings have space
for the additional credit. If the reader stalls, the peer eventually uses
up that channel's credit. The receive thread can keep dispatching packets
for other channels. Window arithmetic is clamped at 2^32-1.

### Stream transmit capacity and live sizing

Each stream channel has a bounded TX queue shared by its ordinary and stderr
writes. A successful write accepts a prefix that the application may immediately
reuse. The session sender transmits those bytes in order when the peer grants
credit. Queued and in-flight bytes count against the local limit until the
transport callback completes. A blocked send or rekey allows other stream
channels to continue accepting writes into their own queues. When the packet
engine is idle, an eligible write copies directly into the transport packet.
The sender completes both paths. If a data or EOF transmission fails fatally,
the session terminates and the diagnostic callback receives the send error code.
If the active key reaches its hard packet limit and refuses a stream send,
the session terminates and wakes drain waiters.
After a successful rekey, the sender splits queued data to fit the new packet
capacity and the available peer credit.
Serialize competing writers and size changes on the same channel when relying
on a poll result.

The public zero-copy calls reserve the packet engine and complete the send on
the calling thread.

The initial TX limit inherits the effective local RX window. An application
can select a different initial limit with `dssh_chan_open_with_tx_buffer()`
or call `dssh_chan_set_tx_buffer_size()` inside a server terminal request
callback. Stream storage is allocated at setup. Budget for two receive rings,
one TX ring, and one stream-identification bit per TX payload byte.

On a live stream channel, `dssh_chan_set_tx_buffer_size(ch, bytes)` and
`dssh_chan_set_rx_window(ch, bytes)` take independent positive byte counts.
If this thread holds a buffer from `dssh_chan_zc_getbuf(a, ...)`, it can call
`dssh_chan_set_rx_window(b, bytes)` when both channels were opened or accepted
with the same `dssh_session` handle. If you used different handles, first call
`dssh_chan_zc_send(a, len)` or `dssh_chan_zc_cancel(a)`. Each successful
`dssh_session_init()` call creates a separate handle, even for the same host.
The existing rings stay usable while the library allocates new storage. Under
the channel's buffer mutex it copies the currently queued bytes in order and
installs the new ring. During a resize, budget for both allocations.
A larger limit takes effect once the TX ring or both RX rings have sufficient
storage. If the second RX allocation fails, the previous window and buffered
data remain valid. Retrying reuses the first ring's additional space.
A concurrent setter that supersedes an allocation in progress causes the
earlier setter to return `DSSH_ERROR_TOOLATE`.

A smaller TX limit restricts new writes immediately. A smaller RX target
reduces an unsent window adjustment to fit the new target. Credit already
advertised or in flight remains committed.
If outstanding obligations prevent immediate reclamation, a per-session worker
shrinks the rings once their contents and obligations fit. The session starts
this worker on the first deferred shrink. A quiet peer can defer an RX shrink
until the peer spends that credit or sends EOF or CLOSE. After a deferred
allocation failure, the next applicable stream operation reports the error.
An immediate failure to reclaim storage is reported by the setter. In both
cases the smaller limit still applies and repeating the setter retries reclamation.
Before an ordinary `dssh_chan_close()`, wait for all other application calls
on the channel, including both size setters, to return. A setter can return while
the library still has a deferred shrink to perform. Close cancels queued
shrinks and waits for any shrink the library worker has already started.

## Events

Signal, window-change, EOF, close, exit-status and exit-signal are delivered
independently of channel data. Choose polling or a callback for each
channel. BREAK uses a [dedicated handler](#receiving-break-requests).
See [notification rules](protocol-notes.md#notifications) for reply behavior.

### Poll + read_event

```c
int ev = dssh_chan_poll(ch,
    DSSH_POLL_READ | DSSH_POLL_READEXT | DSSH_POLL_EVENT, -1);

if (ev < 0)
    return ev;

if (ev & DSSH_POLL_EVENT) {
    struct dssh_chan_event event;
    int ret = dssh_chan_read_event(ch, &event);
    if (ret < 0)
        return ret;

    /* Unread bytes preceding the event when poll froze it. */
    drain_stdout(ch, event.stdout_pos);
    drain_stderr(ch, event.stderr_pos);

    switch (event.type) {
    case DSSH_EVENT_SIGNAL:
        printf("Signal bytes:");
        for (size_t i = 0; i < event.signal.name.len; i++) {
            unsigned int byte = event.signal.name.data[i];
            printf(" %02x", byte);
        }
        printf("\n");
        break;
    case DSSH_EVENT_WINDOW_CHANGE:
        resize(event.window_change.cols, event.window_change.rows);
        break;
    case DSSH_EVENT_EXIT_STATUS:
        exit_code = event.exit_status.exit_code;
        break;
    default:
        break;  /* Handle other event types as needed. */
    }
    continue;  /* poll again — might be more events */
}
```

One event per poll/read_event cycle.  If multiple events are pending,
the next poll returns `DSSH_POLL_EVENT` immediately.

Stream positions are advisory — the app can drain to the position for
correlation, or ignore positions entirely.

Borrowed `dssh_bytes` views (`signal.name`, `exit_signal.signal_name`,
`exit_signal.error_message`, `exit_signal.language`) preserve exact accepted
bytes and lengths, including embedded zero bytes, without a terminator promise.
Empty views have NULL data and zero length. Never free or release these views;
copy bytes you retain beyond their lifetime. They are valid until the next
`dssh_chan_read_event()` or `dssh_chan_poll()` on the same channel.

### Event callback (optional)

For direct delivery on the demux thread, install an event callback.

```c
dssh_chan_set_event_cb(ch, my_event_cb, my_context);

/* Or set a default for all channels on the session: */
dssh_session_set_event_cb(sess, my_event_cb, my_context);
```

The callback consumes each newly published event, in wire order, without also
adding it to the poll queue. Its positions are cumulative bytes delivered on
each stream before the event, saturating at `SIZE_MAX`. The event and its strings
are valid only during that invocation. Callbacks run without library mutexes
and must be fast; queue work for another thread instead of calling channel I/O,
poll/read_event, open/accept, or TX functions.

The setter replaces the callback and context as a pair. An invocation that
already captured the old pair may finish after the setter returns; keep that
code and context alive until it finishes. Installing a callback leaves existing
queued or frozen poll events available. Removing it with a NULL callback sends
future events to the poll queue. A poll event's positions retain their separate
meaning: unread bytes when that event is frozen by poll.

## Control messages

Signal, window-change, and BREAK return success once the local transport has
sent the request. They wait for earlier writes while the peer has credit and
can pass bytes stalled on a zero window. Later writes do not extend that wait.
Use `DSSH_POLL_CONTROL` to check whether any one of these requests can proceed
without waiting for earlier writes, another sender, or rekey. The transport
I/O callback can still block. Zero-copy channels support CONTROL alone.
An otherwise permitted demux callback gets `DSSH_ERROR_NOMORE` if its own
active rekey must finish first. Use a zero-timeout poll in that callback and
return so the exchange can finish.

```c
dssh_chan_send_signal(ch, "INT");
dssh_chan_send_window_change(ch, cols, rows, wpx, hpx);
dssh_chan_send_break(ch, 0);  /* RFC 4335 */
```

### Receiving BREAK requests

A `dssh_chan_break_cb` handles BREAK synchronously outside the event queue.
Set a default with `dssh_session_set_break_cb()` before `dssh_session_start()`,
or replace a channel's handler using
`dssh_chan_set_break_cb()`. Check every setter result. The session default is
inherited by new stream, zero-copy and accepted channels.

```c
/* Application function: return true only if a BREAK of some kind occurred. */
bool perform_break_on_device(uint32_t requested_ms, void *device);

static bool handle_break(dssh_channel ch,
    const struct dssh_chan_break_request *request, void *device)
{
    (void)ch;
    return perform_break_on_device(request->length, device);
}

int configure_break(dssh_session sess, void *device)
{
    return dssh_session_set_break_cb(sess, handle_break, device);
}
```

After channel setup, the handler runs on the demux thread without library
mutexes held. The channel and request are borrowed for the invocation. It gets
the exact uint32 duration, cumulative prior stdout/stderr positions (saturating
at `SIZE_MAX`) and normalized `want_reply`. Return true if any BREAK was
performed, even if a later part of the device operation failed; return false
only if none was performed. Queueing work alone does not establish execution.
A requested SUCCESS/FAILURE follows that return. With no handler, no action or
event occurs, and a requested reply is FAILURE. Requests during setup retain
the unperformed/rejection path. The sender uses `want_reply=false`; its success
reports local transmission, not remote device execution.

The library does no terminal/device I/O or duration clamping. The application
owns authorization, serial/nonserial attention behavior and cascaded forwarding.
RFC 4335 recommends the device default for zero, 500 ms if no default exists,
and ordinarily 500–3000 ms for controllable durations. The application chooses
its device policy.

Follow event callback restrictions: no channel I/O, poll, TX, close, open or
accept from this handler. Getters and callback/limit setters remain available.
Session lifecycle requests retain deferred cleanup. Waiting for a worker/device
here pauses receive progress for every channel in this session. Callback/data
replacement affects future snapshots; keep an already captured pair alive until
its invocation finishes. The examples have no device BREAK action and leave
the handler unset.

## Zero-copy I/O

Open a channel with `dssh_chan_zc_open()` or `dssh_chan_zc_open_ex()`, or
[select zero-copy delivery on accept](#zc-mode-on-accept). A subsystem
such as SFTP can process incoming data directly in a receive callback.

### Receiving data

The receive callback runs on the demux thread. The borrowed packet bytes
are valid only during that call. Process or copy them before returning.
Return the number consumed for receive-window credit, at most `len`.
[Window enforcement](protocol-notes.md#inbound-window-enforcement) can
shorten the payload. Treat a zero length as a no-op. EOF arrives separately
as `DSSH_EVENT_EOF`.

```c
static uint32_t
my_zc_cb(dssh_channel ch, int stream,
    const uint8_t *data, size_t len, void *cbdata)
{
    /* data is valid only for the duration of this callback.
     * Process or copy the data.
     * Return bytes consumed for WINDOW_ADJUST (usually len). */
    if (len > UINT32_MAX)
        return 0;
    uint32_t consumed = (uint32_t)len;
    return consumed;
}
```

**Restrictions:** The callback MUST NOT call any TX function
(`dssh_chan_zc_getbuf`, `dssh_chan_write`, `dssh_chan_close`, etc.)
— the demux thread would deadlock during rekey.  Queue work for a
separate thread instead.

### Sending data

Pair every successful reservation with one send or cancellation on its
owning thread. The packet engine stays reserved without a mutex held across
the fill interval. Do not block while filling the buffer. The pointer belongs
to the library and expires when the reservation ends.

```c
#include <string.h>
#include "deucessh-conn.h"

int send_one_packet(dssh_channel ch, const uint8_t *data, size_t len)
{
    if (data == NULL || len == 0)
        return DSSH_ERROR_INVALID;
    uint8_t *buf;
    size_t capacity;
    int ret = dssh_chan_zc_getbuf(ch, 0, &buf, &capacity);
    if (ret < 0)
        return ret;
    if (len > capacity) {
        ret = dssh_chan_zc_cancel(ch);
        return ret < 0 ? ret : DSSH_ERROR_TOOLONG;
    }
    memcpy(buf, data, len);
    return dssh_chan_zc_send(ch, len);
}
```

## Half-close and close

On a stream channel, `dssh_chan_shutwr()` seals further writes, queues EOF
behind accepted bytes and returns. The channel remains readable. Use
`dssh_chan_poll(ch, DSSH_POLL_DRAINED, timeout_ms)` to wait until the sender has no more
work on this channel. This flag is also ready on an idle open channel.
Subsequent writes can clear it. See [Poll events](#poll-events) for mixed
waits and drain outcomes during closure.

Full close gives the drain five seconds by default. Set the total wait with
`dssh_chan_set_close_linger(ch, milliseconds)` before closing. Zero skips the
wait. If linger expires or peer CLOSE interrupts a pending drain, full close
discards queued bytes and skips the queued EOF. A packet already claimed by
the sender may finish. If all prior output was sent before peer CLOSE
arrives, ordinary close still attempts EOF before the reciprocal CLOSE.
The example servers wait up to five seconds for output to drain before
sending exit status 0. If the wait expires, they close with exit status 1.

Both example servers handle one channel per connection. After closing it,
they send `SSH_MSG_DISCONNECT` with reason `DSSH_DISCONNECT_BY_APPLICATION`
and shut down the socket's write side. A client reading the last output
byte may still need to send a window adjustment before it can process
the exit status. Closing the read side too soon can cause that write to
fail and terminate the client session. Once session cleanup has joined
the reader, the examples discard incoming bytes until EOF or a one-second
deadline, then close the socket.

Calling full close from a demux callback during rekey returns
`DSSH_ERROR_INVALID` and retains the handle, even on an idle channel.
The same applies when the callback would have to wait for stream data to drain.

An ordinary `dssh_chan_close()` consumes the channel handle on every return;
do not retry or reuse it after an error. Packet sends are best effort: zero
reports local disposal, including when sending fails or the session was already
terminated. A failed detach returns `DSSH_ERROR_TERMINATED`; the terminated
session owns any deferred storage until cleanup.

On a server, `exit_code` in `[0, UINT32_MAX]` selects the status packet. All other
`int64_t` values omit status and still close the channel. A client does not send
exit-status. No status argument produces an invalid-argument error.

Calls forbidden by callback or TX-reservation context return
`DSSH_ERROR_INVALID` without consuming the handle. Before an ordinary close,
finish or cancel any zero-copy TX reservation held by the calling thread,
including one on another session. The existing
server setup callback exception records cancellation and defers retirement
until that callback returns. Stop other application use before ordinary close.

For session-wide shutdown, follow the [termination and cleanup sequence](api.md#session-termination).
