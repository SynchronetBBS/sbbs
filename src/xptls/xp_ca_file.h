#ifndef _XP_CA_FILE_H
#define _XP_CA_FILE_H

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "dirwrap.h"
#include "genwrap.h"

#if defined(_WIN32)
	#include <io.h>
	#include <windows.h>
#else
	#include <fcntl.h>
	#include <unistd.h>
#endif

static inline void
xp_ca_scrub_memory(void *memory, size_t size)
{
	volatile unsigned char *byte = (volatile unsigned char *)memory;

	while (size-- != 0)
		*byte++ = 0;
}

/* Keep the original failure unless closing or removing the temporary
 * file fails. A missing temporary file needs no further cleanup. */
static inline int
xp_ca_discard_private_temporary(FILE *file, const char *temporary)
{
	int saved_errno = errno;
	int result = 0;
	if (file != NULL && fclose(file) != 0) {
		saved_errno = errno;
		result = -1;
	}
	if (remove(temporary) != 0 && errno != ENOENT)
		return -1;
	errno = saved_errno;
	return result;
}

static inline FILE *
xp_ca_open_private_temporary(const char *path, char *temporary,
                             size_t temporary_size)
{
	for (unsigned attempt = 0; attempt < 100; attempt++) {
		if (snprintf(temporary, temporary_size, "%s.tmp.%ld.%u", path,
		             (long)getpid(), attempt) >= (int)temporary_size) {
			errno = ENAMETOOLONG;
			return NULL;
		}
#if defined(_WIN32)
		FILE *file = fopen(temporary, "wbx");
		if (file == NULL) {
			if (errno == EEXIST)
				continue;
			return NULL;
		}
		if (CHMOD(temporary, S_IREAD | S_IWRITE) == 0)
			return file;
		(void)xp_ca_discard_private_temporary(file, temporary);
		return NULL;
#else
		int descriptor = open(
			temporary, O_WRONLY | O_CREAT | O_EXCL, S_IRUSR | S_IWUSR);
		if (descriptor < 0) {
			if (errno == EEXIST)
				continue;
			return NULL;
		}
		FILE *file = fdopen(descriptor, "wb");
		if (file != NULL)
			return file;
		int saved_errno = errno;
		if (close(descriptor) == 0)
			errno = saved_errno;
		(void)xp_ca_discard_private_temporary(NULL, temporary);
		return NULL;
#endif
	}
	errno = EEXIST;
	return NULL;
}

static int
xp_ca_sync_file(FILE *file)
{
	if (fflush(file) != 0)
		return -1;
#if defined(_WIN32)
	return _commit(_fileno(file));
#else
	return fsync(fileno(file));
#endif
}

static int
xp_ca_replace_file(const char *temporary, const char *path)
{
#if defined(_WIN32)
	return MoveFileExA(temporary, path,
	                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0 ? 0 : -1;
#else
	return rename(temporary, path);
#endif
}

/* Publish a completed file only if the destination is still absent. */
static inline int
xp_ca_install_new_file(const char *temporary, const char *path)
{
#if defined(_WIN32)
	if (MoveFileExA(temporary, path, MOVEFILE_WRITE_THROUGH))
		return 0;
	DWORD error = GetLastError();
	errno = error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS ? EEXIST : EIO;
	return -1;
#else
	if (link(temporary, path) != 0)
		return -1;
	(void)unlink(temporary);
	return 0;
#endif
}

static void
xp_ca_sync_parent_directory(const char *path)
{
#if !defined(_WIN32)
	char directory[MAX_PATH + 1];
	size_t length = strlen(path);
	if (length > MAX_PATH)
		return;
	memcpy(directory, path, length + 1);
	char *separator = strrchr(directory, '/');
	if (separator == NULL)
		strcpy(directory, ".");
	else if (separator == directory)
		separator[1] = 0;
	else
		*separator = 0;
	int descriptor = open(directory, O_RDONLY);
	if (descriptor >= 0) {
		/* Some otherwise-supported filesystems reject directory fsync. */
		(void)fsync(descriptor);
		close(descriptor);
	}
#else
	(void)path;
#endif
}

static inline int
xp_ca_commit_private_temporary(FILE *file, const char *temporary,
                               const char *path)
{
	int result = xp_ca_sync_file(file);
	if (fclose(file) != 0)
		result = -1;
	if (result == 0)
		result = xp_ca_replace_file(temporary, path);
	if (result == 0)
		xp_ca_sync_parent_directory(path);
	else
		(void)xp_ca_discard_private_temporary(NULL, temporary);
	return result;
}

#endif
