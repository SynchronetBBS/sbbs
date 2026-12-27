# DeuceSSH 1.1.0

DeuceSSH 1.1.0 adds AES-256-GCM, improves compatibility with OpenSSH
and gives applications more control over how SSH channels open.

## What's new

- Register [AES-256-GCM](docs/protocol-notes.md#aes-256-gcm) with
  `dssh_register_aead_aes_256_gcm()` before creating sessions. Both Botan
  and OpenSSL support the RFC 5647 and OpenSSH names. Module authors can
  register their own authenticated encryption algorithms with
  `dssh_transport_register_aead()`.
- Servers can [refuse a channel before confirmation](docs/channels.md#refusing-a-channel-before-confirmation)
  with `dssh_session_set_channel_open_cb()`. For example, a server can
  limit a session to one open channel while leaving that channel connected.
- Four new [channel setup functions](docs/channels.md#channel-setup-errors)
  return an error code alongside the channel handle. Callers can distinguish
  a refusal, a timeout and a local failure. `dssh_chan_accept_ex()` also
  distinguishes an empty poll from an expired wait.
- Diagnostics identify the failed operation and protocol stage. Orderly
  disconnects now log at DEBUG. Servers disconnect peers that repeat a
  service request during authentication.

## Upgrading from 1.0

The shared library retains ABI major 1 and all 149 functions published in
1.0. Existing binaries can use the new shared library without relinking.
Applications using the seven new functions should request
`find_package(deucessh 1.1 CONFIG REQUIRED)` or require version 1.1 or later
with pkg-config.

- Check [log callbacks](docs/api.md#structured-diagnostics) for the new
  `DSSH_LOG_CRITICAL` level. The default ERROR threshold includes it.
  Use the named constants because the numeric values preserve the 1.0 ABI
  and do not follow severity order.
- Curve25519 and sntrup761 now offer their [compatibility aliases](docs/protocol-notes.md#key-exchange-aliases)
  after the standard names. Explicit filters still match exact names.
  `dssh_transport_get_kex_name()` returns the spelling negotiated with the peer.

See the [documentation index](README.md#documentation) for the API guides
and the [ABI policy](docs/audit-dsohowto.md#symbol-versioning-plan) for
platform-specific bindings.
