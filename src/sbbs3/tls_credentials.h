#ifndef SBBS_TLS_CREDENTIALS_H
#define SBBS_TLS_CREDENTIALS_H

#include "tls_credentials_cache.h"
#include "xp_tls.h"
#include "dllexport.h" /* Restore the Synchronet DLL attributes after xp_tls.h. */

#ifdef __cplusplus
extern "C" {
#endif

/* Load the server identity from ctrl/tls.keys, importing legacy credentials.
 * Generate a self-signed identity only if no identity exists and configured. */
DLLEXPORT int sbbs_load_tls_credentials(xp_tls_server_credentials_t *out,
    scfg_t *cfg);

/* On failure, preserve the identity already in service. */
DLLEXPORT int sbbs_refresh_tls_credentials(xp_tls_server_credentials_t *current, scfg_t *cfg);

/* Return a retained reference. Retry after a delay when the first load fails
 * or a writer is busy. A recycle or a new keyset stamp triggers an immediate reload. */
DLLEXPORT int sbbs_acquire_tls_credentials(xp_tls_server_credentials_t *out, scfg_t *cfg);

/* TLSErrorLevel limits peer-related messages. Local setup failures need
 * operator attention regardless of the configured cap. */
static inline int sbbs_tls_open_log_level(enum xp_tls_open_failure failure, int cap)
{
	switch (failure) {
		case XP_TLS_OPEN_LOCAL:
			return LOG_ERR;
		case XP_TLS_OPEN_CLOSED:
			return LOG_DEBUG;
		case XP_TLS_OPEN_HTTP_REQUEST:
		case XP_TLS_OPEN_NO_KEY_SHARE:
			return MAX(LOG_INFO, cap);
		default:
			return MAX(LOG_WARNING, cap);
	}
}

/* Attempt startup import/generation. Handshakes acquire their own reference. */
static inline int sbbs_preload_tls_credentials(scfg_t *cfg)
{
	xp_tls_server_credentials_t credentials = NULL;
	int status = sbbs_acquire_tls_credentials(&credentials, cfg);
	xp_tls_server_credentials_release(credentials);
	return status;
}

#ifdef __cplusplus
}
#endif
#endif
