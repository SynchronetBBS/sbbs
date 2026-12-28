// JavaScript access to xptls signing keys and certificate chains.

#include "sbbs_api.h"
#include "jsdocreg.h"
#include "js_request.h"
#include "js_cryptcon.h"
#include "keyset_migration.h"
#include "xp_ca_file.h"
#include "xp_tls.h"
#include <new>

struct keyset_password {
	char *bytes;
	size_t len;
};

static int
read_password(void *arg, void *out, size_t capacity, size_t *len)
{
	const auto *password = static_cast<const keyset_password *>(arg);
	*len = password->len;
	if (out != NULL) {
		if (capacity < *len)
			return XP_CRYPTO_ERR_BUFFER_TOO_SMALL;
		memcpy(out, password->bytes, *len);
	}
	return XP_CRYPTO_OK;
}

static int
open_signing_key(xp_key_t *key, xp_keyset_config config, const char *label,
    const char *scheme, const char *previous)
{
	const xp_key_spec *spec = scheme ? js_SigningKeySpec(scheme) : NULL;
	if (scheme && !spec)
		return XP_CRYPTO_ERR_INVALID;
	xp_keyset_t store = NULL;
	config.mode = scheme ? XP_KEYSET_READ_WRITE : XP_KEYSET_READ_ONLY;
	int status = sbbs_open_keyset(&store, &config, previous, NULL, NULL);
	if (status == XP_CRYPTO_ERR_NOT_FOUND && scheme) {
		config.mode = XP_KEYSET_CREATE;
		status = xp_keyset_open(&store, &config);
		if (status == XP_CRYPTO_ERR_CONFLICT) {
			config.mode = XP_KEYSET_READ_WRITE;
			status = xp_keyset_open(&store, &config);
		}
	}
	if (status != XP_CRYPTO_OK)
		return status;
	status = xp_keyset_get_private_key(key, store, label);
	if (status == XP_CRYPTO_ERR_NOT_FOUND && scheme) {
		status = xp_key_generate(key, spec);
		if (status == XP_CRYPTO_OK)
			status = xp_keyset_add_private_key(store, label, *key);
	}
	if (status == XP_CRYPTO_ERR_NOT_FOUND && !scheme)
		status = XP_CRYPTO_OK; /* A missing label in an existing store. */
	int closed = xp_keyset_close(store);
	return status == XP_CRYPTO_OK ? closed : status;
}

/* Keep copies owned by the native call while the JS request is suspended. */
struct keyset_argument {
	char *bytes = NULL;
	size_t len = 0;

	bool read(JSContext *cx, jsval value, bool binary = false)
	{
		return js_CopyKeyBytes(cx, value, &bytes, &len, binary) && len;
	}
	~keyset_argument() { free(bytes); }
};

struct secret_argument : keyset_argument {
	~secret_argument() { if (bytes) xp_ca_scrub_memory(bytes, len); }
};

struct identity_arguments {
	keyset_argument path, label;
	secret_argument password;
	keyset_password secret{};
	xp_keyset_config config{};

	bool read(JSContext *cx, jsval *args, bool sole_key_allowed)
	{
		if (!path.read(cx, args[0]) || (!(sole_key_allowed && JSVAL_IS_NULL(args[1]))
		    && !label.read(cx, args[1])) || !password.read(cx, args[2], true))
			return false;
		secret = {password.bytes, password.len};
		config.path = path.bytes;
		config.password = read_password;
		config.password_context = &secret;
		return true;
	}
};

static JSBool keyset_failure(JSContext *cx, const char *operation, int status, const char *path = NULL)
{
	if (JS_IsExceptionPending(cx))
		return JS_FALSE;
#ifndef _WIN32
	struct stat st;
	if (status == XP_CRYPTO_ERR_OWNERSHIP && path && stat(path, &st) == 0) {
		JS_ReportError(cx, "%s '%s': %s (uid %lu, gid %lu)", operation, path,
		    xp_crypto_status_string(status), (unsigned long)st.st_uid, (unsigned long)st.st_gid);
		return JS_FALSE;
	}
#endif
	if (path)
		JS_ReportError(cx, "%s '%s': %s", operation, path, xp_crypto_status_string(status));
	else
		JS_ReportError(cx, "%s: %s", operation, xp_crypto_status_string(status));
	return JS_FALSE;
}

