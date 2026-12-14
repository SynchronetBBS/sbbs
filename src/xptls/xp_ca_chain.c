#include <stdlib.h>
#include <string.h>

#include "xp_key_internal.h"

int
xp_ca_take_chain(xp_ca_cert_t *certs, size_t total, size_t leaf, xp_ca_cert_t **out, size_t *count)
{
	*out = NULL;
	*count = 0;
	if (leaf >= total)
		return XP_CRYPTO_ERR_INVALID;
	xp_ca_cert_t* chain = calloc(total, sizeof(*chain));
	if (!chain)
		return XP_CRYPTO_ERR;
	size_t used = 0, index = leaf;
	for (;;) {
		xp_ca_cert_t current = certs[index];
		chain[used++] = current;
		certs[index] = NULL;
		if (xp_ca_cert_check_issuer(current, current) == XP_CRYPTO_OK)
			break;
		size_t issuer = SIZE_MAX;
		for (size_t i = 0; i < total; i++) {
			if (certs[i]
			    && xp_ca_cert_check_issuer(current, certs[i]) == XP_CRYPTO_OK) {
				if (issuer != SIZE_MAX) {
					xp_ca_cert_chain_free(chain, used);
					return XP_CRYPTO_ERR_CONFLICT;
				}
				issuer = i;
			}
		}
		if (issuer == SIZE_MAX)
			break; /* Servers commonly omit the root. */
		index = issuer;
	}
	*out = chain;
	*count = used;
	return XP_CRYPTO_OK;
}

int
xp_ca_cert_chain_import_for_key(xp_ca_cert_t **out, size_t *count,
    xp_key_t key, const void *data, size_t len)
{
	if (!out || !count)
		return XP_CRYPTO_ERR_INVALID;
	*out = NULL;
	*count = 0;
	if (!key || !data || !len)
		return XP_CRYPTO_ERR_INVALID;
	const unsigned char *bytes = data;
	enum xp_ca_encoding format;
	if (bytes[0] == 0x30) {
		int status = xp_ca_cert_bundle_import(out, count, XP_CA_ENCODING_DER, data, len);
		if (status != XP_CRYPTO_ERR_FORMAT)
			return status;
		format = XP_CA_ENCODING_PKCS7_DER;
	} else {
		while (len && *bytes && strchr(" \r\n\t", *bytes)) {
			++bytes;
			--len;
		}
		static const char header[] = "-----BEGIN PKCS7-----";
		if (len < sizeof(header) - 1 || memcmp(bytes, header, sizeof(header) - 1))
			return xp_ca_cert_chain_import_pem(out, count, bytes, len);
		format = XP_CA_ENCODING_PKCS7_PEM;
	}
	xp_ca_cert_t *bag = NULL;
	size_t total = 0;
	int status = xp_ca_cert_bundle_import(&bag, &total, format, bytes, len);
	unsigned char expected[32];
	size_t size = sizeof(expected);
	if (status == XP_CRYPTO_OK)
		status = xp_key_fingerprint_sha256(key, expected, &size);
	size_t leaf = SIZE_MAX;
	for (size_t i = 0; status == XP_CRYPTO_OK && i < total; ++i) {
		xp_key_t public_key = NULL;
		unsigned char actual[32];
		size_t actual_len = sizeof(actual);
		status = xp_ca_cert_get_public_key(&public_key, bag[i]);
		if (status == XP_CRYPTO_OK)
			status = xp_key_fingerprint_sha256(public_key, actual, &actual_len);
		xp_key_release(public_key);
		if (status == XP_CRYPTO_OK && actual_len == size && !memcmp(actual, expected, size)) {
			if (leaf != SIZE_MAX)
				status = XP_CRYPTO_ERR_CONFLICT;
			leaf = i;
		}
	}
	if (status == XP_CRYPTO_OK)
		status = leaf == SIZE_MAX ? XP_CRYPTO_ERR_VERIFY : xp_ca_take_chain(bag, total, leaf, out, count);
	xp_ca_cert_chain_free(bag, total);
	if (status == XP_CRYPTO_OK && *count != total) {
		xp_ca_cert_chain_free(*out, *count);
		*out = NULL;
		*count = 0;
		return XP_CRYPTO_ERR_CONFLICT;
	}
	return status;
}
