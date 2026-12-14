#ifndef XP_KEYSET_LOCK_H
#define XP_KEYSET_LOCK_H

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "filewrap.h"
#include "xp_crypto.h"

/* Writers lock a stable sibling, since publishing replaces the keyset inode. */
static inline int xp_keyset_writer_lock(const char *path, FILE **result)
{
	*result = NULL;
	size_t len = strlen(path) + sizeof(".lock");
	char *name = (char *)malloc(len);
	if (!name)
		return XP_CRYPTO_ERR;
	snprintf(name, len, "%s.lock", path);
	FILE *lock = fopen(name, "a+b");
	free(name);
	if (!lock)
		return XP_CRYPTO_ERR_IO;
	if (xp_lockfile(fileno(lock), 0, 1, false) != 0) {
		int saved = errno;
		fclose(lock);
		errno = saved;
		return XP_CRYPTO_ERR_BUSY;
	}
	*result = lock;
	return XP_CRYPTO_OK;
}

#endif
