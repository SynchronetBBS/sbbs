/* Network open functions (nopen and fnopen) and friends */

/****************************************************************************
 * @format.tab-size 4		(Plain Text/Source Code File Header)			*
 * @format.use-tabs true	(see http://www.synchro.net/ptsc_hdr.html)		*
 *																			*
 * Copyright Rob Swindell - http://www.synchro.net/copyright.html			*
 *																			*
 * This program is free software; you can redistribute it and/or			*
 * modify it under the terms of the GNU General Public License				*
 * as published by the Free Software Foundation; either version 2			*
 * of the License, or (at your option) any later version.					*
 * See the GNU General Public License for more details: gpl.txt or			*
 * http://www.fsf.org/copyleft/gpl.html										*
 *																			*
 * For Synchronet coding style and modification guidelines, see				*
 * http://www.synchro.net/source.html										*
 *																			*
 * Note: If this box doesn't appear square, then you need to fix your tabs.	*
 ****************************************************************************/

#include <stdlib.h>         /* malloc */

#include "genwrap.h"
#include "dirwrap.h"
#include "filewrap.h"
#include "sockwrap.h"
#include "nopen.h"
#include "xpdatetime.h"
#ifdef _WIN32
	#include <io.h>
#endif

/****************************************************************************/
/* Network open function. Opens all files DENYALL, DENYWRITE, or DENYNONE	*/
/* depending on access, and retries LOOP_NOPEN number of times if the		*/
/* attempted file is already open or denying access  for some other reason. */
/****************************************************************************/
int nopen(const char* str, uint access)
{
	int file, share, count = 0;

	if (access & O_DENYNONE) {
		share = SH_DENYNO;
		access &= ~O_DENYNONE;
	}
	else if ((access & ~(O_TEXT | O_BINARY)) == O_RDONLY)
		share = SH_DENYWR;
	else
		share = SH_DENYRW;

#if !defined(__unix__)  /* Basically, a no-op on Unix anyway */
	if (!(access & O_TEXT))
		access |= O_BINARY;
#endif
	while (((file = sopen(str, access, share, DEFFILEMODE)) == -1)
	       && FILE_OPEN_RETRY_ERRNO(errno) && count++ < LOOP_NOPEN)
		FILE_RETRY_DELAY(count, LOCK_RETRY_DELAY);
	return file;
}

/****************************************************************************/
/* This function performs an nopen, but returns a file stream with a buffer */
/* allocated.																*/
/****************************************************************************/
FILE* fnopen(int* fd, const char* str, uint access)
{
	char*  mode;
	int    file;
	FILE * stream;

	if ((file = nopen(str, access)) == -1)
		return NULL;

	if (fd != NULL)
		*fd = file;

	if (access & O_APPEND) {
		if ((access & O_RDWR) == O_RDWR)
			mode = "a+";
		else
			mode = "a";
	} else if (access & (O_TRUNC | O_WRONLY)) {
		if ((access & O_RDWR) == O_RDWR)
			mode = "w+";
		else
			mode = "w";
	} else {
		if ((access & O_RDWR) == O_RDWR)
			mode = "r+";
		else
			mode = "r";
	}
	stream = fdopen(file, mode);
	if (stream == NULL) {
		close(file);
		return NULL;
	}
	setvbuf(stream, NULL, _IOFBF, FNOPEN_BUF_SIZE);
	return stream;
}

bool ftouch(const char* fname)
{
	int file;

	/* update the time stamp */
	if (utime(fname, NULL) == 0)
		return true;

	/* create the file */
	if ((file = nopen(fname, O_WRONLY | O_CREAT)) < 0)
		return false;
	close(file);
	return true;
}

fmutex_t fmutex_init(void)
{
	fmutex_t fm = { 0 };
	fm.fd = -1;
	fm.time = -1;
	return fm;
}

