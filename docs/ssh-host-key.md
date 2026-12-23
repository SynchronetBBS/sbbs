# SSH host keys

The terminal server offers Ed25519 and RSA on the same SSH port. Each client
chooses a host-key algorithm during connection setup. A new OpenSSH client
normally chooses Ed25519. A returning client that trusts the RSA key can keep
using its existing fingerprint.

On startup, Synchronet creates any missing `ctrl/ssh_host_ed25519.pem` or
`ctrl/ssh_host_rsa.pem` with the system password. A newly generated RSA key is
3072 bits. Back up both files. A recycle keeps both keys in memory.

Startup checks for `ctrl/cryptlib.key` only when both the RSA PEM and the
migration archive are missing. If it finds the legacy RSA key, it imports
it and archives the original as `cryptlib.key.cryptlib`. An existing Ed25519
PEM can stay in place during the import. Once the archive exists, removing
the RSA PEM rotates the RSA key even if an older server recreates `cryptlib.key`.

The terminal server can use imported 1024-bit and 1536-bit RSA keys with
RSA-SHA2 and logs a warning for keys smaller than 2048 bits. SyncTERM prompts
before trusting a key of either size on first contact. Clients configured to
require 2048 bits reject both.

## Older SSH clients

If an older client requires SHA-1, enable **Allow Legacy SHA-1** under
**SSH Support** in SCFG, or append `| SSH_LEGACY_SHA1` to the existing
`[BBS]` `Options` in `ctrl/sbbs.ini`. Recycle the terminal server.
This option is off by default and applies to every client on the listener.
The terminal server logs a warning on each startup and recycle while this
option and SSH are enabled. Disable the option when the old client is retired.

The server adds `diffie-hellman-group14-sha1`, `ssh-rsa` host signatures
and `hmac-sha1` after the modern algorithms. It uses the existing RSA
host key and fingerprint. The server also accepts a client identification
line ending in LF alone and treats it as CRLF during version exchange.
User authentication is unchanged. Clients that lack a supported user
signature algorithm can use password authentication.

`NO_SSH_GROUP14` and `SSH_PQ_KEX_ONLY` each exclude the legacy key exchange.
`NO_SSH_HMAC` excludes all HMACs and requires AES-256-GCM.

## Rotating one key

1. Stop every terminal server process that uses this control directory.
2. Move the PEM for the key you want to rotate into a private backup
   directory. If rotating RSA and there is no `cryptlib.key.cryptlib` archive,
   move any `cryptlib.key` there as well.
3. Start one terminal server. It creates the missing host key. Confirm both
   keys loaded in the startup log, then start the other terminal servers.
4. From a trusted local connection, obtain the new fingerprint and publish it
   to users over an authenticated channel. For example, with OpenSSH and an SSH
   listener on localhost port 22, run
   `ssh -v -o BatchMode=yes -o PreferredAuthentications=none -o HostKeyAlgorithms=ssh-ed25519 127.0.0.1`
   and read the `Server host key:` line. For the RSA fingerprint, use
   `HostKeyAlgorithms=rsa-sha2-512`. The fingerprint appears before login.
   Users should verify that fingerprint when updating their known-hosts entry.

To roll back, stop the terminal servers, move the replacement key aside, restore
the backed-up files to their original paths, and restart.