static JSBool js_open_signing_key(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *args = JS_ARGV(cx, arglist);
	identity_arguments file;
	keyset_argument scheme, previous;
	if (argc < 3 || argc > 5 || !file.read(cx, args, false)
	    || (argc > 3 && !JSVAL_NULL_OR_VOID(args[3]) && !scheme.read(cx, args[3]))
	    || (argc > 4 && !JSVAL_NULL_OR_VOID(args[4]) && !previous.read(cx, args[4])))
		return keyset_failure(cx, "open_signing_key arguments", XP_CRYPTO_ERR_INVALID);
	xp_key_t key = NULL;
	jsrefcount rc = JS_SUSPENDREQUEST(cx);
	int status = open_signing_key(&key, file.config, file.label.bytes, scheme.bytes, previous.bytes);
	JS_RESUMEREQUEST(cx, rc);
	if (status != XP_CRYPTO_OK) {
		xp_key_release(key);
		return keyset_failure(cx, "Opening signing key", status, file.path.bytes);
	}
	if (key)
		return js_ReturnSigningKey(cx, arglist, key);
	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	return JS_TRUE;
}

enum { KEYOPT_NONE, KEYOPT_READONLY, KEYOPT_CREATE };

struct keyset_instance {
	xp_keyset_t set = NULL;
	keyset_password password{};

	~keyset_instance()
	{
		if (set)
			xp_keyset_close(set);
		xp_ca_scrub_memory(password.bytes, password.bytes ? password.len : 0);
		free(password.bytes);
	}
};

static void js_finalize_cryptkeyset(JSContext *cx, JSObject *obj)
{
	delete static_cast<keyset_instance *>(JS_GetPrivate(cx, obj));
}

static JSClass js_cryptkeyset_class = {
	"CryptKeyset", JSCLASS_HAS_PRIVATE,
	JS_PropertyStub, JS_PropertyStub, JS_PropertyStub, JS_StrictPropertyStub,
	JS_EnumerateStub, JS_ResolveStub, JS_ConvertStub, js_finalize_cryptkeyset
};

static keyset_instance *get_instance(JSContext *cx, jsval *arglist)
{
	JSObject *obj = JS_THIS_OBJECT(cx, arglist);
	auto *instance = obj ? static_cast<keyset_instance *>(
	    JS_GetInstancePrivate(cx, obj, &js_cryptkeyset_class, NULL)) : NULL;
	if (!instance && !JS_IsExceptionPending(cx))
		JS_ReportError(cx, "An open CryptKeyset is required");
	return instance;
}

static JSBool js_close(JSContext *cx, uintN argc, jsval *arglist)
{
	if (argc)
		return keyset_failure(cx, "close arguments", XP_CRYPTO_ERR_INVALID);
	auto *instance = get_instance(cx, arglist);
	if (!instance || !JS_SetPrivate(cx, JS_THIS_OBJECT(cx, arglist), NULL))
		return JS_FALSE;
	delete instance;
	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	return JS_TRUE;
}

static JSBool js_delete_key(JSContext *cx, uintN argc, jsval *arglist)
{
	keyset_argument label;
	auto *instance = get_instance(cx, arglist);
	if (!instance || argc != 1 || !label.read(cx, JS_ARGV(cx, arglist)[0]))
		return keyset_failure(cx, "delete_key arguments", XP_CRYPTO_ERR_INVALID);
	int status = xp_keyset_delete(instance->set, label.bytes, XP_KEYSET_PRIVATE_KEY | XP_KEYSET_CERTIFICATE_CHAIN);
	if (status != XP_CRYPTO_OK)
		return keyset_failure(cx, "Deleting key", status);
	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	return JS_TRUE;
}

