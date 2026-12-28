// JavaScript encryption, digest and signing contexts.

#include "sbbs_api.h"
#include "jsdocreg.h"

#ifdef BUILD_JSDOCS
static const char js_cryptcon_desc[] = "Class used for encryption/decryption";
static const char js_cryptcon_desc_ctor[] = "To create a new CryptContext object: `var c = new CryptContext(`*`algorithm`*`)`\\\n"
	                           "where *algorithm* is a property of CryptContext.ALGO";
#endif
#include "js_request.h"
#include "js_cryptcon.h"
#include "base64.h"
#include "xp_ca.h"
#include "xp_sign.h"
#include "xp_cipher.h"
#include "xp_digest.h"
#include "xp_ca_file.h"


// Values retained for scripts which persist the numeric algorithm or mode.
enum { ALGO_AES = 8, ALGO_SHA2 = 205, ALGO_HMAC_SHA2 = 303 };
enum { MODE_ECB = 1, MODE_CBC = 2, MODE_CFB = 3 };

extern JSClass js_cryptcon_class;
struct js_cryptcon_private_data {
	struct js_aes_context *aes;
	int algorithm;
	xp_digest_algorithm digest_type;
	xp_digest_t digest;
	size_t key_len;
	size_t result_len;
	char result[64];
};

static constexpr size_t max_rsa_bytes = 1024;

struct signing_scheme {
	const char *name;
	const char *curve_name;
	xp_key_spec spec;
	xp_sign_algorithm signature;
};

static const signing_scheme signing_schemes[] = {
	{"RS256", NULL, {XP_KEY_RSA, 2048, XP_KEY_CURVE_NONE}, XP_SIGN_RSA_PKCS1_SHA256},
	{"ES256", "P-256", {XP_KEY_ECDSA, 0, XP_KEY_CURVE_P256}, XP_SIGN_ECDSA_SHA256},
	{"ES384", "P-384", {XP_KEY_ECDSA, 0, XP_KEY_CURVE_P384}, XP_SIGN_ECDSA_SHA384},
	{"ES512", "P-521", {XP_KEY_ECDSA, 0, XP_KEY_CURVE_P521}, XP_SIGN_ECDSA_SHA512},
};

const xp_key_spec *js_SigningKeySpec(const char *name)
{
	for (const auto &scheme : signing_schemes)
		if (strcmp(scheme.name, name) == 0)
			return &scheme.spec;
	return NULL;
}

static const signing_scheme *key_scheme(xp_key_t key, unsigned *bits = nullptr)
{
	xp_key_info info;
	if (xp_key_get_info(key, &info) == XP_CRYPTO_OK) {
		if (bits)
			*bits = info.spec.bits;
		for (const auto &scheme : signing_schemes)
			if (info.spec.algorithm == scheme.spec.algorithm && info.spec.curve == scheme.spec.curve)
				return &scheme;
	}
	return NULL;
}

static JSBool define_string(JSContext *cx, JSObject *obj, const char *name, const char *value)
{
	JSString *str = JS_NewStringCopyZ(cx, value);
	return str && JS_DefineProperty(cx, obj, name, STRING_TO_JSVAL(str), NULL, NULL,
	    JSPROP_ENUMERATE | JSPROP_READONLY | JSPROP_PERMANENT);
}

static JSBool
define_jwk_component(JSContext *cx, JSObject *obj, const char *name, const char *bytes, size_t len)
{
	char encoded[4 * ((max_rsa_bytes + 2) / 3) + 1];
	ssize_t count = b64_encode(encoded, sizeof(encoded), bytes, len);
	if (count < 0)
		return JS_FALSE;
	for (ssize_t i = 0; i < count; i++) {
		if (encoded[i] == '+') encoded[i] = '-';
		else if (encoded[i] == '/') encoded[i] = '_';
		else if (encoded[i] == '=') {
			count = i;
			break;
		}
	}
	JSString *value = JS_NewStringCopyN(cx, encoded, count);
	return value && JS_DefineProperty(cx, obj, name, STRING_TO_JSVAL(value),
	    NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);
}

