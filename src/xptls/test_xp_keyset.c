#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

#include "genwrap.h"
#include "xp_keyset.h"
#include "xp_sign.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s (%s)\n", \
										  __FILE__, __LINE__, #x, xp_crypto_status_string(status)); goto fail; } } while (0)

static int
secret(void *context, void *out, size_t size, size_t *len) {
	const char *value = context;
	size_t      required = strlen(value);
	if (len == NULL)
		return -1;
	*len = required;
	if (out == NULL)
		return 0;
	if (size < required)
		return -1;
	memcpy(out, value, required);
	return 0;
}

static int
exercise(const char *path, enum xp_keyset_format format,
         xp_key_t key, xp_ca_cert_t cert) {
	const char *            password = "keyset test password";
	int                     status = 0;
	struct xp_keyset_config config = {path, XP_KEYSET_CREATE, format,
		                              secret, (void *)password, NULL};
	xp_keyset_t             set = NULL;
	xp_key_t                loaded = NULL;
	xp_ca_cert_t *          chain = NULL;
	size_t                  chain_count = 0;
	unsigned char           first[32], second[32];
	size_t                  first_len = sizeof(first), second_len = sizeof(second);
	CHECK((status = xp_keyset_create_identity(&config, "identity", key, &cert, 1)) == XP_CRYPTO_OK);
	CHECK((status = xp_keyset_create_identity(&config, "other", key, &cert, 1)) == XP_CRYPTO_ERR_CONFLICT);
	if (format == XP_KEYSET_FORMAT_PKCS12) {
		config.mode = XP_KEYSET_READ_ONLY;
		config.password_context = (void *)"wrong password";
		CHECK((status = xp_keyset_open(&set, &config))
		      == XP_CRYPTO_ERR_AUTHORIZATION && set == NULL);
		config.password_context = (void *)password;
	}
	config.mode = XP_KEYSET_READ_ONLY;
	CHECK((status = xp_keyset_open(&set, &config)) == XP_CRYPTO_OK);
	CHECK((status = xp_keyset_get_private_key(&loaded, set, "identity")) == XP_CRYPTO_OK);
	CHECK((status = xp_key_fingerprint_sha256(key, first, &first_len)) == XP_CRYPTO_OK);
	CHECK((status = xp_key_fingerprint_sha256(loaded, second, &second_len)) == XP_CRYPTO_OK);
	CHECK(first_len == second_len && memcmp(first, second, first_len) == 0);
	CHECK((status = xp_keyset_get_certificate_chain(&chain, &chain_count, set,
	                                                "identity")) == XP_CRYPTO_OK && chain_count == 1);
	CHECK((status = xp_keyset_delete(set, "identity",
	                                 XP_KEYSET_PRIVATE_KEY)) == XP_CRYPTO_ERR_READ_ONLY);
	xp_ca_cert_chain_free(chain, chain_count);
	chain = NULL;
	chain_count = 0;
	xp_key_release(loaded);
	loaded = NULL;
	xp_keyset_close(set);
	set = NULL;
	config.mode = XP_KEYSET_READ_WRITE;
	CHECK((status = xp_keyset_open(&set, &config)) == XP_CRYPTO_OK);
	if (format == XP_KEYSET_FORMAT_PKCS12) {
		CHECK((status = xp_keyset_delete(set, "identity",
		                                 XP_KEYSET_PRIVATE_KEY)) == XP_CRYPTO_OK);
		CHECK((status = xp_keyset_get_private_key(&loaded, set,
		                                          "identity")) == XP_CRYPTO_ERR_NOT_FOUND);
		xp_keyset_close(set);
		set = NULL;
		config.mode = XP_KEYSET_READ_ONLY;
		CHECK((status = xp_keyset_open(&set, &config)) == XP_CRYPTO_OK);
		CHECK((status = xp_keyset_get_certificate_chain(&chain, &chain_count,
		                                                set, "identity")) == XP_CRYPTO_OK
		      && chain_count == 1);
		xp_ca_cert_chain_free(chain, chain_count);
		chain = NULL;
		chain_count = 0;
		xp_keyset_close(set);
		set = NULL;
		config.mode = XP_KEYSET_READ_WRITE;
		CHECK((status = xp_keyset_open(&set, &config)) == XP_CRYPTO_OK);
		CHECK((status = xp_keyset_delete(set, "identity",
		                                 XP_KEYSET_CERTIFICATE_CHAIN)) == XP_CRYPTO_OK);
		xp_keyset_close(set);
		set = NULL;
		config.mode = XP_KEYSET_READ_ONLY;
		CHECK((status = xp_keyset_open(&set, &config)) == XP_CRYPTO_OK);
		CHECK((status = xp_keyset_get_certificate_chain(&chain, &chain_count,
		                                                set, "identity")) == XP_CRYPTO_ERR_NOT_FOUND);
	} else {
		CHECK((status = xp_keyset_delete(set, "identity",
		                                 XP_KEYSET_CERTIFICATE_CHAIN)) == XP_CRYPTO_OK);
		CHECK((status = xp_keyset_get_certificate_chain(&chain, &chain_count,
		                                                set, "identity")) == XP_CRYPTO_ERR_NOT_FOUND);
	}
	xp_keyset_close(set);
	remove(path);
	char lock[512];
	snprintf(lock, sizeof(lock), "%s.lock", path);
	remove(lock);
	return 0;
fail:
	xp_ca_cert_chain_free(chain, chain_count);
	xp_key_release(loaded);
	if (set)
		xp_keyset_close(set);
	remove(path);
	{
		char lock[512];
		snprintf(lock, sizeof(lock), "%s.lock", path);
		remove(lock);
	}
	return 1;
}

