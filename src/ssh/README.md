# DeuceSSH

[Release notes](RELEASES.md) · [Report a vulnerability](SECURITY.md)

DeuceSSH is a C17 SSH client and server library. Applications supply
transport I/O, host trust and account policy. The library handles SSH
negotiation, authentication exchanges and multiple channels per session.
Open a shell, run a command or carry a subsystem protocol over buffered
streams or zero-copy callbacks.

## Documentation

| I want to… | Start here |
| --- | --- |
| Build an application | [Building](#building) · [Client Quick Start](#quick-start--client) · [Server Quick Start](#quick-start--server) |
| Configure a session and understand failures | [Session API](docs/api.md) · [Diagnostics](docs/api.md#structured-diagnostics) · [Error handling](docs/api.md#error-handling) |
| Verify a server, authenticate users or manage keys | [Authentication and keys](docs/authentication.md) |
| Open or accept channels and move data | [Channels](docs/channels.md) · [Setup errors](docs/channels.md#channel-setup-errors) · [Polling](docs/channels.md#poll-events) |
| Add an algorithm or compression provider | [Custom modules](docs/modules.md) |
| Check wire behavior and interoperability | [Protocol notes](docs/protocol-notes.md) · [RFC audits](docs/protocol-notes.md#conformance-audits) |

The guides show how the calls fit together. The [public headers](docs/api.md#public-headers)
define the exact arguments, return values, ownership and callback restrictions.

## Dependencies

- CMake 3.22 or newer and a C17 compiler
- Botan 3.13.0 or newer (preferred) or OpenSSL 3.0 or newer (libcrypto only)
- C11 threads and atomics, used internally

The public headers expose only standard C types. Building the Botan backend
also requires a C++20 compiler. CMake looks for `botan-3` through pkg-config,
then for the shared `botan::botan` target in Botan's CMake package. Windows CI
uses vcpkg with the `x64-windows` triplet and tests each backend separately.

Use a supported, patched provider that meets these API minimums. See the
[OpenSSL support policy](https://openssl-library.org/policies/releasestrat/),
[OpenSSL advisories](https://openssl-library.org/news/vulnerabilities/) and
[Botan advisories](https://botan.randombit.net/security.html).
Botan updates must be ABI-compatible with the linked binary. Rebuild
DeuceSSH when Botan's ABI changes.

Both backends use the bundled C17 ML-KEM-768 implementation. The selected
backend supplies randomness, X25519 and the SSH transcript hash.

## Building

From the source directory, specify both paths so CMake uses this project's
`CMakeLists.txt` even in a larger source tree.

```sh
cmake -S . -B build
cmake --build build -j8
cmake --install build --prefix /path/to/prefix
```

The build produces static and shared libraries. Installation includes
headers, CMake and pkg-config metadata, and project and bundled-code notices
under `share/licenses/deucessh/LICENSE.md` in the configured data directory.
See the [platform and linking notes](docs/api.md#building-and-linking) for
compiler compatibility, library names and ABI versioning.

```cmake
find_package(deucessh 1.0 CONFIG REQUIRED)
target_link_libraries(myapp PRIVATE deucessh::deucessh_shared)
```

For static linking, use `deucessh::deucessh_static`. With pkg-config, use
`deucessh` for the default library or `deucessh-static` for the archive.
Link the library explicitly into the final consumer. ELF builds use
`-z nodlopen` when supported.

## Built-in Algorithms

| Category | Algorithms |
|----------|-----------|
| Key Exchange | `mlkem768x25519-sha256`, `sntrup761x25519-sha512`, `curve25519-sha256`, `diffie-hellman-group-exchange-sha256`, `diffie-hellman-group16-sha512`, `diffie-hellman-group14-sha256` |
| Host Key | `ssh-ed25519`, `rsa-sha2-256`, `rsa-sha2-512` |
| Encryption | `AEAD_AES_256_GCM`, `aes256-gcm@openssh.com`, `aes256-ctr`, `aes128-cbc`*, `none` |
| MAC | `AEAD_AES_256_GCM`, `hmac-sha2-256`, `hmac-sha2-512`, `none` |
| Compression | `none` |

All algorithms support both client and server side.

See [algorithm registration](docs/api.md#algorithm-registration) for preference
order and [protocol notes](docs/protocol-notes.md#algorithm-negotiation) for
the supported compatibility names.

\* Reserve `aes128-cbc` for clients connecting to legacy servers that offer
no other cipher, such as some Mystic BBS installations. SSH CBC is vulnerable
to predictable-plaintext attacks (CVE-2008-5161). Keep it off servers and use
[per-session filters](docs/api.md#per-session-algorithm-filters) to restrict
it to the clients that need it.

## Quick Start — Client

[examples/client.c](examples/client.c) is the complete POSIX client example.
It requires the trusted host fingerprint and a dedicated password descriptor.
Stdin remains available for channel data. See
[host key verification](docs/authentication.md#host-key-verification) for pin
format and password input rules. Build and run the example on POSIX with a
trusted fingerprint and a password file supplied on descriptor 3.

```sh
cmake --build build --target client
./build/client 'SHA256:<trusted fingerprint>' alice 3 example.net 22 'uname -a' 3<password-file
```

For an application integration, configure algorithms and [I/O](docs/api.md#io-callbacks) before creating
sessions, check `dssh_session_init()` for NULL, and install the session's
termination and host-key verification callbacks before handshaking. The
[registration example](docs/api.md#algorithm-registration) includes both fixed SHA-2 DH
groups alongside the hybrid and Curve25519 methods. Select an encrypted cipher
and an integrity MAC for credential authentication.

```c
#include "deucessh.h"
#include "deucessh-auth.h"
#include "deucessh-conn.h"

/* sess has application I/O, termination and host-trust callbacks configured. */
int start_client(dssh_session sess, const char *username, const char *password)
{
    int ret = dssh_transport_handshake(sess);
    if (ret != 0)
        return ret;
    ret = dssh_auth_password(sess, username, password, NULL, NULL);
    if (ret != DSSH_AUTH_SUCCESS)
        return ret;
    return dssh_session_start(sess);
}
```

A `DSSH_AUTH_PARTIAL` or `DSSH_AUTH_CONTINUE` result leaves authentication
incomplete. [Inspect the current methods](docs/authentication.md#client-authentication)
and choose another action before starting the connection layer. After a
successful start, [open a channel](docs/channels.md#opening-a-channel).
The application owns [session cleanup](docs/api.md#session-termination)
on every outcome.

## Quick Start — Server

[examples/server.c](examples/server.c) and
[examples/kbi-game-server.c](examples/kbi-game-server.c) provide complete POSIX
I/O, key provisioning, authentication, channel setup and cleanup examples.
Build them with `cmake --build build --target server kbi-game-server`.

Register algorithms and load/generate host keys before the first session-init
attempt. Check every registration, key and callback setter result. Authentication
callbacks authorize credentials against the application's [account policy](docs/authentication.md#server-authentication).
Channel callbacks separately authorize the requested shell/exec/subsystem.

```c
#include "deucessh.h"
#include "deucessh-auth.h"
#include "deucessh-conn.h"

/* sess has application I/O and termination callbacks configured.
 * cbs contains the application's credential-checking callbacks. */
int start_server(dssh_session sess, const struct dssh_auth_server_cbs *cbs)
{
    int ret = dssh_transport_handshake(sess);
    if (ret != 0)
        return ret;
    ret = dssh_auth_server(sess, cbs, NULL, NULL);
    if (ret != 0)
        return ret;
    return dssh_session_start(sess);
}
```

After successful start, [accept a channel](docs/channels.md#accepting-a-channel)
using the server's setup callbacks. Close each owned channel with
`dssh_chan_close()`. Stop application workers before cleaning up the session.

## Testing

```sh
cmake -S . -B build -DDEUCESSH_BUILD_TESTS=ON
cmake --build build -j8
cd build
ctest -j16                   # run all in parallel
ctest -R dssh_unit           # unit tests only
ctest -R dssh_transport      # transport layer tests
ctest -R dssh_self           # integration selftests
```

CTest prepares the shared Ed25519/RSA key cache before parallel consumers
start, including filtered runs.

Optional independent OpenSSH tests require POSIX process/I/O support, Python
3.9+, `ssh`, `sshd`, and `ssh-keygen`. Enable them with
`-DDEUCESSH_TEST_OPENSSH=ON` together with `-DDEUCESSH_BUILD_TESTS=ON`, then build
and run `ctest --test-dir build -L openssh -j2 --output-on-failure`. They exercise
the production static/shared libraries in both roles over stdio, with temporary
fixture keys, pinned host keys, signed authentication, exact stdout/stderr/exit
status, forced plain algorithm names and peer-initiated rekey. No listening
socket, account change or global SSH configuration change is made. The daemon role requires that
the current local account is permitted to authenticate using its isolated test
configuration. Complete diagnostics and actual process exits remain in the
build tree's `test/openssh-evidence/` directory. Private keys are removed.

Optional independent BREAK interoperability checks use a separately built SSH
client. It does not compile or link the C API. The audit helper
`test/build_break_ssh_peer.py` builds `test/break_ssh_peer.go` from existing
offline `golang.org/x/crypto` v0.58.0 and `golang.org/x/sys` v0.49.0 module
sources with Go 1.26. Pass the resulting executable as
`-DDEUCESSH_BREAK_SSH_PEER=/absolute/path/to/break-ssh-peer` to enable the two
`dssh_break_independent_*` CTests. Library builds and the C test suites require
no Go installation. These checks verify handler-derived acknowledgements,
pinned host authentication, transfer, exit status and rekey against the foreign
implementation. They do not operate a physical serial device. The optional
`dssh_terminal_mode_independent_*` checks additionally verify absent, disabled
and enabled IUTF8 through PTY callbacks and retained getters.

The optional `dssh_notification_flags_independent_*` checks verify notification
reply flags, callback fields and delivery against the same independent peer,
while retaining its transfer/status/rekey and BREAK checks.

For packet metadata in debug builds, see [wire tracing](docs/api.md#wire-tracing).

## Source layout

| Area | Files |
| --- | --- |
| Session and transport | [Lifecycle](ssh.c), [packets and key exchange](ssh-trans.c), [internal types](ssh-internal.h) |
| Authentication and channels | [Authentication](ssh-auth.c), [connection layer](ssh-conn.c) |
| Algorithms | [Primitives](crypto/), [key exchange](kex/), [host keys](key_algo/), [ciphers](enc/), [MACs](mac/), [compression](comp/) |
| Portability | [POSIX](posix/) and [Windows](win32/) thread shims |
| Integration and tests | [Examples](examples/), [test framework](test/dssh_test.h), [mock I/O](test/mock_io.c), [test suite](test/) |