static JSBool
define_public_key(JSContext *cx, JSObject *parent, xp_key_t key, const signing_scheme *scheme)
{
	char first[max_rsa_bytes], second[max_rsa_bytes];
	size_t first_len = sizeof(first), second_len = sizeof(second);
	bool rsa = scheme->spec.algorithm == XP_KEY_RSA;
	int status = rsa ? xp_key_get_rsa_public(key, first, &first_len, second, &second_len)
	                 : xp_key_get_ec_public(key, first, &first_len, second, &second_len);
	if (status != XP_CRYPTO_OK) {
		JS_ReportError(cx, "Reading public key: %s", xp_crypto_status_string(status));
		return JS_FALSE;
	}
	JSObject *obj = JS_DefineObject(cx, parent, "jwk", NULL, NULL,
	    JSPROP_ENUMERATE | JSPROP_READONLY | JSPROP_PERMANENT);
	if (!obj)
		return JS_FALSE;
	/* ACME thumbprints serialize the JWK members in lexical order. */
	if (rsa) {
		if (!define_jwk_component(cx, obj, "e", second, second_len)
		    || !define_string(cx, obj, "kty", "RSA")
		    || !define_jwk_component(cx, obj, "n", first, first_len))
			return JS_FALSE;
	} else {
		if (!define_string(cx, obj, "crv", scheme->curve_name) || !define_string(cx, obj, "kty", "EC"))
			return JS_FALSE;
		if (!define_jwk_component(cx, obj, "x", first, first_len) || !define_jwk_component(cx, obj, "y", second, second_len))
			return JS_FALSE;
	}
	return JS_DeepFreezeObject(cx, obj);
}

static void
finalize_signing_key(JSContext *cx, JSObject *obj)
{
	xp_key_release(static_cast<xp_key_t>(JS_GetPrivate(cx, obj)));
}

static JSClass signing_key_class = {
	"SigningKey", JSCLASS_HAS_PRIVATE,
	JS_PropertyStub, JS_PropertyStub, JS_PropertyStub, JS_StrictPropertyStub,
	JS_EnumerateStub, JS_ResolveStub, JS_ConvertStub, finalize_signing_key
};

bool js_CopyKeyBytes(JSContext *cx, jsval value, char **out, size_t *len, bool binary)
{
	if (!JSVAL_IS_STRING(value))
		return false;
	const jschar *chars = JS_GetStringCharsAndLength(cx, JSVAL_TO_STRING(value), len);
	if (!chars)
		return false;
	for (size_t i = 0; i < *len; ++i)
		if (chars[i] > 255 || (!binary && !chars[i]))
			return false;
	*out = static_cast<char *>(malloc(*len + 1));
	if (!*out) {
		JS_ReportOutOfMemory(cx);
		return false;
	}
	for (size_t i = 0; i < *len; ++i)
		(*out)[i] = static_cast<char>(chars[i]);
	(*out)[*len] = 0;
	return true;
}

xp_key_t js_GetSigningKey(JSContext *cx, JSObject *obj)
{
	return obj ? static_cast<xp_key_t>(JS_GetInstancePrivate(cx, obj, &signing_key_class, NULL)) : NULL;
}

static JSBool
js_sign(JSContext *cx, uintN argc, jsval *arglist)
{
	xp_key_t key = js_GetSigningKey(cx, JS_THIS_OBJECT(cx, arglist));
	const signing_scheme *scheme = key ? key_scheme(key) : NULL;
	if (!scheme) {
		JS_ReportError(cx, "sign() requires a supported signing key");
		return JS_FALSE;
	}
	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;
	xp_signature_encoding encoding = scheme->curve_name ? XP_SIGNATURE_ENCODING_P1363 : XP_SIGNATURE_ENCODING_STANDARD;
	char *data = NULL;
	size_t len;
	JSVALUE_TO_MSTRING(cx, JS_ARGV(cx, arglist)[0], data, &len);
	HANDLE_PENDING(cx, data);
	if (data == NULL)
		return JS_FALSE;
	jsrefcount rc = JS_SUSPENDREQUEST(cx);
	size_t sig_len = 0;
	int status = xp_sign(key, scheme->signature, encoding, data, len, NULL, &sig_len);
	char *sig = status == XP_CRYPTO_OK ? static_cast<char *>(malloc(sig_len)) : NULL;
	if (status == XP_CRYPTO_OK)
		status = sig ? xp_sign(key, scheme->signature, encoding, data, len, sig, &sig_len) : XP_CRYPTO_ERR;
	free(data);
	JS_RESUMEREQUEST(cx, rc);
	if (status != XP_CRYPTO_OK) {
		free(sig);
		JS_ReportError(cx, "Signing: %s", xp_crypto_status_string(status));
		return JS_FALSE;
	}
	JSString *str = JS_NewStringCopyN(cx, sig, sig_len);
	free(sig);
	if (!str)
		return JS_FALSE;
	JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(str));
	return JS_TRUE;
}

/* The first DNS name is also the subject common name. Copy all script data
 * before releasing the JS request to sign and encode the request. */
