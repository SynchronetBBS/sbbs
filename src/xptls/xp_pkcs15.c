/* Read the PKCS #15 software identities written by Synchronet. This is
 * migration-only code. It never opens, modifies or replaces a file. */
#include <stdlib.h>
#include <string.h>
#include "xp_pkcs15.h"
#include "xp_key_internal.h"
#include "xp_kdf.h"
#include "xp_cipher.h"
#include "xp_ca_file.h"

struct span {
	const unsigned char* p;
	size_t n;
};
struct element {
	unsigned tag;
	struct span body, encoded;
};

static bool
next(struct span* in, struct element* out)
{
	if (in->n < 2)
		return false;
	const unsigned char* p = in->p;
	size_t header = 2, n = p[1];
	if ((p[0] & 31) == 31)
		return false;
	if (n >= 128) {
		size_t octets = n & 127;
		if (!octets || octets > sizeof(size_t) || octets > in->n - header || !p[2])
			return false;
		n = 0;
		while (octets--)
			n = n * 256 + p[header++];
		if (n < 128)
			return false;
	}
	if (n > in->n - header)
		return false;
	out->tag = p[0];
	out->body = (struct span) { p + header, n };
	out->encoded = (struct span) { p, header + n };
	in->p += header + n;
	in->n -= header + n;
	return true;
}

static bool
take(struct span* in, unsigned tag, struct span* body)
{
	struct element e;
	if (!next(in, &e) || e.tag != tag)
		return false;
	*body = e.body;
	return true;
}

static bool
same(struct span a, struct span b)
{
	return a.n == b.n && memcmp(a.p, b.p, a.n) == 0;
}

static bool
oid(struct span* in, const char* bytes, size_t len)
{
	struct span value;
	return take(in, 6, &value) && same(value, (struct span) { (const unsigned char*)bytes, len });
}
#define OID(input, bytes) oid(input, bytes, sizeof(bytes) - 1)
#define PKCS "\x2a\x86\x48\x86\xf7\x0d\x01"
#define PBKDF2 PKCS "\x05\x0c"
#define HMAC_SHA256 "\x2a\x86\x48\x86\xf7\x0d\x02\x09"

static bool
uint_value(struct span* in, uint32_t* number)
{
	struct span v;
	if (!take(in, 2, &v) || !v.n || v.n > 4 || (v.p[0] & 128))
		return false;
	uint32_t n = 0;
	for (size_t i = 0; i < v.n; i++)
		n = n * 256 + v.p[i];
	*number = n;
	return true;
}

static bool
integer_is(struct span* in, uint32_t expected)
{
	uint32_t n;
	return uint_value(in, &n) && n == expected;
}

static bool
read_hmac(struct span* in, enum xp_digest_algorithm *digest)
{
	struct span alg, id, null;
	if (!take(in, 0x30, &alg) || !take(&alg, 6, &id)
	    || (alg.n && (!take(&alg, 5, &null) || null.n || alg.n)))
		return false;
	static const unsigned char sha256[] = HMAC_SHA256;
	static const unsigned char sha1[] = "\x2b\x06\x01\x05\x05\x08\x01\x02";
	if (same(id, (struct span){sha256, sizeof(sha256) - 1}))
		*digest = XP_DIGEST_SHA256;
	else if (same(id, (struct span){sha1, sizeof(sha1) - 1}))
		*digest = XP_DIGEST_SHA1;
	else
		return false;
	return true;
}

struct kdf {
	struct span salt;
	uint32_t iterations;
	enum xp_digest_algorithm digest;
};

static bool
read_kdf(struct span* in, struct kdf* kdf)
{
	struct span alg, params;
	kdf->digest = XP_DIGEST_SHA1; /* PBKDF2's default PRF. */
	return take(in, 0xa0, &alg) && OID(&alg, PBKDF2) && take(&alg, 0x30, &params) && !alg.n
	    && take(&params, 4, &kdf->salt) && uint_value(&params, &kdf->iterations)
	    && (!params.n || read_hmac(&params, &kdf->digest))
	    && !params.n;
}

struct cbc {
	enum xp_cipher_algorithm algorithm;
	struct span iv;
	size_t key_len;
};