static bool
expected_sha256(const unsigned char digest[32], const char *expected)
{
	char text[65];
	for (size_t i = 0; i < 32; ++i)
		snprintf(text + 2 * i, 3, "%02x", (unsigned)digest[i]);
	return strcmp(text, expected) == 0;
}

static int
exercise_pkcs15(const char *path, const char *label, const char *password, const char *fingerprint,
                enum xp_sign_algorithm algorithm, const char **certificates, size_t count)
{
	struct xp_keyset_config config = {.path = path, .mode = XP_KEYSET_READ_ONLY,
	    .password = secret, .password_context = (void *)"wrong password"};
	xp_keyset_t set = NULL;
	xp_key_t key = NULL;
	xp_ca_cert_t *chain = NULL;
	size_t loaded_count = 0;
	int status = xp_keyset_open(&set, &config);
	CHECK(status == XP_CRYPTO_ERR_AUTHORIZATION && set == NULL);
	config.password_context = (void *)password;
	CHECK((status = xp_keyset_open(&set, &config)) == XP_CRYPTO_OK);
	CHECK((status = xp_keyset_get_private_key(&key, set, label)) == XP_CRYPTO_OK);
	unsigned char digest[32], signature[512];
	size_t len = sizeof(digest), signature_len = sizeof(signature);
	CHECK(xp_key_fingerprint_sha256(key, digest, &len) == XP_CRYPTO_OK);
	CHECK(len == sizeof(digest) && expected_sha256(digest, fingerprint));
	CHECK(xp_sign(key, algorithm, XP_SIGNATURE_ENCODING_STANDARD, "migration", 9, signature, &signature_len) == XP_CRYPTO_OK);
	CHECK(xp_verify(key, algorithm, XP_SIGNATURE_ENCODING_STANDARD, "migration", 9, signature, signature_len) == XP_CRYPTO_OK);
	status = xp_keyset_get_certificate_chain(&chain, &loaded_count, set, label);
	CHECK(status == (count ? XP_CRYPTO_OK : XP_CRYPTO_ERR_NOT_FOUND));
	CHECK(count == loaded_count);
	for (size_t i = 0; i < loaded_count; ++i) {
		len = sizeof(digest);
		CHECK(xp_ca_cert_get_fingerprint(chain[i], XP_DIGEST_SHA256, digest, &len) == XP_CRYPTO_OK);
		CHECK(len == sizeof(digest) && expected_sha256(digest, certificates[i]));
	}
	status = XP_CRYPTO_OK;
	xp_ca_cert_chain_free(chain, loaded_count);
	xp_key_release(key);
	xp_keyset_close(set);
	return 0;
fail:
	xp_ca_cert_chain_free(chain, loaded_count);
	xp_key_release(key);
	xp_keyset_close(set);
	return 1;
}

