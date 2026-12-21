# RFC 4254 connection API

The public connection interface is declared in [deucessh-conn.h](../deucessh-conn.h)
and implemented in `ssh-conn.c`. The [README](../README.md) and the checked
applications in [examples](../examples) show complete transport, authentication,
connection and I/O setup.

## Session and channel ownership

A `dssh_session` and a `dssh_channel` are opaque handles. Finish transport
handshake and authentication before `dssh_session_start()`. The session's demux
worker receives packets and dispatches channel traffic. Applications perform
network I/O through the configured transport callbacks.

Open shell, exec and subsystem channels with a `dssh_chan_params` builder and
`dssh_chan_open()` or `dssh_chan_zc_open()`. A terminal request determines the
channel's purpose. `dssh_chan_accept()` performs server setup through
`dssh_chan_accept_cbs` and returns the established channel.

Serialize lifecycle operations and stop application threads that use the handles
before stopping or cleaning up the session. From a permitted calling context,
`dssh_chan_close()` consumes its handle; follow the header
restrictions for rejected callback/reservation contexts. `dssh_session_stop()` joins the
worker and releases remaining channels. Callback and zero-copy reservation
contexts have the deferred-cleanup restrictions in the public headers.

## Algorithm setup

Register algorithms before session initialization, while application setup is
serialized. Registration order determines preference. This example includes
both standard fixed-group SHA-2 methods; their constructors are available on
both cryptographic backends.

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

Check the result before continuing setup. Register the desired host-key,
encryption, MAC and compression algorithms as shown in the applications.
Host-key verification and authorization policies belong to the application.

## Building an exec channel

This helper expects an authenticated session whose demux worker is running.
The builder copies the command. Opening snapshots the parameters, so the caller
can free its builder after open returns. A successful returned handle belongs
to the caller until close or session shutdown.

```c
#include "deucessh-conn.h"

dssh_channel example_open_exec(dssh_session session, const char *command)
{
    struct dssh_chan_params params;
    int ret = dssh_chan_params_init(&params, DSSH_CHAN_EXEC);
    if (ret != 0)
        return NULL;
    ret = dssh_chan_params_set_command(&params, command);
    dssh_channel channel = NULL;
    if (ret == 0)
        channel = dssh_chan_open(session, &params);
    dssh_chan_params_free(&params);
    return channel;
}
```

Shell channels use `DSSH_CHAN_SHELL`; configure PTY, terminal size/modes and
environment through the builder before open. Subsystems use
`DSSH_CHAN_SUBSYSTEM` and `dssh_chan_params_set_subsystem()`.

Terminal modes use `dssh_chan_params_set_mode()` with nonzero byte opcodes.
The encoder supplies TTY_OP_END itself and puts future opcodes after known
ones. Repeated setters update the existing entry without allocating storage.
For RFC 8160 IUTF8, use opcode 42 with value 0 or 1 when the application knows
its terminal state. The generic builder preserves raw uint32 values; device
policy, terminal configuration and ignoring unsupported modes belong to the
application. PTY callbacks/getters expose the accepted values; channel bytes
remain binary data regardless of those values.

## Stream I/O and events

Use `dssh_chan_poll()` for readiness and `dssh_chan_read()` /
`dssh_chan_write()` for stream I/O. Stream0 carries ordinary data; stream1 is
stderr. Reads and writes may be short. `DSSH_ERROR_NOMORE` means that an operation
would block; a zero read means EOF after buffered data is drained. A zero write
is successful only for an empty input. Check negative errors before converting
an I/O result to `size_t`. Peeking with `dssh_chan_read(ch, stream, NULL, 0)`
reports buffered bytes without consuming them.

Shell, exec and subsystem channels support either stream or zero-copy I/O;
the open function or terminal accept result selects the I/O model. The
early-data workaround is limited to shell/exec channels in either model.
Subsystem channels retain ordinary zero-window setup.

Once a read delivers bytes, it returns their count. The channel retains the
first later receive-credit error. The next non-NULL positive-capacity read on
either stream reports it once without copying or consuming bytes. Peeks and
zero-capacity calls preserve that error. Requested read directions poll ready
while it remains pending, including when their buffers are empty. A subsequent
read can retry queued credit without another application data send. After
termination, reads report a retained error and drain buffered data before EOF.

A stream poll waits for any requested flag and returns the bitwise OR of
those ready. A positive timeout sets one deadline for the entire call, zero
checks immediately, and a negative timeout waits indefinitely. A timed wait
returns zero if its deadline expires without a ready flag. If the clock
cannot supply the deadline, poll still returns flags that are already ready.
Check for a negative result before testing the flags.

A writable stream poll reports space in this channel's local TX queue, even
with zero peer credit. A retained write error, local write shutdown, peer CLOSE,
or session termination also makes a write poll ready. A thread holding a
zero-copy TX reservation gets write readiness even on a full queue because
its own nonempty stream write would return `DSSH_ERROR_INVALID`.
An advertised peer maximum packet size of zero also makes an open channel
write-ready because every nonempty stream write returns `DSSH_ERROR_TOOLONG`.
Successful writes return the number of bytes the caller can reuse.
The sender transmits them in order and releases capacity on completion. Other
channels cannot consume that capacity. Applications serialize competing writers
and resizing on the same channel when relying on a poll result.