static bool
read_cbc(struct span* in, struct cbc* cipher)
{
	struct span alg, id;
	if (!take(in, 0x30, &alg) || !take(&alg, 6, &id) || !take(&alg, 4, &cipher->iv) || alg.n)
		return false;
	static const unsigned char des3[] = "\x2a\x86\x48\x86\xf7\x0d\x03\x07";
	if (same(id, (struct span){des3, sizeof(des3) - 1})) {
		cipher->algorithm = XP_CIPHER_3DES;
		cipher->key_len = 24;
		return cipher->iv.n == 8;
	}
	if (id.n != 9 || memcmp(id.p, "\x60\x86\x48\x01\x65\x03\x04\x01", 8) != 0 || cipher->iv.n != 16)
		return false;
	cipher->algorithm = XP_CIPHER_AES;
	switch (id.p[8]) {
	case 2:
		cipher->key_len = 16;
		return true;
	case 22:
		cipher->key_len = 24;
		return true;
	case 42:
		cipher->key_len = 32;
		return true;
	default:
		return false;
	}
}

static int
cbc_decrypt(
    const struct cbc *params, const unsigned char* key, const unsigned char* iv, struct span input, unsigned char* out)
{
	struct xp_cipher_config config = {
		.algorithm = params->algorithm,
		.mode = XP_CIPHER_MODE_CBC,
		.direction = XP_CIPHER_DECRYPT,
		.key = key,
		.key_len = params->key_len,
		.iv = iv,
		.iv_len = params->iv.n,
	};
	xp_cipher_t cipher = NULL;
	int st = xp_cipher_create(&cipher, &config);
	/* The provider update API may require room for one extra block. */
	size_t len = input.n + 16;
	if (st == XP_CRYPTO_OK)
		st = xp_cipher_update(cipher, input.p, input.n, out, &len);
	if (st == XP_CRYPTO_OK) {
		size_t tail = input.n + 16 - len;
		st = xp_cipher_final(cipher, out + len, &tail);
		if (st == XP_CRYPTO_OK && len + tail != input.n)
			st = XP_CRYPTO_ERR_FORMAT;
	}
	xp_cipher_free(cipher);
	return st;
}

/* RFC 3211 password recipient key wrap, two CBC passes. */
static int
unwrap(struct span recipient, struct span password, unsigned char secret[64], size_t* secret_len)
{
	struct kdf kdf;
	struct cbc cipher;
	struct span alg, wrapped;
	if (!integer_is(&recipient, 0) || !read_kdf(&recipient, &kdf) || !kdf.salt.n || !kdf.iterations
	    || kdf.iterations > 10000000 || !take(&recipient, 0x30, &alg)
	    || !OID(&alg, PKCS "\x09\x10\x03\x09") || !read_cbc(&alg, &cipher) || alg.n
	    || !take(&recipient, 4, &wrapped) || recipient.n || wrapped.n < 2 * cipher.iv.n || wrapped.n > 80
	    || wrapped.n % cipher.iv.n)
		return XP_CRYPTO_ERR_FORMAT;
	unsigned char key[32], last[32], inner[96], plain[96];
	int st = xp_kdf_pbkdf2(kdf.digest, password.p, password.n, kdf.salt.p, kdf.salt.n,
	    kdf.iterations, key, cipher.key_len);
	size_t block = cipher.iv.n, prefix = wrapped.n - block;
	if (st == XP_CRYPTO_OK)
		st = cbc_decrypt(&cipher, key, wrapped.p + prefix - block,
		    (struct span) { wrapped.p + prefix, block }, last);
	if (st == XP_CRYPTO_OK)
		st = cbc_decrypt(&cipher, key, last, (struct span) { wrapped.p, prefix }, inner);
	if (st == XP_CRYPTO_OK) {
		memcpy(inner + prefix, last, block);
		st = cbc_decrypt(&cipher, key, cipher.iv.p, (struct span) { inner, wrapped.n }, plain);
	}
	if (st == XP_CRYPTO_OK) {
		if (plain[0] < 8 || plain[0] > 64 || plain[0] > wrapped.n - 4
		    || ((plain[1] ^ plain[4]) & (plain[2] ^ plain[5]) & (plain[3] ^ plain[6])) != 255)
			st = XP_CRYPTO_ERR_AUTHORIZATION;
		else {
			*secret_len = plain[0];
			memcpy(secret, plain + 4, *secret_len);
		}
	}
	xp_ca_scrub_memory(key, sizeof(key));
	xp_ca_scrub_memory(last, sizeof(last));
	xp_ca_scrub_memory(inner, sizeof(inner));
	xp_ca_scrub_memory(plain, sizeof(plain));
	return st;
}