static int
copy_fixture(const char *source, const char *dest)
{
	FILE *in = fopen(source, "rb");
	if (in == NULL) return 1;
	FILE *out = fopen(dest, "wb");
	if (out == NULL) { fclose(in); return 1; }
	unsigned char buffer[4096];
	size_t len;
	bool ok = true;
	while ((len = fread(buffer, 1, sizeof(buffer), in)) != 0) {
		if (fwrite(buffer, 1, len, out) != len) { ok = false; break; }
	}
	ok = !ferror(in) && ok;
	fclose(in);
	return fclose(out) != 0 || !ok;
}

static int
exercise_migration(void)
{
	char previous[128], dest[128], backup[160], lock[160];
	snprintf(previous, sizeof(previous), "xptls-legacy-%ld.key", (long)getpid());
	snprintf(dest, sizeof(dest), "xptls-tls-%ld.keys", (long)getpid());
	snprintf(backup, sizeof(backup), "%s.cryptlib", previous);
	snprintf(lock, sizeof(lock), "%s.lock", dest);
	const char *fixture = TEST_DATA "/tls-ecdsa-chain.p15";
	int status = 0, result = 1;
	struct xp_keyset_config config = {.path = dest, .mode = XP_KEYSET_CREATE,
	    .password = secret, .password_context = (void *)"wrong password"};
	CHECK(copy_fixture(fixture, previous) == 0);
	CHECK((status = xp_keyset_migrate(&config, previous, "ssl_cert", "tls")) == XP_CRYPTO_ERR_AUTHORIZATION);
	CHECK(access(previous, F_OK) == 0 && access(dest, F_OK) != 0 && access(backup, F_OK) != 0);
	config.password_context = (void *)"TestSystem";
	/* An occupied backup must survive. Completing the import is retryable. */
	CHECK(copy_fixture(TEST_DATA "/ssh-rsa.p15", backup) == 0);
	CHECK((status = xp_keyset_migrate(&config, previous, "ssl_cert", "tls")) == XP_CRYPTO_ERR_CONFLICT);
	CHECK(access(previous, F_OK) == 0);
	CHECK(remove(backup) == 0);
	CHECK((status = xp_keyset_migrate(&config, previous, "ssl_cert", "tls")) == XP_CRYPTO_OK);
	CHECK(access(previous, F_OK) != 0 && access(backup, F_OK) == 0);
	struct xp_keyset_config reopened = config;
	reopened.mode = XP_KEYSET_READ_ONLY;
	xp_keyset_t set = NULL;
	CHECK((status = xp_keyset_open(&set, &reopened)) == XP_CRYPTO_OK);
	xp_key_t key = NULL;
	status = xp_keyset_get_private_key(&key, set, "tls");
	xp_keyset_close(set);
	xp_key_release(key);
	CHECK(status == XP_CRYPTO_OK);
	/* The same path with a different key must never replace the committed identity. */
	CHECK(copy_fixture(TEST_DATA "/ssh-rsa.p15", previous) == 0);
	CHECK((status = xp_keyset_migrate(&config, previous, "ssh_server", "tls")) == XP_CRYPTO_ERR_CONFLICT);
	CHECK(access(previous, F_OK) == 0);
	result = 0;
fail:
	remove(previous);
	remove(dest);
	remove(backup);
	remove(lock);
	return result;
}