static JSBool js_add_private_key(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *args = JS_ARGV(cx, arglist);
	keyset_argument label;
	auto *instance = get_instance(cx, arglist);
	if (!instance || argc != 2 || !label.read(cx, args[0]) || !JSVAL_IS_OBJECT(args[1]))
		return keyset_failure(cx, "add_private_key arguments", XP_CRYPTO_ERR_INVALID);
	xp_key_t key = js_GetSigningKey(cx, JSVAL_TO_OBJECT(args[1]));
	if (!key || !instance->password.len)
		return keyset_failure(cx, "Expected a signing key and a password-protected keyset", XP_CRYPTO_ERR_INVALID);
	int status = xp_keyset_add_private_key(instance->set, label.bytes, key);
	if (status != XP_CRYPTO_OK)
		return keyset_failure(cx, "Adding private key", status);
	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	return JS_TRUE;
}

static JSBool js_get_private_key(JSContext *cx, uintN argc, jsval *arglist)
{
	keyset_argument label;
	auto *instance = get_instance(cx, arglist);
	if (!instance || argc != 1 || !label.read(cx, JS_ARGV(cx, arglist)[0]))
		return keyset_failure(cx, "get_private_key arguments", XP_CRYPTO_ERR_INVALID);
	xp_key_t key = NULL;
	int status = xp_keyset_get_private_key(&key, instance->set, label.bytes);
	return status == XP_CRYPTO_OK ? js_ReturnSigningKey(cx, arglist, key)
	    : keyset_failure(cx, "Reading private key", status);
}

static jsSyncMethodSpec js_cryptkeyset_functions[] = {
	{"add_private_key", js_add_private_key, 2, JSTYPE_VOID, "string label, object signing_key",
	 JSDOCSTR("Store a signing key under a new label using the keyset password."), 322},
	{"get_private_key", js_get_private_key, 1, JSTYPE_OBJECT, "string label",
	 JSDOCSTR("Read the signing key under this label."), 322},
	{"delete_key", js_delete_key, 1, JSTYPE_VOID, "string label",
	 JSDOCSTR("Remove the private key and its certificate chain."), 316},
	{"close", js_close, 0, JSTYPE_VOID, "",
	 JSDOCSTR("Close the keyset and release its writer lock."), 316},
	{0}
};

static JSBool js_cryptkeyset_constructor(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *args = JS_ARGV(cx, arglist);
	keyset_argument path;
	if (argc < 1 || argc > 3 || !path.read(cx, args[0]) || (argc > 1 && !JSVAL_IS_INT(args[1])))
		return keyset_failure(cx, "CryptKeyset arguments", XP_CRYPTO_ERR_INVALID);
	const xp_keyset_mode modes[] = {XP_KEYSET_READ_WRITE, XP_KEYSET_READ_ONLY, XP_KEYSET_CREATE};
	int mode = argc > 1 ? JSVAL_TO_INT(args[1]) : KEYOPT_NONE;
	if (mode < KEYOPT_NONE || mode > KEYOPT_CREATE)
		return keyset_failure(cx, "Keyset access mode", XP_CRYPTO_ERR_INVALID);
	JSObject *obj = JS_NewObject(cx, &js_cryptkeyset_class, NULL, NULL);
	if (!obj)
		return JS_FALSE;
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(obj));
	auto *instance = new(std::nothrow) keyset_instance;
	if (!instance) {
		JS_ReportOutOfMemory(cx);
		return JS_FALSE;
	}
	if (argc > 2 && (!js_CopyKeyBytes(cx, args[2], &instance->password.bytes, &instance->password.len, true)
	    || !instance->password.len)) {
		delete instance;
		return keyset_failure(cx, "Keyset password", XP_CRYPTO_ERR_INVALID);
	}
	xp_keyset_config config{};
	config.path = path.bytes;
	config.mode = modes[mode];
	config.password = instance->password.len ? read_password : NULL;
	config.password_context = &instance->password;
	jsrefcount rc = JS_SUSPENDREQUEST(cx);
	int status = xp_keyset_open(&instance->set, &config);
	JS_RESUMEREQUEST(cx, rc);
	if (status != XP_CRYPTO_OK || !JS_SetPrivate(cx, obj, instance)) {
		delete instance;
		return status == XP_CRYPTO_OK ? JS_FALSE : keyset_failure(cx, "Opening keyset", status);
	}
	return js_SyncResolve(cx, obj, NULL, NULL, js_cryptkeyset_functions, NULL, 0);
}