static JSBool
js_create_csr(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *args = JS_ARGV(cx, arglist);
	xp_key_t key = js_GetSigningKey(cx, JS_THIS_OBJECT(cx, arglist));
	JSObject *domains = argc && JSVAL_IS_OBJECT(args[0]) ? JSVAL_TO_OBJECT(args[0]) : NULL;
	jsuint count;
	if (!key || !domains || !JS_IsArrayObject(cx, domains) || !JS_GetArrayLength(cx, domains, &count)
	    || !count || argc > 3 || (argc > 1 && !JSVAL_IS_STRING(args[1]))
	    || (argc > 2 && !JSVAL_IS_BOOLEAN(args[2]))) {
		JS_ReportError(cx, "create_csr requires DNS names [, organization [, PEM boolean]]");
		return JS_FALSE;
	}
	char **names = static_cast<char **>(calloc(count, sizeof(*names)));
	if (!names) {
		JS_ReportOutOfMemory(cx);
		return JS_FALSE;
	}
	int status = XP_CRYPTO_OK;
	for (jsuint i = 0; i < count; ++i) {
		jsval name;
		size_t n = 0;
		if (!JS_GetElement(cx, domains, i, &name) || !js_CopyKeyBytes(cx, name, &names[i], &n, false) || !n) {
			status = XP_CRYPTO_ERR_INVALID;
			break;
		}
	}
	char *organization = NULL;
	if (status == XP_CRYPTO_OK && argc > 1) {
		size_t n = 0;
		if (!js_CopyKeyBytes(cx, args[1], &organization, &n, false))
			status = XP_CRYPTO_ERR_INVALID;
	}
	xp_ca_encoding encoding = argc > 2 && JSVAL_TO_BOOLEAN(args[2]) ? XP_CA_ENCODING_PEM : XP_CA_ENCODING_DER;
	xp_ca_identity identity{};
	identity.common_name = names[0];
	identity.dns_names = names;
	identity.dns_name_count = count;
	identity.organization = organization && *organization ? organization : NULL;
	xp_ca_csr_t csr = NULL;
	size_t n = 0;
	jsrefcount rc = JS_SUSPENDREQUEST(cx);
	if (status == XP_CRYPTO_OK)
		status = xp_ca_csr_create_with_identity(&csr, key, &identity);
	if (status == XP_CRYPTO_OK)
		status = xp_ca_csr_export(csr, encoding, NULL, &n);
	char *data = status == XP_CRYPTO_OK ? static_cast<char *>(malloc(n)) : NULL;
	if (status == XP_CRYPTO_OK)
		status = data ? xp_ca_csr_export(csr, encoding, data, &n) : XP_CRYPTO_ERR;
	xp_ca_csr_free(csr);
	JS_RESUMEREQUEST(cx, rc);
	for (jsuint i = 0; i < count; ++i)
		free(names[i]);
	free(names);
	free(organization);
	if (status != XP_CRYPTO_OK) {
		free(data);
		if (!JS_IsExceptionPending(cx))
			JS_ReportError(cx, "Creating certificate request: %s", xp_crypto_status_string(status));
		return JS_FALSE;
	}
	JSString *str = JS_NewStringCopyN(cx, data, n);
	free(data);
	if (!str)
		return JS_FALSE;
	JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(str));
	return JS_TRUE;
}

JSBool
js_ReturnSigningKey(JSContext *cx, jsval *arglist, xp_key_t key)
{
	JSObject *obj = JS_NewObject(cx, &signing_key_class, NULL, NULL);
	if (!obj || !JS_SetPrivate(cx, obj, key)) {
		xp_key_release(key);
		return JS_FALSE;
	}
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(obj));
	unsigned bits;
	const signing_scheme *scheme = key_scheme(key, &bits);
	if (!scheme) {
		JS_ReportError(cx, "Unsupported signing key");
		return JS_FALSE;
	}
	return JS_DefineProperty(cx, obj, "bits", INT_TO_JSVAL(bits), NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY | JSPROP_PERMANENT)
	    && define_string(cx, obj, "alg", scheme->name)
	    && define_public_key(cx, obj, key, scheme)
	    && JS_DefineFunction(cx, obj, "sign", js_sign, 1, 0)
	    && JS_DefineFunction(cx, obj, "create_csr", js_create_csr, 1, 0);
}

static JSBool
can_set_hmac_key(JSContext *cx, js_cryptcon_private_data *p)
{
	if (p->algorithm != ALGO_HMAC_SHA2 || p->digest || p->result_len) {
		JS_ReportError(cx, "A key can only be set on a new HMAC context");
		return JS_FALSE;
	}
	return JS_TRUE;
}

static JSBool
set_hmac_key(JSContext *cx, js_cryptcon_private_data *p, const void *key, size_t len)
{
	p->digest = xp_hmac_create(p->digest_type, key, len);
	if (!p->digest) {
		JS_ReportError(cx, "Unable to initialize HMAC");
		return JS_FALSE;
	}
	p->key_len = len;
	return JS_TRUE;
}

