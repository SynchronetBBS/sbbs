#ifndef DSSH_BASE64_H
#define DSSH_BASE64_H

#include "deucessh-crypto.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Both pointers are valid. The caller checked that the padded encoded
 * length fits int and that out also has room for the terminating NUL. */
DSSH_PRIVATE int dssh_base64_encode_inner(const uint8_t *in, size_t len,
    char *out, size_t encoded_len);

#ifdef __cplusplus
}
#endif
#endif
