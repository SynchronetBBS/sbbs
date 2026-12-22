#ifndef _JS_CRYPTCON_H_
#define _JS_CRYPTCON_H_

#include "xp_key.h"

/* Copy Synchronet byte strings without silently narrowing UTF-16 characters. */
bool js_CopyKeyBytes(JSContext *cx, jsval value, char **out, size_t *len, bool binary);
xp_key_t js_GetSigningKey(JSContext *cx, JSObject *obj);
const xp_key_spec *js_SigningKeySpec(const char *name);
/* Takes ownership of key, including on failure. */
JSBool js_ReturnSigningKey(JSContext *cx, jsval *arglist, xp_key_t key);

#endif
