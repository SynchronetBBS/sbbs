/* RFC 4253 compatibility modules for Synchronet's SSH listener only.
 * DeuceSSH freezes registration at first session creation. ssh_node.cpp
 * controls what each session offers, including after a server recycle. */
#include "ssh_legacy.h"

#ifndef WITHOUT_DEUCESSH
#include <stdlib.h>
#include <string.h>

#include "../xptls/xp_digest.h"
#include "../xptls/xp_sign.h"
#include "deucessh-kex.h"
#include "deucessh-mac.h"

/* Reuse the bundled static library's fixed-group exchange and RSA wire
 * encoder. These private interfaces are not part of the shared library ABI. */
#include "kex/dh-gex-groups.h"
#include "kex/dh-gex-sha256-ops.h"
#include "key_algo/key-rsa-cache.h"

#define SHA1_BYTES 20
static const char kex_name[] = "diffie-hellman-group14-sha1";
static const char key_name[] = "ssh-rsa";
static const char mac_name[] = "hmac-sha1";

static int group14_init(bool client, void *config, void **state)
{
	static const struct dssh_dh_fixed_group group = {rfc3526_grp14_p, 256, "SHA-1", SHA1_BYTES};
	(void)config;
	return dssh_dh_fixed_init(client, state, &group);
}

static int group14_exchange(const struct dssh_kex_context *ctx, struct dssh_kex_result *out)
{
	return dhgex_handler_impl(ctx, out, &dssh_dhgex_backend);
}

struct legacy_rsa {
	xp_key_t key;
	uint8_t *blob;
	size_t length;
};

static struct legacy_rsa host;

static void rsa_cleanup(dssh_key_algo_ctx *ctx)
{
	struct legacy_rsa *rsa = (struct legacy_rsa *)ctx;
	if (rsa != NULL) {
		xp_key_release(rsa->key);
		free(rsa->blob);
		memset(rsa, 0, sizeof(*rsa));
	}
}

/* The caller holds the same host-key lock used for both RSA-SHA2 loads. */
int ssh_legacy_set_host_key(xp_key_t key)
{
	size_t nlen, elen;
	if (xp_key_get_rsa_public(key, NULL, &nlen, NULL, &elen) != XP_CRYPTO_OK
	    || nlen == 0 || elen == 0 || nlen > SIZE_MAX - elen)
		return DSSH_ERROR_INVALID;
	uint8_t *n = malloc(nlen + elen);
	if (n == NULL)
		return DSSH_ERROR_ALLOC;
	uint8_t *e = n + nlen;
	if (xp_key_get_rsa_public(key, n, &nlen, e, &elen) != XP_CRYPTO_OK) {
		free(n);
		return DSSH_ERROR_INIT;
	}
	struct dssh_rsa_cache_number exponent = {elen, (e[0] & 0x80) != 0};
	struct dssh_rsa_cache_number modulus = {nlen, (n[0] & 0x80) != 0};
	struct dssh_rsa_cache_layout layout;
	int ret = dssh_rsa_cache_size_native(exponent, modulus, &layout);
	if (ret < 0) {
		free(n);
		return ret;
	}
	uint8_t *blob = malloc(layout.length);
	if (blob == NULL) {
		free(n);
		return DSSH_ERROR_ALLOC;
	}
	uint8_t *ep, *np;
	ret = dssh_rsa_cache_prefix(blob, &layout, &ep, &np);
	if (ret < 0) {
		free(blob);
		free(n);
		return ret;
	}
	memcpy(ep, e, elen);
	memcpy(np, n, nlen);
	free(n);
	xp_key_retain(key);
	rsa_cleanup((dssh_key_algo_ctx *)&host);
	host.key = key;
	host.blob = blob;
	host.length = layout.length;
	return 0;
}

static int rsa_available(dssh_key_algo_ctx *ctx)
{
	return ctx != NULL && ((struct legacy_rsa *)ctx)->key != NULL;
}

static int rsa_public(const uint8_t **out, size_t *len, dssh_key_algo_ctx *ctx)
{
	struct legacy_rsa *rsa = (struct legacy_rsa *)ctx;
	if (!rsa_available(ctx))
		return DSSH_ERROR_INIT;
	*out = rsa->blob;
	*len = rsa->length;
	return 0;
}