/* Authenticate both the encoded algorithm parameters and the ciphertext. */
static int
verify_mac(enum xp_digest_algorithm algorithm, const unsigned char *key, struct span params,
    struct span ciphertext, struct span expected)
{
	unsigned char digest[32];
	size_t len = sizeof(digest);
	xp_digest_t mac = xp_hmac_create(algorithm, key, expected.n);
	if (!mac)
		return XP_CRYPTO_ERR;
	int status = xp_digest_update(mac, params.p, params.n);
	if (status == XP_CRYPTO_OK)
		status = xp_digest_update(mac, ciphertext.p, ciphertext.n);
	if (status == XP_CRYPTO_OK)
		status = xp_digest_final(mac, digest, &len);
	xp_digest_free(mac);
	if (status == XP_CRYPTO_OK) {
		unsigned diff = 0;
		for (size_t i = 0; i < expected.n; ++i)
			diff |= digest[i] ^ expected.p[i];
		if (len != expected.n || diff)
			status = XP_CRYPTO_ERR_VERIFY;
	}
	xp_ca_scrub_memory(digest, sizeof(digest));
	return status;
}

static int
restore_components(struct span data, bool legacy, xp_key_t pub, xp_key_t* key)
{
	struct span first, second = { 0 };
	/* 3.4.5 stored the bare RSA components or EC scalar. In both formats
	 * xp_key_recover_private checks the reconstructed key against pub. */
	if (!legacy) {
		struct span wrapper, binding, hash;
		unsigned char actual[32];
		size_t len = sizeof(actual);
		if (!take(&data, 0x30, &wrapper) || data.n || !take(&wrapper, 0x30, &binding)
		    || !take(&binding, 4, &hash) || binding.n || hash.n != len)
			return XP_CRYPTO_ERR_FORMAT;
		int st = xp_key_fingerprint_sha256(pub, actual, &len);
		if (st != XP_CRYPTO_OK)
			return st;
		if (!same(hash, (struct span) { actual, len }))
			return XP_CRYPTO_ERR_VERIFY;
		data = wrapper;
	}
	if (data.n && data.p[0] == 0x30) {
		struct span rsa;
		if (!take(&data, 0x30, &rsa) || data.n || !take(&rsa, 0x83, &first)
		    || !take(&rsa, 0x84, &second) || !second.n)
			return XP_CRYPTO_ERR_FORMAT;
		if (rsa.n) {
			/* The providers recompute the optional CRT acceleration values. */
			struct span value;
			for (unsigned tag = 0x85; tag <= 0x87; tag++)
				if (!take(&rsa, tag, &value) || !value.n)
					return XP_CRYPTO_ERR_FORMAT;
			if (rsa.n)
				return XP_CRYPTO_ERR_FORMAT;
		}
	} else if (!take(&data, 2, &first) || data.n)
		return XP_CRYPTO_ERR_FORMAT;
	if (!first.n || first.n > 1024 || second.n > 1024)
		return XP_CRYPTO_ERR_FORMAT;
	return xp_key_recover_private(key, pub, first.p, first.n, second.p, second.n);
}

