#ifndef _XP_TLS_INTERNAL_H
#define _XP_TLS_INTERNAL_H

#include "xp_tls.h"
#include "xp_ca.h"

#include <stdarg.h>
#include <errno.h>

#if defined(__cplusplus)
extern "C" {
#endif

bool xp_tls_resolve_policy(struct xp_tls_policy *out, bool server,
	const struct xp_tls_policy *policy, enum xp_tls_version minimum,
	enum xp_tls_version maximum, enum xp_tls_version psk_version);

const void *xp_tls_credentials_chain_pem(
	xp_tls_server_credentials_t credentials, size_t *length);
xp_key_t xp_tls_credentials_key(xp_tls_server_credentials_t credentials);
xp_tls_t xp_tls_provider_server_open(
	SOCKET socket, const void *chain_pem, size_t chain_pem_length,
	xp_key_t private_key, const struct xp_tls_server_config *config, int *failure);

static inline bool xp_tls_socket_closed(int error)
{
#ifndef _WIN32
	if (error == EPIPE)
		return true;
#endif
	return error == ECONNRESET || error == ECONNABORTED;
}

int xp_ca_cert_tls_server_usable(xp_ca_cert_t certificate);
int xp_tls_client_identity_validate(
	const struct xp_tls_client_identity *identity);

static inline bool xp_tls_leaf_checks_valid(const struct xp_tls_client_config *cfg,
    bool have_psk)
{
	if (!cfg->leaf_checks)
		return true;
	return cfg->server_auth == XP_TLS_SERVER_AUTH_NONE && !have_psk
	    && !(cfg->leaf_checks & ~(XP_TLS_CHECK_NAME | XP_TLS_CHECK_VALIDITY | XP_TLS_CHECK_SERVER_USAGE))
	    && (!(cfg->leaf_checks & XP_TLS_CHECK_NAME) || (cfg->server_name && cfg->server_name[0]));
}

struct xp_tls_logger {
	xp_tls_log_cb callback;
	void *arg;
	enum xp_tls_log_level level;
	const char *backend;
};

void xp_tls_log_emit(const struct xp_tls_logger *logger,
	enum xp_tls_log_level level, enum xp_tls_log_source source,
	int error_code, unsigned long native_code, bool fatal,
	const char *message);
void xp_tls_log_emitf(const struct xp_tls_logger *logger,
	enum xp_tls_log_level level, enum xp_tls_log_source source,
	int error_code, unsigned long native_code, bool fatal,
	const char *format, ...);

#if defined(__cplusplus)
}
#endif

#endif
