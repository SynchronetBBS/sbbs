/*
 * deucessh-aead.h -- Authenticated SSH packet encryption modules.
 */

#ifndef DSSH_AEAD_H
#define DSSH_AEAD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "deucessh-portable.h"

#ifdef __cplusplus
extern "C" {
#endif

enum dssh_aead_mac_mode {
	DSSH_AEAD_MAC_EXPLICIT, /* Cipher and MAC must select this same name. */
	DSSH_AEAD_MAC_IMPLICIT  /* Cipher alone selects the packet transform. */
};

struct dssh_aead_name {
	const char              *name;
	enum dssh_aead_mac_mode  mac;
};

/* Same opaque context and lifetime as a conventional encryption module.
 * init receives NULL for an absent IV. cleanup owns each successful
 * initialization and any non-NULL partial context returned on failure. */
typedef struct dssh_enc_ctx dssh_aead_ctx;
typedef int (*dssh_aead_init)(const uint8_t *key, const uint8_t *iv, bool encrypt, dssh_aead_ctx **ctx);
typedef void (*dssh_aead_cleanup)(dssh_aead_ctx *ctx);

/* Read the four wire bytes without modifying them or advancing state.
 * Return the unauthenticated SSH packet_length in host order. */
typedef int (*dssh_aead_get_length)(const uint8_t header[4], uint32_t seq,
    uint32_t *packet_length, const dssh_aead_ctx *ctx);

/* In place, wire_len = 4 + packet_length + tag_size. encrypt receives
 * the clear length and body followed by space for the tag. decrypt gets
 * the original wire bytes and must authenticate the entire packet before
 * returning success with the plaintext body at wire + 4. Return
 * DSSH_ERROR_INVALID on authentication failure. seq is the SSH sequence
 * number for this direction, independent of any module-owned nonce. */
typedef int (*dssh_aead_packet)(uint8_t *wire, size_t wire_len, uint32_t seq, dssh_aead_ctx *ctx);

typedef const struct dssh_aead_s {
	const struct dssh_aead_name *names;
	size_t                       name_count;
	uint64_t                     bytes_per_key; /* Nonzero, UINT64_MAX to opt out. */
	uint16_t                     key_size;
	uint16_t                     iv_size;       /* May be zero. */
	uint16_t                     blocksize;     /* Body alignment, 8..252. */
	uint16_t                     tag_size;      /* 1..UINT16_MAX - 4. */
	dssh_aead_init               init;
	dssh_aead_get_length         get_length;    /* NULL for a clear length. */
	dssh_aead_packet             encrypt;
	dssh_aead_packet             decrypt;
	dssh_aead_cleanup            cleanup;
} *dssh_aead;

/* All fallible callbacks return zero on success or a negative DSSH_ERROR_*.
 * Register all wire names together before the first session-init attempt.
 * The descriptor, names and code must remain valid and immutable for the
 * process lifetime. AEADs precede ordinary ciphers and MACs in registration
 * order, with each module's names in array order. Filters override order. */
DSSH_PUBLIC int dssh_transport_register_aead(dssh_aead module) DSSH_ABI(dssh_transport_register_aead);

#ifdef __cplusplus
}
#endif

#endif /* DSSH_AEAD_H */
