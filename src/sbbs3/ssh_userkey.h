#ifndef SBBS_SSH_USERKEY_H
#define SBBS_SSH_USERKEY_H

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Match an SSH wire-format public key against a user's authorized keys file. */
bool ssh_userkey_authorized(FILE *keys, const uint8_t *blob, size_t len);

#ifdef __cplusplus
}
#endif
#endif