static int
exercise_ssh_migration(void)
{
	char previous[128], dest[128], backup[160], lock[160];
	snprintf(previous, sizeof(previous), "xptls-ssh-%ld.key", (long)getpid());
	snprintf(dest, sizeof(dest), "xptls-ssh-%ld.pem", (long)getpid());
	snprintf(backup, sizeof(backup), "%s.cryptlib", previous);
	snprintf(lock, sizeof(lock), "%s.lock", dest);
	struct xp_keyset_config config = {.path = dest, .mode = XP_KEYSET_CREATE,
	    .format = XP_KEYSET_FORMAT_PKCS8_PEM, .password = secret, .password_context = (void *)"TestSystem"};
	xp_key_t key = NULL;
	int result = 1, status = 0;
	CHECK(copy_fixture(TEST_DATA "/tls-ecdsa-chain.p15", previous) == 0);
	CHECK((status = xp_keyset_migrate(&config, previous, "ssl_cert", "default")) == XP_CRYPTO_ERR_CONFLICT);
	CHECK(access(previous, F_OK) == 0 && access(dest, F_OK) != 0 && access(backup, F_OK) != 0);
	CHECK(copy_fixture(TEST_DATA "/ssh-rsa.p15", previous) == 0);
	CHECK((status = xp_keyset_migrate(&config, previous, "ssh_server", "default")) == XP_CRYPTO_OK);
	CHECK(access(previous, F_OK) != 0 && access(backup, F_OK) == 0);
	CHECK((status = xp_key_load_private_pem_file(&key, dest, "wrong password")) != XP_CRYPTO_OK);
	CHECK((status = xp_key_load_private_pem_file(&key, dest, "TestSystem")) == XP_CRYPTO_OK);
	unsigned char fingerprint[32];
	size_t len = sizeof(fingerprint);
	CHECK((status = xp_key_fingerprint_sha256(key, fingerprint, &len)) == XP_CRYPTO_OK);
	CHECK(len == sizeof(fingerprint) && expected_sha256(fingerprint,
	    "23ca9aa1e530da4ca59f429f422908cb2ddc03c05e42851524730d8875a07cf2"));
	result = 0;
fail:
	xp_key_release(key);
	remove(previous);
	remove(backup);
	remove(dest);
	remove(lock);
	return result;
}

static int
exercise_fixture(const char *path) {
	const char *            password = getenv("XPTLS_PKCS12_FIXTURE_PASSWORD");
	if (password == NULL)
		password = "keyset test password";
	struct xp_keyset_config config = {
		.path = path,
		.mode = XP_KEYSET_READ_ONLY,
		.format = XP_KEYSET_FORMAT_PKCS12,
		.password = secret,
		.password_context = (void *)password,
	};
	xp_keyset_t             set = NULL;
	xp_key_t                key = NULL;
	xp_ca_cert_t *          chain = NULL;
	size_t                  count = 0;
	int                     status = xp_keyset_open(&set, &config);
	if (status == XP_CRYPTO_OK)
		status = xp_keyset_get_private_key(&key, set, "identity");
	if (status == XP_CRYPTO_OK)
		status = xp_keyset_get_certificate_chain(&chain, &count, set,
		                                         "identity");
	xp_ca_cert_chain_free(chain, count);
	xp_key_release(key);
	if (set != NULL)
		xp_keyset_close(set);
	if (status != XP_CRYPTO_OK || count == 0) {
		fprintf(stderr, "PKCS#12 fixture import failed: %s\n",
		        xp_crypto_status_string(status));
		return 1;
	}
	return 0;
}