static JSBool
update_digest(JSContext *cx, js_cryptcon_private_data *p, const void *bytes, size_t len)
{
	if (p->result_len) {
		if (len == 0)
			return JS_TRUE;
		JS_ReportError(cx, "Digest is already finalized");
		return JS_FALSE;
	}
	if (!p->digest && p->algorithm == ALGO_SHA2)
		p->digest = xp_digest_create(p->digest_type);
	if (!p->digest) {
		JS_ReportError(cx, p->algorithm == ALGO_HMAC_SHA2 ? "HMAC requires a key" : "Unable to initialize SHA-2");
		return JS_FALSE;
	}
	if (len) {
		if (xp_digest_update(p->digest, bytes, len) == 0)
			return JS_TRUE;
	} else {
		size_t size = sizeof(p->result);
		if (xp_digest_final(p->digest, p->result, &size) == 0) {
			p->result_len = size;
			xp_digest_free(p->digest);
			p->digest = NULL;
			return JS_TRUE;
		}
	}
	JS_ReportError(cx, "Digest operation failed");
	return JS_FALSE;
}

struct aes_mode {
	int js_value;
	xp_cipher_mode native;
	const char *name;
};

static const aes_mode aes_modes[] = {
	{MODE_CBC, XP_CIPHER_MODE_CBC, "CBC"},
	{MODE_CFB, XP_CIPHER_MODE_CFB, "CFB"},
	{MODE_ECB, XP_CIPHER_MODE_ECB, "ECB"},
};

struct js_aes_context {
	const aes_mode *mode;
	uint8_t key[32], iv[16];
	size_t key_len;
	bool keyed, have_iv;
	xp_cipher_t cipher;
	xp_cipher_direction direction;
};

static bool aes_key_size(size_t len)
{
	return len == 16 || len == 24 || len == 32;
}

static JSBool aes_start(JSContext *cx, js_aes_context *aes, xp_cipher_direction direction)
{
	if (!aes->keyed) {
		JS_ReportError(cx, "AES requires a key");
		return JS_FALSE;
	}
	if (aes->cipher && aes->direction == direction)
		return JS_TRUE;
	if (aes->cipher && aes->mode->native != XP_CIPHER_MODE_ECB) {
		JS_ReportError(cx, "Set the IV before changing AES direction");
		return JS_FALSE;
	}
	xp_cipher_config config{};
	config.algorithm = XP_CIPHER_AES;
	config.mode = aes->mode->native;
	config.direction = direction;
	config.key = aes->key;
	config.key_len = aes->key_len;
	if (aes->mode->native != XP_CIPHER_MODE_ECB) {
		if (!aes->have_iv) {
			if (direction == XP_CIPHER_DECRYPT) {
				JS_ReportError(cx, "AES decryption requires an IV");
				return JS_FALSE;
			}
			if (xp_crypto_random(aes->iv, sizeof(aes->iv)) != XP_CRYPTO_OK) {
				JS_ReportError(cx, "Unable to generate AES IV");
				return JS_FALSE;
			}
			aes->have_iv = true;
		}
		config.iv = aes->iv;
		config.iv_len = sizeof(aes->iv);
	}
	xp_cipher_t cipher = nullptr;
	int status = xp_cipher_create(&cipher, &config);
	if (status != XP_CRYPTO_OK) {
		JS_ReportError(cx, "Initializing AES: %s", xp_crypto_status_string(status));
		return JS_FALSE;
	}
	xp_cipher_free(aes->cipher);
	aes->cipher = cipher;
	aes->direction = direction;
	return JS_TRUE;
}

static JSString *aes_transform(JSContext *cx, js_aes_context *aes, xp_cipher_direction direction,
    const char *input, size_t len)
{
	if ((aes->mode->native != XP_CIPHER_MODE_CFB && len % 16 != 0) || len > INT_MAX - 16) {
		JS_ReportError(cx, "Invalid input length for this AES mode");
		return nullptr;
	}
	if (!aes_start(cx, aes, direction))
		return nullptr;
	size_t capacity = len + 16;
	char *out = static_cast<char *>(malloc(capacity));
	if (!out) {
		JS_ReportOutOfMemory(cx);
		return nullptr;
	}
	int status = xp_cipher_update(aes->cipher, input, len, out, &capacity);
	JSString *str = nullptr;
	if (status == XP_CRYPTO_OK && capacity == len)
		str = JS_NewStringCopyN(cx, out, len);
	else
		JS_ReportError(cx, "AES operation failed: %s", xp_cipher_errstr(aes->cipher));
	xp_ca_scrub_memory(out, len + 16);
	free(out);
	return str;
}

// Destructor

