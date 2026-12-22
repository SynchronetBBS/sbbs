#ifndef SBBS_KEYSET_MIGRATION_H
#define SBBS_KEYSET_MIGRATION_H

#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include "xp_keyset.h"
#include "dirwrap.h"

/* Preserve valid symlinks. A dangling link or inaccessible path is not an
 * unused credential filename. */
static inline int keyset_file_status(const char *path)
{
	struct stat st;
	if (stat(path, &st) == 0)
		return (st.st_mode & S_IFMT) == S_IFREG ? XP_CRYPTO_OK : XP_CRYPTO_ERR_IO;
	if (errno != ENOENT)
		return XP_CRYPTO_ERR_IO;
#ifndef _WIN32
	if (lstat(path, &st) == 0 || errno != ENOENT)
		return XP_CRYPTO_ERR_IO;
#endif
	return XP_CRYPTO_ERR_NOT_FOUND;
}

/* Automatic import is for first use. The caller opens and validates the
 * active store, even if an older host has since recreated the source. */
static inline int sbbs_migrate_keyset_if_missing(const struct xp_keyset_config *config,
    const char *previous, const char *old_label, const char *new_label)
{
	int status = keyset_file_status(config->path);
	if (status != XP_CRYPTO_ERR_NOT_FOUND)
		return status;

	char archive[MAX_PATH + 1];
	int len = snprintf(archive, sizeof(archive), "%s.cryptlib", previous);
	if (len < 0 || (size_t)len >= sizeof(archive))
		return XP_CRYPTO_ERR_INVALID;
	status = keyset_file_status(archive);
	if (status == XP_CRYPTO_OK)
		status = XP_CRYPTO_ERR_CONFLICT; /* Recover the missing migrated identity. */
	else if (status == XP_CRYPTO_ERR_NOT_FOUND) {
		status = keyset_file_status(previous);
		if (status == XP_CRYPTO_OK)
			status = xp_keyset_migrate_with_permissions(config, previous, old_label, new_label,
			    old_label && !strcmp(old_label, "ssl_cert") && new_label && !strcmp(new_label, "tls"));
	}
	/* Another process may have installed the active file during the checks. */
	if (status == XP_CRYPTO_ERR_CONFLICT || status == XP_CRYPTO_ERR_NOT_FOUND) {
		int active = keyset_file_status(config->path);
		if (active != XP_CRYPTO_ERR_NOT_FOUND)
			return active;
	}
	return status;
}

/* Only report NOT_FOUND when first use is possible. If an installed store
 * disappears before the open, do not let the caller generate a new identity. */
static inline int sbbs_open_keyset(xp_keyset_t *out, const struct xp_keyset_config *config,
    const char *previous, const char *old_label, const char *new_label)
{
	if (previous == NULL)
		return xp_keyset_open(out, config);
	*out = NULL;
	struct xp_keyset_config migration = *config;
	migration.mode = XP_KEYSET_CREATE;
	int status = sbbs_migrate_keyset_if_missing(&migration, previous, old_label, new_label);
	if (status != XP_CRYPTO_OK)
		return status;
	status = xp_keyset_open(out, config);
	return status == XP_CRYPTO_ERR_NOT_FOUND ? XP_CRYPTO_ERR_CONFLICT : status;
}
#endif