static int
exercise_rotation(const char *path, xp_key_t first, xp_ca_cert_t cert, xp_key_t next, xp_ca_cert_t next_cert)
{
	struct xp_keyset_config cfg = {.path = path, .mode = XP_KEYSET_CREATE,
	    .password = secret, .password_context = (void *)"renewal"};
	char backup[512];
	snprintf(backup, sizeof(backup), "%s.before-recovery", path);
	int status = 0, result = 1;
	xp_keyset_t set = NULL;
	xp_ca_cert_t *chain = NULL;
	size_t count = 0;
	const char *label = NULL;
#ifndef _WIN32
	/* Recovery must leave a symlink untouched, with no backup published. */
	struct stat link_info;
	CHECK(symlink("missing-keyset", path) == 0);
	cfg.mode = XP_KEYSET_READ_WRITE;
	CHECK((status = xp_keyset_recover_identity(&cfg, "tls", first, &cert, 1, false)) == XP_CRYPTO_ERR_IO);
	CHECK(lstat(path, &link_info) == 0 && S_ISLNK(link_info.st_mode));
	CHECK(lstat(backup, &link_info) != 0 && errno == ENOENT);
	CHECK(unlink(path) == 0);
	cfg.mode = XP_KEYSET_CREATE;
#endif
	CHECK((status = xp_keyset_store_identity(&cfg, "tls", first, &cert, 1, false)) == XP_CRYPTO_OK);
	cfg.mode = XP_KEYSET_READ_WRITE;
	CHECK((status = xp_keyset_open(&set, &cfg)) == XP_CRYPTO_OK);
	CHECK(xp_keyset_sole_key_label(set, &label) == XP_CRYPTO_OK && !strcmp(label, "tls"));
	CHECK((status = xp_keyset_add_private_key(set, "other", first)) == XP_CRYPTO_OK);
	CHECK(xp_keyset_sole_key_label(set, &label) == XP_CRYPTO_ERR_CONFLICT && label == NULL);
	xp_keyset_close(set);
	set = NULL;
	CHECK((status = xp_keyset_store_identity(&cfg, "tls", next, &cert, 1, true)) == XP_CRYPTO_ERR_VERIFY);
	CHECK((status = xp_keyset_open(&set, &cfg)) == XP_CRYPTO_OK);
	CHECK((status = xp_keyset_get_certificate_chain(&chain, &count, set, "tls")) == XP_CRYPTO_OK && count == 1);
	unsigned char hash[32], expected[32];
	size_t len = sizeof(hash), size = sizeof(expected);
	CHECK(xp_ca_cert_get_fingerprint(chain[0], XP_DIGEST_SHA256, hash, &len) == XP_CRYPTO_OK);
	CHECK(xp_ca_cert_get_fingerprint(cert, XP_DIGEST_SHA256, expected, &size) == XP_CRYPTO_OK);
	CHECK(len == size && memcmp(hash, expected, size) == 0);
	xp_ca_cert_chain_free(chain, count);
	chain = NULL;
	xp_keyset_close(set);
	set = NULL;
	CHECK((status = xp_keyset_store_identity(&cfg, "tls", next, &next_cert, 1, true)) == XP_CRYPTO_OK);
#ifndef _WIN32
	struct stat st;
	CHECK(stat(path, &st) == 0 && (st.st_mode & 0777) == 0640);
#endif
	CHECK((status = xp_keyset_open(&set, &cfg)) == XP_CRYPTO_OK);
	CHECK(xp_keyset_sole_key_label(set, &label) == XP_CRYPTO_ERR_CONFLICT);
	CHECK((status = xp_keyset_get_certificate_chain(&chain, &count, set, "tls")) == XP_CRYPTO_OK && count == 1);
	CHECK(xp_ca_cert_get_fingerprint(chain[0], XP_DIGEST_SHA256, hash, &len) == XP_CRYPTO_OK);
	CHECK(xp_ca_cert_get_fingerprint(next_cert, XP_DIGEST_SHA256, expected, &size) == XP_CRYPTO_OK);
	CHECK(len == size && memcmp(hash, expected, size) == 0);
	xp_keyset_close(set);
	set = NULL;

	/* Recover a store whose original password is no longer known to the writer. */
	cfg.password_context = (void *)"replacement";
	CHECK((status = xp_keyset_recover_identity(&cfg, "recovered", first, &next_cert, 1, false)) == XP_CRYPTO_ERR_VERIFY);
	CHECK(access(backup, F_OK) != 0);
	CHECK((status = xp_keyset_recover_identity(&cfg, "recovered", first, &cert, 1, false)) == XP_CRYPTO_OK);
	CHECK((status = xp_keyset_recover_identity(&cfg, "second", next, &next_cert, 1, false)) == XP_CRYPTO_ERR_CONFLICT);
	cfg.mode = XP_KEYSET_READ_ONLY;
	CHECK((status = xp_keyset_open(&set, &cfg)) == XP_CRYPTO_OK);
	CHECK(xp_keyset_sole_key_label(set, &label) == XP_CRYPTO_OK && !strcmp(label, "recovered"));
	xp_keyset_close(set);
	set = NULL;
	cfg.path = backup;
	cfg.password_context = (void *)"renewal";
	CHECK((status = xp_keyset_open(&set, &cfg)) == XP_CRYPTO_OK);
	CHECK(xp_keyset_sole_key_label(set, &label) == XP_CRYPTO_ERR_CONFLICT);
	xp_ca_cert_chain_free(chain, count);
	chain = NULL;
	count = 0;
	CHECK((status = xp_keyset_get_certificate_chain(&chain, &count, set, "tls")) == XP_CRYPTO_OK && count == 1);
	len = sizeof(hash);
	CHECK(xp_ca_cert_get_fingerprint(chain[0], XP_DIGEST_SHA256, hash, &len) == XP_CRYPTO_OK);
	CHECK(len == size && memcmp(hash, expected, size) == 0);
	result = 0;
fail:
	xp_ca_cert_chain_free(chain, count);
	xp_keyset_close(set);
	remove(backup);
	remove(path);
	char lock[512];
	snprintf(lock, sizeof(lock), "%s.lock", path);
	remove(lock);
	return result;
}