static JSBool js_generate_signing_key(JSContext *cx, uintN argc, jsval *arglist)
{
	keyset_argument algorithm;
	const xp_key_spec *spec = NULL;
	if ((argc == 1 || argc == 2) && algorithm.read(cx, JS_ARGV(cx, arglist)[0]))
		spec = js_SigningKeySpec(algorithm.bytes);
	if (!spec)
		return keyset_failure(cx, "Signing algorithm", XP_CRYPTO_ERR_INVALID);
	xp_key_spec requested = *spec;
	if (argc == 2) {
		jsval bits = JS_ARGV(cx, arglist)[1];
		if (spec->algorithm != XP_KEY_RSA || !JSVAL_IS_INT(bits))
			return keyset_failure(cx, "Expected an RSA modulus size", XP_CRYPTO_ERR_INVALID);
		requested.bits = JSVAL_TO_INT(bits);
		if (requested.bits != 2048 && requested.bits != 3072 && requested.bits != 4096)
			return keyset_failure(cx, "RSA key size must be 2048, 3072 or 4096 bits", XP_CRYPTO_ERR_INVALID);
	}
	xp_key_t key = NULL;
	jsrefcount rc = JS_SUSPENDREQUEST(cx);
	int status = xp_key_generate(&key, &requested);
	JS_RESUMEREQUEST(cx, rc);
	if (status != XP_CRYPTO_OK)
		return keyset_failure(cx, "Generating signing key", status);
	return js_ReturnSigningKey(cx, arglist, key);
}

static JSBool js_import_signing_key(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *args = JS_ARGV(cx, arglist);
	secret_argument pem, pass;
	if (argc < 1 || argc > 2 || !pem.read(cx, args[0], true)
	    || (argc == 2 && !pass.read(cx, args[1], true)))
		return keyset_failure(cx, "import_signing_key arguments", XP_CRYPTO_ERR_INVALID);
	keyset_password secret{pass.bytes, pass.len};
	xp_key_t key = NULL;
	jsrefcount rc = JS_SUSPENDREQUEST(cx);
	int status = xp_key_import_private_pem(&key, pem.bytes, pem.len, pass.len ? read_password : NULL, &secret);
	JS_RESUMEREQUEST(cx, rc);
	return status == XP_CRYPTO_OK ? js_ReturnSigningKey(cx, arglist, key)
	    : keyset_failure(cx, "Importing PEM private key", status);
}

/* Export public metadata separately from the opaque signing key. A stored
 * pending CSR key has no certificate yet. */
