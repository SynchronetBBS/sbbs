# Authentication and keys

[DeuceSSH](../README.md) · [Session API](api.md) · [Channels](channels.md) · [Modules](modules.md) · [Protocol notes](protocol-notes.md)

A client [verifies the server](#host-key-verification) during the handshake.
After the handshake, the [client](#client-authentication) supplies credentials
and the [server](#server-authentication) decides whether to authorize the user.
Only then can either side start the [connection layer](channels.md).

- **Client methods** · [Password](#password) · [Public key](#public-key) · [Keyboard-interactive](#keyboard-interactive)
- **Server policy** · [Callback results](#callback-return-values) · [Banners](#banner-api) · [Password changes](#password-change-callback) · [Public keys](#public-key-callback) · [Interactive challenges](#keyboard-interactive-callback-server)
- **Storage** · [Key management](#key-management) · [Secure memory](api.md#secure-memory)

For exact callback signatures and ownership rules, see [deucessh.h](../deucessh.h),
[deucessh-auth.h](../deucessh-auth.h) and [deucessh-algorithms.h](../deucessh-algorithms.h).

## Host key verification

Client sessions **must** set a host key verification callback before
`dssh_transport_handshake()`.  The callback fires during KEX with the
server's host key information:

```c
#include <string.h>
#include "deucessh.h"
#include "deucessh-crypto.h"

static dssh_hostkey_decision
my_hostkey_verify(const char *algo_name, unsigned int key_bits,
    const uint8_t *sha256_hash, const uint8_t *key_blob,
    size_t key_blob_len, void *cbdata)
{
    const char *expected = (const char *)cbdata; /* trusted SHA256: fingerprint */
    if (expected == NULL || strlen(expected) != DSSH_SHA256_FINGERPRINT_SIZE - 1 || algo_name == NULL
        || sha256_hash == NULL || key_blob == NULL || key_blob_len == 0)
        return DSSH_HOSTKEY_REJECT;

    /* Sizes are algorithm-specific: 256 for Ed25519, modulus bits for RSA. */
    bool rsa = strcmp(algo_name, "rsa-sha2-256") == 0
        || strcmp(algo_name, "rsa-sha2-512") == 0;
    if (rsa && key_bits < 2048)
        return DSSH_HOSTKEY_REJECT;

    char fingerprint[DSSH_SHA256_FINGERPRINT_SIZE];
    if (dssh_format_sha256_fingerprint(sha256_hash, 32, fingerprint, sizeof(fingerprint)) != 0)
        return DSSH_HOSTKEY_REJECT;
    return strcmp(expected, fingerprint) == 0
        ? DSSH_HOSTKEY_ACCEPT : DSSH_HOSTKEY_REJECT;
}

int install_host_pin(dssh_session sess, char *expected_hostkey)
{
	return dssh_session_set_hostkey_verify_cb(sess, my_hostkey_verify,
	    expected_hostkey);
}
```

Pass a validated pin from trusted configuration. Check the setter result
before the handshake and keep the pin storage alive until session cleanup.
The callback passes the 32-byte digest directly to `dssh_format_sha256_fingerprint()`
from `<deucessh-crypto.h>`. Allow `DSSH_SHA256_FINGERPRINT_SIZE` bytes including
the terminating NUL. The helper leaves the output unchanged on failure.

The callback checks the key again during rekey. The expected fingerprint is
`SHA256:` followed by 43 unpadded base64 characters. Obtain it through trusted
configuration before connecting. The [POSIX client](../examples/client.c) takes it as its first argument.

```sh
client 'SHA256:<trusted fingerprint>' username password-fd [host] [port] [command]
```

Supply a dedicated readable descriptor numbered at least 3.
See the [client Quick Start](../README.md#quick-start--client) for an invocation.

The example reads one password line before resolving the host, then closes its
descriptor. LF ends the line and an immediately preceding CR is removed; EOF
also ends input. Empty passwords are allowed. Embedded NUL bytes and passwords
longer than 16 KiB are rejected without truncation. Other bytes are preserved.
The application clears and frees its password storage after authentication or
an error. Stdin remains available for channel input. The parent supplies and
owns its credential source; there is no password argument or fallback source.

If the callback is not set on a client session,
`dssh_transport_handshake()` returns `DSSH_ERROR_INIT`.  Server
sessions ignore this callback (the server's own host key is not
verified this way).

## Client authentication

`dssh_auth_begin(sess, username)` optionally starts authentication without
credentials. It may authenticate immediately or discover the methods needed
to continue. An application that already knows its desired method can call
password, public-key or keyboard-interactive directly; those calls never
implicitly perform discovery.

All four actions return the same outcomes:

| Outcome | Meaning |
| --- | --- |
| `DSSH_AUTH_SUCCESS` | Authentication is complete; the connection can start. |
| `DSSH_AUTH_PARTIAL` | This factor succeeded; another authentication is needed. |
| `DSSH_AUTH_CONTINUE` | Authentication is incomplete; this action accepted no factor. |
| Negative `DSSH_ERROR_*` | An operation error. |

After PARTIAL or CONTINUE, read the current list with
`dssh_auth_get_methods(sess, methods, methods_sz)` and choose the next method.
The getter performs no I/O and cannot authenticate. It reports the last complete
reply from any method, not just the initial discovery response. Banners and
interactive challenges leave that snapshot unchanged; SUCCESS publishes an empty
list. Failed operations preserve the prior completed snapshot.

Pass NULL output or zero capacity to query the required bytes including NUL.
A short buffer returns TOOLONG unchanged; an empty list needs one byte and does
not itself mean authentication succeeded. Before any completed reply the getter
returns INIT. Reuse a caller-owned buffer, growing it only when the required size
increases. The [client example](../examples/client.c) implements this flow, refreshes
the list after each action and attempts each supported credential method once.

### Password

```c
/* Simple password auth (no password change support): */
dssh_auth_password(sess, "user", "pass", NULL, NULL);

/* With password change support: */
dssh_auth_password(sess, "user", "pass",
    my_passwd_change_cb, my_context);
```

If the server sends `SSH_MSG_USERAUTH_PASSWD_CHANGEREQ`, the callback
receives the prompt and returns the new password:

Pass a separate zero-initialized `password_change_state` as callback data for
each authentication operation, and keep it alive until `dssh_auth_password()`
returns. The same storage is reused for repeated password-change requests.
The library initializes `out` to zero and borrows its bytes until release,
including when the callback or a later operation fails. The producer owns and
clears its storage; the library never frees it.

```c
struct password_change_state {
    char storage[256];
    bool in_use;
};

static void
release_new_password(void *owner)
{
    struct password_change_state *state = owner;
    dssh_cleanse(state->storage, sizeof(state->storage));
    state->in_use = false;
}

static int
my_passwd_change_cb(const uint8_t *prompt, size_t prompt_len,
    const uint8_t *language, size_t language_len,
    struct dssh_bytes_result *out, void *cbdata)
{
    (void)language;
    (void)language_len;
    struct password_change_state *state = cbdata;
    if (state == NULL || state->in_use)
        return DSSH_ERROR_INVALID;
    if (prompt_len > 0 && fwrite(prompt, 1, prompt_len, stdout) != prompt_len)
        return DSSH_ERROR_INIT;
    if (fgets(state->storage, sizeof(state->storage), stdin) == NULL) {
        dssh_cleanse(state->storage, sizeof(state->storage));
        return DSSH_ERROR_INIT;
    }
    size_t len = strlen(state->storage);
    if (len > 0 && state->storage[len - 1] == '\n')
        len--;
    const uint8_t *bytes = (const uint8_t *)state->storage;
    state->in_use = true;
    out->bytes.data = bytes;
    out->bytes.len = len;
    out->lease.release = release_new_password;
    out->lease.owner = state;
    return 0;
}
```

### Public key

```c
#include "deucessh-algorithms.h"
#include "deucessh-auth.h"

/* Register ssh-ed25519 during global setup, checking its return there.
 * After creating this client session and completing its handshake: */
int ret = dssh_session_load_client_key_file(sess, "ssh-ed25519",
    "/path/to/id_ed25519", NULL, NULL);
if (ret == 0)
    ret = dssh_auth_publickey(sess, "user", "ssh-ed25519", DSSH_AUTH_PUBLICKEY_PROBE_FIRST);
/* Handle ret using the client authentication outcomes described above. */
```

The last argument, `bool probe_first`, selects the RFC 4252 §7 exchange for
each attempt.

- `DSSH_AUTH_PUBLICKEY_DIRECT` (`false`) signs and sends the request immediately.
- `DSSH_AUTH_PUBLICKEY_PROBE_FIRST` (`true`) sends an unsigned offer. If the
  server declines, the call returns `DSSH_AUTH_CONTINUE` without invoking the
  signer. If the server echoes the exact algorithm and key in `SSH_MSG_USERAUTH_PK_OK`,
  the same call signs and sends the request, then waits for the authentication
  result. This adds one round trip for an accepted offer.

Both modes use the session ID and request fields for signing. The application
chooses the order of methods and keys through explicit authentication calls.

Each client session can hold one local key per algorithm. When no local key is
installed, authentication uses that algorithm's global key if one is present.
A failed or refused local credential never triggers an automatic fallback.
Global private keys are optional for client-only applications; server handshakes
need an available host key. Algorithm registration remains global setup, and
global keys freeze at the first session-init attempt.

Load or replace a local key before authentication succeeds, including between
unsuccessful attempts. `dssh_session_clear_client_key(sess, algo_name)` removes
it and restores global fallback. Failed replacement preserves the old key.
`dssh_session_generate_client_key()` generates a local key, using 256 bits for
Ed25519 or the requested RSA modulus size. The session releases local keys on
replacement, clearing or cleanup. Serialize key operations with authentication,
handshake and lifecycle operations on that session; different sessions can run
independently. Callback reentry on the same session is rejected.

`dssh_session_get_client_key_pub_str()`, `dssh_session_save_client_pub_file()`
and `dssh_session_save_client_key_file()` export the same local/global key
selected for authentication. Exports also work after authentication. They use
the existing public-text size, PEM password and private-file save conventions.
Builtin loading, generation and private export support `ssh-ed25519`,
`rsa-sha2-256` and `rsa-sha2-512`.

Custom modules install a context with `dssh_session_set_client_key_ctx()`.
Its descriptor and callbacks remain registered for process lifetime; each local
context uses a producer-owned release lease. Successful installation moves and
clears the caller's lease; failure leaves it with the caller. Release runs once
on replacement, clearing or cleanup without library locks, with the usual
result-release restrictions. Private allocation ownership stays with the module.

### Keyboard-interactive

`dssh_auth_keyboard_interactive()` passes borrowed name, instruction and
prompt spans to the application (RFC 4256). Return a `dssh_auth_responses`
bundle with one `dssh_bytes` entry per prompt and a release lease covering
all output storage. The library releases a present lease on every outcome,
including callback errors and invalid metadata. It never clears or frees
application storage.

This example accepts one prompt and retains its answer buffer between rounds.
Use a separate state for each authentication call; the application can support
larger prompt sets with retained arrays, as in [examples/client.c](../examples/client.c).

```c
struct kbi_answer_state {
    uint8_t answer[256];
    struct dssh_bytes item;
};

/* Application UI: respect echo, return 0 and an explicit byte length,
 * or a negative error. Never write beyond capacity. */
int read_kbi_answer(uint8_t *buffer, size_t capacity, size_t *length, bool echo);

static void
release_kbi_answer(void *owner)
{
    struct kbi_answer_state *state = owner;
    dssh_cleanse(state->answer, sizeof(state->answer));
    state->item = (struct dssh_bytes){0};
}

static int
my_kbi_prompt(const uint8_t *name, size_t name_len,
    const uint8_t *instruction, size_t instruction_len,
    uint32_t num_prompts, const uint8_t **prompts,
    const size_t *prompt_lens, const bool *echo,
    struct dssh_auth_responses *out, void *cbdata)
{
    (void)name;
    (void)name_len;
    (void)instruction;
    (void)instruction_len;
    struct kbi_answer_state *state = cbdata;
    if (num_prompts > 1)
        return DSSH_ERROR_TOOLONG;
    if (num_prompts == 0)
        return 0; /* An empty response bundle is valid. */
    out->lease.release = release_kbi_answer;
    out->lease.owner = state;
    if (fwrite(prompts[0], 1, prompt_lens[0], stdout) != prompt_lens[0])
        return DSSH_ERROR_INIT;
    if (fflush(stdout) != 0)
        return DSSH_ERROR_INIT;
    size_t length = 0;
    int ret = read_kbi_answer(state->answer, sizeof(state->answer), &length, echo[0]);
    if (ret < 0)
        return ret;
    if (ret != 0 || length > sizeof(state->answer))
        return DSSH_ERROR_INVALID;
    state->item = (struct dssh_bytes){state->answer, length};
    out->items = &state->item;
    out->count = 1;
    return 0;
}

int authenticate_interactively(dssh_session sess, const char *user)
{
	struct kbi_answer_state answers = {0};
	return dssh_auth_keyboard_interactive(sess, user, my_kbi_prompt, &answers);
}
```

Returned arrays and bytes must remain valid until release, including on errors.
Clear actual owned capacity in the producer's release callback; do not use a
reported result length to decide how much storage to clear. Callback input spans
are borrowed only for that callback and cannot back its returned result.

## Server authentication

`dssh_auth_server()` drives the server-side authentication loop.
It accepts the `ssh-userauth` service once per session, dispatches each
USERAUTH_REQUEST to your callbacks, and sends SUCCESS/FAILURE/CHANGEREQ/PK_OK
responses. Clients retry or switch methods by sending another USERAUTH_REQUEST.
A repeated SERVICE_REQUEST for `ssh-userauth` during authentication causes a
protocol-error disconnect, including during a keyboard-interactive challenge.
A request for an unavailable service causes a service-unavailable disconnect.

```c
struct dssh_auth_server_cbs cbs = {
    .methods_str = "publickey,password,keyboard-interactive",
    .request_cb = my_request_cb,             /* optional; see below */
    .password_cb = my_password_cb,
    .passwd_change_cb = my_passwd_change_cb,  /* optional */
    .publickey_cb = my_pubkey_cb,             /* optional */
    .keyboard_interactive_cb = my_kbi_cb,     /* optional */
    .none_cb = my_none_cb,                    /* optional */
    .cbdata = my_server_context,
};
uint8_t username[256];
size_t username_len = sizeof(username);

/* Optional: set a banner shown before the first auth exchange */
dssh_auth_set_banner(sess, "Welcome to my server!\r\n", NULL);

int r = dssh_auth_server(sess, &cbs, username, &username_len);
```

Without `request_cb`, the first request binds the complete username for the
login exchange; a later change disconnects. A missing `none_cb` automatically
rejects the normal discovery probe. Simple password/public-key servers need
neither callback.

The optional request hook runs once per USERAUTH_REQUEST, including unknown
methods and replacement interactive attempts. It runs before method handling,
but never for an INFO_RESPONSE round. Reset accumulated factors when
`new_identity` is true, and reset attempt-local dialogue on every invocation.
The hook returns zero to continue; this grants no authentication. A negative
error or invalid positive result ends the session. Updated `methods_str` values
are validated before method handling. Inputs are borrowed only during the hook.
The successful username output is capped at 255 bytes and the caller's capacity;
callbacks and identity comparisons always use the complete username bytes.

Applications prepare textual usernames, passwords and messages in the wire
encoding required by their SSH fields (normally UTF-8), converting from local
encodings as needed. The library preserves callback byte spans without Unicode
normalization; account mapping, local password conversion and display validation
belong to the application. Channel stream bytes have no imposed text encoding.

### Callback return values

These values apply to credential callbacks, not the request hook.

| Value | Meaning |
|-------|---------|
| `DSSH_AUTH_SUCCESS` | User authenticated — library sends SUCCESS |
| `DSSH_AUTH_FAILURE` | Rejected — library sends FAILURE |
| `DSSH_AUTH_PARTIAL` | Succeeded, but more auth needed — library sends FAILURE with partial_success=TRUE |
| `DSSH_AUTH_DISCONNECT` | Reject and disconnect (too many attempts, etc.) |
| `DSSH_AUTH_CHANGE_PASSWORD` | Password expired — library sends PASSWD_CHANGEREQ (password method only) |
| `DSSH_AUTH_KBI_PROMPT` | Send INFO_REQUEST with prompts (keyboard-interactive only) |

### Banner API

Set a pending banner at any time during auth.  It will be sent
before the next SUCCESS, FAILURE, or INFO_REQUEST.  Callbacks can
set new banners dynamically.

```c
dssh_auth_set_banner(sess, "Message of the day\r\n", NULL);
/* The language tag may be NULL (defaults to empty). */
dssh_auth_set_banner(sess, NULL, NULL);  /* cancel pending banner */
```

### Password callback

The examples below assume application functions `check_password()`,
`set_password()` and `is_key_authorized()` that return true on success.
They take byte spans because usernames, passwords and key blobs can
contain embedded zero bytes.

```c
static int
my_password_cb(const uint8_t *username, size_t username_len,
    const uint8_t *password, size_t password_len,
    struct dssh_bytes_result *change_prompt, void *cbdata)
{
    /* Validate credentials.
     * To request a password change, set change_prompt->bytes.data/len
     * and its producer-owned release lease, then return
     * DSSH_AUTH_CHANGE_PASSWORD. Static prompt storage may use a no-op
     * release callback. The library never clears or frees the result. */
    if (check_password(username, username_len, password, password_len))
        return DSSH_AUTH_SUCCESS;
    return DSSH_AUTH_FAILURE;
}
```

### Password change callback

```c
static int
my_passwd_change_cb(const uint8_t *username, size_t username_len,
    const uint8_t *old_password, size_t old_password_len,
    const uint8_t *new_password, size_t new_password_len,
    struct dssh_bytes_result *change_prompt, void *cbdata)
{
    /* Validate old password and set new one.
     * Return DSSH_AUTH_CHANGE_PASSWORD to re-prompt. */
    if (!check_password(username, username_len,
            old_password, old_password_len))
        return DSSH_AUTH_FAILURE;
    if (!set_password(username, username_len, new_password, new_password_len))
        return DSSH_AUTH_FAILURE;
    return DSSH_AUTH_SUCCESS;
}
```

### Public key callback

```c
static int
my_pubkey_cb(const uint8_t *username, size_t username_len,
    const char *algo_name,
    const uint8_t *pubkey_blob, size_t pubkey_blob_len,
    bool has_signature, void *cbdata)
{
    /* When has_signature is false, this is a key probe —
     * return SUCCESS if the key is in the user's authorized_keys.
     * When has_signature is true, the library has already verified
     * the signature — just check authorization. */
    if (is_key_authorized(username, username_len,
            pubkey_blob, pubkey_blob_len))
        return DSSH_AUTH_SUCCESS;
    return DSSH_AUTH_FAILURE;
}
```

### Keyboard-interactive callback (server)

Called in a loop. The first call has `num_responses=0` and `responses=NULL`.
Subsequent calls contain the client's answers. Return `DSSH_AUTH_KBI_PROMPT`
with a `dssh_auth_challenge`, or a final authentication result. The challenge
contains explicit name/instruction spans and an array of prompt text/echo pairs.
One release lease covers the entire bundle. Static storage uses a no-op release.

```c
struct kbi_server_state {
    bool prompted;
};

/* Install this as request_cb with the same cbdata as my_kbi_cb.
 * This single-factor example has no completed factors to reset. */
static int
my_request_cb(const uint8_t *username, size_t username_len,
    const uint8_t *method, size_t method_len, bool new_identity, void *cbdata)
{
    (void)username;
    (void)username_len;
    (void)method;
    (void)method_len;
    (void)new_identity;
    struct kbi_server_state *state = cbdata;
    state->prompted = false;
    return 0;
}

static void
release_static_challenge(void *owner)
{
    (void)owner;
}

static int
my_kbi_cb(const uint8_t *username, size_t username_len,
    uint32_t num_responses, const uint8_t **responses,
    const size_t *response_lens, struct dssh_auth_challenge *out,
    void *cbdata)
{
    (void)username;
    (void)username_len;
    struct kbi_server_state *state = cbdata;
    if (!state->prompted) {
        static const uint8_t name[] = "Auth";
        static const uint8_t instruction[] = "Enter your token";
        static const uint8_t text[] = "Token: ";
        static const struct dssh_auth_prompt prompts[] = {
            {{text, sizeof(text) - 1}, false}
        };
        state->prompted = true;
        out->name = (struct dssh_bytes){name, sizeof(name) - 1};
        out->instruction = (struct dssh_bytes){instruction, sizeof(instruction) - 1};
        out->prompts = prompts;
        out->count = 1;
        out->lease.release = release_static_challenge;
        return DSSH_AUTH_KBI_PROMPT;
    }
    if (num_responses == 1 && response_lens[0] == 6
        && memcmp(responses[0], "secret", 6) == 0)
        return DSSH_AUTH_SUCCESS;
    return DSSH_AUTH_FAILURE;
}
```

The library releases a present lease after its final read on every outcome.
It never clears or frees producer storage. Text spans do not require NUL
terminators. Name and instruction may be empty; prompt text must be nonempty.
A zero-prompt challenge still requires a response, so track rounds in application
state and reset it in `request_cb`, rather than treating every zero-response
callback as the first call.

## Key management

Load or generate server host keys on the global algorithm registrations
before the first session-init attempt. The server advertises only algorithms
with a loaded key. Multiple algorithms can have keys loaded simultaneously.
For user authentication, a client can also [load a session-local key](#public-key)
without replacing the global key.

Each key algorithm provides these functions:

| Function | Purpose |
|----------|---------|
| `_load_key_file(path, pw_cb, cbdata)` | Load private key from PEM file |
| `_save_key_file(path, pw_cb, cbdata)` | Save private key to PEM file |
| `_save_pub_file(path)` | Save public key in OpenSSH format |
| `_get_pub_str(buf, bufsz)` | Get OpenSSH public key string (NULL, 0 to query size) |
| `_generate_key(...)` | Generate a new key in memory |

The key-file helpers own their file I/O. `pw_cb` is a
`dssh_pem_password_cb`: it returns an exact byte count in `[0, size]`, or a
negative value on failure. Empty passwords, embedded NUL bytes and a full
buffer are valid; no NUL terminator is required. A callback selects encrypted
private-key output using AES-256-CBC and supplies a password when encrypted
input needs one. NULL permits unencrypted input/output only, ignores cbdata
and never invokes a provider prompt. Failed imports do not publish a new key.

Private-key saves overwrite the selected file and retain its identity. The
opened target must be regular, singly linked and owned by the effective caller;
a final symbolic link or Windows reparse point is rejected before mutation.
The saved file uses POSIX mode 0600 or a protected caller-SID Windows ACL.
A save error may leave empty or partial output. The application coordinates
the destination directory/namespace and manages recovery and key retirement;
a failed save does not guarantee that the previous file was removed or changed.
Parent path resolution follows the native platform rules.

The following provisioning helper takes a C-string password and rejects an
oversized password. Use it once to create a new host key. On later starts,
load the existing key with `dssh_ed25519_load_key_file(path, my_pw_cb, password)`
and check the result before creating sessions.

```c
#include "deucessh-algorithms.h"
#include <limits.h>
#include <stdint.h>
#include <string.h>

int my_pw_cb(char *buf, int size, int rwflag, void *u)
{
	const char *pass = u;
	if (buf == NULL || pass == NULL || size < 1 || (rwflag != 0 && rwflag != 1))
		return -1;
#if INT_MAX > SIZE_MAX
	if (size > SIZE_MAX)
		return -1;
#endif
	size_t capacity = (size_t)size;
	size_t length = strlen(pass);
	if (length > capacity)
		return -1;
	memcpy(buf, pass, length);
	int result = (int)length;
	return result;
}

int provision_host_key(const char *path, const char *public_path, char *password)
{
	int ret = dssh_ed25519_generate_key();
	if (ret == 0)
		ret = dssh_ed25519_save_key_file(path, my_pw_cb, password);
	if (ret == 0)
		ret = dssh_ed25519_save_pub_file(public_path);
	return ret;
}
```

To export the public key in memory, query the size with
`dssh_ed25519_get_pub_str(NULL, 0)`. Check for a negative result and
verify that the size fits in `size_t` before allocating the buffer.
Call `dssh_ed25519_get_pub_str(buf, size)` and check the result before
using the string. Free the buffer when done.
