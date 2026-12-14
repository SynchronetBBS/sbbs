#ifndef XP_PKCS15_H
#define XP_PKCS15_H

#include "xp_ca.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Identify the legacy container before attempting migration. */
bool xp_pkcs15_recognized(const void* data, size_t len);

/* Visit the label of every software private key. Refuse unsupported object
 * groups so a file containing other types of secrets cannot be retired. */
typedef int (*xp_pkcs15_label_cb)(const char* label, void* context);
typedef int (*xp_pkcs15_public_cb)(bool certificate, const unsigned char fingerprint[32], void *context);
int xp_pkcs15_visit(const void *data, size_t len, xp_pkcs15_label_cb visit,
    xp_pkcs15_public_cb check, void *context);

/* Read a named legacy identity in memory. The caller owns the recovered key
 * and leaf-first chain. Bare SSH and ACME keys return a zero-length chain. */
DLLEXPORT int xp_pkcs15_import_identity(const void* data, size_t len, const char* label, const void* password,
    size_t password_len, xp_key_t* key, xp_ca_cert_t** chain, size_t* count);

#ifdef __cplusplus
}
#endif
#endif