static JSBool define_identity_chain(JSContext *cx, JSObject *obj, xp_ca_cert_t *chain, size_t count)
{
	size_t pem_len = 0, der_len = 0;
	time_t from, to;
	int status = xp_ca_cert_get_validity(chain[0], &from, &to);
	if (status == XP_CRYPTO_OK)
		status = xp_ca_cert_chain_export_pem(chain, count, NULL, &pem_len);
	if (status == XP_CRYPTO_OK)
		status = xp_ca_cert_export_der(chain[0], NULL, &der_len);
	if (status != XP_CRYPTO_OK)
		return keyset_failure(cx, "Reading certificate", status);
	char *pem = static_cast<char *>(malloc(pem_len));
	char *der = static_cast<char *>(malloc(der_len));
	if (!pem || !der) {
		free(pem);
		free(der);
		JS_ReportOutOfMemory(cx);
		return JS_FALSE;
	}
	status = xp_ca_cert_chain_export_pem(chain, count, pem, &pem_len);
	if (status == XP_CRYPTO_OK)
		status = xp_ca_cert_export_der(chain[0], der, &der_len);
	const unsigned flags = JSPROP_ENUMERATE | JSPROP_READONLY;
	JSBool ok = JS_FALSE;
	if (status == XP_CRYPTO_OK) {
		JSString *value = JS_NewStringCopyN(cx, pem, pem_len);
		jsval number;
		ok = value && JS_DefineProperty(cx, obj, "certificate_chain", STRING_TO_JSVAL(value), NULL, NULL, flags)
		    && (value = JS_NewStringCopyN(cx, der, der_len))
		    && JS_DefineProperty(cx, obj, "certificate_der", STRING_TO_JSVAL(value), NULL, NULL, flags)
		    && JS_NewNumberValue(cx, (double)from, &number)
		    && JS_DefineProperty(cx, obj, "valid_from", number, NULL, NULL, flags)
		    && JS_NewNumberValue(cx, (double)to, &number)
		    && JS_DefineProperty(cx, obj, "valid_to", number, NULL, NULL, flags);
	}
	free(pem);
	free(der);
	return status == XP_CRYPTO_OK ? ok : keyset_failure(cx, "Exporting certificate", status);
}

static JSBool js_read_identity(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *args = JS_ARGV(cx, arglist);
	identity_arguments file;
	keyset_argument previous, old_label;
	if ((argc != 3 && argc != 5) || !file.read(cx, args, true)
	    || (argc == 5 && (!file.label.bytes || !previous.read(cx, args[3]) || !old_label.read(cx, args[4]))))
		return keyset_failure(cx, "read_identity arguments", XP_CRYPTO_ERR_INVALID);
	const char *label = file.label.bytes;
	xp_keyset_t set = NULL;
	xp_key_t key = NULL;
	xp_ca_cert_t *chain = NULL;
	size_t count = 0;
	jsrefcount rc = JS_SUSPENDREQUEST(cx);
	file.config.mode = XP_KEYSET_READ_ONLY;
	int status = sbbs_open_keyset(&set, &file.config, previous.bytes, old_label.bytes, label);
	bool absent = status == XP_CRYPTO_ERR_NOT_FOUND;
	if (status == XP_CRYPTO_OK && !label)
		status = xp_keyset_sole_key_label(set, &label);
	if (status == XP_CRYPTO_OK)
		status = xp_keyset_get_private_key(&key, set, label);
	if (status == XP_CRYPTO_OK) {
		status = xp_keyset_get_certificate_chain(&chain, &count, set, label);
		if (status == XP_CRYPTO_ERR_NOT_FOUND)
			status = XP_CRYPTO_OK;
	}
	xp_keyset_close(set);
	JS_RESUMEREQUEST(cx, rc);
	JSBool ok;
	if (absent) {
		JS_SET_RVAL(cx, arglist, JSVAL_VOID);
		return JS_TRUE;
	}
	if (status == XP_CRYPTO_OK) {
		ok = js_ReturnSigningKey(cx, arglist, key)
		    && (!count || define_identity_chain(cx, JSVAL_TO_OBJECT(JS_RVAL(cx, arglist)), chain, count));
	} else {
		xp_key_release(key);
		ok = keyset_failure(cx, "Reading keyset identity", status);
	}
	xp_ca_cert_chain_free(chain, count);
	return ok;
}