static int
decrypt_identity(struct span envelope, struct span password, xp_key_t pub, xp_key_t* key)
{
	struct span set, recipient, content, params, ciphertext, mac;
	struct element auth;
	struct cbc cipher;
	struct kdf kdf = { .digest = XP_DIGEST_SHA1 };
	enum xp_digest_algorithm mac_algorithm;
	if (!integer_is(&envelope, 2) || !take(&envelope, 0x31, &set) || !take(&set, 0xa3, &recipient)
	    || set.n || !take(&envelope, 0x30, &content) || !take(&envelope, 4, &mac)
	    || envelope.n || !OID(&content, PKCS "\x07\x01") || !next(&content, &auth) || auth.tag != 0x30
	    || !take(&content, 0x80, &ciphertext) || content.n || !ciphertext.n || ciphertext.n > 16384
	    || !OID(&auth.body, PKCS "\x09\x10\x03\x0f")
	    || !take(&auth.body, 0x30, &params) || auth.body.n || !params.n)
		return XP_CRYPTO_ERR_UNSUPPORTED;
	bool default_prf = params.p[0] != 0xa0;
	if (!default_prf && (!read_kdf(&params, &kdf) || kdf.salt.n || kdf.iterations != 1))
		return XP_CRYPTO_ERR_UNSUPPORTED;
	if (!read_cbc(&params, &cipher) || ciphertext.n % cipher.iv.n
	    || !read_hmac(&params, &mac_algorithm) || params.n
	    || mac.n != (mac_algorithm == XP_DIGEST_SHA1 ? 20u : 32u))
		return XP_CRYPTO_ERR_UNSUPPORTED;

	unsigned char secret[64], mac_key[32], enc_key[32];
	size_t secret_len = 0;
	unsigned char* clear = NULL;
	int st = unwrap(recipient, password, secret, &secret_len);
	if (st == XP_CRYPTO_OK)
		st = xp_kdf_pbkdf2(kdf.digest, secret, secret_len, "authentication", 14, 1, mac_key, mac.n);
	if (st == XP_CRYPTO_OK)
		st = verify_mac(mac_algorithm, mac_key, auth.encoded, ciphertext, mac);
	if (st == XP_CRYPTO_OK)
		st = xp_kdf_pbkdf2(kdf.digest, secret, secret_len, "encryption", 10, 1, enc_key, cipher.key_len);
	if (st == XP_CRYPTO_OK) {
		clear = malloc(ciphertext.n + 16);
		st = clear ? cbc_decrypt(&cipher, enc_key, cipher.iv.p, ciphertext, clear)
			   : XP_CRYPTO_ERR;
	}
	if (st == XP_CRYPTO_OK) {
		size_t pad = clear[ciphertext.n - 1];
		if (!pad || pad > cipher.iv.n)
			st = XP_CRYPTO_ERR_FORMAT;
		for (size_t i = 0; st == XP_CRYPTO_OK && i < pad; i++)
			if (clear[ciphertext.n - 1 - i] != pad)
				st = XP_CRYPTO_ERR_FORMAT;
		if (st == XP_CRYPTO_OK)
			st = restore_components((struct span) { clear, ciphertext.n - pad }, default_prf, pub, key);
	}
	if (clear) {
		xp_ca_scrub_memory(clear, ciphertext.n + 16);
		free(clear);
	}
	xp_ca_scrub_memory(secret, sizeof(secret));
	xp_ca_scrub_memory(mac_key, sizeof(mac_key));
	xp_ca_scrub_memory(enc_key, sizeof(enc_key));
	return st;
}

struct stored_object {
	struct span label, id;
	struct element value;
};

static bool
object_fields(struct span record, struct stored_object* out)
{
	struct span common, attributes, type, sequence;
	if (!take(&record, 0x30, &common) || !take(&record, 0x30, &attributes)
	    || !take(&attributes, 4, &out->id) || !out->id.n)
		return false;
	out->label = (struct span) { 0 };
	if (common.n && common.p[0] == 12 && !take(&common, 12, &out->label))
		return false;
	if (record.n && record.p[0] == 0xa0 && !take(&record, 0xa0, &type))
		return false;
	if (!take(&record, 0xa1, &type) || record.n || !take(&type, 0x30, &sequence) || type.n)
		return false;
	if (sequence.n && sequence.p[0] == 0xa0) {
		struct span direct;
		if (!take(&sequence, 0xa0, &direct))
			return false;
		return next(&direct, &out->value) && !direct.n;
	}
	return next(&sequence, &out->value);
}

static bool
container(struct span file, struct span* groups)
{
	struct span seq, wrapper, objects;
	return take(&file, 0x30, &seq) && !file.n && OID(&seq, PKCS "\x0f\x03\x01")
	    && take(&seq, 0xa0, &wrapper) && !seq.n && take(&wrapper, 0x30, &objects) && !wrapper.n
	    && integer_is(&objects, 0) && take(&objects, 0x30, groups) && !objects.n;
}

bool
xp_pkcs15_recognized(const void* data, size_t len)
{
	struct span groups;
	return data != NULL && container((struct span) { data, len }, &groups);
}

/* Account for every public object before retiring a store, including issuers
 * without a private-key label. The public data in a PKCS #15 key record is an
 * implicitly tagged SubjectPublicKeyInfo. Hash it with its normal DER tag. */