static int
exercise_password_change(const char *path, xp_key_t key, xp_ca_cert_t cert, xp_key_t pending)
{
	char copy[256], lock[280], stored_path[256];
	snprintf(copy, sizeof(copy), "%s.next", path);
	snprintf(stored_path, sizeof(stored_path), "%s.stored", path);
	struct xp_key_store_config store = {
		.policy = XP_KEY_STORAGE_FILE,
		.file_path = stored_path,
		.authorize = secret,
		.authorize_context = (void *)"stored password",
	};
	xp_key_t stored = NULL;
	struct xp_keyset_config cfg = {path, XP_KEYSET_CREATE, XP_KEYSET_FORMAT_MANIFEST,
	    secret, (void *)"original password", NULL};
	struct xp_keyset_config next = cfg;
	next.path = copy;
	next.password_context = (void *)"new password";
	xp_keyset_t source = NULL, reopened = NULL;
	xp_key_t loaded = NULL;
	int result = 1;
	int status = xp_keyset_create_identity(&cfg, "tls", key, &cert, 1);
	CHECK(status == XP_CRYPTO_OK);
	cfg.mode = XP_KEYSET_READ_WRITE;
	CHECK((status = xp_keyset_open(&source, &cfg)) == XP_CRYPTO_OK);
	CHECK((status = xp_key_import_stored(&stored, &store, pending)) == XP_CRYPTO_OK);
	CHECK((status = xp_keyset_add_private_key(source, "reference", stored)) == XP_CRYPTO_OK);
	/* Reusing a label for an inline key must discard the old reference flag. */
	CHECK((status = xp_keyset_add_private_key(source, "pending", stored)) == XP_CRYPTO_OK);
	CHECK((status = xp_keyset_delete(source, "pending", XP_KEYSET_PRIVATE_KEY)) == XP_CRYPTO_OK);
	CHECK((status = xp_keyset_add_private_key(source, "pending", pending)) == XP_CRYPTO_OK);
	CHECK((status = xp_keyset_add_certificate_chain(source, "trusted", &cert, 1)) == XP_CRYPTO_OK);
	CHECK((status = xp_keyset_reencrypt_copy(source, &next, true)) == XP_CRYPTO_OK);
	CHECK(xp_keyset_reencrypt_copy(source, &next, true) == XP_CRYPTO_ERR_CONFLICT);
	next.mode = XP_KEYSET_READ_ONLY;
	CHECK((status = xp_keyset_open(&reopened, &next)) == XP_CRYPTO_OK);
	CHECK((status = xp_keyset_get_private_key(&loaded, reopened, "pending")) == XP_CRYPTO_OK);
	unsigned char expect[32], actual[32];
	size_t n = sizeof(expect), m = sizeof(actual);
	CHECK(xp_key_fingerprint_sha256(pending, expect, &n) == XP_CRYPTO_OK);
	CHECK(xp_key_fingerprint_sha256(loaded, actual, &m) == XP_CRYPTO_OK);
	CHECK(n == sizeof(expect) && m == n && !memcmp(expect, actual, n));
	xp_keyset_close(reopened);
	reopened = NULL;
	next.password_context = cfg.password_context;
	CHECK(xp_keyset_open(&reopened, &next) != XP_CRYPTO_OK && reopened == NULL);
#ifndef _WIN32
	struct stat st;
	CHECK(stat(copy, &st) == 0 && (st.st_mode & 0777) == 0640);
#endif
	result = 0;
fail:
	xp_key_release(stored);
	remove(stored_path);
	xp_key_release(loaded);
	xp_keyset_close(reopened);
	xp_keyset_close(source);
	remove(copy);
	snprintf(lock, sizeof(lock), "%s.lock", copy);
	remove(lock);
	remove(path);
	snprintf(lock, sizeof(lock), "%s.lock", path);
	remove(lock);
	return result;
}