static JSBool store_identity(JSContext *cx, uintN argc, jsval *arglist, bool recover)
{
	jsval *args = JS_ARGV(cx, arglist);
	identity_arguments file;
	keyset_argument certificates;
	if (argc < 4 || argc > (recover ? 6u : 7u) || !file.read(cx, args, false) || !JSVAL_IS_OBJECT(args[3])
	    || (argc > 4 && !JSVAL_NULL_OR_VOID(args[4]) && !certificates.read(cx, args[4], true))
	    || (argc > 5 && !JSVAL_IS_BOOLEAN(args[5])) || (argc > 6 && !JSVAL_IS_BOOLEAN(args[6])))
		return keyset_failure(cx, "write_identity arguments", XP_CRYPTO_ERR_INVALID);
	xp_key_t key = js_GetSigningKey(cx, JSVAL_TO_OBJECT(args[3]));
	if (!key)
		return keyset_failure(cx, "Expected a signing key", XP_CRYPTO_ERR_INVALID);
	bool group_readable = argc > 5 && JSVAL_TO_BOOLEAN(args[5]);
	bool create_only = argc > 6 && JSVAL_TO_BOOLEAN(args[6]);
	xp_ca_cert_t *chain = NULL;
	size_t count = 0;
	int status = XP_CRYPTO_OK;
	jsrefcount rc = JS_SUSPENDREQUEST(cx);
	if (certificates.bytes) {
		status = xp_ca_cert_chain_import_for_key(&chain, &count, key, certificates.bytes, certificates.len);
		xp_tls_server_credentials_t credentials = NULL;
		if (status == XP_CRYPTO_OK)
			status = xp_tls_server_credentials_create(&credentials, chain, count, key);
		xp_tls_server_credentials_release(credentials);
	}
	if (status == XP_CRYPTO_OK && recover) {
		file.config.mode = XP_KEYSET_READ_WRITE;
		status = xp_keyset_recover_identity(&file.config, file.label.bytes, key, chain, count, group_readable);
	} else if (status == XP_CRYPTO_OK) {
		file.config.mode = XP_KEYSET_CREATE;
		status = xp_keyset_store_identity(&file.config, file.label.bytes, key, chain, count, group_readable);
		if (status == XP_CRYPTO_ERR_CONFLICT && !create_only) {
			file.config.mode = XP_KEYSET_READ_WRITE;
			status = xp_keyset_store_identity(&file.config, file.label.bytes, key, chain, count, group_readable);
		}
	}
	xp_ca_cert_chain_free(chain, count);
	JS_RESUMEREQUEST(cx, rc);
	if (status != XP_CRYPTO_OK)
		return keyset_failure(cx, "Writing keyset identity", status, file.path.bytes);
	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	return JS_TRUE;
}

static JSBool js_write_identity(JSContext *cx, uintN argc, jsval *arglist)
{
	return store_identity(cx, argc, arglist, false);
}

static JSBool js_recover_identity(JSContext *cx, uintN argc, jsval *arglist)
{
	return store_identity(cx, argc, arglist, true);
}

JSObject* js_CreateCryptKeysetClass(JSContext* cx, JSObject* parent)
{
	JSObject *proto = JS_InitClass(cx, parent, NULL, &js_cryptkeyset_class,
	    js_cryptkeyset_constructor, 1, NULL, NULL, NULL, NULL);
	JSObject *constructor = proto ? JS_GetConstructor(cx, proto) : NULL;
	if (!constructor
	    || !JS_DefineFunction(cx, constructor, "open_signing_key", js_open_signing_key, 3, 0)
	    || !JS_DefineFunction(cx, constructor, "generate_signing_key", js_generate_signing_key, 1, 0)
	    || !JS_DefineFunction(cx, constructor, "import_signing_key", js_import_signing_key, 1, 0)
	    || !JS_DefineFunction(cx, constructor, "read_identity", js_read_identity, 3, 0)
	    || !JS_DefineFunction(cx, constructor, "recover_identity", js_recover_identity, 5, 0)
	    || !JS_DefineFunction(cx, constructor, "write_identity", js_write_identity, 4, 0))
		return NULL;
	const unsigned flags = JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY;
	JSObject *opts = JS_DefineObject(cx, constructor, "KEYOPT", NULL, NULL, flags);
	if (!opts
	    || !JS_DefineProperty(cx, opts, "NONE", INT_TO_JSVAL(KEYOPT_NONE), NULL, NULL, flags)
	    || !JS_DefineProperty(cx, opts, "READONLY", INT_TO_JSVAL(KEYOPT_READONLY), NULL, NULL, flags)
	    || !JS_DefineProperty(cx, opts, "CREATE", INT_TO_JSVAL(KEYOPT_CREATE), NULL, NULL, flags)
	    || !JS_DeepFreezeObject(cx, opts))
		return NULL;
	return proto;
}

