# DeuceSSH 1.0.0

DeuceSSH 1.0.0 is the first stable release of the C17 SSH client and server
library. Applications supply transport callbacks, so they can use their own
sockets and connection management. The public headers work with either
Botan or OpenSSL.

## Highlights

- Open shell, command and subsystem channels with buffered or zero-copy I/O.
- Authenticate with passwords, public keys or keyboard-interactive exchanges.
  Client applications can select a different signing key for each session.
- Negotiate Curve25519, fixed-group or group-exchange Diffie–Hellman, and
  hybrid key exchange with ML-KEM-768 or sntrup761.
- Inspect the linked library and crypto backend versions, negotiated algorithms,
  SSH identification strings and peer disconnect reasons.

## Building and linking

Build with CMake 3.22 or newer and either Botan 3.13.0+ or OpenSSL 3.0+.
The Botan implementation also needs a C++20 compiler. Applications can
link the static or shared library from C.

Rebuild pre-release consumers with the 1.0 headers and library. The shared
library ABI major is 1. The [ABI policy](docs/audit-dsohowto.md#symbol-versioning-plan)
describes how future releases will retain published interfaces.

See the [client](README.md#quick-start--client) and
[server](README.md#quick-start--server) examples to get started.
