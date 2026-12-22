#ifndef SBBS_TLS_CREDENTIALS_CACHE_H
#define SBBS_TLS_CREDENTIALS_CACHE_H

#include "scfgdefs.h"
#include "dllexport.h"

#ifdef __cplusplus
extern "C" {
#endif

DLLEXPORT void sbbs_invalidate_tls_credentials(const scfg_t *cfg);
DLLEXPORT void sbbs_watch_tls_recycle_file(const scfg_t *cfg);

#ifdef __cplusplus
}
#endif
#endif
