/* Size a built-in KEX reply containing a producer-owned host signature. */
#ifndef DSSH_KEX_SIGNED_REPLY_H
#define DSSH_KEX_SIGNED_REPLY_H

#include "deucessh-key-algo.h"
#include "deucessh.h"

/* prefix includes every field except the signature blob itself, including
 * the maximum public mpint width for DH. Allocate for the current signature
 * and check transport capacity separately for the largest future signature. */
static inline int
dssh_kex_signed_reply_sizes(size_t prefix, const struct dssh_bytes_result *signature,
    uint32_t max_signature_len, size_t *size, size_t *rekey_size)
{
	size_t len = signature->bytes.len;
	uintmax_t bound = max_signature_len ? max_signature_len : len;
	if (signature->lease.release == NULL || signature->bytes.data == NULL || len == 0
	    || len > bound || bound > UINT32_MAX || bound > SIZE_MAX - prefix)
		return DSSH_ERROR_INVALID;
	size_t max_len = (size_t)bound;
	*size = prefix + len;
	*rekey_size = prefix + max_len;
	return 0;
}

#endif
