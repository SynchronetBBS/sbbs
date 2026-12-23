#ifndef SBBS_SSH_LEGACY_H
#define SBBS_SSH_LEGACY_H

#include "../xptls/xp_key.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Process-wide setup, before the first DeuceSSH session. */
int ssh_legacy_register(void);
int ssh_legacy_set_host_key(xp_key_t key);

#ifdef __cplusplus
}
#endif
#endif
