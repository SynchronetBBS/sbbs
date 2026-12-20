#include <openssl/evp.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "aes256-gcm.h"
#ifdef DSSH_TESTING
 #include "ssh-internal.h"
#endif

struct dssh_enc_ctx {
	EVP_CIPHER_CTX *cipher;
	uint8_t iv[DSSH_GCM_IV];
	bool encrypt;
};

DSSH_PRIVATE void
dssh_gcm_cleanup(struct dssh_enc_ctx *ctx)
{
	if (ctx != NULL) {
		EVP_CIPHER_CTX_free(ctx->cipher);
		dssh_cleanse(ctx, sizeof(*ctx));
		free(ctx);
	}
}

DSSH_PRIVATE int
dssh_gcm_init(const uint8_t *key, const uint8_t *iv, bool encrypt, struct dssh_enc_ctx **out)
{
	struct dssh_enc_ctx *ctx = malloc(sizeof(*ctx));
	if (ctx == NULL)
		return DSSH_ERROR_ALLOC;
	ctx->cipher = EVP_CIPHER_CTX_new();
	if (ctx->cipher == NULL) {
		free(ctx);
		return DSSH_ERROR_ALLOC;
	}
	EVP_CIPHER *cipher = EVP_CIPHER_fetch(NULL, "AES-256-GCM", NULL);
	int ok = cipher != NULL && EVP_CipherInit_ex(ctx->cipher, cipher, NULL, key, NULL, encrypt) == 1
	    && EVP_CIPHER_CTX_get_iv_length(ctx->cipher) == DSSH_GCM_IV;
	EVP_CIPHER_free(cipher);
	if (!ok) {
		dssh_gcm_cleanup(ctx);
		return DSSH_ERROR_INIT;
	}
	memcpy(ctx->iv, iv, sizeof(ctx->iv));
	ctx->encrypt = encrypt;
	*out = ctx;
	return 0;
}

DSSH_PRIVATE int
dssh_gcm_packet(uint8_t *wire, size_t len, uint32_t seq, struct dssh_enc_ctx *ctx)
{
	(void)seq; /* RFC 5647 uses its own invocation counter. */
	if (len < 4 + DSSH_GCM_TAG || len - 4 - DSSH_GCM_TAG > INT_MAX)
		return DSSH_ERROR_INVALID;
	int length = (int)(len - 4 - DSSH_GCM_TAG);
	EVP_CIPHER_CTX *cipher = ctx->cipher;
	uint8_t *data = wire + 4;
	uint8_t *tag = wire + len - DSSH_GCM_TAG;
	int written;
	/* Retain the expanded key and replace just the IV for each packet. */
	if (EVP_CipherInit_ex(cipher, NULL, NULL, NULL, ctx->iv, -1) != 1
	    || EVP_CipherUpdate(cipher, NULL, &written, wire, 4) != 1
	    || EVP_CipherUpdate(cipher, data, &written, data, length) != 1 || written != length)
		return DSSH_ERROR_INIT;
	if (!ctx->encrypt && EVP_CIPHER_CTX_ctrl(cipher, EVP_CTRL_GCM_SET_TAG, DSSH_GCM_TAG, tag) != 1)
		return DSSH_ERROR_INIT;
	/* GCM emits no final bytes. The transport scrubs the private receive
	 * buffer on any failure before exposing a payload. */
	uint8_t final[EVP_MAX_BLOCK_LENGTH];
	if (EVP_CipherFinal_ex(cipher, final, &written) != 1)
		return ctx->encrypt ? DSSH_ERROR_INIT : DSSH_ERROR_INVALID;
	if (written != 0)
		return DSSH_ERROR_INIT;
	if (ctx->encrypt && EVP_CIPHER_CTX_ctrl(cipher, EVP_CTRL_GCM_GET_TAG, DSSH_GCM_TAG, tag) != 1)
		return DSSH_ERROR_INIT;
	dssh_gcm_advance(ctx->iv);
	return 0;
}