/* A PKCS#8 file cannot be published until the caller supplies the key. */
static int
exercise_create_conflict(const char *path, xp_key_t key)
{
	struct xp_keyset_config cfg = {path, XP_KEYSET_CREATE, XP_KEYSET_FORMAT_PKCS8_PEM,
	    secret, (void *)"test password", NULL};
	xp_keyset_t set = NULL;
	FILE *file = NULL;
	int status = xp_keyset_open(&set, &cfg);
	int result = 1;
	CHECK(status == XP_CRYPTO_OK);
	file = fopen(path, "wb");
	CHECK(file && fputc('X', file) != EOF);
	int closed = fclose(file);
	file = NULL;
	CHECK(closed == 0);
	CHECK((status = xp_keyset_add_private_key(set, "default", key)) == XP_CRYPTO_ERR_CONFLICT);
	file = fopen(path, "rb");
	CHECK(file && fgetc(file) == 'X' && fgetc(file) == EOF && !ferror(file));
	result = 0;
fail:
	if (file)
		fclose(file);
	xp_keyset_close(set);
	remove(path);
	char lock[512];
	snprintf(lock, sizeof(lock), "%s.lock", path);
	remove(lock);
	return result;
}

static int
exercise_mismatch(const char *path, xp_key_t key,
                  xp_ca_cert_t wrong_certificate) {
	const char *            password = "keyset test password";
	struct xp_keyset_config config = {
		.path = path,
		.mode = XP_KEYSET_CREATE,
		.format = XP_KEYSET_FORMAT_MANIFEST,
		.password = secret,
		.password_context = (void *)password,
	};
	xp_keyset_t             set = NULL;
	int                     status = xp_keyset_create_identity(&config, "identity", key, &wrong_certificate, 1);
	if (status != XP_CRYPTO_ERR_VERIFY || access(path, F_OK) == 0)
		return 1;
	status = xp_keyset_open(&set, &config);
	if (status == XP_CRYPTO_OK)
		status = xp_keyset_add_private_key(set, "identity", key);
	if (status == XP_CRYPTO_OK
	    && xp_keyset_add_certificate_chain(set, "identity",
	                                       &wrong_certificate, 1) != XP_CRYPTO_ERR_VERIFY)
		status = XP_CRYPTO_ERR;
	if (set != NULL)
		xp_keyset_close(set);
	remove(path);
	char lock[512];
	snprintf(lock, sizeof(lock), "%s.lock", path);
	remove(lock);
	return status == XP_CRYPTO_OK ? 0 : 1;
}