#ifdef BUILD_JSDOCS
static jsSyncPropertySpec js_cryptkeyset_keyopt_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "NONE",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	318
	    , JSDOCSTR("No special access options (this option implies read/write access).") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "READONLY",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	318
	    , JSDOCSTR("Open an existing keyset for reading.") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "CREATE",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	318
	    , JSDOCSTR("Create a new keyset at an unused path.") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};

void js_register_cryptkeyset_docs(jsdoc_registry_t* reg)
{
	{
		jsdoc_object_t obj = {"CryptKeyset", "Encrypted signing keys and certificate chains", 31601, NULL, js_cryptkeyset_functions, NULL, "new CryptKeyset(path [, access_mode [, password]])", NULL, 0, NULL};

		obj.kind = JSDOC_KIND_CLASS;
		jsdoc_registry_add(reg, &obj);
	}
	{
		static jsSyncMethodSpec methods[] = {
			{"generate_signing_key", js_generate_signing_key, 1, JSTYPE_OBJECT, "string algorithm [, number rsa_bits]",
			 JSDOCSTR("Generate an in-memory signing key. create_csr(dns_names [, organization [, pem]]) returns a signed DER or PEM request."), 322},
			{"import_signing_key", js_import_signing_key, 1, JSTYPE_OBJECT, "string pem [, string password]",
			 JSDOCSTR("Import a PEM private key into memory."), 322},
			{"read_identity", js_read_identity, 3, JSTYPE_OBJECT, "string path, string label, string password [, string previous_path, string previous_label]",
			 JSDOCSTR("Read a signing key, optionally migrating a previous keyset. Use null for the only private key in a file. A certified key includes certificate_chain (PEM), certificate_der (leaf) and valid_from/valid_to (Unix time)."), 322},
			{"write_identity", js_write_identity, 4, JSTYPE_VOID, "string path, string label, string password, object signing_key [, string server_certificates [, bool group_readable [, bool create_only]]]",
			 JSDOCSTR("Atomically write a private key and optional TLS server certificate chain under the requested label."), 322},
			{"recover_identity", js_recover_identity, 5, JSTYPE_VOID, "string path, string label, string password, object signing_key, string server_certificates [, bool group_readable]",
			 JSDOCSTR("Validate a complete TLS identity, save the existing file as path.before-recovery and atomically replace the entire keyset. An existing backup blocks recovery."), 322},
			{"open_signing_key", js_open_signing_key, 3, JSTYPE_OBJECT, "string path, string label, string password [,string create_algorithm [,string import_from]]",
			 JSDOCSTR("Open an encrypted signing key with alg, jwk and sign(message) members. "
			          "Supply RS256, ES256, ES384 or ES512 to create a missing key. "
			          "An optional previous keyset is imported and archived after verification."), 322},
			{0}
		};
		jsdoc_object_t obj = {"CryptKeyset (class)", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0, NULL, methods};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"CryptKeyset.KEYOPT", "Associative array of keyset option constants", 31800, NULL, NULL, NULL, NULL, NULL, 0, js_cryptkeyset_keyopt_doc_properties};

		jsdoc_registry_add(reg, &obj);
	}
}
#endif