static void
js_finalize_cryptcon(JSContext *cx, JSObject *obj)
{
	struct js_cryptcon_private_data* p;

	if ((p = (struct js_cryptcon_private_data *)JS_GetPrivate(cx, obj)) == NULL)
		return;

	xp_digest_free(p->digest);
	if (p->aes) {
		xp_cipher_free(p->aes->cipher);
		xp_ca_scrub_memory(p->aes, sizeof(*p->aes));
		free(p->aes);
	}
	free(p);

	JS_SetPrivate(cx, obj, NULL);
}

// Methods

static js_cryptcon_private_data *context(JSContext *cx, jsval *arglist)
{
	JSObject *obj = JS_THIS_OBJECT(cx, arglist);
	auto *p = obj ? static_cast<js_cryptcon_private_data *>(JS_GetInstancePrivate(cx, obj, &js_cryptcon_class, NULL)) : NULL;
	if (!p && !JS_IsExceptionPending(cx))
		JS_ReportError(cx, "A CryptContext is required");
	return p;
}

static JSBool
js_generate_key(JSContext *cx, uintN argc, jsval *arglist)
{
	auto *p = context(cx, arglist);
	if (!p)
		return JS_FALSE;
	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	if (p->aes) {
		auto *aes = p->aes;
		if (aes->keyed || xp_crypto_random(aes->key, aes->key_len) != XP_CRYPTO_OK) {
			JS_ReportError(cx, "Cannot generate AES key");
			return JS_FALSE;
		}
		aes->keyed = true;
		return JS_TRUE;
	}
	if (!can_set_hmac_key(cx, p))
		return JS_FALSE;
	unsigned char key[64];
	size_t len = xp_digest_size(p->digest_type);
	if (len == 0 || len > sizeof(key) || xp_crypto_random(key, len) != XP_CRYPTO_OK) {
		xp_ca_scrub_memory(key, sizeof(key));
		JS_ReportError(cx, "Unable to generate HMAC key");
		return JS_FALSE;
	}
	JSBool ok = set_hmac_key(cx, p, key, len);
	xp_ca_scrub_memory(key, sizeof(key));
	return ok;
}

static JSBool
js_set_key(JSContext *cx, uintN argc, jsval *arglist)
{
	auto *p = context(cx, arglist);
	if (!p)
		return JS_FALSE;
	char *key = NULL;
	size_t len = 0;
	if (argc != 1 || !js_CopyKeyBytes(cx, JS_ARGV(cx, arglist)[0], &key, &len, true)) {
		if (!JS_IsExceptionPending(cx))
			JS_ReportError(cx, "Expected a key byte string");
		return JS_FALSE;
	}
	JSBool ok = JS_TRUE;
	if (p->aes) {
		if (p->aes->keyed || !aes_key_size(len)) {
			JS_ReportError(cx, "A new AES context requires a 16, 24 or 32 byte key");
			ok = JS_FALSE;
		} else {
			memcpy(p->aes->key, key, len);
			p->aes->key_len = len;
			p->aes->keyed = true;
		}
	} else
		ok = can_set_hmac_key(cx, p) && set_hmac_key(cx, p, key, len);
	xp_ca_scrub_memory(key, len);
	free(key);
	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	return ok;
}

static JSBool
js_transform(JSContext *cx, uintN argc, jsval *arglist, bool encrypt)
{
	auto *p = context(cx, arglist);
	if (!p)
		return JS_FALSE;
	if (!encrypt && !p->aes) {
		JS_ReportError(cx, "A digest cannot decrypt data");
		return JS_FALSE;
	}
	jsval *args = JS_ARGV(cx, arglist);
	char *data = NULL;
	size_t len = 0;
	if (argc != 1 || !js_CopyKeyBytes(cx, args[0], &data, &len, true)) {
		if (!JS_IsExceptionPending(cx))
			JS_ReportError(cx, "Expected a byte string");
		return JS_FALSE;
	}
	JSString *result = NULL;
	if (p->aes)
		result = aes_transform(cx, p->aes, encrypt ? XP_CIPHER_ENCRYPT : XP_CIPHER_DECRYPT, data, len);
	else if (update_digest(cx, p, data, len))
		result = JSVAL_TO_STRING(args[0]);
	xp_ca_scrub_memory(data, len);
	free(data);
	if (!result)
		return JS_FALSE;
	JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(result));
	return JS_TRUE;
}

static JSBool
js_encrypt(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_transform(cx, argc, arglist, TRUE);
}

static JSBool
js_decrypt(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_transform(cx, argc, arglist, FALSE);
}

// Properties

enum {
	CRYPTCON_PROP_ALGO
	, CRYPTCON_PROP_BLOCKSIZE
	, CRYPTCON_PROP_HASHVALUE
	, CRYPTCON_PROP_IV
	, CRYPTCON_PROP_IVSIZE
	, CRYPTCON_PROP_KEYSIZE
	, CRYPTCON_PROP_MODE
	, CRYPTCON_PROP_NAME_ALGO
	, CRYPTCON_PROP_NAME_MODE
};


