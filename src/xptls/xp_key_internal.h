#ifndef _XP_KEY_INTERNAL_H
#define _XP_KEY_INTERNAL_H

#include "xp_ca.h"

#if defined(__cplusplus)
extern "C" {
#endif

void xp_key_set_storage_metadata(
	xp_key_t key, enum xp_key_store_kind storage, bool exportable);
int xp_key_set_reference(xp_key_t key, const void *reference, size_t len);
void *xp_key_native_private(xp_key_t key);
/* Takes ownership of a provider-native private key. */
xp_key_t xp_key_wrap_native_private(
	void *native, enum xp_key_store_kind storage, bool exportable);

/* Recover the private part of a legacy RSA (p, q) or EC (scalar) key.
 * Verify it against the stored public key before returning it. */
int xp_key_recover_private(xp_key_t *out, xp_key_t public_key,
    const unsigned char *first, size_t first_len,
    const unsigned char *second, size_t second_len);

/* Check the subject/issuer names and certificate signature together. */
int xp_ca_cert_check_issuer(xp_ca_cert_t certificate, xp_ca_cert_t issuer);

/* Move the leaf and its unique issuers out of a certificate bag. Unrelated
 * certificates remain owned by the caller, including on error. */
int xp_ca_take_chain(xp_ca_cert_t *certs, size_t total, size_t leaf,
    xp_ca_cert_t **out, size_t *count);

int xp_key_provider_store_query(
	const struct xp_key_store_config *store, const struct xp_key_spec *spec,
	struct xp_key_store_capabilities *capabilities);
int xp_key_provider_generate_stored(
	xp_key_t *out, void *locator, size_t *locator_len,
	const struct xp_key_store_config *store, const struct xp_key_spec *spec);
int xp_key_provider_import_stored(
	xp_key_t *out, void *locator, size_t *locator_len,
	const struct xp_key_store_config *store, xp_key_t source);
int xp_key_provider_open_stored(
	xp_key_t *out, const struct xp_key_store_config *store,
	const void *locator, size_t locator_len);
int xp_key_provider_destroy_stored(
	const struct xp_key_store_config *store,
	const void *locator, size_t locator_len,
	const void *expected_fingerprint, size_t fingerprint_len);

#if defined(__cplusplus)
}
#endif

#endif
