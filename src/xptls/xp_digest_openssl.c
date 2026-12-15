#include <stdlib.h>
#include "xp_digest.h"
#include <openssl/evp.h>

struct xp_digest_context {
	EVP_MD_CTX *native;
	const EVP_MD *algorithm;
	int keyed;
};

static const EVP_MD *digest_algorithm(enum xp_digest_algorithm algorithm)
{
	switch (algorithm) {
		case XP_DIGEST_SHA256: return EVP_sha256();
		case XP_DIGEST_SHA1: return EVP_sha1();
		case XP_DIGEST_SHA384: return EVP_sha384();
		case XP_DIGEST_SHA512: return EVP_sha512();
		default: return NULL;
	}
}

size_t xp_digest_size(enum xp_digest_algorithm algorithm)
{
	const EVP_MD *md = digest_algorithm(algorithm);
	return md == NULL ? 0 : (size_t)EVP_MD_get_size(md);
}

xp_digest_t xp_digest_create(enum xp_digest_algorithm algorithm)
{
	const EVP_MD *md = digest_algorithm(algorithm);
	xp_digest_t result = md == NULL ? NULL : calloc(1, sizeof(*result));
	if (result == NULL)
		return NULL;
	result->native = EVP_MD_CTX_new();
	result->algorithm = md;
	if (result->native == NULL || EVP_DigestInit_ex(result->native, md, NULL) != 1) {
		xp_digest_free(result);
		return NULL;
	}
	return result;
}

xp_digest_t xp_hmac_create(enum xp_digest_algorithm algorithm, const void *key, size_t key_len)
{
	const EVP_MD *md = digest_algorithm(algorithm);
	if (md == NULL || (key == NULL && key_len != 0))
		return NULL;
	xp_digest_t result = calloc(1, sizeof(*result));
	if (result == NULL)
		return NULL;
	result->algorithm = md;
	result->keyed = 1;
	result->native = EVP_MD_CTX_new();
	EVP_PKEY *secret = EVP_PKEY_new_raw_private_key_ex(NULL, "HMAC", NULL,
	    key ? key : (const unsigned char *)"", key_len);
	int ok = secret && result->native && EVP_DigestSignInit(result->native, NULL, md, NULL, secret) == 1;
	EVP_PKEY_free(secret);
	if (!ok) {
		xp_digest_free(result);
		return NULL;
	}
	return result;
}

int xp_digest_update(xp_digest_t context, const void *data, size_t len)
{
	if (context == NULL || (data == NULL && len != 0))
		return -1;
	int ok = context->keyed ? EVP_DigestSignUpdate(context->native, data, len)
	                        : EVP_DigestUpdate(context->native, data, len);
	return ok == 1 ? 0 : -1;
}

int xp_digest_final(xp_digest_t context, void *out, size_t *len)
{
	if (context == NULL || len == NULL)
		return -1;
	size_t required = (size_t)EVP_MD_get_size(context->algorithm);
	if (out == NULL) {
		*len = required;
		return 0;
	}
	if (*len < required) {
		*len = required;
		return -1;
	}
	if (context->keyed)
		return EVP_DigestSignFinal(context->native, out, len) == 1 ? 0 : -1;
	unsigned int actual = 0;
	if (EVP_DigestFinal_ex(context->native, out, &actual) != 1)
		return -1;
	*len = actual;
	return 0;
}

void xp_digest_free(xp_digest_t context)
{
	if (context != NULL) {
		EVP_MD_CTX_free(context->native);
		free(context);
	}
}

int xp_digest(enum xp_digest_algorithm algorithm, const void *data, size_t len,
	          void *out, size_t *out_len)
{
	xp_digest_t context = xp_digest_create(algorithm);
	if (context == NULL)
		return -1;
	int status = xp_digest_update(context, data, len);
	if (status == 0)
		status = xp_digest_final(context, out, out_len);
	xp_digest_free(context);
	return status;
}
