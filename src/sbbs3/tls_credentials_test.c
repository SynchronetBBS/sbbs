/* Standalone Unix test, linked with libsbbs. Pass an
 * empty temporary directory and the path to xptls/testdata/tls-ecdsa-chain.p15. */
#include "tls_credentials.h"
#include "nopen.h"

#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%s:%d: %s\n", \
    __FILE__, __LINE__, #expr); return 1; } } while (0)

/* This executable supplies libsbbs with a clock inside the fixture chain's
 * validity period. The test CA was valid for just two days. */
static time_t test_time = 1797249600; /* 2026-12-14 12:00 UTC */

time_t time(time_t *result)
{
	if (result != NULL)
		*result = test_time;
	return test_time;
}

static int fingerprint(xp_tls_server_credentials_t credentials, unsigned char hash[32], size_t *count)
{
	struct xp_tls_client_identity identity;
	int status = xp_tls_credentials_client_identity(credentials, &identity);
	xp_ca_cert_t *chain = NULL;
	*count = 0;
	if (status == XP_CRYPTO_OK)
		status = xp_ca_cert_chain_import_pem(&chain, count, identity.certificate_chain_pem,
		    identity.certificate_chain_pem_len);
	size_t len = 32;
	if (status == XP_CRYPTO_OK)
		status = xp_ca_cert_get_fingerprint(chain[0], XP_DIGEST_SHA256, hash, &len);
	xp_ca_cert_chain_free(chain, *count);
	return status;
}