static int rsa_sign(struct dssh_bytes_result *out, const uint8_t *data, size_t len, dssh_key_algo_ctx *ctx)
{
	struct legacy_rsa *rsa = (struct legacy_rsa *)ctx;
	const size_t prefix = 4 + sizeof(key_name) - 1 + 4;
	size_t size;
	if (!rsa_available(ctx) || xp_sign(rsa->key, XP_SIGN_RSA_PKCS1_SHA1,
	    XP_SIGNATURE_ENCODING_STANDARD, data, len, NULL, &size) != XP_CRYPTO_OK
	    || size == 0 || size > UINT32_MAX - prefix || size > SIZE_MAX - prefix)
		return DSSH_ERROR_INIT;
	size_t capacity = prefix + size;
	uint8_t *buf = malloc(capacity);
	if (buf == NULL)
		return DSSH_ERROR_ALLOC;
	size_t pos = 0;
	if (xp_sign(rsa->key, XP_SIGN_RSA_PKCS1_SHA1, XP_SIGNATURE_ENCODING_STANDARD,
	    data, len, buf + prefix, &size) != XP_CRYPTO_OK || size != capacity - prefix
	    || dssh_serialize_uint32(sizeof(key_name) - 1, buf, capacity, &pos) < 0) {
		free(buf);
		return DSSH_ERROR_INIT;
	}
	memcpy(buf + pos, key_name, sizeof(key_name) - 1);
	pos += sizeof(key_name) - 1;
	if (dssh_serialize_uint32((uint32_t)size, buf, capacity, &pos) < 0) {
		free(buf);
		return DSSH_ERROR_INIT;
	}
	out->bytes.data = buf;
	out->bytes.len = capacity;
	out->lease.owner = buf;
	out->lease.release = free;
	return 0;
}

static int hmac_init(const uint8_t *key, dssh_mac_ctx **out)
{
	uint8_t *copy = malloc(SHA1_BYTES);
	if (copy == NULL)
		return DSSH_ERROR_ALLOC;
	memcpy(copy, key, SHA1_BYTES);
	*out = (dssh_mac_ctx *)copy;
	return 0;
}

static int hmac_generate(const uint8_t *buf, size_t len, uint8_t *out, dssh_mac_ctx *ctx)
{
	xp_digest_t mac = xp_hmac_create(XP_DIGEST_SHA1, ctx, SHA1_BYTES);
	size_t size = SHA1_BYTES;
	bool ok = mac != NULL && xp_digest_update(mac, buf, len) == 0
	    && xp_digest_final(mac, out, &size) == 0 && size == SHA1_BYTES;
	xp_digest_free(mac);
	return ok ? 0 : DSSH_ERROR_INIT;
}

static void hmac_cleanup(dssh_mac_ctx *ctx)
{
	if (ctx != NULL) {
		dssh_cleanse(ctx, SHA1_BYTES);
		free(ctx);
	}
}

int ssh_legacy_register(void)
{
	dssh_kex kex = calloc(1, sizeof(*kex) + sizeof(kex_name));
	if (kex == NULL)
		return DSSH_ERROR_ALLOC;
	memcpy(kex->name, kex_name, sizeof(kex_name));
	kex->init = group14_init;
	kex->handler = group14_exchange;
	kex->cleanup = dhgex_cleanup;
	kex->flags = DSSH_KEX_FLAG_NEEDS_SIGNATURE_CAPABLE;
	kex->hash_name = "SHA-1";
	int ret = dssh_transport_register_kex(kex);
	if (ret < 0) {
		free(kex);
		return ret;
	}

	dssh_key_algo key = calloc(1, sizeof(*key) + sizeof(key_name));
	if (key == NULL)
		return DSSH_ERROR_ALLOC;
	memcpy(key->name, key_name, sizeof(key_name));
	key->flags = DSSH_KEY_ALGO_FLAG_SIGNATURE_CAPABLE;
	key->ctx = (dssh_key_algo_ctx *)&host;
	key->sign = rsa_sign;
	key->pubkey = rsa_public;
	key->haskey = rsa_available;
	key->cleanup = rsa_cleanup;
	/* No verifier. SHA-1 is never offered or accepted for user authentication. */
	ret = dssh_transport_register_key_algo(key);
	if (ret < 0) {
		free(key);
		return ret;
	}

	dssh_mac mac = calloc(1, sizeof(*mac) + sizeof(mac_name));
	if (mac == NULL)
		return DSSH_ERROR_ALLOC;
	memcpy(mac->name, mac_name, sizeof(mac_name));
	mac->init = hmac_init;
	mac->generate = hmac_generate;
	mac->cleanup = hmac_cleanup;
	mac->key_size = SHA1_BYTES;
	mac->digest_size = SHA1_BYTES;
	ret = dssh_transport_register_mac(mac);
	if (ret < 0)
		free(mac);
	return ret;
}
#endif