int
main(void) {
	int                        status = 0, result = 1;
	xp_key_t                   key = NULL, wrong_key = NULL;
	xp_ca_cert_t               cert = NULL, wrong_cert = NULL;
	struct xp_key_spec         spec = {XP_KEY_RSA, 2048, XP_KEY_CURVE_NONE};
	const char *               dns[] = {"keyset.example.test"};
	struct xp_ca_issue_request request = {
		.subject = {
			.common_name = "keyset.example.test",
			.dns_names = dns,
			.dns_name_count = 1,
		},
		.policy = {
			.basic_constraints_critical = true,
			.key_usage_critical = true,
			.key_usage = XP_CA_KEY_USE_SIGN,
			.extended_key_usage = XP_CA_EKU_SERVER_AUTH,
			.path_length = -1,
		},
	};
	request.not_before = time(NULL) - 60;
	request.not_after = time(NULL) + 3600;
	CHECK((status = xp_key_generate(&key, &spec)) == XP_CRYPTO_OK);
	CHECK((status = xp_ca_cert_create_self_signed(&cert, key, &request)) == XP_CRYPTO_OK);
	CHECK((status = xp_key_generate(&wrong_key, &spec)) == XP_CRYPTO_OK);
	CHECK((status = xp_ca_cert_create_self_signed(&wrong_cert, wrong_key, &request)) == XP_CRYPTO_OK);
	char manifest[128], p12[128], mismatch[128];
	snprintf(manifest, sizeof(manifest), "xptls-keyset-%ld.manifest", (long)getpid());
	snprintf(p12, sizeof(p12), "xptls-keyset-%ld.p12", (long)getpid());
	snprintf(mismatch, sizeof(mismatch), "xptls-keyset-%ld-mismatch.manifest", (long)getpid());
	CHECK(exercise(manifest, XP_KEYSET_FORMAT_MANIFEST, key, cert) == 0);
	CHECK(exercise(p12, XP_KEYSET_FORMAT_PKCS12, key, cert) == 0);
	CHECK(exercise_mismatch(mismatch, key, wrong_cert) == 0);
	CHECK(exercise_password_change(manifest, key, cert, wrong_key) == 0);
	CHECK(exercise_create_conflict(mismatch, key) == 0);
	CHECK(exercise_rotation(manifest, key, cert, wrong_key, wrong_cert) == 0);
	CHECK(exercise_migration() == 0);
	CHECK(exercise_ssh_migration() == 0);
	/* From Cryptlib 3.4.2 test/keys/{ssh1,server1}.p15. Only the SSH
	 * object's two display labels were changed to the Synchronet label. */
	CHECK(exercise_pkcs15(TEST_DATA "/ssh-rsa-342.p15", "ssh_server", "test",
	    "02bde2ba15c9eca82a6083110952489f0fcfcf27416811030aa827d053e06536",
	    XP_SIGN_RSA_PKCS1_SHA256, NULL, 0) == 0);
	const char *old_chain[] = {
	    "1e4596c8f817b49ddfd5ba9fc0d332ec94c37fe8946e5c60d707b48d719a8bd3",
	    "fd1f3ac2107f8ba0373ae9733fd551971f7d1d9fe03bb88fc8f3e4ca29cf3cdd",
	};
	CHECK(exercise_pkcs15(TEST_DATA "/tls-rsa-342.p15", "Test user key", "test",
	    "baa8906960b3b0b5b1480872bb0822e78a2c2fa926eff7c704eef4c79c8dd62b",
	    XP_SIGN_RSA_PKCS1_SHA256, old_chain, 2) == 0);
	CHECK(exercise_pkcs15(TEST_DATA "/ssh-rsa-345.p15", "ssh_server", "TestSystem",
	    "29183e8a2b1a5000381b71bd3cd77ccf15d28a1daaaf6f3f0045e88352794c05",
	    XP_SIGN_RSA_PKCS1_SHA256, NULL, 0) == 0);
	CHECK(exercise_pkcs15(TEST_DATA "/ssh-rsa.p15", "ssh_server", "TestSystem",
	    "23ca9aa1e530da4ca59f429f422908cb2ddc03c05e42851524730d8875a07cf2",
	    XP_SIGN_RSA_PKCS1_SHA256, NULL, 0) == 0);
	const char *certificates[] = {
	    "189b728842a927d95e865ca01ff22cf24c384bbb9797cbce73c824572cb584eb",
	    "a843aa710d85c34eedbd6590d27154bf1cf8b518cfcc87a427e0cfb0ad972db8",
	};
	CHECK(exercise_pkcs15(TEST_DATA "/tls-ecdsa-chain.p15", "ssl_cert", "TestSystem",
	    "cf69c59e7b3cfc50d5c3b566b739bdc11bb7a65af3e182d36627e6802cda16a3",
	    XP_SIGN_ECDSA_SHA256, certificates, 2) == 0);
	const char *fixture = getenv("XPTLS_PKCS12_FIXTURE");
	if (fixture != NULL)
		CHECK(exercise_fixture(fixture) == 0);
	result = 0;
fail:
	xp_ca_cert_free(wrong_cert);
	xp_ca_cert_free(cert);
	xp_key_release(wrong_key);
	xp_key_release(key);
	return result;
}