static int
public_object_digest(const struct stored_object *object, bool certificate, unsigned char out[32])
{
	const struct span der = object->value.encoded;
	size_t len = 32;
	if (certificate || object->value.tag == 0x30) {
		if (object->value.tag != 0x30)
			return XP_CRYPTO_ERR_FORMAT;
		return xp_digest(XP_DIGEST_SHA256, der.p, der.n, out, &len);
	}
	if (object->value.tag != 0xa1)
		return XP_CRYPTO_ERR_FORMAT;
	const unsigned char sequence = 0x30;
	xp_digest_t digest = xp_digest_create(XP_DIGEST_SHA256);
	if (!digest)
		return XP_CRYPTO_ERR;
	int status = xp_digest_update(digest, &sequence, 1);
	if (status == XP_CRYPTO_OK)
		status = xp_digest_update(digest, der.p + 1, der.n - 1);
	if (status == XP_CRYPTO_OK)
		status = xp_digest_final(digest, out, &len);
	xp_digest_free(digest);
	return status;
}

int
xp_pkcs15_visit(const void *data, size_t len, xp_pkcs15_label_cb visit,
                xp_pkcs15_public_cb check, void *context)
{
	struct span groups;
	if (!data || (!visit && !check) || !container((struct span){data, len}, &groups))
		return XP_CRYPTO_ERR_FORMAT;
	size_t key_count = 0;
	while (groups.n != 0) {
		struct element group;
		struct span records;
		if (!next(&groups, &group))
			return XP_CRYPTO_ERR_FORMAT;
		bool private_keys = group.tag == 0xa0;
		bool certificates = group.tag >= 0xa4 && group.tag <= 0xa6;
		if (!private_keys && group.tag != 0xa1 && !certificates)
			return XP_CRYPTO_ERR_UNSUPPORTED;
		if ((private_keys && !visit) || (!private_keys && !check))
			continue;
		if (!take(&group.body, 0xa0, &records) || group.body.n)
			return XP_CRYPTO_ERR_FORMAT;
		while (records.n) {
			struct element record;
			struct stored_object object;
			if (!next(&records, &record) || !object_fields(record.body, &object))
				return XP_CRYPTO_ERR_FORMAT;
			int status;
			if (private_keys) {
				if (!object.label.n || object.label.n > 256 ||
				    memchr(object.label.p, 0, object.label.n) || ++key_count > 256)
					return XP_CRYPTO_ERR_FORMAT;
				char label[257];
				memcpy(label, object.label.p, object.label.n);
				label[object.label.n] = 0;
				status = visit(label, context);
			} else {
				unsigned char fingerprint[32];
				status = public_object_digest(&object, certificates, fingerprint);
				if (status == XP_CRYPTO_OK)
					status = check(certificates, fingerprint, context);
			}
			if (status != XP_CRYPTO_OK)
				return status;
		}
	}
	return visit && !key_count ? XP_CRYPTO_ERR_UNSUPPORTED : XP_CRYPTO_OK;
}

struct identity {
	struct span name, id, protected_key;
	xp_key_t pub;
	xp_ca_cert_t* certs;
	size_t count, leaf;
};

static int
read_object(struct identity* identity, unsigned kind, struct stored_object object, bool private_only)
{
	if (private_only) {
		if (!object.label.n || !same(object.label, identity->name))
			return XP_CRYPTO_OK;
		if (identity->protected_key.n)
			return XP_CRYPTO_ERR_CONFLICT;
		if (object.value.tag != 0xa4)
			return XP_CRYPTO_ERR_UNSUPPORTED;
		identity->id = object.id;
		identity->protected_key = object.value.body;
		return XP_CRYPTO_OK;
	}
	bool matches = same(object.id, identity->id);
	if (kind == 0xa1) {
		if (!matches)
			return XP_CRYPTO_OK;
		if (identity->pub)
			return XP_CRYPTO_ERR_CONFLICT;
		if (object.value.tag != 0xa1 && object.value.tag != 0x30)
			return XP_CRYPTO_ERR_FORMAT;
		/* ObjectValue.direct retags SubjectPublicKeyInfo with [1]. */
		size_t len = object.value.encoded.n;
		unsigned char* der = malloc(len);
		if (!der)
			return XP_CRYPTO_ERR;
		memcpy(der, object.value.encoded.p, len);
		der[0] = 0x30;
		int st = xp_key_import_spki_der(&identity->pub, der, len);
		free(der);
		return st;
	}
	if (matches && identity->leaf != SIZE_MAX)
		return XP_CRYPTO_ERR_CONFLICT;
	if (object.value.tag != 0x30 || identity->count >= 256)
		return XP_CRYPTO_ERR_FORMAT;
	xp_ca_cert_t cert = NULL;
	int st = xp_ca_cert_import_der(&cert, object.value.encoded.p, object.value.encoded.n);
	if (st != XP_CRYPTO_OK)
		return st;
	xp_ca_cert_t* items = realloc(identity->certs, (identity->count + 1) * sizeof(*items));
	if (items == NULL) {
		xp_ca_cert_free(cert);
		return XP_CRYPTO_ERR;
	}
	identity->certs = items;
	identity->certs[identity->count] = cert;
	if (matches)
		identity->leaf = identity->count;
	identity->count++;
	return XP_CRYPTO_OK;
}

