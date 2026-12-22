/* Shared by the configuration reader and the password-change writer.
 * main.ini is locked exclusively while preparing or completing a change.
 * main.ini.rekey is published last and contains the complete new configuration.
 * Its presence commits the change, so a restart can finish it without either
 * password being passed to the recovery code. */
#ifndef SBBS_PASSWORD_CHANGE_IO_H
#define SBBS_PASSWORD_CHANGE_IO_H

#include "nopen.h"
#include "ini_file.h"
#include "../xptls/xp_ca_file.h"
#include "../xptls/xp_keyset_lock.h"

static const struct {
	const char *name, *previous, *old_label, *new_label;
	bool pkcs8;
} system_key_files[] = {
	/* Append entries. The recovery record uses these indexes as bit positions. */
	{"tls.keys", "ssl.cert", "ssl_cert", "tls", false},
	{"csr.keys", "csr.cert", "ssl_cert", "tls", false},
	{"letsyncrypt.keys", "letsyncrypt.key", NULL, NULL, false},
	{"ssh_host_rsa.pem", "cryptlib.key", "ssh_server", "default", true},
	{"oid.keys", "oid.key", NULL, NULL, false},
	{"ssh_host_ed25519.pem", NULL, NULL, NULL, true},
};
#define SYSTEM_KEY_FILES (sizeof(system_key_files) / sizeof(system_key_files[0]))

struct password_file {
	char active[MAX_PATH + 1], candidate[MAX_PATH + 1], original[MAX_PATH + 1];
	FILE *lock;
};

int lprintf(int level, const char *fmt, ...);

static inline void backup_main_ini(const char *path, int level, FILE *main)
{
	if (level && !backup_open_file(path, level, main))
		lprintf(LOG_WARNING, "Could not back up %s: %s", path, strerror(errno));
}

static inline bool password_path(char *path, const char *base, const char *suffix)
{
	if (strlen(base) + strlen(suffix) > MAX_PATH) {
		errno = ENAMETOOLONG;
		return false;
	}
	strcpy(path, base);
	strcat(path, suffix);
	return true;
}

/* Distinguish an absent file from an unreadable file or dangling symlink. */
static inline int password_file_exists(const char *path)
{
	struct stat st;
#ifdef _WIN32
	int rc = stat(path, &st);
#else
	int rc = lstat(path, &st);
#endif
	if (rc != 0)
		return errno == ENOENT ? 0 : -1;
	if ((st.st_mode & S_IFMT) != S_IFREG) {
		errno = EINVAL;
		return -1;
	}
	return 1;
}

static inline bool lock_password_files(const char *ctrl, struct password_file *files)
{
	for (size_t i = 0; i < SYSTEM_KEY_FILES; ++i) {
		struct password_file *f = &files[i];
		if (!password_path(f->active, ctrl, system_key_files[i].name)
		    || !password_path(f->candidate, f->active, ".rekey")
		    || !password_path(f->original, f->active, ".rekey-source"))
			return false;
		if (xp_keyset_writer_lock(f->active, &f->lock) != XP_CRYPTO_OK)
			return false;
	}
	return true;
}

static inline void unlock_password_files(struct password_file *files)
{
	for (size_t i = 0; i < SYSTEM_KEY_FILES; ++i)
		if (files[i].lock)
			fclose(files[i].lock);
}

static inline bool copy_password_file(FILE *from, FILE *to)
{
	char buf[8192];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), from)) != 0)
		if (fwrite(buf, 1, n, to) != n)
			return false;
	return !ferror(from) && xp_ca_sync_file(to) == 0;
}

static inline bool remove_if_present(const char *name)
{
	return unlink(name) == 0 || errno == ENOENT;
}

/* The outer lock serializes use of this reserved staging name. */
static inline void clean_key_candidate(const struct password_file *file)
{
	char lock[MAX_PATH + 1];
	(void)remove_if_present(file->candidate);
	if (password_path(lock, file->candidate, ".lock"))
		(void)remove_if_present(lock);
}

/* Check this on the staged file before committing a change. */
static inline bool preserve_key_permissions(FILE *dst, const char *active_path)
{
#ifdef _WIN32
	(void)dst;
	(void)active_path;
	return true;
#else
	struct stat active, fresh;
	if (stat(active_path, &active) != 0 || fstat(fileno(dst), &fresh) != 0)
		return false;
	if ((active.st_uid != fresh.st_uid || active.st_gid != fresh.st_gid)
	    && fchown(fileno(dst), active.st_uid, active.st_gid) != 0)
		return false;
	return fchmod(fileno(dst), active.st_mode & 0640) == 0;
#endif
}

