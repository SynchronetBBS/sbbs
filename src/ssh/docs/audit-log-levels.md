# Log level audit

Reviewed DeuceSSH at `a8dd333` for [issue #5](https://github.com/RealDeuce/DeuceSSH/issues/5).
At that revision the public API defined ERROR, WARNING and DEBUG.
The observations, line numbers and site counts below refer to that revision.
The decisions describe the fixes. No public API or ABI changes were needed.

## Subsequent change to application diagnostics

The [public severity policy](../deucessh.h#L73) now reserves CRITICAL for
confirmed application contract violations. These include missing mandatory
client host-key verification, starting the connection layer twice, invalid
authentication configuration, and malformed results from application
callbacks. Classify these at the validation site because the same error
code may also indicate bad peer data or a valid callback failure. The
default ERROR threshold includes CRITICAL. The regression tests in
[test_log_levels.c](../test/test_log_levels.c) check all four thresholds.

## Findings

Filtering worked at all three thresholds. Several paths reported session
termination as a separate failure. Others lost the original error before
the callback could report it. The fixes keep termination summaries at DEBUG
and report the cause at the operation that failed.

### Disconnect and cleanup

| Event | Observed before the fix | Decision |
| --- | --- | --- |
| Well-formed peer disconnect, reason 11, during normal connection processing | Two ERRORs, the peer record and a termination summary | Deliver the peer record at DEBUG with its reason, description and language. Keep the summary at DEBUG. |
| Reason 11 during client authentication | The same two ERRORs plus an authentication ERROR | Keep the operation ERROR if the peer unexpectedly interrupted authentication. Apply the same rule to handshake and rekey. |
| Peer protocol error, reason 2 | Peer ERROR and summary ERROR | Keep the peer ERROR. Move redundant context to DEBUG. |
| Malformed disconnect | Parse ERROR and summary ERROR | Keep the parse ERROR, even when the packet starts with reason 11. Classify the reason only after validating the whole message. |
| Successful local disconnect followed by cleanup | Cleanup reports an already-marked session at ERROR | Use DEBUG. Ordinary cleanup of a live session already uses DEBUG. |
| Failed local disconnect send | The caller gets the send error. Cleanup emits the same generic ERROR as on success. | Report the failed send and its original code at ERROR in the public disconnect path. Use DEBUG for cleanup. |

[Peer processing](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-trans.c#L2915) records the reason before logging.
[Local disconnect](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-trans.c#L784) marks the session even after a
successful send. [Cleanup](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-trans.c#L5021) calls
`dssh_session_terminate()`, which checks the flag before invoking the
[one-time termination logger](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh.c#L382). Its atomic guard covers only
summaries. It cannot prevent a separate operation or peer record.

Reason 11 identifies an application decision. DeuceSSH itself sends it for
[authentication rejection](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-auth.c#L567). Other peer reasons retain
ERROR severity, including reason 13 (user cancellation). A peer's choice
of reason alone cannot establish local cancellation. The disconnect getter,
return codes and termination notification retain their existing semantics.

### Duplicate and misleading errors

* **Receive failures.** A read timeout produced an operation ERROR with
  the stage and original code, then another ERROR for termination.
  [Handshake](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-trans.c#L546), [authentication](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-auth.c#L1240)
  and [demultiplexing](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-conn.c#L3987) shared this pattern.
  The operation keeps its ERROR even if another thread has already
  logged the DEBUG summary.
* **Malformed peer debug message.** One packet produced three ERRORs
  for the malformed message, failed receive operation and termination.
  Report one parse ERROR naming the message and keep the operation
  context at DEBUG. If sending the protocol disconnect also fails, preserve
  that distinct failure and its code.
* **Server policy.** A `none_cb` returning `DSSH_AUTH_DISCONNECT` produced
  two ERRORs despite a successful rejection and disconnect. Treat this
  explicit policy decision as DEBUG across all five method paths. Keep
  invalid callback results and failed sends at ERROR. Ordinary
  `DSSH_AUTH_CONTINUE` and `DSSH_AUTH_PARTIAL` already use DEBUG.
  [Request callbacks](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-auth.c#L1069) can also return real operation
  errors. Preserve their cause and distinguish invalid positive results.
* **Cancellation.** After application termination, a blocked read returning
  `DSSH_ERROR_TERMINATED` produced only DEBUG in the demultiplexer but
  an extra ERROR during version exchange. A demultiplexer read returning
  `DSSH_ERROR_TIMEOUT` on the same wakeup produced an ERROR. The
  [I/O contract](../deucessh.h#L141-L157) allows any negative result on shutdown.
  The callback's return code alone cannot distinguish these cases.
  The library checks whether shutdown was already in progress when
  the I/O callback returned, before the failing path sets the flag.
  Stream transmission, rekey and forwarding follow the same rule.

### Missing or incorrect failure diagnostics

1. **Dispatch mislabeled a failed reply.** A transmit callback returning
   `DSSH_ERROR_PARSE` while replying to message type 200 caused a WARNING
   that a malformed message was ignored. The send ended the session.
   [Dispatch](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-conn.c#L3903) can return a send result as well as
   a parse result. Reserve the [warning](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-conn.c#L4011) for a
   recoverable inbound parse failure. Report the failed reply at ERROR.
2. **A queued reply lost the transmit error.** A queued global reply
   failed with `DSSH_ERROR_INIT`. The owner received
   `DSSH_ERROR_TERMINATED` and cleanup supplied the only ERROR.
   [Slot draining](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-trans.c#L1574) replaces the original result
   after termination. Capture the operation and code before that step and
   report them once after releasing ownership and locks. Keep recoverable
   pre-send refusals quiet.
3. **Unexpected receive termination was silent until cleanup.** An RX
   callback returning `DSSH_ERROR_TERMINATED` on an active session caused
   the [demultiplexer](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-conn.c#L3988) to exit without a receive
   diagnostic. Distinguish a fresh read failure from a handled disconnect
   or a wakeup requested by the application. [Raw receive](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-trans.c#L2667)
   already sets the flag before returning, so testing it on exit is too late.
4. **Server authentication lost the cause.** By inspection,
   [identity allocation and method validation](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-auth.c#L1052)
   can return generic termination without setting diagnostic detail.
   Preserve allocation failure or invalid configuration in the operation
   record while keeping the public termination result.

Ordinary channel rejection, empty queues and caller-selected wait timeouts
can be handled through API results. They do not need blanket ERROR logging.
A failure on a worker with no direct caller needs a useful diagnostic.

## Emission sites

Line numbers refer to the reviewed revision. The 29 explicit sites comprise
21 ERROR, one WARNING and seven DEBUG. The optional wire trace adds two
local DEBUG sites. Shared logging helpers are counted once per emission
statement, regardless of how many operations call them.

| File and lines | Original level | Decision |
| --- | --- | --- |
| [ssh.c](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh.c#L369) 374, 377 | ERROR | Keep operation errors. Distinguish policy decisions and cancellation. |
| ssh.c 387 | DEBUG | Keep application termination. |
| ssh.c 389, 391, 393 | ERROR | Lower cleanup and redundant summaries as described above. |
| [ssh-trans.c](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-trans.c#L517) 517 | ERROR | Keep missing host-key verifier. |
| ssh-trans.c 539, 2999 | DEBUG | Keep handshake success and peer debug text. |
| ssh-trans.c 1939, 2344 | ERROR | Keep failed rekey offers and failed diagnostic sends. |
| ssh-trans.c 2937 | ERROR | Separate reason 11 from other peer disconnects. |
| ssh-trans.c 2942, 2966, 2984 | ERROR | Keep malformed control packets at ERROR. Consolidate duplicate debug-packet reports. |
| [ssh-auth.c](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-auth.c#L1250) 1251, 1254, 1256 | DEBUG | Keep partial success, continuation and completion. |
| [ssh-conn.c](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-conn.c#L4011) 4012 | WARNING | Keep only for recoverable parse failures. |
| ssh-conn.c 4016, 5645 | ERROR | Keep fatal dispatch and stream send failures. Exclude known cancellation. |
| ssh-conn.c 4045, 4054, 4059, 4065, 4073, 4112, 6944 | ERROR | Keep duplicate startup, initialization failures and invalid channel-open callback results. |
| ssh-conn.c 4104 | DEBUG | Keep worker startup. |
| [ssh-trans.c](https://github.com/RealDeuce/DeuceSSH/blob/a8dd33352c8401cae6ec9e937a5032d7746c8359/ssh-trans.c#L1247) 1247, 2643 | DEBUG | Keep optional transmit and receive traces local. |

## Verification and regression coverage

A temporary test harness used the test library with scripted I/O and
collected records through cleanup. It exercised 18 cases at the default,
WARNING and DEBUG thresholds. The two filtered streams matched the
corresponding subsets of the DEBUG records. The harness called the demux
loop directly, used prepared session state for authentication and queued
replies, and used a second thread for cancellation and queueing. These
observations cover specific schedules. The rekey and stream cancellation
cases remain source-review findings.

[Callback regression tests](../test/test_log_levels.c) capture records
through session cleanup. Each callback copies its fields into a separate
slot. Tests inspect them after workers join. They check all four thresholds,
peer metadata, summaries, error counts, failed sends including queued and
batched replies, authentication policy, and cancellation during I/O.
Transport and key exchange tests explicitly enable DEBUG when checking
reason 11. The recoverable short-payload case in
[test_conn.c](../test/test_conn.c) checks WARNING delivery.
