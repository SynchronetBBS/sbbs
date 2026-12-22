# Custom algorithm modules

[DeuceSSH](../README.md) · [Session API](api.md) · [Authentication](authentication.md) · [Channels](channels.md) · [Protocol notes](protocol-notes.md)

For existing algorithms, see [registration and filtering](api.md#algorithm-registration).
To add an implementation, fill in the descriptor for its module type and
register it before creating a session. The examples below illustrate callback
shapes and ownership. Functions with placeholder bodies need an implementation.

## Module headers

| Provider | Interface |
| --- | --- |
| [Encryption](#encryption-module) | [deucessh-enc.h](../deucessh-enc.h) |
| [Authenticated encryption](#aead-module) | [deucessh-aead.h](../deucessh-aead.h) |
| [Message authentication](#mac-module) | [deucessh-mac.h](../deucessh-mac.h) |
| [Compression](#compression-module) | [deucessh-comp.h](../deucessh-comp.h) |
| [Host keys](#host-key-module) | [deucessh-key-algo.h](../deucessh-key-algo.h) |
| [Key exchange](#kex-module) and [DH group selection](#dh-group-provider) | [deucessh-kex.h](../deucessh-kex.h) |

See [deucessh-result.h](../deucessh-result.h) for shared byte spans and the
release callback contract.

## Registration rules

- A permitted first `dssh_session_init()` attempt locks registration before
  allocation. Later registration returns `DSSH_ERROR_TOOLATE`.
- Names must be 1–64 printable ASCII characters (no spaces, no control chars).
- For descriptors with a `next` pointer, set it to NULL before registration.
- Registered descriptors, names, configuration and callback code remain borrowed
  for process lifetime; keep their storage and code alive. Do not modify registered
  records or names directly. Use configuration setters before the first session;
  the library manages links and freezes configuration pointers at session creation.
  Mutable producer state referenced through configuration follows its module's
  concurrency and lifetime contract. Successful registration neither transfers
  allocation ownership nor copies the descriptor.

## Encryption module

The provider initializes a context for each direction, encrypts or
decrypts in place and releases the context in its cleanup callback.
Pass those callbacks to a registration helper during global setup.

```c
#include <stdlib.h>
#include <string.h>
#include "deucessh.h"
#include "deucessh-enc.h"

int register_my_enc(dssh_enc_init my_init, dssh_enc_crypt my_encrypt,
    dssh_enc_crypt my_decrypt, dssh_enc_cleanup my_cleanup)
{
    static const char name[] = "my-cipher";
    struct dssh_enc_s *enc = malloc(sizeof(*enc) + sizeof(name));
    if (enc == NULL)
        return DSSH_ERROR_ALLOC;
    enc->next = NULL;
    enc->init = my_init;
    enc->encrypt = my_encrypt;
    enc->decrypt = my_decrypt;
    enc->cleanup = my_cleanup;
    enc->flags = 0;
    enc->bytes_per_key = UINT64_C(1) << 36; /* 128-bit block limit */
    enc->blocksize = 16;  /* cipher block size in bytes */
    enc->key_size = 32;   /* key size in bytes */
    memcpy(enc->name, name, sizeof(name));
    int ret = dssh_transport_register_enc(enc);
    if (ret < 0)
        free(enc);
    return ret;
}
```

The `struct dssh_enc_s` (typedef `dssh_enc`) is defined in `deucessh-enc.h`.

## AEAD module

Use [deucessh-aead.h](../deucessh-aead.h) and register a single
`struct dssh_aead_s` with `dssh_transport_register_aead()`. The
[AES-256-GCM module](../enc/aes256-gcm.c) shows how to share one set of
callbacks across wire names. Registration is atomic. A collision in either
registry leaves both unchanged.

Each entry in `names` specifies the MAC negotiation rule for that name.

- `DSSH_AEAD_MAC_EXPLICIT` offers the name in both lists when both filters
  allow it. The two negotiated names must agree exactly, even when two
  different names share a module.
- `DSSH_AEAD_MAC_IMPLICIT` offers only a cipher. The MAC list and MAC filter
  have no effect when this cipher wins. The MAC query returns `<implicit>`.

The transport initializes one context per direction at each key change.
It derives the requested key and IV, passing NULL for a zero-length IV.
The module handles authentication without a separate MAC key. Each packet
callback receives the SSH sequence number for that direction. Modules
that use a separate invocation counter keep it in the context.

The packet buffer contains a four-byte length, a body aligned to
`blocksize`, and `tag_size` bytes for the tag. All three regions are
included in the length passed to `encrypt` and `decrypt`.

- `encrypt` transforms the packet in place and writes the tag.
- For an encrypted length, `get_length` decodes just the first four bytes
  without changing the wire bytes or advancing the context. Leave it NULL
  for a cleartext length. The transport checks bounds and alignment before
  reading the body.
- `decrypt` receives the original wire packet. Authenticate the header and
  body and return success with the plaintext body at offset four. Return
  `DSSH_ERROR_INVALID` on tag failure. The transport discards the buffer
  and terminates the session on failure.

## MAC module

Initialize the context with the supplied key. The generation callback
writes `digest_size` bytes into the output buffer and returns zero on
success. Release the context in the cleanup callback.

```c
#include <stdlib.h>
#include <string.h>
#include "deucessh.h"
#include "deucessh-mac.h"

int register_my_mac(dssh_mac_init my_mac_init, dssh_mac_generate my_mac_generate,
    dssh_mac_cleanup my_mac_cleanup)
{
    static const char name[] = "my-mac";
    struct dssh_mac_s *mac = malloc(sizeof(*mac) + sizeof(name));
    if (mac == NULL)
        return DSSH_ERROR_ALLOC;
    mac->next = NULL;
    mac->init = my_mac_init;
    mac->generate = my_mac_generate;
    mac->cleanup = my_mac_cleanup;
    mac->digest_size = 32;  /* output tag size in bytes */
    mac->key_size = 32;     /* key size in bytes */
    memcpy(mac->name, name, sizeof(name));
    int ret = dssh_transport_register_mac(mac);
    if (ret < 0)
        free(mac);
    return ret;
}
```

The `struct dssh_mac_s` (typedef `dssh_mac`) is defined in `deucessh-mac.h`.

## Compression module

[deucessh-comp.h](../deucessh-comp.h) defines the five callbacks for
initialization, size bounds, compression, decompression and cleanup.

`init` creates an independent context for each direction after key exchange.
`compress` is true for local transmit. On same-module rekey, `*ctx` contains
the existing context. Reset stream history in place and reuse allocations.
If replacement is necessary, the provider releases its old context itself.
On failure, leave a valid cleanup target or NULL after releasing all resources.
The transport uses each old context through NEWKEYS before resetting it.

`bound` supplies a nondecreasing maximum compressed length, including flush
overhead, valid for every input and all future states of that context.
Compression may increase payload length. For each new outbound compression
context, the transport finds the largest uncompressed input whose bound fits
the wire buffer after framing, padding, and MAC. A compressor can therefore
lower the usable payload capacity even when the buffer stays the same size.
Key setup checks that this capacity can carry the local rekey offer using both
language lists configured at NEWKEYS. It also checks the largest local method
packet from this exchange and the method's reported rekey requirement.
Finite-field DH reserves room for a full-width public value and any SSH sign
byte for the negotiated group. Return
`DSSH_ERROR_TOOLONG` if the bound cannot be represented in `size_t`.

Transforms receive disjoint library buffers borrowed only for that call. They
return zero and set `*output_len <= output_capacity`, or a negative error;
positive results are invalid. The receive output capacity is fixed by the
session packet limit. A transform failure terminates the session because the
stream may already have advanced. Callbacks run without library mutexes and
must not reenter session/channel APIs. Clear private histories before releasing
them. Provider allocations remain owned and released by the provider; library
scratch buffers are retained and reused for the session.

The optional [zlib module example](../examples/zlib-comp.c) demonstrates the full
contract, checked expansion bounds, packet flushes, private allocation cleanup,
and stream reset without reallocating dictionaries. Compile that file in your
application, add the public DeuceSSH include directory and link zlib; include
[its example header](../examples/zlib-comp.h) and call
`dssh_example_register_zlib_comp()` before creating a session. It registers
standard `zlib`; registration order determines negotiation preference.
The example and zlib are not part of libdeucessh, its installed headers,
exported API or dependency list. Only `none` is built into the library.

The optional example can also be built as a separate CMake target:

```sh
cmake -S . -B build-example -DDEUCESSH_BUILD_ZLIB_EXAMPLE=ON
cmake --build build-example --target dssh_example_zlib
```

## Host key module

Host key modules implement sign, verify, public key export, and
optional key management (generate, load, save).  They use the `ctx`
field on the registered struct to store key material.

```c
#include <stdlib.h>
#include <string.h>
#include "deucessh.h"
#include "deucessh-algorithms.h"
#include "deucessh-key-algo.h"

static int my_sign(struct dssh_bytes_result *out,
    const uint8_t *data, size_t data_len, dssh_key_algo_ctx *ctx)
{
    /* Sign into producer-owned storage. Set out->bytes to the nonempty
     * SSH-encoded blob, and out->lease to its producer release callback/owner.
     * Retain capacity for reuse; each live result needs independent storage.
     * Return 0 on success or a negative error. Publish partial resources
     * through the lease on error, or release them before returning.
     * The consumer releases every present lease; it never frees the blob.
     * Implement the algorithm here; this outline reports unavailable. */
    (void)out;
    (void)data;
    (void)data_len;
    (void)ctx;
    return DSSH_ERROR_INIT;
}

static int my_verify(const uint8_t *key_blob, size_t key_blob_len,
    const uint8_t *sig_blob, size_t sig_blob_len,
    const uint8_t *data, size_t data_len)
{
    /* Verify that sig_blob is a valid signature of data under
     * the public key in key_blob. Return 0 only after verification. */
    (void)key_blob;
    (void)key_blob_len;
    (void)sig_blob;
    (void)sig_blob_len;
    (void)data;
    (void)data_len;
    return DSSH_ERROR_INIT;
}

static int my_pubkey(const uint8_t **out, size_t *outlen,
    dssh_key_algo_ctx *ctx)
{
    /* Set *out to the SSH-encoded public key blob (internal pointer,
     * NOT malloc'd -- caller must not free).
     * Set *outlen to the blob size. Return 0 on success. */
    (void)out;
    (void)outlen;
    (void)ctx;
    return DSSH_ERROR_INIT;
}

static int my_haskey(dssh_key_algo_ctx *ctx)
{
    /* Positive for a usable private key, zero for unavailable, negative error. */
    (void)ctx;
    return 0;
}

static void my_key_cleanup(dssh_key_algo_ctx *ctx)
{
    /* Release this producer's context; keep outstanding result leases valid. */
    (void)ctx;
}

static unsigned int my_key_bits(const uint8_t *key_blob,
    size_t key_blob_len)
{
    /* Return the key strength in bits from the wire-format public
     * key blob.  E.g. RSA: modulus bit count; Ed25519: 256.
     * Return 0 if the blob cannot be parsed. */
    (void)key_blob;
    (void)key_blob_len;
    return 0;
}

int register_my_key_algo(void)
{
    static const char name[] = "my-key-type";
    struct dssh_key_algo_s *ka = malloc(sizeof(*ka) + sizeof(name));
    if (ka == NULL)
        return DSSH_ERROR_ALLOC;
    ka->next = NULL;
    ka->sign = my_sign;
    ka->verify = my_verify;
    ka->pubkey = my_pubkey;
    ka->haskey = my_haskey;
    ka->cleanup = my_key_cleanup;
    ka->key_bits = my_key_bits; /* NULL ok: 0 passed to verify cb */
    ka->ctx = NULL;     /* set by generate/load */
    ka->flags = DSSH_KEY_ALGO_FLAG_SIGNATURE_CAPABLE;
    ka->max_signature_len = 0; /* fixed blob length for a given key */
    memcpy(ka->name, name, sizeof(name));
    int ret = dssh_transport_register_key_algo(ka);
    if (ret < 0)
        free(ka);
    return ret;
}
```

The `struct dssh_key_algo_s` (typedef `dssh_key_algo`) is defined in
`deucessh-key-algo.h`.  Key blobs and signature blobs use the SSH wire
format defined in the relevant RFC for the algorithm.  Use
`dssh_key_algo_set_ctx()` (from `deucessh-algorithms.h`) to store key
material on the registration entry. Signers whose encoded SSH signature length
can vary for the same key must set `max_signature_len` to an upper bound on the
complete signature blob. Built-in server KEX methods use it to check whether a
future signed reply fits the negotiated outbound packet capacity.

Signature results start zeroed and remain immutable until their release callback.
The producer knows its actual capacities and clears owned storage before freeing
or reusing it; reported result lengths never determine cleanup size. Consumers
release on every outcome, including malformed metadata and downstream failures,
and after their last copy before packet I/O. A static result also requires an
explicit no-op release. The producer's release code must remain callable while
any result is outstanding. Built-in key modules retain independent output buffers
and preserve already returned signatures through key-context cleanup; this does
not add a registry shutdown or change registration lifetime.

## KEX module

KEX modules drive the key exchange protocol after KEXINIT negotiation.
The handler receives borrowed inputs through a `const struct dssh_kex_context *`
and returns a `struct dssh_kex_result` containing immutable K/H spans under one
producer-owned lease. Modules need only the installed public headers.

Every registration supplies an initializer, handler and cleanup callback:

```c
#include <stdlib.h>
#include <string.h>
#include "deucessh-kex.h"

/* Application-defined functions implement the actual method and storage. */
int my_method_reset(bool client, void *config, void **state);
int my_method_exchange(const struct dssh_kex_context *ctx,
    struct dssh_kex_result *out);
void my_method_destroy(void *state);

int register_my_kex(void)
{
    static const char name[] = "my-kex-method";
    struct dssh_kex_s *kex = malloc(sizeof(*kex) + sizeof(name));
    if (kex == NULL)
        return DSSH_ERROR_ALLOC;
    kex->next = NULL;
    kex->init = my_method_reset;
    kex->handler = my_method_exchange;
    kex->cleanup = my_method_destroy;
    kex->flags = DSSH_KEX_FLAG_NEEDS_SIGNATURE_CAPABLE;
    kex->config = NULL;
    kex->hash_name = "SHA-256";
    memcpy(kex->name, name, sizeof(name));
    int ret = dssh_transport_register_kex(kex);
    if (ret < 0)
        free(kex);
    return ret;
}
```

`init(client, config, &state)` receives NULL state on the first exchange and the
same module's previous state on rekey. It can reset and reuse allocations; each
exchange must generate fresh ephemeral material. If it replaces state, it must
release the old state itself. Failure leaves NULL or a cleanup-valid state.
Stateless success with NULL is valid. Cleanup accepts NULL and releases session
state; it never owns global configuration. The library remembers the initialized
creator separately from the next negotiated method, so cleanup always returns to
the correct module, including partial initialization and method replacement.

The input context supplies role, versions, KEXINIT payloads, host-key operations,
`config`, `state`, host-key verification and `send`/`recv` callbacks. The handler
initially receives a zero result. It publishes unsigned big-endian K without SSH
length/sign encoding, the complete exchange hash matching `hash_name`, and one
real release callback covering both spans. On failure, it either releases partial
resources itself or publishes their lease. Return zero or a negative error;
positive status is invalid. The library validates output metadata, copies the
initial session identifier, derives directional keys and releases the result
before resetting or cleaning state. The producer clears its actual secret
capacity on release and may retain storage for the next exchange.

Init/cleanup must not enter session, lifecycle or configuration APIs. The common
result contract applies to release callbacks. No physical library mutex spans
these callbacks. Registrations, their names, configuration and callback code
remain borrowed for process lifetime. Set global configuration before the first
session with `dssh_kex_set_ctx()`; session state is separate. See
`deucessh-kex.h` and `deucessh-result.h` for the complete contracts.

## DH group provider

The built-in provider implements the [default group selection policy](protocol-notes.md#dh-group-exchange).

To override with custom groups (e.g. from a moduli file), use the provider and
result types in the installed `deucessh-kex.h`. Configure a registered DH-GEX
algorithm before `dssh_session_init()`:

```c
#include "deucessh-algorithms.h"
#include "deucessh-kex.h"

/* Application implementation: select a group within min/preferred/max,
 * set out->p and out->g to unsigned big-endian spans, and set out->lease.
 * Return zero on success or a negative error. */
int my_group_selector(uint32_t min, uint32_t preferred, uint32_t max,
    struct dssh_dh_gex_group_result *out, void *cbdata);

int configure_my_dh_groups(void)
{
    static struct dssh_dh_gex_provider provider = {
        .select_group = my_group_selector,
        .cbdata = NULL,
    };
    return dssh_kex_set_ctx("diffie-hellman-group-exchange-sha256", &provider);
}
```

The callback receives the client's min/preferred/max bit sizes and a zeroed
`dssh_dh_gex_group_result`. Its nonempty `p` and `g` spans contain unsigned
big-endian integers, without SSH length prefixes or sign padding. One producer
lease covers both spans. The library validates/imports the group and releases
its lease before sending packets, on success and every failure. It never clears
or frees provider storage; invalid reported lengths do not determine producer
cleanup sizes. Publish partial resources through a lease on failure or release
them before returning. Positive status and missing release functions are invalid.

A static group needs an explicit no-op release. The built-in selector lends its
immutable RFC tables this way, with no per-selection allocations or copies.
Custom producers can retain their own capacities for reuse. Different sessions
can select concurrently, so each live mutable result needs independent storage.
Provider configuration and callback code have the borrowed process lifetime of
the registration. The common result contract governs release restrictions.