/* Create a complete, durable replacement before switching a live key file.
 * Keep the staged ciphertext until main.ini has also been written. */
static inline bool copy_key_file(const char *from, const char *to, bool publish)
{
	FILE *src = fopen(from, "rb");
	if (!src)
		return false;
	char temp[MAX_PATH + 1];
	FILE *dst = xp_ca_open_private_temporary(to, temp, sizeof(temp));
	bool ok = dst && copy_password_file(src, dst);
	if (ok && publish)
		ok = preserve_key_permissions(dst, to);

	fclose(src);
	if (dst) {
		if (ok)
			return xp_ca_commit_private_temporary(dst, temp, to) == 0;
		xp_ca_discard_private_temporary(dst, temp);
	}
	return false;
}

#define PASSWORD_CHANGE_RECORD "Synchronet-password-change-v1 "

/* main.ini and all active keyset writer locks are held. A concurrent writer
 * after a crash may already have published a newer certificate. Only replace
 * an active file if it still matches the snapshot taken under its lock. */
static inline bool finish_password_change(FILE *main, const char *marker, struct password_file *files)
{
	FILE *config = fopen(marker, "rb");
	if (!config)
		return false;
	unsigned mask = 0;
	char header[64], end;
	bool ok = fgets(header, sizeof(header), config)
	    && sscanf(header, PASSWORD_CHANGE_RECORD "%u%c", &mask, &end) == 2
	    && end == '\n' && mask < (1U << SYSTEM_KEY_FILES);
	long offset = ftell(config);
	str_list_t ini = ok ? iniReadFile(config) : NULL;
	ok = ini && iniKeyExists(ini, ROOT_SECTION, "password")
	    && !ferror(config) && offset >= 0 && fseek(config, offset, SEEK_SET) == 0;
	iniFreeStringList(ini);
	for (size_t i = 0; ok && i < SYSTEM_KEY_FILES; ++i) {
		if (!(mask & (1U << i)))
			continue;
		struct password_file *f = &files[i];
		if (password_file_exists(f->candidate) != 1 || password_file_exists(f->active) != 1)
			ok = false;
		else if (!fcompare(f->candidate, f->active)) {
			if (!fcompare(f->original, f->active)) {
				errno = EBUSY;
				ok = false;
			} else
				ok = copy_key_file(f->candidate, f->active, true);
		}
	}
	if (ok) {
		/* Keep the active inode and its sharing/permissions on SMB (#1404). */
		ok = fseek(main, 0, SEEK_SET) == 0 && chsize(fileno(main), 0) == 0
		    && copy_password_file(config, main);
	}
	fclose(config);
	for (size_t i = 0; ok && i < SYSTEM_KEY_FILES; ++i)
		ok = remove_if_present(files[i].original);
	if (ok)
		ok = unlink(marker) == 0;
	if (ok) {
		xp_ca_sync_parent_directory(marker);
		for (size_t i = 0; i < SYSTEM_KEY_FILES; ++i)
			clean_key_candidate(&files[i]);
	}
	return ok;
}

static inline FILE *open_main_after_password_change(const char *path, const char *ctrl)
{
	char marker[MAX_PATH + 1];
	if (!password_path(marker, path, ".rekey"))
		return NULL;
	FILE *fp = fnopen(NULL, path, O_RDONLY);
	if (!fp)
		return NULL;
	int pending = password_file_exists(marker);
	if (pending == 0)
		return fp;
	fclose(fp);
	if (pending < 0 || !(fp = fnopen(NULL, path, O_RDWR | O_BINARY)))
		return NULL;
	/* Another reader may have completed the change before we got the lock. */
	pending = password_file_exists(marker);
	struct password_file files[SYSTEM_KEY_FILES] = {0};
	bool ok = pending == 0 || (pending == 1 && lock_password_files(ctrl, files)
	    && finish_password_change(fp, marker, files));
	unlock_password_files(files);
	if (ok && fseek(fp, 0, SEEK_SET) == 0)
		return fp;
	fclose(fp);
	return NULL;
}

#endif
