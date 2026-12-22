/* Standalone Unix integration test. Link with libsbbs and pass an empty
 * temporary ctrl directory and the absolute path to src/xptls/testdata. */
#include "scfgsave.h"
#include "scfglib.h"
#include "nopen.h"
#include "xp_keyset.h"

#include <unistd.h>
#include <grp.h>
#include <sys/wait.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%s:%d: %s (%s)\n", \
    __FILE__, __LINE__, #expr, error); return 1; } } while (0)

static bool put(const char *path, const char *text)
{
	FILE *out = fopen(path, "wb");
	if (!out)
		return false;
	bool ok = fputs(text, out) >= 0;
	return fclose(out) == 0 && ok;
}

/* Container CI normally runs as root. Check actual reads after dropping to a
 * second UID with only the shared group, in addition to checking mode bits. */
static bool check_shared_access(void)
{
	if (geteuid() != 0)
		return true;
	struct stat dir;
	if (stat(".", &dir) != 0 || chmod(".", 0710) != 0)
		return false;
	pid_t child = fork();
	if (child == 0) {
		if (setgroups(1, &dir.st_gid) != 0 || setgid(dir.st_gid) != 0 || setuid(65534) != 0)
			_exit(1);
		_exit(access("tls.keys", R_OK) == 0 && access("csr.keys", R_OK) != 0 && errno == EACCES ? 0 : 1);
	}
	int status;
	return child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static bool copy_fixture(const char *dir, const char *name, const char *dest)
{
	char path[MAX_PATH + 1];
	return snprintf(path, sizeof(path), "%s/%s", dir, name) < (int)sizeof(path)
	    && nfcopy(path, dest);
}

static int host_fingerprint(const char *path, const char *password, unsigned char digest[32])
{
	xp_key_t key = NULL;
	int status = xp_key_load_private_pem_file(&key, path, password);
	size_t len = 32;
	if (status == XP_CRYPTO_OK)
		status = xp_key_fingerprint_sha256(key, digest, &len);
	xp_key_release(key);
	return status;
}

int main(int argc, char **argv)
{
	char error[512] = "";
	CHECK(argc == 3 && chdir(argv[1]) == 0 && access("main.ini", F_OK) != 0);
	static scfg_t cfg;
	cfg.size = sizeof(cfg);
	strcpy(cfg.ctrl_dir, "./");
	CHECK(put("main.ini", "name=Original\npassword=TestSystem\n"));
	CHECK(nfcopy("main.ini", "original.ini"));
	CHECK(read_main_cfg(&cfg, error, sizeof(error)));
	const char *legacy[] = {"ssl.cert", "csr.cert", "letsyncrypt.key", "cryptlib.key", "oid.key"};
	const char *active[] = {"tls.keys", "csr.keys", "letsyncrypt.keys", "ssh_host_rsa.pem", "oid.keys"};
	for (size_t i = 0; i < sizeof(legacy) / sizeof(legacy[0]); ++i)
		CHECK(copy_fixture(argv[2], i < 2 ? "tls-ecdsa-chain.p15" : "ssh-rsa.p15", legacy[i]));
	cfg.config_backup_level = 1;
	CHECK(chmod("ssl.cert", 0640) == 0 && chmod("csr.cert", 0600) == 0);
	strcpy(cfg.sys_pass, "NextSystem");
	strcpy(cfg.sys_name, "Updated");
	CHECK(!change_system_password(&cfg, "Stale", error, sizeof(error)));
	CHECK(change_system_password(&cfg, "TestSystem", error, sizeof(error)));
	struct stat st;
	CHECK(stat("tls.keys", &st) == 0 && (st.st_mode & 0777) == 0640);
	CHECK(stat("csr.keys", &st) == 0 && (st.st_mode & 0777) == 0600);
	CHECK(check_shared_access());
	CHECK(fcompare("main.0.ini", "original.ini"));
	for (size_t i = 0; i < sizeof(legacy) / sizeof(legacy[0]); ++i) {
		char archived[MAX_PATH + 1];
		snprintf(archived, sizeof(archived), "%s.cryptlib", legacy[i]);
		CHECK(access(legacy[i], F_OK) != 0 && access(archived, F_OK) == 0);
		/* Older hosts can recreate the source after migration. */
		CHECK(nfcopy(archived, legacy[i]));
	}
	unsigned char original[32], ed_original[32], after[32];
	const char *rsa = "ssh_host_rsa.pem", *ed = "ssh_host_ed25519.pem";
	CHECK(host_fingerprint(rsa, "NextSystem", original) == XP_CRYPTO_OK);
	CHECK(host_fingerprint(rsa, "TestSystem", after) != XP_CRYPTO_OK);
	xp_key_t key = NULL;
	const struct xp_key_spec spec = {XP_KEY_ED25519, 0, XP_KEY_CURVE_NONE};
	CHECK(xp_key_generate(&key, &spec) == XP_CRYPTO_OK);
	CHECK(xp_key_save_private_pem_file(key, ed, "NextSystem") == XP_CRYPTO_OK);
	xp_key_release(key);
	CHECK(host_fingerprint(ed, "NextSystem", ed_original) == XP_CRYPTO_OK);
	CHECK(nfcopy("main.ini", "previous.ini"));
	CHECK(nfcopy("tls.keys", "old-tls.keys"));
	CHECK(nfcopy("letsyncrypt.keys", "old-acme.keys"));
	CHECK(put("letsyncrypt.keys", "unreadable credential fixture"));
	strcpy(cfg.sys_pass, "FinalSystem");
	CHECK(!change_system_password(&cfg, "NextSystem", error, sizeof(error)));
	CHECK(strstr(error, "letsyncrypt.keys") != NULL);
	CHECK(fcompare("main.ini", "previous.ini") && fcompare("tls.keys", "old-tls.keys"));
	CHECK(access("main.ini.rekey", F_OK) != 0);
	CHECK(nfcopy("old-acme.keys", "letsyncrypt.keys"));
	CHECK(chmod("tls.keys", 0640) == 0);
	for (size_t i = 0; i < 4; ++i) {
		char before[32];
		snprintf(before, sizeof(before), "previous-%zu", i);
		CHECK(nfcopy(active[i], before));
	}
	CHECK(change_system_password(&cfg, "NextSystem", error, sizeof(error)));
	CHECK(fcompare("main.0.ini", "previous.ini"));
	for (size_t i = 0; i < sizeof(legacy) / sizeof(legacy[0]); ++i) {
		char archived[MAX_PATH + 1];
		snprintf(archived, sizeof(archived), "%s.cryptlib", legacy[i]);
		CHECK(fcompare(archived, legacy[i]));
	}
	CHECK(stat("tls.keys", &st) == 0 && (st.st_mode & 0777) == 0640);
	CHECK(host_fingerprint(rsa, "FinalSystem", after) == XP_CRYPTO_OK && !memcmp(original, after, sizeof(after)));
	CHECK(host_fingerprint(rsa, "NextSystem", after) != XP_CRYPTO_OK);
	CHECK(host_fingerprint(ed, "FinalSystem", after) == XP_CRYPTO_OK && !memcmp(ed_original, after, sizeof(after)));
	CHECK(host_fingerprint(ed, "NextSystem", after) != XP_CRYPTO_OK);
	strcpy(cfg.sys_pass, "NextSystem");
	CHECK(!write_main_cfg(&cfg));
	free_main_cfg(&cfg);

	/* Recreate a durable transaction interrupted after the first key was
	 * installed. A concurrent renewal must survive failed recovery. */
	for (size_t i = 0; i < 4; ++i) {
		char candidate[MAX_PATH + 1], source[MAX_PATH + 1], before[32];
		snprintf(candidate, sizeof(candidate), "%s.rekey", active[i]);
		snprintf(source, sizeof(source), "%s.rekey-source", active[i]);
		snprintf(before, sizeof(before), "previous-%zu", i);
		CHECK(nfcopy(active[i], candidate) && nfcopy(before, source));
		if (i)
			CHECK(nfcopy(before, active[i]));
	}
	CHECK(put("main.ini.rekey", "Synchronet-password-change-v1 15\npassword=FinalSystem\nname=Updated\n"));
	CHECK(put("main.ini", "partial") && put("csr.keys", "concurrent renewal"));
	CHECK(!read_main_cfg(&cfg, error, sizeof(error)));
	free_main_cfg(&cfg);
	CHECK(!fcompare("csr.keys", "csr.keys.rekey") && access("main.ini.rekey", F_OK) == 0);
	CHECK(nfcopy("previous-1", "csr.keys"));
	CHECK(read_main_cfg(&cfg, error, sizeof(error)));
	CHECK(!strcmp(cfg.sys_name, "Updated") && !strcmp(cfg.sys_pass, "FinalSystem"));
	CHECK(access("main.ini.rekey", F_OK) != 0 && access("tls.keys.rekey-source", F_OK) != 0);
	CHECK(host_fingerprint(rsa, "FinalSystem", after) == XP_CRYPTO_OK && !memcmp(original, after, sizeof(after)));
	/* A nonempty directory prevents rotation even for the file owner. */
	cfg.config_backup_level = 1;
	CHECK(unlink("main.0.ini") == 0 && mkdir("main.0.ini", 0700) == 0);
	CHECK(put("main.0.ini/occupied", "fixture"));
	CHECK(write_main_cfg(&cfg));
	strcpy(cfg.sys_pass, "BackupTest");
	CHECK(unlink("csr.cert") == 0 && unlink("csr.keys") == 0);
	CHECK(change_system_password(&cfg, "FinalSystem", error, sizeof(error)));
	CHECK(access("csr.cert.cryptlib", F_OK) == 0 && access("csr.keys", F_OK) != 0);
	CHECK(host_fingerprint(rsa, "BackupTest", after) == XP_CRYPTO_OK && !memcmp(original, after, sizeof(after)));
	free_main_cfg(&cfg);
	return 0;
}
