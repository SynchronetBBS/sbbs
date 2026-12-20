/* Private RFC 5647 packet interface. Both spellings use the same framing. */
#ifndef DSSH_AES256_GCM_H
#define DSSH_AES256_GCM_H

#include "deucessh.h"

#define DSSH_GCM_NAME "AEAD_AES_256_GCM"
#define DSSH_GCM_ALIAS "aes256-gcm@openssh.com"
#define DSSH_GCM_IV 12
#define DSSH_GCM_KEY 32
#define DSSH_GCM_TAG 16
#define DSSH_GCM_BLOCK 16

/* RFC 9212 section 4. Increment only the low 64 bits, modulo 2^64.
 * The transport's per-key packet limit precludes cycling back to the IV. */
static inline void
dssh_gcm_advance(uint8_t *iv)
{
	for (size_t i = DSSH_GCM_IV; i > 4; i--) {
		if (iv[i - 1] != UINT8_MAX) {
			iv[i - 1]++;
			break;
		}
		iv[i - 1] = 0;
	}
}

#ifdef __cplusplus
extern "C" {
#endif
struct dssh_enc_ctx;
DSSH_PRIVATE int dssh_gcm_init(const uint8_t *key, const uint8_t *iv, bool encrypt, struct dssh_enc_ctx **ctx);
DSSH_PRIVATE int dssh_gcm_packet(uint8_t *wire, size_t len, uint32_t seq, struct dssh_enc_ctx *ctx);
DSSH_PRIVATE void dssh_gcm_cleanup(struct dssh_enc_ctx *ctx);
#ifdef __cplusplus
}
#endif
#endif
