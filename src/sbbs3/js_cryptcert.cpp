// JavaScript access to X.509 certificates and TLS peer chains.

#include "sbbs_api.h"
#include "jsdocreg.h"
#include "js_cryptcert.h"
#include "js_cryptcon.h"
#include "xp_ca.h"
#include "xp_tls.h"
#include "utf8.h"

#include <memory>
#include <new>
#include <utility>

namespace {
struct certificate {
	xp_ca_cert_t *chain = nullptr;
	size_t count = 0;
	size_t cursor = 0;

	~certificate() { xp_ca_cert_chain_free(chain, count); }
	xp_ca_cert_t selected() const { return chain[cursor]; }
};

// Preserve numeric constants used by existing scripts.
enum { FIRST = -200, PREVIOUS = -201, NEXT = -202, LAST = -203 };
enum { CERTIFICATE = 1, CERTCHAIN = 3 };
enum { DER_CERT = 1, DER_CHAIN = 2, PEM_CERT = 3, PEM_CHAIN = 4 };
enum { EXTKEYUSAGE = 2310, EXTKEY_SERVERAUTH = 2317, EXTKEY_ANYKEYUSAGE = 2327 };
enum property { TYPE, CERT_VERSION, SELF_SIGNED, CA, COMMON_NAME, VALID_FROM, VALID_TO, CURSOR, TRUSTED };

static JSBool failure(JSContext *cx, const char *message)
{
	if (!JS_IsExceptionPending(cx))
		JS_ReportError(cx, "%s", message);
	return JS_FALSE;
}

static JSBool get_property(JSContext *, JSObject *, jsid, jsval *);
static JSBool set_property(JSContext *, JSObject *, jsid, JSBool, jsval *);
static void finalize(JSContext *cx, JSObject *obj)
{
	delete static_cast<certificate *>(JS_GetPrivate(cx, obj));
}

static JSClass cert_class = {
	"CryptCert", JSCLASS_HAS_PRIVATE,
	JS_PropertyStub, JS_PropertyStub, get_property, set_property,
	JS_EnumerateStub, JS_ResolveStub, JS_ConvertStub, finalize
};

static certificate *instance(JSContext *cx, JSObject *obj)
{
	auto *cert = obj ? static_cast<certificate *>(JS_GetInstancePrivate(cx, obj, &cert_class, nullptr)) : nullptr;
	if (!cert)
		failure(cx, "A live CryptCert is required");
	return cert;
}

// The global owns the explicit anchors. The private array has no prototype or
// script-visible references. Destroying or untrusting a certificate removes it.
static JSObject *anchors(JSContext *cx, JSObject *obj, jsuint *count)
{
	JSObject *global = JS_GetGlobalForObject(cx, obj);
	jsval value;
	if (global && JS_GetReservedSlot(cx, global, JS_GLOBAL_CERT_TRUST_SLOT, &value)
	    && !JSVAL_IS_PRIMITIVE(value) && JS_GetArrayLength(cx, JSVAL_TO_OBJECT(value), count))
		return JSVAL_TO_OBJECT(value);
	failure(cx, "Certificate trust store is unavailable");
	return nullptr;
}

static JSBool set_trust(JSContext *cx, JSObject *obj, certificate *cert, bool trusted)
{
	jsuint count;
	JSObject *roots = anchors(cx, obj, &count);
	if (!roots)
		return JS_FALSE;
	for (jsuint i = 0; i < count; ++i) {
		jsval value;
		if (!JS_GetElement(cx, roots, i, &value))
			return JS_FALSE;
		if (value != OBJECT_TO_JSVAL(obj))
			continue;
		if (trusted)
			return JS_TRUE;
		if (i != count - 1 && (!JS_GetElement(cx, roots, count - 1, &value)
		    || !JS_SetElement(cx, roots, i, &value)))
			return JS_FALSE;
		return JS_SetArrayLength(cx, roots, count - 1);
	}
	if (!trusted)
		return JS_TRUE;
	xp_ca_cert_info info;
	if (cert->count != 1 || xp_ca_cert_get_info(cert->selected(), &info) != XP_CA_OK || !info.is_ca)
		return failure(cx, "Trust requires a single CA certificate");
	jsval value = OBJECT_TO_JSVAL(obj);
	return JS_SetElement(cx, roots, count, &value);
}

static int same_certificate(xp_ca_cert_t a, xp_ca_cert_t b, bool *equal)
{
	unsigned char first[32], second[32];
	size_t n = sizeof(first), m = sizeof(second);
	int status = xp_ca_cert_get_fingerprint(a, XP_DIGEST_SHA256, first, &n);
	if (status == XP_CA_OK)
		status = xp_ca_cert_get_fingerprint(b, XP_DIGEST_SHA256, second, &m);
	*equal = status == XP_CA_OK && n == sizeof(first) && m == n && memcmp(first, second, n) == 0;
	return status;
}

static JSBool trusted_by_anchor(JSContext *cx, JSObject *obj, certificate *cert, bool validate, jsval *result)
{
	jsuint count;
	JSObject *roots = anchors(cx, obj, &count);
	if (!roots)
		return JS_FALSE;
	*result = JSVAL_FALSE;
	for (jsuint i = 0; i < count; ++i) {
		jsval value;
		if (!JS_GetElement(cx, roots, i, &value))
			return JS_FALSE;
		certificate *root = instance(cx, JSVAL_TO_OBJECT(value));
		if (!root)
			return JS_FALSE;
		bool equal;
		if (same_certificate(validate ? cert->chain[cert->count - 1] : cert->selected(),
		    root->selected(), &equal) != XP_CA_OK)
			return failure(cx, "Could not compare X.509 certificates");
		if (validate) {
			size_t intermediates = cert->count - 1;
			if (equal && intermediates)
				--intermediates;
			xp_ca_validation_policy policy{};
			policy.allow_partial_chain = true;
			int status = xp_ca_cert_validate(cert->chain[0], cert->chain + 1, intermediates,
			    root->selected(), nullptr, 0, &policy);
			if (status != XP_CA_OK && status != XP_CA_ERR_VERIFY)
				return failure(cx, "Could not validate certificate chain");
			equal = status == XP_CA_OK;
		}
		if (equal) {
			*result = JSVAL_TRUE;
			break;
		}
	}
	return JS_TRUE;
}

static JSBool check(JSContext *cx, uintN argc, jsval *vp)
{
	JSObject *obj = JS_THIS_OBJECT(cx, vp);
	certificate *cert = instance(cx, obj);
	if (!cert || argc)
		return failure(cx, "check() requires a certificate and no arguments");
	jsval result;
	if (!trusted_by_anchor(cx, obj, cert, true, &result))
		return JS_FALSE;
	JS_SET_RVAL(cx, vp, result);
	return JS_TRUE;
}

static JSBool destroy(JSContext *cx, uintN argc, jsval *vp)
{
	JSObject *obj = JS_THIS_OBJECT(cx, vp);
	certificate *cert = instance(cx, obj);
	if (!cert || argc || !set_trust(cx, obj, cert, false) || !JS_SetPrivate(cx, obj, nullptr))
		return failure(cx, "Could not destroy certificate");
	delete cert;
	JS_SET_RVAL(cx, vp, JSVAL_VOID);
	return JS_TRUE;
}

static JSBool get_attribute(JSContext *cx, uintN argc, jsval *vp)
{
	certificate *cert = instance(cx, JS_THIS_OBJECT(cx, vp));
	jsval *args = JS_ARGV(cx, vp);
	if (!cert || argc != 1 || !JSVAL_IS_INT(args[0]))
		return failure(cx, "Expected a CryptCert attribute");
	xp_ca_cert_info info;
	if (xp_ca_cert_get_info(cert->selected(), &info) != XP_CA_OK)
		return failure(cx, "Could not read certificate extensions");
	bool present;
	switch (JSVAL_TO_INT(args[0])) {
		case EXTKEYUSAGE: present = info.has_extended_key_usage; break;
		case EXTKEY_SERVERAUTH: present = (info.extended_key_usage & XP_CA_EKU_SERVER_AUTH) != 0; break;
		case EXTKEY_ANYKEYUSAGE: present = info.any_extended_key_usage; break;
		default: return failure(cx, "Unknown CryptCert attribute");
	}
	JS_SET_RVAL(cx, vp, present ? JSVAL_TRUE : JSVAL_VOID);
	return JS_TRUE;
}

static JSBool export_cert(JSContext *cx, uintN argc, jsval *vp)
{
	certificate *cert = instance(cx, JS_THIS_OBJECT(cx, vp));
	jsval *args = JS_ARGV(cx, vp);
	if (!cert || argc > 1 || (argc && !JSVAL_IS_INT(args[0])))
		return failure(cx, "Expected a CryptCert export format");
	xp_ca_encoding format;
	switch (argc ? JSVAL_TO_INT(args[0]) : DER_CERT) {
		case DER_CERT: format = XP_CA_ENCODING_DER; break;
		case DER_CHAIN: format = XP_CA_ENCODING_PKCS7_DER; break;
		case PEM_CERT: format = XP_CA_ENCODING_PEM; break;
		case PEM_CHAIN: format = XP_CA_ENCODING_PKCS7_PEM; break;
		default: return failure(cx, "Unknown certificate format");
	}
	bool single = format == XP_CA_ENCODING_DER || format == XP_CA_ENCODING_PEM;
	auto chain = single ? cert->chain + cert->cursor : cert->chain;
	size_t count = single ? 1 : cert->count, size = 0;
	if (xp_ca_cert_bundle_export(chain, count, format, nullptr, &size) != XP_CA_OK)
		return failure(cx, "Could not export certificate");
	std::unique_ptr<char[]> data(new(std::nothrow) char[size]);
	if (!data) {
		JS_ReportOutOfMemory(cx);
		return JS_FALSE;
	}
	if (xp_ca_cert_bundle_export(chain, count, format, data.get(), &size) != XP_CA_OK)
		return failure(cx, "Could not export certificate");
	JSString *str = JS_NewStringCopyN(cx, data.get(), size);
	if (!str)
		return JS_FALSE;
	JS_SET_RVAL(cx, vp, STRING_TO_JSVAL(str));
	return JS_TRUE;
}

// X.509 names are UTF-8. Synchronet JS byte strings are also used for DER,
// so converting a name must not change SpiderMonkey's process-wide encoding.
static JSString *subject_name(JSContext *cx, const char *bytes, size_t size)
{
	std::unique_ptr<jschar[]> chars(new(std::nothrow) jschar[size]);
	if (!chars) {
		JS_ReportOutOfMemory(cx);
		return nullptr;
	}
	size_t length = 0;
	while (size) {
		unicode_codepoint point;
		int used = utf8_getc(bytes, size, &point);
		if (used <= 0 || point > 0x10ffff || (point >= 0xd800 && point <= 0xdfff)) {
			failure(cx, "Invalid UTF-8 in certificate subject");
			return nullptr;
		}
		if (point < 0x10000)
			chars[length++] = (jschar)point;
		else {
			unsigned value = (unsigned)point - 0x10000;
			chars[length++] = (jschar)(0xd800 + (value >> 10));
			chars[length++] = (jschar)(0xdc00 + (value & 0x3ff));
		}
		bytes += used;
		size -= used;
	}
	return JS_NewUCStringCopyN(cx, chars.get(), length);
}

static JSBool get_property(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	if (!JSID_IS_INT(id))
		return JS_TRUE;
	certificate *cert = instance(cx, obj);
	if (!cert)
		return JS_FALSE;
	auto selected = cert->selected();
	switch (JSID_TO_INT(id)) {
		case TYPE: *vp = INT_TO_JSVAL(cert->count == 1 ? CERTIFICATE : CERTCHAIN); break;
		case CURSOR: return JS_NewNumberValue(cx, (double)cert->cursor, vp);
		case TRUSTED: return trusted_by_anchor(cx, obj, cert, false, vp);
		case VALID_FROM:
		case VALID_TO: {
			time_t from, to;
			if (xp_ca_cert_get_validity(selected, &from, &to) != XP_CA_OK)
				return failure(cx, "Could not read certificate validity");
			JSObject *date = JS_NewDateObjectMsec(cx, 1000.0 * (JSID_TO_INT(id) == VALID_FROM ? from : to));
			if (!date)
				return JS_FALSE;
			*vp = OBJECT_TO_JSVAL(date);
			break;
		}
		case COMMON_NAME: {
			size_t count, size = 0;
			if (xp_ca_cert_get_name_count(selected, XP_CA_NAME_SUBJECT, XP_CA_NAME_COMMON_NAME, &count) != XP_CA_OK)
				return failure(cx, "Could not read certificate subject");
			if (!count) {
				*vp = JSVAL_VOID;
				break;
			}
			if (xp_ca_cert_get_name(selected, XP_CA_NAME_SUBJECT, XP_CA_NAME_COMMON_NAME, 0, nullptr, &size) != XP_CA_OK)
				return failure(cx, "Could not read certificate name");
			std::unique_ptr<char[]> data(new(std::nothrow) char[size + 1]);
			if (!data) {
				JS_ReportOutOfMemory(cx);
				return JS_FALSE;
			}
			if (xp_ca_cert_get_name(selected, XP_CA_NAME_SUBJECT, XP_CA_NAME_COMMON_NAME, 0, data.get(), &size) != XP_CA_OK)
				return failure(cx, "Could not read certificate name");
			JSString *str = subject_name(cx, data.get(), size);
			if (!str)
				return JS_FALSE;
			*vp = STRING_TO_JSVAL(str);
			break;
		}
		case CA:
		case SELF_SIGNED:
		case CERT_VERSION: {
			xp_ca_cert_info info;
			if (xp_ca_cert_get_info(selected, &info) != XP_CA_OK)
				return failure(cx, "Could not read certificate information");
			*vp = JSID_TO_INT(id) == CERT_VERSION ? INT_TO_JSVAL(info.version)
			    : BOOLEAN_TO_JSVAL(JSID_TO_INT(id) == CA ? info.is_ca : info.self_signed);
			break;
		}
	}
	return JS_TRUE;
}

static JSBool set_property(JSContext *cx, JSObject *obj, jsid id, JSBool strict, jsval *vp)
{
	if (!JSID_IS_INT(id))
		return JS_TRUE;
	certificate *cert = instance(cx, obj);
	if (!cert)
		return JS_FALSE;
	if (JSID_TO_INT(id) == TRUSTED) {
		if (!JSVAL_IS_BOOLEAN(*vp))
			return failure(cx, "trusted_implicit requires a boolean");
		return set_trust(cx, obj, cert, JSVAL_TO_BOOLEAN(*vp));
	}
	if (JSID_TO_INT(id) != CURSOR)
		return JS_TRUE;
	if (!JSVAL_IS_INT(*vp))
		return failure(cx, "Expected a certificate cursor");
	switch (JSVAL_TO_INT(*vp)) {
		case FIRST: cert->cursor = 0; return JS_TRUE;
		case LAST: cert->cursor = cert->count - 1; return JS_TRUE;
		case NEXT:
			if (cert->cursor + 1 == cert->count) break;
			++cert->cursor;
			return JS_TRUE;
		case PREVIOUS:
			if (!cert->cursor) break;
			--cert->cursor;
			return JS_TRUE;
		default: return failure(cx, "Unknown certificate cursor");
	}
	// Shipped IRC scripts recognize this error when iterating a chain.
	return failure(cx, "Cryptlib error -43 (end of certificate chain)");
}

static const unsigned ro = JSPROP_ENUMERATE | JSPROP_READONLY;
static jsSyncPropertySpec properties[] = {
	{"certtype", TYPE, ro, 316, JSDOCSTR("`CryptCert.TYPE.CERTIFICATE` for a single certificate, `CryptCert.TYPE.CERTCHAIN` for a chain") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{"version", CERT_VERSION, ro, 316, JSDOCSTR("X.509 version number of the selected certificate") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{"selfsigned", SELF_SIGNED, ro, 316, JSDOCSTR("`true` if the selected certificate is self-signed") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{"ca", CA, ro, 316, JSDOCSTR("`true` if the selected certificate is a certificate authority (CA)") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{"commonname", COMMON_NAME, ro, 316, JSDOCSTR("Common name (CN) of the selected certificate's subject, `undefined` if it has none") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{"validfrom", VALID_FROM, ro, 316, JSDOCSTR("Date and time the selected certificate becomes valid") JSDOCTYPE(JSDOC_TYPE_DATE)},
	{"validto", VALID_TO, ro, 316, JSDOCSTR("Date and time the selected certificate expires") JSDOCTYPE(JSDOC_TYPE_DATE)},
	{"current_certificate", CURSOR, JSPROP_ENUMERATE, 316, JSDOCSTR("Index of the selected certificate in the chain (0 = first). Set it to a `CryptCert.CURSOR` value to select another") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{"trusted_implicit", TRUSTED, JSPROP_ENUMERATE, 316, JSDOCSTR("Enable this CA for check() in this global scope.") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{0}
};
static jsSyncMethodSpec methods[] = {
	{"check", check, 0, JSTYPE_BOOLEAN, "", JSDOCSTR("Validate the leaf and intermediates using the explicitly trusted CAs."), 316},
	{"destroy", destroy, 0, JSTYPE_VOID, "", JSDOCSTR("Remove trust and release the chain."), 316},
	{"export_cert", export_cert, 0, JSTYPE_STRING, "[number format]", JSDOCSTR("Export the selected certificate or the whole chain."), 316},
	{"get_attribute", get_attribute, 1, JSTYPE_BOOLEAN, "number attribute", JSDOCSTR("Read an extended key usage. An absent usage yields undefined."), 316},
	{0}
};

static JSObject *wrap(JSContext *cx, std::unique_ptr<certificate> cert)
{
	JSObject *obj = JS_NewObject(cx, &cert_class, nullptr, nullptr);
	if (!obj || !JS_SetPrivate(cx, obj, cert.get()))
		return nullptr;
	cert.release();
	if (!JS_AddObjectRoot(cx, &obj))
		return nullptr;
	bool ok = js_SyncResolve(cx, obj, nullptr, properties, methods, nullptr, 0);
	JS_RemoveObjectRoot(cx, &obj);
	return ok ? obj : nullptr;
}

static JSBool construct(JSContext *cx, uintN argc, jsval *vp)
{
	char *bytes = nullptr;
	size_t len = 0;
	if (argc != 1 || !js_CopyKeyBytes(cx, JS_ARGV(cx, vp)[0], &bytes, &len, true))
		return failure(cx, "Expected an encoded certificate or a leaf-first PEM chain");
	std::unique_ptr<char, decltype(&free)> input(bytes, free);
	std::unique_ptr<certificate> cert(new(std::nothrow) certificate);
	if (!cert) {
		JS_ReportOutOfMemory(cx);
		return JS_FALSE;
	}
	size_t pos = 0;
	while (pos < len && isspace((unsigned char)bytes[pos]))
		++pos;
	auto format = pos < len && bytes[pos] == '-' ? XP_CA_ENCODING_PEM : XP_CA_ENCODING_DER;
	if (xp_ca_cert_bundle_import(&cert->chain, &cert->count, format, bytes, len) != XP_CA_OK || !cert->count)
		return failure(cx, "Invalid X.509 certificate or PEM chain");
	JSObject *obj = wrap(cx, std::move(cert));
	if (!obj)
		return JS_FALSE;
	JS_SET_RVAL(cx, vp, OBJECT_TO_JSVAL(obj));
	return JS_TRUE;
}

static jsConstIntSpec types[] = {{"CERTIFICATE", CERTIFICATE}, {"CERTCHAIN", CERTCHAIN}, {0}};
static jsConstIntSpec cursors[] = {{"FIRST", FIRST}, {"LAST", LAST}, {"NEXT", NEXT}, {"PREVIOUS", PREVIOUS}, {0}};
static jsConstIntSpec formats[] = {{"CERTIFICATE", DER_CERT}, {"TEXT_CERTIFICATE", PEM_CERT},
    {"CERTCHAIN", DER_CHAIN}, {"TEXT_CERTCHAIN", PEM_CHAIN}, {0}};
static jsConstIntSpec attributes[] = {{"EXTKEYUSAGE", EXTKEYUSAGE}, {"EXTKEY_SERVERAUTH", EXTKEY_SERVERAUTH},
    {"EXTKEY_ANYKEYUSAGE", EXTKEY_ANYKEYUSAGE}, {0}};
static const struct { const char *name, *doc_name; jsConstIntSpec *values; } constant_groups[] = {
	{"TYPE", "CryptCert.TYPE", types}, {"CURSOR", "CryptCert.CURSOR", cursors},
	{"FORMAT", "CryptCert.FORMAT", formats}, {"ATTR", "CryptCert.ATTR", attributes}
};
}

JSObject *js_CreateTlsPeerCertificate(JSContext *cx, xp_tls_t tls)
{
	std::unique_ptr<certificate> cert(new(std::nothrow) certificate);
	if (!cert) {
		JS_ReportOutOfMemory(cx);
		return nullptr;
	}
	size_t count = xp_tls_peer_certificate_count(tls);
	if (!count) {
		failure(cx, "TLS peer supplied no certificate");
		return nullptr;
	}
	cert->chain = static_cast<xp_ca_cert_t *>(calloc(count, sizeof(*cert->chain)));
	if (!cert->chain) {
		JS_ReportOutOfMemory(cx);
		return nullptr;
	}
	for (; cert->count < count; ++cert->count) {
		size_t size = 0;
		if (xp_tls_peer_certificate_der(tls, cert->count, nullptr, &size) != XP_CA_OK)
			break;
		std::unique_ptr<char[]> der(new(std::nothrow) char[size]);
		if (!der) {
			JS_ReportOutOfMemory(cx);
			return nullptr;
		}
		if (xp_tls_peer_certificate_der(tls, cert->count, der.get(), &size) != XP_CA_OK
		    || xp_ca_cert_import_der(&cert->chain[cert->count], der.get(), size) != XP_CA_OK)
			break;
	}
	if (cert->count != count) {
		failure(cx, "Could not import TLS peer certificate chain");
		return nullptr;
	}
	return wrap(cx, std::move(cert));
}

JSObject *js_CreateCryptCertClass(JSContext *cx, JSObject *parent)
{
	JSObject *proto = JS_InitClass(cx, parent, nullptr, &cert_class, construct, 1,
	    nullptr, nullptr, nullptr, nullptr);
	JSObject *ctor = proto ? JS_GetConstructor(cx, proto) : nullptr;
	if (!ctor)
		return nullptr;
	JSObject *roots = JS_NewArrayObject(cx, 0, nullptr);
	if (!roots || !JS_SetReservedSlot(cx, parent, JS_GLOBAL_CERT_TRUST_SLOT, OBJECT_TO_JSVAL(roots))
	    || !JS_SetPrototype(cx, roots, nullptr))
		return nullptr;
	const unsigned flags = ro | JSPROP_PERMANENT;
	for (const auto& group : constant_groups) {
		JSObject *obj = JS_DefineObject(cx, ctor, group.name, nullptr, nullptr, flags);
		if (!obj || !js_SyncResolve(cx, obj, nullptr, nullptr, nullptr, group.values, flags)
		    || !JS_DeepFreezeObject(cx, obj))
			return nullptr;
	}
	return proto;
}

#ifdef BUILD_JSDOCS
void js_register_cryptcert_docs(jsdoc_registry_t *reg)
{
	jsdoc_object_t obj = {"CryptCert", "An X.509 certificate or leaf-first PEM chain.", 31601,
	    properties, methods, nullptr, "new CryptCert(encoded_certificate)", nullptr, 0};
	obj.kind = JSDOC_KIND_CLASS;
	jsdoc_registry_add(reg, &obj);
	for (const auto& group : constant_groups) {
		jsdoc_object_t constants = {group.doc_name, nullptr, 31800, nullptr, nullptr, group.values};
		jsdoc_registry_add(reg, &constants);
	}
}
#endif