int main(int argc, char **argv)
{
	for (int cap = LOG_EMERG; cap <= LOG_DEBUG; cap++) {
		CHECK(sbbs_tls_open_log_level(XP_TLS_OPEN_LOCAL, cap) == LOG_ERR);
		CHECK(sbbs_tls_open_log_level(XP_TLS_OPEN_CLOSED, cap) == LOG_DEBUG);
		CHECK(sbbs_tls_open_log_level(XP_TLS_OPEN_HTTP_REQUEST, cap) == MAX(LOG_INFO, cap));
		CHECK(sbbs_tls_open_log_level(XP_TLS_OPEN_NO_KEY_SHARE, cap) == MAX(LOG_INFO, cap));
		CHECK(sbbs_tls_open_log_level(XP_TLS_OPEN_HANDSHAKE, cap) == MAX(LOG_WARNING, cap));
	}
	CHECK(argc == 3);
	FILE *fixture = fopen(argv[2], "rb");
	CHECK(fixture != NULL && chdir(argv[1]) == 0);
	static scfg_t cfg;
	strcpy(cfg.ctrl_dir, "./");
	strcpy(cfg.sys_pass, "TestSystem");
	strcpy(cfg.sys_inetaddr, "localhost");
	xp_tls_server_credentials_t original = NULL, rotated = NULL;
	CHECK(sbbs_load_tls_credentials(&original, &cfg) == XP_CRYPTO_ERR_NOT_FOUND);
	xp_tls_server_credentials_t cached = NULL;
	CHECK(sbbs_acquire_tls_credentials(&cached, &cfg) == XP_CRYPTO_ERR_NOT_FOUND && cached == NULL);
	FILE *legacy = fopen("ssl.cert", "wbx");
	CHECK(legacy != NULL);
	unsigned char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), fixture)) > 0)
		CHECK(fwrite(buf, 1, n, legacy) == n);
	CHECK(!ferror(fixture) && fclose(fixture) == 0 && fclose(legacy) == 0);
	CHECK(sbbs_load_tls_credentials(&original, &cfg) == XP_CRYPTO_OK);
	/* A new stamp triggers a load. After an initial failure, the same file
	 * must be retried even if neither the stamp nor the recycle flag changes. */
	test_time += 2 * 86400;
	CHECK(sbbs_acquire_tls_credentials(&cached, &cfg) == XP_CRYPTO_ERR_VERIFY && cached == NULL);
	test_time -= 2 * 86400;
	sleep(2);
	CHECK(sbbs_acquire_tls_credentials(&cached, &cfg) == XP_CRYPTO_OK);
	CHECK(access("ssl.cert", F_OK) != 0 && access("ssl.cert.cryptlib", F_OK) == 0);
	struct stat old;
	CHECK(stat("tls.keys", &old) == 0);
	unsigned char before[32], after[32], retained[32];
	size_t count = 0;
	CHECK(fingerprint(original, before, &count) == XP_CRYPTO_OK && count > 1);
	test_time += 2 * 86400; /* The issuer has expired, while the leaf is still valid. */
	CHECK(sbbs_load_tls_credentials(&rotated, &cfg) == XP_CRYPTO_ERR_VERIFY && rotated == NULL);
	xp_tls_server_credentials_t acquired = NULL;
	CHECK(sbbs_acquire_tls_credentials(&acquired, &cfg) == XP_CRYPTO_OK && acquired == cached);
	xp_tls_server_credentials_release(acquired);
	sbbs_invalidate_tls_credentials(&cfg);
	CHECK(sbbs_acquire_tls_credentials(&acquired, &cfg) == XP_CRYPTO_OK && acquired == cached);
	xp_tls_server_credentials_release(acquired);
	CHECK(rename("tls.keys", "prior.keys") == 0);
	cfg.create_self_signed_cert = true;
	CHECK(sbbs_load_tls_credentials(&rotated, &cfg) == XP_CRYPTO_ERR_CONFLICT);
	CHECK(rename("ssl.cert.cryptlib", "prior.cryptlib") == 0);
	CHECK(sbbs_load_tls_credentials(&rotated, &cfg) == XP_CRYPTO_OK);
	xp_tls_server_credentials_release(rotated);
	struct utimbuf times = {old.st_atime, old.st_mtime};
	CHECK(utime("tls.keys", &times) == 0);
	CHECK(sbbs_load_tls_credentials(&rotated, &cfg) == XP_CRYPTO_OK);
	CHECK(fingerprint(rotated, after, &count) == XP_CRYPTO_OK && count == 1);
	CHECK(memcmp(before, after, sizeof(before)) != 0);
	/* Two publications may have the same whole-second recycle timestamp.
	 * The cache gets no second invalidation, and the file mtime also matches. */
	CHECK(sbbs_acquire_tls_credentials(&acquired, &cfg) == XP_CRYPTO_OK && acquired != cached);
	CHECK(fingerprint(acquired, retained, &count) == XP_CRYPTO_OK && !memcmp(after, retained, sizeof(after)));
	xp_tls_server_credentials_release(acquired);
	xp_tls_server_credentials_release(cached);
	CHECK(fingerprint(original, retained, &count) == XP_CRYPTO_OK && count > 1);
	CHECK(memcmp(before, retained, sizeof(before)) == 0);
	xp_tls_server_credentials_release(rotated);
	/* A host running the old software can recreate ssl.cert after rotation. */
	CHECK(link("prior.cryptlib", "ssl.cert.cryptlib") == 0 && nfcopy("prior.cryptlib", "ssl.cert"));
	CHECK(sbbs_load_tls_credentials(&rotated, &cfg) == XP_CRYPTO_OK);
	CHECK(fingerprint(rotated, retained, &count) == XP_CRYPTO_OK && !memcmp(after, retained, sizeof(after)));
	CHECK(rename("tls.keys", "active.keys") == 0);
	xp_tls_server_credentials_t missing = NULL;
	CHECK(sbbs_load_tls_credentials(&missing, &cfg) == XP_CRYPTO_ERR_CONFLICT && missing == NULL);
	CHECK(access("tls.keys", F_OK) != 0 && rename("active.keys", "tls.keys") == 0);
	CHECK(unlink("ssl.cert") == 0 && unlink("ssl.cert.cryptlib") == 0);
	xp_tls_server_credentials_release(rotated);
	xp_tls_server_credentials_release(original);
	CHECK(remove("tls.keys") == 0 && remove("prior.keys") == 0 && remove("prior.cryptlib") == 0);
	CHECK(remove("tls.keys.lock") == 0);
	return 0;
}
