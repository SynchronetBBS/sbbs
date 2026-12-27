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

### Shared TLS policy

Both Botan and OpenSSL use the following xptls defaults. The settings apply
to certificate and PSK sessions. Certificate trust is configured separately.

| Setting | Default | Meaning |
| --- | --- | --- |
| `min_version` | 102 | Lowest TLS version, 102 for 1.2 or 103 for 1.3 |
| `max_version` | 103 | Highest TLS version, using the same numbers |
| `require_ems` | client false, server true | Require Extended Master Secret for TLS 1.2 |
| `max_certificate_chain_size` | client 102400, server 65536 | Provider limit on the received certificate chain in bytes, 1 through 16777215 |
| `middlebox_compatibility` | true | Use TLS 1.3 compatibility mode |
| `server_cipher_preference` | true | Prefer the server's cipher order when accepting TLS |

EMS binds the TLS 1.2 session to its handshake. The client always offers EMS.
Allowing a peer that omits it loses this protection. TLS 1.3 includes the
binding in the protocol. OpenSSL checks negotiated EMS before returning a
session to the caller. Botan checks it while processing the peer's hello.
The libraries can count certificate framing bytes differently near the limit.

The client defaults follow [Chromium](https://github.com/google/boringssl/blob/main/ssl/extensions.cc#L795-L831)
and [Firefox](https://github.com/mozilla-firefox/firefox/blob/main/security/nss/lib/ssl/ssl3con.c#L3620-L3629)
in accepting a fresh TLS 1.2 handshake without EMS. The client chain limit
uses [Chromium's 100 KiB limit](https://github.com/google/boringssl/blob/main/include/openssl/ssl.h#L4923-L4925).

Synchronet reads the same `ctrl/sockopts.ini` for native and JavaScript
sockets, including `jsexec`. Outgoing SMTP and the built-in MQTT client use `[tls_client]`.
Mail listeners, FTP control and data channels, HTTPS, TLS services and the
built-in MQTT broker use `[tls_server]`. These settings govern TLS handshakes.
Outgoing SMTP still uses opportunistic STARTTLS and can retry in plaintext
after a negotiation failure. The built-in MQTT client uses TLS 1.2 for PSK.
Builds using libmosquitto delegate MQTT client TLS to that library.

```ini
[tls_client]
min_version = 102

[tls_server]
server_cipher_preference = true

[tls_client:*.example.org]
min_version = 103

[tls_client:api.example.org]
max_certificate_chain_size = 131072
```

The client matches the selected SMTP relay or MX, the MQTT broker or the
destination passed to `connect()` or `ConnectedSocket`, ignoring case.
A `*` matches zero or more characters including dots, and a `?` matches one
character. For example,
`*.example.org` matches `api.example.org` and `a.b.example.org`, but excludes
`example.org`. Settings apply field by field, starting with the client
defaults, then matching wildcards in file order, then the exact host.
No DNS lookup is performed for matching.

Assign a partial object to `tls_policy` for outgoing TLS or
`tls_server_policy` for incoming TLS on the accepted socket. These fields
take precedence over the INI settings. Reading either property returns a
copy. Assign `null` to clear that role's overrides. Set the policy before
`ssl_session`, `ssl_server`, `connectTLS()` or `acceptTLS()`. Each handshake
takes a snapshot, so later INI edits only affect future handshakes.
The legacy `tls_minver` is an additional floor. Outgoing JS Socket PSK sessions use
the effective minimum as their exact version.

```js
var sock = new Socket();
sock.tls_policy = { min_version: 103 };
sock.tls_trust = "system";
if (!sock.connect("api.example.org", 443))
    throw new Error(sock.error_str);
sock.ssl_session = true;
if (!sock.ssl_session)
    throw new Error(sock.error_str);
```

`HTTPRequest` accepts the same client policy. Each HTTPS redirect resolves
the new destination's settings and reapplies the request's explicit fields.
A request with an explicit policy rejects a redirect to plain HTTP.

```js
load("http.js");
var req = new HTTPRequest();
req.tls_trust = "system";
req.tls_policy = { min_version: 103 };
var body = req.Get("https://api.example.org/");
```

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