// Opens a mutex file (implementation)
static
bool _fmutex_open(fmutex_t* fm, const char* text, long max_age, bool auto_remove)
{
	size_t len;
	time_t now;
#if !defined(NO_SOCKET_SUPPORT)
	char   hostname[128];
#endif
#if defined _WIN32
	DWORD  attributes = FILE_ATTRIBUTE_NORMAL;
	HANDLE h;
#endif

	if (fm == NULL)
		return false;
	now = time(NULL);
	fm->fd = -1;
	fm->time = fdate(fm->name);
	if (max_age > 0 && fm->time != -1 && now > fm->time && (now - fm->time) > max_age) {
		if (remove(fm->name) != 0)
			return false;
	}
#if defined _WIN32
	if (auto_remove)
		attributes |= FILE_FLAG_DELETE_ON_CLOSE;
	h = CreateFileA(fm->name,
	                GENERIC_WRITE, // dwDesiredAccess
	                0,  // dwShareMode (deny all)
	                NULL, // lpSecurityAttributes,
	                CREATE_NEW, // dwCreationDisposition
	                attributes, // dwFlagsAndAttributes,
	                NULL // hTemplateFile
	                );
	if (h == INVALID_HANDLE_VALUE)
		return false;
	if (!LockFile(h,
	              0, // dwFileOffsetLow
	              0, // dwFileOffsetHigh
	              1, // nNumberOfBytesToLockLow
	              0 // nNumberOfBytesToLockHigh
	              )) {
		CloseHandle(h);
		return false;
	}
	if ((fm->fd = _open_osfhandle((intptr_t)h, O_WRONLY)) == -1) {
		CloseHandle(h);
		return false;
	}
#else
	if ((fm->fd = sopen(fm->name, O_CREAT | O_WRONLY | O_EXCL, SH_DENYRW, DEFFILEMODE)) < 0)
		return false;
#endif
#if !defined(NO_SOCKET_SUPPORT)
	if (text == NULL && gethostname(hostname, sizeof(hostname)) == 0)
		text = hostname;
#endif
	if (text != NULL) {
		len = strlen(text);
		if (write(fm->fd, text, len) != len) {
			close(fm->fd);
			return false;
		}
	}
	return true;
}

// Opens a mutex file (public API: always auto-removes upon close)
bool fmutex_open(fmutex_t* fm, const char* text, long max_age)
{
	return _fmutex_open(fm, text, max_age, /* auto-remove: */ true);
}

bool fmutex_close(fmutex_t* fm)
{
	bool        result = true;
	int         error = 0;
#if !defined _WIN32
	struct stat fd_st;
	struct stat name_st;
#endif

	if (fm == NULL)
		return false;
	if (fm->fd < 0) // already closed (or never opened)
		return true;
#if !defined _WIN32 // should only be necessary (and possible) on *nix
	// Remove before close, and only the file we opened: once our lock aged out and
	// was taken over, the file by this name is the new holder's
	if (fstat(fm->fd, &fd_st) != 0) {
		error = errno;
		result = false;
	}
	// coverity[TOCTOU:SUPPRESS] POSIX has no unlink by descriptor; re-checked before each retry
	else if (stat(fm->name, &name_st) != 0) {
		if (errno != ENOENT) {
			error = errno;
			result = false;
		}
	} else if (fd_st.st_dev == name_st.st_dev && fd_st.st_ino == name_st.st_ino) {
		// Another host merely opening the file (e.g. to read our text) fails an SMB/CIFS
		// unlink with EBUSY: retry, rather than leave a lock file that nobody holds
		for (int retry = 0; unlink(fm->name) != 0; retry++) {
			if (errno == ENOENT)
				break;
			if (errno != EBUSY || retry >= FMUTEX_UNLINK_RETRIES) {
				error = errno;
				result = false;
				break;
			}
			SLEEP(LOCK_RETRY_DELAY);
			// coverity[TOCTOU:SUPPRESS] as above
			if (stat(fm->name, &name_st) != 0) {
				if (errno != ENOENT) {
					error = errno;
					result = false;
				}
				break;
			}
			if (fd_st.st_dev != name_st.st_dev || fd_st.st_ino != name_st.st_ino)
				break;
		}
	}
#endif
	if (close(fm->fd) != 0) {
		if (result)
			error = errno;
		result = false;
	}
	fm->fd = -1;
	if (!result)
		errno = error;
	return result;
}

// Opens and immediately closes a mutex file
bool fmutex(const char* fname, const char* text, long max_age, time_t* tp)
{
	fmutex_t fm;

	SAFECOPY(fm.name, fname);
	if (!_fmutex_open(&fm, text, max_age, /* auto_remove: */ false)) {
		if (tp != NULL)
			*tp = fm.time;
		return false;
	}
	return close(fm.fd) == 0;
}

bool fcompare(const char* fn1, const char* fn2)
{
	FILE* fp1;
	FILE* fp2;
	bool  success = true;
	unsigned char a[4096], b[4096];
	size_t count;

	if (flength(fn1) != flength(fn2))
		return false;
	if ((fp1 = fopen(fn1, "rb")) == NULL)
		return false;
	if ((fp2 = fopen(fn2, "rb")) == NULL) {
		fclose(fp1);
		return false;
	}

	do {
		count = fread(a, 1, sizeof(a), fp1);
		if (fread(b, 1, sizeof(b), fp2) != count || memcmp(a, b, count) != 0) {
			success = false;
			break;
		}
	} while (count == sizeof(a));
	success = success && feof(fp1) && feof(fp2) && !ferror(fp1) && !ferror(fp2);

	fclose(fp1);
	fclose(fp2);

	return success;
}