static JSBool set_aes_property(JSContext *cx, js_aes_context *aes, int property, jsval value)
{
	if (property == CRYPTCON_PROP_IV) {
		char *iv = nullptr;
		size_t len;
		if (!js_CopyKeyBytes(cx, value, &iv, &len, true)) {
			if (!JS_IsExceptionPending(cx))
				JS_ReportError(cx, "Expected an IV byte string");
			return JS_FALSE;
		}
		if (aes->mode->native == XP_CIPHER_MODE_ECB || len != sizeof(aes->iv)) {
			free(iv);
			JS_ReportError(cx, "AES CBC and CFB require a 16 byte IV");
			return JS_FALSE;
		}
		memcpy(aes->iv, iv, len);
		free(iv);
		xp_cipher_free(aes->cipher);
		aes->cipher = nullptr;
		aes->have_iv = true;
		return JS_TRUE;
	}
	int32 n;
	if ((property == CRYPTCON_PROP_MODE || property == CRYPTCON_PROP_KEYSIZE)
	    && !JS_ValueToInt32(cx, value, &n))
		return JS_FALSE;
	if (property == CRYPTCON_PROP_KEYSIZE && !aes->keyed && aes_key_size(n)) {
		aes->key_len = n;
		return JS_TRUE;
	}
	if (property == CRYPTCON_PROP_MODE && !aes->cipher) {
		for (const auto& mode : aes_modes) {
			if (mode.js_value == n) {
				aes->mode = &mode;
				if (mode.native == XP_CIPHER_MODE_ECB)
					aes->have_iv = false;
				return JS_TRUE;
			}
		}
	}
	JS_ReportError(cx, "Invalid AES property or value");
	return JS_FALSE;
}

static JSBool get_aes_property(JSContext *cx, const js_aes_context *aes, int property, jsval *vp)
{
	*vp = JSVAL_VOID;
	switch (property) {
		case CRYPTCON_PROP_ALGO: *vp = INT_TO_JSVAL(ALGO_AES); break;
		case CRYPTCON_PROP_MODE: *vp = INT_TO_JSVAL(aes->mode->js_value); break;
		case CRYPTCON_PROP_KEYSIZE: *vp = INT_TO_JSVAL(aes->key_len); break;
		case CRYPTCON_PROP_BLOCKSIZE: *vp = INT_TO_JSVAL(aes->mode->native == XP_CIPHER_MODE_CFB ? 1 : 16); break;
		case CRYPTCON_PROP_IVSIZE:
			if (aes->mode->native != XP_CIPHER_MODE_ECB)
				*vp = INT_TO_JSVAL(sizeof(aes->iv));
			break;
		case CRYPTCON_PROP_IV:
			if (aes->have_iv) {
				JSString *str = JS_NewStringCopyN(cx, reinterpret_cast<const char *>(aes->iv), sizeof(aes->iv));
				if (!str) return JS_FALSE;
				*vp = STRING_TO_JSVAL(str);
			}
			break;
		case CRYPTCON_PROP_NAME_MODE:
		case CRYPTCON_PROP_NAME_ALGO: {
			const char *name = property == CRYPTCON_PROP_NAME_MODE ? aes->mode->name : "AES";
			JSString *str = JS_NewStringCopyZ(cx, name);
			if (!str) return JS_FALSE;
			*vp = STRING_TO_JSVAL(str);
			break;
		}
	}
	return JS_TRUE;
}

static JSBool
js_cryptcon_set(JSContext *cx, JSObject *obj, jsid id, JSBool strict, jsval *vp)
{
	if (!JSID_IS_INT(id))
		return JS_TRUE;
	auto *p = static_cast<js_cryptcon_private_data *>(JS_GetInstancePrivate(cx, obj, &js_cryptcon_class, NULL));
	if (!p)
		return JS_TRUE;
	int tiny = JSID_TO_INT(id);
	if (p->aes)
		return set_aes_property(cx, p->aes, tiny, *vp);
	if (tiny == CRYPTCON_PROP_BLOCKSIZE && !p->digest && !p->result_len && JSVAL_IS_INT(*vp)) {
		switch (JSVAL_TO_INT(*vp)) {
			case 32: p->digest_type = XP_DIGEST_SHA256; return JS_TRUE;
			case 48: p->digest_type = XP_DIGEST_SHA384; return JS_TRUE;
			case 64: p->digest_type = XP_DIGEST_SHA512; return JS_TRUE;
		}
	}
	JS_ReportError(cx, "Set blocksize to 32, 48 or 64 before starting the digest");
	return JS_FALSE;
}