static int
scan(struct span groups, struct identity* identity, bool private_only)
{
	while (groups.n) {
		struct element group;
		struct span records;
		if (!next(&groups, &group))
			return XP_CRYPTO_ERR_FORMAT;
		if (private_only ? group.tag != 0xa0
				 : (group.tag != 0xa1 && (group.tag < 0xa4 || group.tag > 0xa6)))
			continue;
		if (!take(&group.body, 0xa0, &records) || group.body.n)
			return XP_CRYPTO_ERR_FORMAT;
		while (records.n) {
			struct element record;
			struct stored_object object;
			if (!next(&records, &record) || !object_fields(record.body, &object))
				return XP_CRYPTO_ERR_FORMAT;
			int st = read_object(identity, group.tag, object, private_only);
			if (st != XP_CRYPTO_OK)
				return st;
		}
	}
	return XP_CRYPTO_OK;
}


int
xp_pkcs15_import_identity(const void* data, size_t len, const char* label, const void* password,
    size_t password_len, xp_key_t* key, xp_ca_cert_t** chain, size_t* count)
{
	if (!key || !chain || !count)
		return XP_CRYPTO_ERR_INVALID;
	*key = NULL;
	*chain = NULL;
	*count = 0;
	if (!data || len > 16u * 1024 * 1024 || !label || !label[0] || !password || !password_len)
		return XP_CRYPTO_ERR_INVALID;
	struct span groups;
	if (!container((struct span) { data, len }, &groups))
		return XP_CRYPTO_ERR_FORMAT;
	struct identity identity
	    = { .name = { (const unsigned char*)label, strlen(label) }, .leaf = SIZE_MAX };
	int st = scan(groups, &identity, true);
	if (st == XP_CRYPTO_OK && !identity.protected_key.n)
		st = XP_CRYPTO_ERR_NOT_FOUND;
	if (st == XP_CRYPTO_OK)
		st = scan(groups, &identity, false);
	if (st == XP_CRYPTO_OK && identity.leaf != SIZE_MAX) {
		xp_key_t leaf_key = NULL;
		st = xp_ca_cert_get_public_key(&leaf_key, identity.certs[identity.leaf]);
		if (st == XP_CRYPTO_OK && identity.pub) {
			unsigned char expected[32], actual[32];
			size_t expected_len = sizeof(expected), actual_len = sizeof(actual);
			st = xp_key_fingerprint_sha256(identity.pub, expected, &expected_len);
			if (st == XP_CRYPTO_OK)
				st = xp_key_fingerprint_sha256(leaf_key, actual, &actual_len);
			if (st == XP_CRYPTO_OK
			    && (actual_len != expected_len || memcmp(actual, expected, actual_len) != 0))
				st = XP_CRYPTO_ERR_VERIFY;
		}
		xp_key_release(identity.pub);
		identity.pub = leaf_key;
	}
	if (st == XP_CRYPTO_OK && identity.pub == NULL)
		st = XP_CRYPTO_ERR_FORMAT;
	xp_key_t recovered = NULL;
	if (st == XP_CRYPTO_OK)
		st = decrypt_identity(identity.protected_key, (struct span) { password, password_len },
		    identity.pub, &recovered);
	if (st == XP_CRYPTO_OK && identity.leaf != SIZE_MAX)
		st = xp_ca_take_chain(identity.certs, identity.count, identity.leaf, chain, count);
	if (st == XP_CRYPTO_OK)
		*key = recovered;
	else
		xp_key_release(recovered);
	xp_key_release(identity.pub);
	xp_ca_cert_chain_free(identity.certs, identity.count);
	return st;
}
