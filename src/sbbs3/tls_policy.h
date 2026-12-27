#ifndef SBBS_TLS_POLICY_H
#define SBBS_TLS_POLICY_H

#include "scfgdefs.h"
#include "xp_tls.h"
#include "dllexport.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Snapshot the xptls defaults plus sockopts.ini at handshake time. For a
 * client, host is the destination name or literal address used to connect.
 * Servers pass NULL. No state is shared between connections. */
DLLEXPORT bool sbbs_get_tls_policy(const scfg_t *cfg, bool server, const char *host,
    struct xp_tls_policy *policy, char *error, size_t errlen);

/* Internal field mapping shared by the INI reader and JS Socket properties.
 * Boolean fields start at POLICY_EMS. The last field is server-only. */
enum sbbs_tls_policy_field {
	POLICY_MIN, POLICY_MAX, POLICY_CHAIN, POLICY_EMS, POLICY_MIDDLEBOX,
	POLICY_SERVER_PREFERENCE, POLICY_COUNT
};
extern const char *const sbbs_tls_policy_names[POLICY_COUNT];
int sbbs_tls_policy_field_index(const char *name, bool server);
bool sbbs_tls_set_policy_field(struct xp_tls_policy *policy, int field, int value);

#ifdef __cplusplus
}
#endif
#endif
