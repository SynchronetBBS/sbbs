#ifndef SBBS_TERMINAL_SSH_H
#define SBBS_TERMINAL_SSH_H

#include "scfgdefs.h"
#include "sockwrap.h"
#include "../ssh/deucessh.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Configure the listener before accepting SSH. Return the RSA modulus size in bits, or zero on failure. */
unsigned terminal_ssh_configure(scfg_t *cfg);
typedef struct terminal_ssh_transport *terminal_ssh_transport_t;
terminal_ssh_transport_t terminal_ssh_create(SOCKET socket, unsigned timeout_seconds, bool allow_bare_lf);
dssh_session terminal_ssh_session(terminal_ssh_transport_t transport);
const char *terminal_ssh_strerror(terminal_ssh_transport_t transport, int status);
void terminal_ssh_set_deadline(terminal_ssh_transport_t transport, uint64_t deadline);
bool terminal_ssh_timed_out(terminal_ssh_transport_t transport, uint64_t deadline);
void terminal_ssh_free(terminal_ssh_transport_t transport);

#ifdef __cplusplus
}
#endif
#endif