static JSBool
js_cryptcon_get(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	if (!JSID_IS_INT(id))
		return JS_TRUE;
	auto *p = static_cast<js_cryptcon_private_data *>(JS_GetInstancePrivate(cx, obj, &js_cryptcon_class, NULL));
	if (!p)
		return JS_TRUE;
	int tiny = JSID_TO_INT(id);

	if (p->aes)
		return get_aes_property(cx, p->aes, tiny, vp);
	*vp = JSVAL_VOID;
	switch (tiny) {
		case CRYPTCON_PROP_ALGO:
			*vp = INT_TO_JSVAL(p->algorithm);
			break;
		case CRYPTCON_PROP_BLOCKSIZE:
			*vp = INT_TO_JSVAL(xp_digest_size(p->digest_type));
			break;
		case CRYPTCON_PROP_KEYSIZE:
			if (p->algorithm == ALGO_HMAC_SHA2)
				return JS_NewNumberValue(cx, p->key_len, vp);
			break;
		case CRYPTCON_PROP_HASHVALUE: {
			if (p->algorithm == ALGO_HMAC_SHA2 && !p->digest && !p->result_len)
				break;
			if (!update_digest(cx, p, NULL, 0))
				return JS_FALSE;
			JSString *str = JS_NewStringCopyN(cx, p->result, p->result_len);
			if (!str)
				return JS_FALSE;
			*vp = STRING_TO_JSVAL(str);
			break;
		}
	}
	return JS_TRUE;
}

