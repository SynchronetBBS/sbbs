#include "xp_tls_internal.h"

#ifdef _MSC_VER
/* MSVC leaves this defined even with /experimental:c11atomics enabled. */
#undef __STDC_NO_ATOMICS__
#endif
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "xp_ca.h"
#include "xp_key_internal.h"

struct xp_tls_server_credentials {
	atomic_size_t references;
	unsigned char *chain_pem;
	size_t chain_pem_len;
	xp_key_t key;
};

int
xp_tls_client_identity_validate(const struct xp_tls_client_identity *identity)
{
	if (identity == NULL || identity->certificate_chain_pem == NULL
	    || identity->certificate_chain_pem_len == 0
	    || identity->private_key == NULL)
		return XP_CRYPTO_ERR_INVALID;
	struct xp_key_info key_info;
	int status = xp_key_get_info(identity->private_key, &key_info);
	if (status != XP_CRYPTO_OK)
		return status;
	if (!key_info.has_private)
		return XP_CRYPTO_ERR_POLICY;
	xp_ca_cert_t *chain = NULL;
	size_t count = 0;
	status = xp_ca_cert_chain_import_pem(&chain, &count,
		identity->certificate_chain_pem, identity->certificate_chain_pem_len);
	xp_key_t public_key = NULL;
	unsigned char certificate_fingerprint[32];
	unsigned char key_fingerprint[32];
	size_t certificate_fingerprint_len = sizeof(certificate_fingerprint);
	size_t key_fingerprint_len = sizeof(key_fingerprint);
	if (status == XP_CRYPTO_OK && count == 0)
		status = XP_CRYPTO_ERR_FORMAT;
	if (status == XP_CRYPTO_OK)
		status = xp_ca_cert_get_public_key(&public_key, chain[0]);
	if (status == XP_CRYPTO_OK)
		status = xp_key_fingerprint_sha256(public_key,
			certificate_fingerprint, &certificate_fingerprint_len);
	if (status == XP_CRYPTO_OK)
		status = xp_key_fingerprint_sha256(identity->private_key,
			key_fingerprint, &key_fingerprint_len);
	if (status == XP_CRYPTO_OK
	    && (certificate_fingerprint_len != sizeof(certificate_fingerprint)
	        || key_fingerprint_len != sizeof(key_fingerprint)
	        || memcmp(certificate_fingerprint, key_fingerprint,
	                  sizeof(key_fingerprint)) != 0))
		status = XP_CRYPTO_ERR_CONFLICT;
	xp_key_release(public_key);
	xp_ca_cert_chain_free(chain, count);
	memset(certificate_fingerprint, 0, sizeof(certificate_fingerprint));
	memset(key_fingerprint, 0, sizeof(key_fingerprint));
	return status;
}

static int
read_file(const char *path, unsigned char **out, size_t *len)
{
	*out = NULL; *len = 0;
	FILE *file = fopen(path, "rb");
	if (file == NULL) return XP_CRYPTO_ERR_IO;
	if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return XP_CRYPTO_ERR_IO; }
	long size = ftell(file);
	if (size <= 0 || fseek(file, 0, SEEK_SET) != 0) { fclose(file); return XP_CRYPTO_ERR_FORMAT; }
	unsigned char *data = malloc((size_t)size);
	if (data == NULL) { fclose(file); return XP_CRYPTO_ERR; }
	if (fread(data, 1, (size_t)size, file) != (size_t)size) {
		free(data); fclose(file); return XP_CRYPTO_ERR_IO;
	}
	fclose(file); *out = data; *len = (size_t)size; return XP_CRYPTO_OK;
}

int
xp_tls_server_credentials_load(xp_tls_server_credentials_t *out,
	const struct xp_tls_server_credentials_config *config)
{
	if (out == NULL) return XP_CRYPTO_ERR_INVALID;
	*out = NULL;
	if (config == NULL || config->certificate_chain_file == NULL
	    || config->private_key == NULL) return XP_CRYPTO_ERR_INVALID;
	if (strcmp(xp_crypto_provider_name(), "none") == 0)
		return XP_CRYPTO_ERR_DISABLED;
	unsigned char *pem = NULL;
	size_t pem_len = 0;
	int status = read_file(config->certificate_chain_file, &pem, &pem_len);
	xp_ca_cert_t *chain = NULL;
	size_t count = 0;
	if (status == XP_CRYPTO_OK)
		status = xp_ca_cert_chain_import_pem(&chain, &count, pem, pem_len);
	free(pem);
	if (status == XP_CRYPTO_OK)
		status = xp_tls_server_credentials_create(out, chain, count, config->private_key);
	xp_ca_cert_chain_free(chain, count);
	return status;
}