/****************************************************************************/
/* Copies a file, opening the source and destination DENYNONE, so that a		*/
/* copy in progress never blocks other openers (local or over a network		*/
/* file system) from writing to either file.  This is the nopen() flavor of	*/
/* xpdev's CopyFile(), which does neither the share mode nor the retries.	*/
/****************************************************************************/
bool nfcopy(const char* src, const char* dest)
{
	int      in;
	int      out;
	int      rd;
	bool     success = true;
	uint8_t* buf;

	if ((buf = malloc(FCOPY_BUF_SIZE)) == NULL)
		return false;

	if ((in = nopen(src, O_RDONLY | O_DENYNONE)) == -1) {
		free(buf);
		return false;
	}
	if ((out = nopen(dest, O_WRONLY | O_CREAT | O_TRUNC | O_DENYNONE)) == -1) {
		close(in);
		free(buf);
		return false;
	}

#if !defined _WIN32
	{
		struct stat st;

		/* nopen() created the destination with DEFFILEMODE & ~umask, which can
		   be *wider* than the source: a backup of a 0600 file would be
		   world-readable. The set-user/group-ID bits are not copied. */
		if (fstat(in, &st) == 0)
			fchmod(out, st.st_mode & 0777);
	}
#endif

	while ((rd = read(in, buf, FCOPY_BUF_SIZE)) > 0) {
		if (write(out, buf, rd) != rd) {
			success = false;
			break;
		}
		MAYBE_YIELD();
	}
	if (rd < 0)
		success = false;

	close(in);
	if (close(out) != 0)
		success = false;
	free(buf);

	return success;
}


/****************************************************************************/
/****************************************************************************/
/* The configuration editor already holds an exclusive handle to the source.
 * Opening it again for the backup would violate Windows sharing rules. */
static bool copy_locked_backup(FILE *source, const char *path)
{
	int fd;
	char buf[8192];
	size_t n;
	bool ok = true;

	if (fseek(source, 0, SEEK_SET) != 0)
		return false;
	fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_BINARY, S_IREAD | S_IWRITE);
	if (fd < 0)
		return false;
	while ((n = fread(buf, 1, sizeof(buf), source)) != 0) {
		if (write(fd, buf, n) != (int)n) {
			ok = false;
			break;
		}
	}
	if (close(fd) != 0 || ferror(source))
		ok = false;
	if (!ok)
		unlink(path);
	return ok;
}

static bool backup_file(const char *fname, int backup_level, bool ren, FILE *source)
{
	char  oldname[MAX_PATH + 1];
	char  newname[MAX_PATH + 1];
	const char* ext;
	int   i;
	int   len;

	if ((source ? filelength(fileno(source)) : flength(fname)) < 1)  /* no need to backup a 0-byte (or non-existent) file */
		return false;

	if ((ext = strrchr(fname, '.')) == NULL)
		ext = "";

	len = strlen(fname) - strlen(ext);

	for (i = backup_level; i; i--) {
		safe_snprintf(newname, sizeof(newname), "%.*s.%d%s", len, fname, i - 1, ext);
		if (i == backup_level)
			if (fexist(newname) && remove(newname) != 0)
				return false;
		if (i == 1) {
			if (ren == true) {
				if (rename(fname, newname) != 0)
					return false;
			} else {
				struct utimbuf ut;

				/* preserve the original time stamp */
				ut.modtime = fdate(fname);

				if (!(source ? copy_locked_backup(source, newname) : nfcopy(fname, newname)))
					return false;

				ut.actime = time(NULL);
				utime(newname, &ut);
			}
			continue;
		}
		safe_snprintf(oldname, sizeof(oldname), "%.*s.%d%s", len, fname, i - 2, ext);
		if (fexist(oldname) && rename(oldname, newname) != 0)
			return false;
	}

	return true;
}

bool backup(const char *fname, int backup_level, bool ren)
{
	return backup_file(fname, backup_level, ren, NULL);
}

bool backup_open_file(const char *fname, int backup_level, FILE *locked_source)
{
	return backup_file(fname, backup_level, false, locked_source);
}

/****************************************************************************/
/* The comment that begins a configuration file: "; Written by <writer>	*/
/* <time>", the writer naming the program and build (WRITTEN_BY_BUILD_FMT)	*/
/****************************************************************************/
char* written_by(char* buf, size_t size, const char* writer)
{
	char when[64];

	xpDateTime_to_isoDateTimeStr(xpDateTime_now(), "-", " ", ":", 0, when, sizeof when);
	snprintf(buf, size, "%s%s %s", WRITTEN_BY_PREFIX, writer, when);
	return buf;
}

/****************************************************************************/
/* Makes that comment the first line of a .ini file's contents, replacing	*/
/* the one a previous write put there										*/
/****************************************************************************/
void ini_set_written_by(str_list_t* ini, const char* writer)
{
	char line[256];

	written_by(line, sizeof line, writer);
	if (*ini != NULL && (*ini)[0] != NULL
	    && strncmp((*ini)[0], WRITTEN_BY_PREFIX, strlen(WRITTEN_BY_PREFIX)) == 0)
		strListReplace(*ini, 0, line);
	else
		strListInsert(ini, line, 0);
}