static jsSyncPropertySpec js_cryptcon_properties[] = {
/*	name				,tinyid						,flags,				ver	*/
	{"algo", CRYPTCON_PROP_ALGO, JSPROP_ENUMERATE, 316
		, JSDOCSTR("Algorithm constant (CryptContext.ALGO.XXX)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{"blocksize", CRYPTCON_PROP_BLOCKSIZE, JSPROP_ENUMERATE, 316
		, JSDOCSTR("Cipher block size in bytes") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{"hashvalue", CRYPTCON_PROP_HASHVALUE, JSPROP_ENUMERATE, 316
		, JSDOCSTR("Final SHA-2 digest or HMAC bytes") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{"iv", CRYPTCON_PROP_IV, JSPROP_ENUMERATE, 316
		, JSDOCSTR("Cipher IV") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{"ivsize", CRYPTCON_PROP_IVSIZE, JSPROP_ENUMERATE, 316
		, JSDOCSTR("Cipher IV size in bytes") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{"keysize", CRYPTCON_PROP_KEYSIZE, JSPROP_ENUMERATE, 316
		, JSDOCSTR("Key size in bytes") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{"mode", CRYPTCON_PROP_MODE, JSPROP_ENUMERATE, 316
		, JSDOCSTR("Mode constant (CryptContext.MODE.XXX)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{"algo_name", CRYPTCON_PROP_NAME_ALGO, JSPROP_ENUMERATE, 316
		, JSDOCSTR("Algorithm name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{"mode_name", CRYPTCON_PROP_NAME_MODE, JSPROP_ENUMERATE, 316
		, JSDOCSTR("Mode name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{0}
};

static jsSyncMethodSpec   js_cryptcon_functions[] = {
	{"generate_key",    js_generate_key,    0,  JSTYPE_VOID,    ""
	 , JSDOCSTR("Generate a new key for the context.")
	 , 316},
	{"set_key",         js_set_key,         1,  JSTYPE_VOID,    "string key_str"
	 , JSDOCSTR("Set the key for the context directly.")
	 , 316},
	{"encrypt",         js_encrypt,         1,  JSTYPE_STRING,  "string plaintext"
	 , JSDOCSTR("Encrypt the string and return as a new string.")
	 , 316},
	{"decrypt",         js_decrypt,         1,  JSTYPE_STRING,  "string ciphertext"
	 , JSDOCSTR("Decrypt the string and return as a new string.")
	 , 316},
	{0}
};

static JSBool js_cryptcon_resolve(JSContext *cx, JSObject *obj, jsid id)
{
	char*  name = NULL;
	JSBool ret;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval)) {
			JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(idval), name, NULL);
			HANDLE_PENDING(cx, name);
		}
	}

	ret = js_SyncResolve(cx, obj, name, js_cryptcon_properties, js_cryptcon_functions, NULL, 0);
	if (name)
		free(name);
	return ret;
}

static JSBool js_cryptcon_enumerate(JSContext *cx, JSObject *obj)
{
	return js_cryptcon_resolve(cx, obj, JSID_VOID);
}

JSClass js_cryptcon_class = {
	"CryptContext"          /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_cryptcon_get        /* getProperty	*/
	, js_cryptcon_set        /* setProperty	*/
	, js_cryptcon_enumerate  /* enumerate	*/
	, js_cryptcon_resolve    /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, js_finalize_cryptcon       /* finalize		*/
};

// Constructor

static JSBool
js_cryptcon_constructor(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *                       obj;
	jsval *                          argv = JS_ARGV(cx, arglist);
	struct js_cryptcon_private_data *p;
	int                              algo;

	obj = JS_NewObject(cx, &js_cryptcon_class, NULL, NULL);
	if (!obj)
		return JS_FALSE;
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(obj));
	if (argc != 1) {
		JS_ReportError(cx, "Incorrect number of arguments to CryptContext constructor.  Got %d, expected 1.", argc);
		return JS_FALSE;
	}
	if (!JSVAL_IS_INT(argv[0])) {
		JS_ReportError(cx, "Expected a CryptContext.ALGO constant");
		return JS_FALSE;
	}
	algo = JSVAL_TO_INT(argv[0]);

	if ((p = static_cast<js_cryptcon_private_data *>(calloc(1, sizeof(*p)))) == NULL) {
		JS_ReportOutOfMemory(cx);
		return JS_FALSE;
	}

	if (!JS_SetPrivate(cx, obj, p)) {
		free(p);
		return JS_FALSE;
	}
	if (algo == ALGO_AES) {
		if (!xp_cipher_supported(XP_CIPHER_AES, XP_CIPHER_MODE_CBC, XP_CIPHER_ENCRYPT)) {
			JS_ReportError(cx, "AES provider is unavailable");
			return JS_FALSE;
		}
		p->aes = static_cast<js_aes_context *>(calloc(1, sizeof(js_aes_context)));
		if (!p->aes) {
			JS_ReportOutOfMemory(cx);
			return JS_FALSE;
		}
		p->aes->mode = &aes_modes[0];
		p->aes->key_len = 16;
		return JS_TRUE;
	}
	if (algo == ALGO_SHA2 || algo == ALGO_HMAC_SHA2) {
		p->algorithm = algo;
		p->digest_type = XP_DIGEST_SHA256;
		if (!xp_digest_size(p->digest_type)) {
			JS_ReportError(cx, "SHA-2 provider is unavailable");
			return JS_FALSE;
		}
		return JS_TRUE;
	}
	JS_ReportError(cx, "Unsupported CryptContext algorithm");
	return JS_FALSE;
}

static jsConstIntSpec algorithms[] = {
	{"AES", ALGO_AES}, {"SHA2", ALGO_SHA2}, {"HMAC-SHA2", ALGO_HMAC_SHA2}, {0}
};
static jsConstIntSpec modes[] = {
	{"ECB", MODE_ECB}, {"CBC", MODE_CBC}, {"CFB", MODE_CFB}, {0}
};

JSObject* js_CreateCryptContextClass(JSContext* cx, JSObject* parent)
{
	JSObject *proto = JS_InitClass(cx, parent, NULL, &js_cryptcon_class,
	    js_cryptcon_constructor, 1, NULL, NULL, NULL, NULL);
	JSObject *constructor = proto ? JS_GetConstructor(cx, proto) : NULL;
	if (!constructor)
		return NULL;
	const unsigned flags = JSPROP_ENUMERATE | JSPROP_READONLY | JSPROP_PERMANENT;
	JSObject *algo = JS_DefineObject(cx, constructor, "ALGO", NULL, NULL, flags);
	JSObject *mode = JS_DefineObject(cx, constructor, "MODE", NULL, NULL, flags);
	if (!algo || !mode || !js_SyncResolve(cx, algo, NULL, NULL, NULL, algorithms, flags)
	    || !js_SyncResolve(cx, mode, NULL, NULL, NULL, modes, flags)
	    || !JS_DeepFreezeObject(cx, algo) || !JS_DeepFreezeObject(cx, mode))
		return NULL;
	return proto;
}

#ifdef BUILD_JSDOCS
void js_register_cryptcon_docs(jsdoc_registry_t *reg)
{
	jsdoc_object_t obj = {"CryptContext", js_cryptcon_desc, 31601, js_cryptcon_properties,
	    js_cryptcon_functions, NULL, js_cryptcon_desc_ctor};
	obj.kind = JSDOC_KIND_CLASS;
	jsdoc_registry_add(reg, &obj);
	jsdoc_object_t algo = {"CryptContext.ALGO", "Supported algorithms", 31800, NULL, NULL, algorithms};
	jsdoc_registry_add(reg, &algo);
	jsdoc_object_t mode = {"CryptContext.MODE", "AES modes", 31800, NULL, NULL, modes};
	jsdoc_registry_add(reg, &mode);
}
#endif