int
xp_tls_server_credentials_create(xp_tls_server_credentials_t *out,
    const xp_ca_cert_t *chain, size_t count, xp_key_t key)
{
	if (out == NULL)
		return XP_CRYPTO_ERR_INVALID;
	*out = NULL;
	if (chain == NULL || count == 0 || key == NULL)
		return XP_CRYPTO_ERR_INVALID;
	struct xp_key_info info;
	int status = xp_key_get_info(key, &info);
	if (status != XP_CRYPTO_OK)
		return status;
	if (!info.has_private)
		return XP_CRYPTO_ERR_POLICY;
	time_t from = 0, to = 0, now = time(NULL);
	if (xp_ca_cert_get_validity(chain[0], &from, &to) != XP_CRYPTO_OK
	    || now < from || now > to) status = XP_CRYPTO_ERR_POLICY;
	if (status == XP_CRYPTO_OK)
		status = xp_ca_cert_tls_server_usable(chain[0]);
	for (size_t i = 1; status == XP_CRYPTO_OK && i < count; ++i)
		status = chain[i] ? xp_ca_cert_check_issuer(chain[i - 1], chain[i]) : XP_CRYPTO_ERR_INVALID;
	if (status == XP_CRYPTO_OK && count > 1) {
		/* A configured presentation chain normally omits the self-signed
		 * root. Check the supplied path up to its last issuer. */
		struct xp_ca_validation_policy policy = {.validation_time = now, .allow_partial_chain = true};
		status = xp_ca_cert_validate(chain[0],
			count > 2 ? chain + 1 : NULL, count > 2 ? count - 2 : 0,
			chain[count - 1], NULL, 0, &policy);
	}
	xp_key_t public_key = NULL;
	unsigned char first[32], second[32]; size_t first_len = 32, second_len = 32;
	if (status == XP_CRYPTO_OK)
		status = xp_ca_cert_get_public_key(&public_key, chain[0]);
	if (status == XP_CRYPTO_OK)
		status = xp_key_fingerprint_sha256(public_key, first, &first_len);
	if (status == XP_CRYPTO_OK)
		status = xp_key_fingerprint_sha256(key, second, &second_len);
	if (status == XP_CRYPTO_OK && memcmp(first, second, 32) != 0)
		status = XP_CRYPTO_ERR_CONFLICT;
	xp_key_release(public_key);
	if (status != XP_CRYPTO_OK)
		return status;
	size_t len = 0;
	status = xp_ca_cert_chain_export_pem(chain, count, NULL, &len);
	if (status != XP_CRYPTO_OK)
		return status;
	xp_tls_server_credentials_t value = calloc(1, sizeof(*value));
	if (value == NULL)
		return XP_CRYPTO_ERR;
	value->chain_pem = malloc(len);
	if (value->chain_pem == NULL) {
		free(value);
		return XP_CRYPTO_ERR;
	}
	status = xp_ca_cert_chain_export_pem(chain, count, value->chain_pem, &len);
	if (status != XP_CRYPTO_OK) {
		free(value->chain_pem);
		free(value);
		return status;
	}
	atomic_init(&value->references, 1);
	value->chain_pem_len = len;
	value->key = key;
	xp_key_retain(value->key);
	*out = value;
	return XP_CRYPTO_OK;
}

int xp_tls_credentials_client_identity(xp_tls_server_credentials_t value,
    struct xp_tls_client_identity *identity)
{
	if (value == NULL || identity == NULL)
		return XP_CRYPTO_ERR_INVALID;
	identity->certificate_chain_pem = value->chain_pem;
	identity->certificate_chain_pem_len = value->chain_pem_len;
	identity->private_key = value->key;
	return XP_CRYPTO_OK;
}

void xp_tls_server_credentials_retain(xp_tls_server_credentials_t value)
{
	if (value != NULL) atomic_fetch_add_explicit(&value->references, 1, memory_order_relaxed);
}
void xp_tls_server_credentials_release(xp_tls_server_credentials_t value)
{
	if (value != NULL && atomic_fetch_sub_explicit(&value->references, 1,
	    memory_order_acq_rel) == 1) {
		xp_key_release(value->key); free(value->chain_pem); free(value);
	}
}
const void *xp_tls_credentials_chain_pem(
	xp_tls_server_credentials_t value, size_t *length)
{
	if (length != NULL)
		*length = value == NULL ? 0 : value->chain_pem_len;
	return value == NULL ? NULL : value->chain_pem;
}
xp_key_t xp_tls_credentials_key(xp_tls_server_credentials_t value)
{
	return value == NULL ? NULL : value->key;
}

xp_tls_t
xp_tls_server_open(SOCKET socket, xp_tls_server_credentials_t credentials,
	const struct xp_tls_server_config *config)
{
	return xp_tls_server_open_ex(socket, credentials, config, NULL);
}

xp_tls_t
xp_tls_server_open_ex(SOCKET socket, xp_tls_server_credentials_t credentials,
	const struct xp_tls_server_config *config, int *status)
{
	size_t chain_pem_length = 0;
	const void *chain_pem = xp_tls_credentials_chain_pem(
		credentials, &chain_pem_length);
	int failure = XP_TLS_ERR;
	xp_tls_t session = xp_tls_provider_server_open(socket, chain_pem, chain_pem_length,
		xp_tls_credentials_key(credentials), config, &failure);
	if (status != NULL)
		*status = session != NULL ? XP_TLS_OK : failure;
	return session;
}