Signal, window-change, and BREAK complete on local transmission. Their shared
`DSSH_POLL_CONTROL` bit covers earlier sendable stream data and packet-engine
availability, including rekey. A transport callback can still block.
Each returned poll bit describes one operation from the observed state.
Recheck readiness after taking an action that can change it.

Use `DSSH_POLL_WRITE` alone to wait for the next write, or
`DSSH_POLL_DRAINED` alone to wait until the channel has no pending local
transmissions. Either can be combined with other flags. A lack of peer
credit leaves queued data pending. Closure or session termination abandons
any output that can no longer be sent, including a queued EOF. A send already
in flight keeps the drain pending until it returns, whether it succeeds or
fails. A closed channel can therefore report both WRITE and DRAINED even
if some accepted bytes were never transmitted.

The initial TX limit defaults to the local RX window. Set a different limit at
open with `dssh_chan_open_with_tx_buffer()` or in the terminal accept callback
with `dssh_chan_set_tx_buffer_size()`. Live channels support that TX setter
and `dssh_chan_set_rx_window()`. Growth takes effect once storage covers the new
limit on every affected ring. Shrinkage limits future admission or credit grants
immediately, including reductions to a pending unsent window adjustment.
A per-session worker reclaims storage when queued bytes and
previously advertised credit fit. Live rings remain usable during allocation.
Only the FIFO copy and swap need exclusive access to the channel.

`DSSH_POLL_EVENT` exposes ordered events through `dssh_chan_read_event()`. Event
text uses complete borrowed byte views, including exact lengths and peer
language. It has no promised NUL terminator. Views remain valid until the next
poll/read-event on that channel; callback views last only for the callback.
Copy data needed afterward, and never free or release these borrowed views.

Poll positions describe unread bytes before an event. Event callbacks instead
observe cumulative received positions and run on the demux thread. Follow the
public callback restrictions and pass application work to an appropriate worker.
Callbacks and queued delivery are alternative consumers of each event.

## BREAK actions

BREAK uses `dssh_chan_break_cb`, with defaults set before start through
`dssh_session_set_break_cb()` and per-channel replacement through
`dssh_chan_set_break_cb()`. It is not a general event. The borrowed request
contains raw duration, cumulative stream positions and normalized reply flag.
Return whether a BREAK of any kind was performed; the requested wire reply
follows that result. An absent handler performs no action and fails a requested
reply. The library performs no device I/O or duration clamping. Follow the
public callback and captured-code/data lifetime restrictions. The handler runs
on the demux thread after setup; waiting inside it stalls session receive work.

## Zero-copy I/O

`dssh_chan_zc_open()` supplies a receive callback rather than buffered stream
reads. A zero-length callback is a no-op, with EOF delivered as an event. The
returned consumed count controls receive-window credit and cannot exceed the
provided length.

For transmission, pair each successful `dssh_chan_zc_getbuf()` reservation with
`dssh_chan_zc_send()` or `dssh_chan_zc_cancel()` on its owning thread. The buffer
is a borrow from the packet engine; never free it or keep it after the
reservation ends. See the public headers for operations prohibited while a TX
reservation is owned.

## Server setup and shutdown

Before `dssh_session_start()`, a server can register a session policy with
`dssh_session_set_channel_open_cb()`. The accept thread calls it with only
application data before allocating or confirming each queued channel. A
negative result refuses the open and continues the accept loop. The peer
specifies a shell, command or subsystem later during setup.

The acceptor invokes PTY/environment and terminal callbacks on the thread
calling `dssh_chan_accept()`, with borrowed accumulated parameters and handle.
Getters and the documented event/BREAK setters are available during setup. Do not
retain those parameter views, hand the borrowed handle to another thread or
perform same-session channel I/O/TX/nested accept there. A terminal callback
fills `dssh_chan_accept_result` to select stream or zero-copy delivery.

Calling `dssh_chan_close()` during setup records cancellation; the acceptor
finishes rejection/retirement after the callback returns. Do not use the handle
after recording cancellation. A successful accept transfers the established
handle to the caller.

`dssh_chan_shutwr()` seals a stream's writes and queues EOF after accepted
bytes. The sender transmits them asynchronously while the channel is open.
The application can poll `DSSH_POLL_DRAINED` to wait until the sender is idle
on this channel while retaining the read side.
A full close from a demux callback during rekey or while a stream drain
would require a wait returns `DSSH_ERROR_INVALID` and retains the channel.
An ordinary close uses the channel's linger interval for the stream drain.
The default is five seconds. Set the interval in milliseconds with
`dssh_chan_set_close_linger()`, using zero to skip the wait. Close optionally
sends the exit status, attempts EOF if all prior output was sent, then sends CLOSE
and consumes the handle. Linger expiry discards queued data and EOF. A packet
already claimed by the sender may finish. Keep application workers and
in-flight callbacks within the lifetime rules before session cleanup.
Library window adjustment, rekey and transport dispatch preserve the channel
abstraction; the application still handles short I/O, errors and termination.

X11 and TCP forwarding channels are outside the implemented channel set.
Subsystem payload interpretation and terminal policy belong to the application.
This overview describes the public connection contract. Exact declarations and
callback restrictions are in [deucessh-conn.h](../deucessh-conn.h); source and
regression history remain in Git.
