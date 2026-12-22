# Porting JavaScript crypto code to Synchronet 3.22

## Signing keys and certificates

Scripts that used an RSA or ECDSA `CryptContext` now obtain a signing key from
`CryptKeyset`. The key exposes `alg`, `bits`, its public `jwk`, and
`sign(message)`. Pass the message bytes directly. The result is a binary
string. ECDSA signatures use fixed-width JOSE (P1363) encoding.

The old API took the password when it loaded the private key.

```js
var store = new CryptKeyset(path, CryptKeyset.KEYOPT.READONLY);
var key = store.get_private_key("account", password);
store.close();
```

With the new API, pass the password when opening the store. A loaded key can
sign messages after the store closes.

```js
var store = new CryptKeyset(path, CryptKeyset.KEYOPT.READONLY, password);
var key = store.get_private_key("account");
store.close();
var signature = key.sign("message");
```

To create an account signing key on first use and reopen the same key on later
runs, use `CryptKeyset.open_signing_key(path, "account", password, "ES256")`.
Omit the fourth argument when a missing key should be reported to the caller.
The supported signing algorithms are RS256, ES256, ES384 and ES512.
`add_private_key(label, signing_key)` stores a generated or imported key under
an explicit label.

For a certificate request, replace `new CryptCert(type)`, attribute setters and
`cert.sign(key)` with a signing key and its CSR method.

```js
var key = CryptKeyset.generate_signing_key("ES256");
var csr = key.create_csr(["bbs.example.org"], "Example BBS", true);
CryptKeyset.write_identity(path, "pending", password, key);
```

The third CSR argument selects PEM. The default is DER. When the issuer
returns a PEM chain, reopen the pending key with `read_identity` and supply
it and the chain to `write_identity`. The binding checks the certificate and
private key before publishing them. `CryptCert` still imports, inspects,
exports and verifies certificates and chains. Arbitrary certificate issuance,
extension setters, `CryptContext.derive_key()` and `create_signature()` have
been removed. `CryptContext.ALGO` contains AES, SHA2 and HMAC-SHA2.
The [signing-key examples](../exec/tests/crypt/signingkey.js) exercise all four
signing algorithms and show how to reopen a pending request.

## TLS sockets

With application-managed trust, the client script authenticates the peer.
Leaf validity dates are checked by default. Set `tls_nameverify = true` before
starting TLS to require a hostname match. To verify the hostname and chain
during the handshake, set `tls_trust` to `"system"` or a trusted CA PEM path.
`peek(n)` may return up to `n` bytes without consuming them. A timed-out TLS
read leaves the session usable. A terminal TLS read error sets
`is_connected` and `ssl_session` to false and leaves the provider status in
`last_error`.

## Recovering an installed server identity

Normal upgrades import the legacy TLS identity on first use. Normal renewal
and `letsyncrypt.js --force` require an existing identity to be readable.
If `ctrl/tls.keys` is damaged or its password is lost, use one of these
commands with the current system password configured in `main.ini`.

```sh
jsexec certtool.js --recover --import server-key-and-chain.pem
jsexec certtool.js --recover --import-pkcs12 server.p12
jsexec letsyncrypt.js --recover
```

ACME recovery needs a usable account key for an existing registration.
Recovery validates the replacement and keeps the original file at
`ctrl/tls.keys.before-recovery`. It atomically publishes the full replacement
and signals the servers. An existing backup blocks another recovery. Keep or
move that backup before retrying. On Unix, TLS migration and replacement
retain the owner, group and existing group-read access. To withdraw shared
access, clear `GroupReadableKeyFile` and remove group read from `tls.keys`.
