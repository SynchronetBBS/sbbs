/* File-related system-call wrappers */

/****************************************************************************
 * @format.tab-size 4		(Plain Text/Source Code File Header)			*
 * @format.use-tabs true	(see http://www.synchro.net/ptsc_hdr.html)		*
 *																			*
 * Copyright Rob Swindell - http://www.synchro.net/copyright.html			*
 *																			*
 * This library is free software; you can redistribute it and/or			*
 * modify it under the terms of the GNU Lesser General Public License		*
 * as published by the Free Software Foundation; either version 2			*
 * of the License, or (at your option) any later version.					*
 * See the GNU Lesser General Public License for more details: lgpl.txt or	*
 * http://www.fsf.org/copyleft/lesser.html									*
 *																			*
 * For Synchronet coding style and modification guidelines, see				*
 * http://www.synchro.net/source.html										*
 *																			*
 * Note: If this box doesn't appear square, then you need to fix your tabs.	*
 ****************************************************************************/

/* OS-specific */
#if defined(__unix__)

#include <stdarg.h>     /* va_list */
#include <string.h>     /* strlen() */
#include <unistd.h>     /* getpid() */
#include <fcntl.h>      /* fcntl() file/record locking */
#include <sys/file.h>   /* L_SET for Solaris */
#include <errno.h>
#include <sys/param.h>  /* BSD */

#endif

/* ANSI */
#include <sys/types.h>  /* _dev_t */
#include <sys/stat.h>   /* struct stat */
#include <limits.h> /* struct stat */
#include <stdlib.h>     /* realloc() */

#include <errno.h>
#include <stdio.h>      /* remove(), rename() */

#include "filewrap.h"   /* Verify prototypes */
#include "genwrap.h"    /* SLEEP() */

/****************************************************************************/
/* Returns the modification time of the file in 'fd'						*/
/* or -1 if file doesn't exist.												*/
/****************************************************************************/
time_t filetime(int fd)
{
	struct stat st;

	if (fstat(fd, &st) != 0)
		return -1;

	return st.st_mtime;
}

#if defined(__unix__) && !defined(__BORLANDC__)

/****************************************************************************/
/* Returns the length of the file in 'fd'									*/
/* or -1 if file doesn't exist.												*/
/****************************************************************************/
off_t filelength(int fd)
{
	struct stat st;

	if (fstat(fd, &st) != 0)
		return -1L;

	return st.st_size;
}

/*************************************/
/* Use OFD fcntl() locks when we can */
/*************************************/
#if defined __linux__
	#define USE_FCNTL_LOCKS
// See https://patchwork.kernel.org/patch/9289177/
	#if defined F_OFD_SETLK && _FILE_OFFSET_BITS != 64
		#undef F_OFD_SETLK
	#endif

	#if defined F_OFD_SETLK
		#undef F_SETLK
		#define F_SETLK F_OFD_SETLK
		#undef F_SETLKW
		#define F_SETLKW F_OFD_SETLKW
	#else
		#warning Linux OFD locks not enabled!
	#endif

	#include <sys/vfs.h>    /* fstatfs() */
	#define CIFS_SUPER_MAGIC 0xFF534D42
	#define SMB2_SUPER_MAGIC 0xFE534D42

/* Linux CIFS can fail a lock with EAGAIN (local conflict) after the server
   granted it, leaving the server lock held: release it. */
static void undo_failed_lock(int fd, struct flock* alock, int err)
{
	struct statfs fs;
	struct flock  unlck = *alock;

	if (err != EAGAIN)
		return;
	if (fstatfs(fd, &fs) != 0
	    || (fs.f_type != CIFS_SUPER_MAGIC && fs.f_type != SMB2_SUPER_MAGIC))
		return;
	unlck.l_type = F_UNLCK;
	(void)fcntl(fd, F_SETLK, &unlck);
	errno = err;
}
#elif !defined(__QNX__) && !defined(__solaris__)
	#define USE_FLOCK_LOCKS
	#if defined F_OFD_SETLK
		#define USE_OFD_LOCKS
	#endif
	#if defined __APPLE__
		#include <sys/mount.h>  /* fstatfs() */
		#define USE_NFS_LOCK_TABLE
	#endif
#endif

#if defined USE_OFD_LOCKS
/* Returns 0 or -1 when the lock is set or refused, or 1 when the filesystem
   doesn't do OFD locks (macOS NFS and smbfs): use flock() instead. */
static int ofdlock_set(int fd, short type, off_t pos, off_t len, bool block)
{
	struct flock alock = {0};

	alock.l_type = type;
	alock.l_whence = SEEK_SET;
	alock.l_start = pos;
	alock.l_len = len;
	if (fcntl(fd, block ? F_OFD_SETLKW : F_OFD_SETLK, &alock) == 0)
		return 0;
	if (errno == ENOTSUP || errno == EOPNOTSUPP || errno == EINVAL)
		return 1;
	if (errno == EACCES)
		errno = EAGAIN;
	return -1;
}
#endif

#if defined USE_FLOCK_LOCKS
/* flock() locks the whole file, and unlocking releases it all. So track the
   ranges each descriptor has locked, and the share mode sopen() locked it in:
   release or downgrade the flock() only as those end (#1578). */

#if defined XPDEV_THREAD_SAFE
	#include <pthread.h>
static pthread_mutex_t flock_mutex = PTHREAD_MUTEX_INITIALIZER;
	#define FLOCK_ENTER()   pthread_mutex_lock(&flock_mutex)
	#define FLOCK_LEAVE()   pthread_mutex_unlock(&flock_mutex)
#else
	#define FLOCK_ENTER()
	#define FLOCK_LEAVE()
#endif

struct flock_range {
	off_t pos;
	off_t len;
	bool exclusive;
};

struct flock_fd {
	dev_t dev;
	ino_t ino;
	int share;          /* LOCK_SH, LOCK_EX or 0: sopen()'s share mode */
	int held;           /* LOCK_SH, LOCK_EX or 0: the flock() this fd holds */
	size_t ranges;
	size_t max_ranges;
	struct flock_range* range;
};

static struct flock_fd* flock_fds;
static size_t           flock_fds_len;

/* Returns the record for fd (which is the file 'st' describes), starting a
   new one if fd now refers to a different file than the one recorded (a
   closed and reused descriptor). The caller calls fstat() before taking the
   mutex: on a network filesystem it can be a round trip to the server. */
static struct flock_fd* flock_lookup(int fd, const struct stat* st, bool create)
{
	struct flock_fd* f;

	if (fd < 0)
		return NULL;
	if ((size_t)fd >= flock_fds_len) {
		size_t len = fd + 16;

		if (!create)
			return NULL;
		f = realloc(flock_fds, len * sizeof *f);
		if (f == NULL)
			return NULL;
		memset(f + flock_fds_len, 0, (len - flock_fds_len) * sizeof *f);
		flock_fds = f;
		flock_fds_len = len;
	}
	f = &flock_fds[fd];
	if (f->dev != st->st_dev || f->ino != st->st_ino) {
		if (!create)
			return NULL;
		f->dev = st->st_dev;
		f->ino = st->st_ino;
		f->share = 0;
		f->held = 0;
		f->ranges = 0;
	}
	return f;
}

/* The flock() operation the descriptor's share mode and ranges call for */
static int flock_wanted(const struct flock_fd* f)
{
	int    op = f->share;
	size_t i;

	for (i = 0; i < f->ranges; i++) {
		if (f->range[i].exclusive)
			return LOCK_EX;
		op = LOCK_SH;
	}
	return op;
}

/* Does the range overlap the one from 'pos' for 'len' bytes? A length of 0
   means through the end of the file, as with fcntl(). */
static bool flock_overlap(const struct flock_range* r, off_t pos, off_t len)
{
	if (r->pos < pos)
		return r->len == 0 || r->len > pos - r->pos;
	return len == 0 || len > r->pos - pos;
}

/* Updates the record after a failed flock(fd, op) */
static void flock_failed(int fd, struct flock_fd* f, int op, int err)
{
	if (f->held == op) {
		/* A conflict over a lock the record says is held: it wasn't, so
		   the record is stale */
		if (err == EWOULDBLOCK) {
			f->share = 0;
			f->held = 0;
			f->ranges = 0;
		}
	} else if (f->held != 0) {
		/* A conversion (shared <-> exclusive) is not atomic: a failed one
		   may have dropped the lock that was held */
		if (flock(fd, f->held | LOCK_NB) != 0 && errno != EOPNOTSUPP)
			f->held = 0;
	}
}

/* Takes the flock() the descriptor's record calls for. This always calls
   flock(), even when the record says it's held: a descriptor closed with a
   lock still held leaves its record behind, and if the number is reused for
   the same file, the record is stale. */
static int flock_take(int fd, struct flock_fd* f, int op)
{
	int err;

	if (flock(fd, op | LOCK_NB) == 0 || errno == EOPNOTSUPP) {
		f->held = op;
		return 0;
	}
	err = errno;
	flock_failed(fd, f, op, err);
	errno = err;
	return -1;
}

/* Releases or downgrades the descriptor's flock() as its record now calls for */
static int flock_release(int fd, struct flock_fd* f)
{
	int op = flock_wanted(f);

	if (op == f->held)
		return 0;
	if (op == 0) {
		if (flock(fd, LOCK_UN) != 0 && errno != EOPNOTSUPP)
			return -1;
	} else if (flock(fd, op | LOCK_NB) != 0 && errno != EOPNOTSUPP) {
		/* A failed downgrade (not atomic) leaves nothing held. The range
		   is unlocked as asked; the share mode's lock is lost. */
		f->held = 0;
		return 0;
	}
	f->held = op;
	return 0;
}

#if defined USE_NFS_LOCK_TABLE
/* On macOS NFS, flock() takes a whole-file lock owned by the process: other
   descriptors in the process don't conflict with it, and unlocking or closing
   any descriptor that called flock() releases it. So threads exclude each
   other through this table of the locks each descriptor holds, and the
   process holds the strongest flock() any of them needs (#1579). */

struct nfslock_held {
	int fd;
	off_t pos;
	off_t len;
	bool exclusive;
	bool share;         /* sopen()'s share mode: held until close */
};

struct nfslock_file {
	dev_t dev;
	ino_t ino;
	int held;           /* LOCK_SH, LOCK_EX or 0: the process's flock() */
	int busy;           /* a thread is in flock() for this file: 2 if blocking */
	size_t locks;
	size_t max_locks;
	struct nfslock_held* lock;
	struct nfslock_file* next;
};

static struct nfslock_file* nfslock_files;

/* Called with the mutex held */
static bool nfslock_is_nfs(int fd, dev_t dev)
{
	static struct {
		dev_t dev;
		bool nfs;
	}             cache[32];
	static size_t cached;
	struct statfs fs;
	size_t        i;
	bool          nfs;

	for (i = 0; i < cached; i++) {
		if (cache[i].dev == dev)
			return cache[i].nfs;
	}
	if (fstatfs(fd, &fs) != 0)
		return false;
	nfs = strcmp(fs.f_fstypename, "nfs") == 0;
	if (cached < sizeof cache / sizeof cache[0]) {
		cache[cached].dev = dev;
		cache[cached].nfs = nfs;
		cached++;
	}
	return nfs;
}

static int nfslock_rank(int op)
{
	return op == LOCK_EX ? 2 : (op == LOCK_SH);
}

static struct nfslock_file* nfslock_find(const struct stat* st, bool create)
{
	struct nfslock_file* f;

	for (f = nfslock_files; f != NULL; f = f->next) {
		if (f->dev == st->st_dev && f->ino == st->st_ino)
			return f;
	}
	if (!create)
		return NULL;
	f = calloc(1, sizeof *f);
	if (f == NULL)
		return NULL;
	f->dev = st->st_dev;
	f->ino = st->st_ino;
	f->next = nfslock_files;
	nfslock_files = f;
	return f;
}

static void nfslock_prune(struct nfslock_file* f)
{
	struct nfslock_file** p;

	if (f->locks != 0 || f->held != 0 || f->busy)
		return;
	for (p = &nfslock_files; *p != NULL; p = &(*p)->next) {
		if (*p == f) {
			*p = f->next;
			free(f->lock);
			free(f);
			return;
		}
	}
}

static int nfslock_wanted(const struct nfslock_file* f)
{
	int    op = 0;
	size_t i;

	for (i = 0; i < f->locks; i++) {
		if (f->lock[i].exclusive)
			return LOCK_EX;
		op = LOCK_SH;
	}
	return op;
}

/* Drops the locks of a descriptor that was closed without unlocking them.
   That close released the process's flock() too. */
static void nfslock_forget(struct nfslock_file* f, int fd)
{
	size_t i;
	bool   found = false;

	for (i = 0; i < f->locks;) {
		if (f->lock[i].fd == fd) {
			f->lock[i] = f->lock[--f->locks];
			found = true;
		} else
			i++;
	}
	if (found)
		f->held = 0;
}

/* A descriptor's locks are recorded by number, which a closed descriptor's
   successor reuses. So mark the open file description of each descriptor
   that takes a lock, with a flag that only affects pipes and sockets: a
   recorded lock whose descriptor is closed, or is no longer marked, is left
   over from a closed descriptor. */
static bool nfslock_live(int fd)
{
	return fcntl(fd, F_GETNOSIGPIPE) == 1;
}

static int nfslock_claim(int fd)
{
	struct nfslock_file* f;
	struct nfslock_file* next;
	int                  marked = fcntl(fd, F_GETNOSIGPIPE);

	if (marked != 0)
		return marked == 1 ? 0 : -1;
	for (f = nfslock_files; f != NULL; f = next) {
		next = f->next;
		nfslock_forget(f, fd);
		nfslock_prune(f);
	}
	return fcntl(fd, F_SETNOSIGPIPE, 1);
}

static void nfslock_sweep(struct nfslock_file* f)
{
	size_t i = 0;

	while (i < f->locks) {
		if (nfslock_live(f->lock[i].fd))
			i++;
		else {
			nfslock_forget(f, f->lock[i].fd);
			i = 0;
		}
	}
}

/* Does another descriptor in this process hold a conflicting lock? */
static bool nfslock_conflict(struct nfslock_file* f, int fd, off_t pos, off_t len, bool exclusive)
{
	struct flock_range r;
	size_t             i = 0;

	while (i < f->locks) {
		r.pos = f->lock[i].pos;
		r.len = f->lock[i].len;
		if (f->lock[i].fd == fd || !(exclusive || f->lock[i].exclusive)
		    || !flock_overlap(&r, pos, len)) {
			i++;
			continue;
		}
		if (nfslock_live(f->lock[i].fd))
			return true;
		nfslock_forget(f, f->lock[i].fd);
		i = 0;
	}
	return false;
}

/* Releases or downgrades the process's flock() to what its locks still need */
static int nfslock_settle(int fd, struct nfslock_file* f)
{
	int op;
	int result = 0;

	nfslock_sweep(f);
	op = nfslock_wanted(f);
	if (!f->busy && nfslock_rank(op) < nfslock_rank(f->held)) {
		if (op == 0) {
			if (flock(fd, LOCK_UN) != 0 && errno != EOPNOTSUPP)
				result = -1;
			else
				f->held = 0;
		} else if (flock(fd, op | LOCK_NB) != 0 && errno != EOPNOTSUPP)
			f->held = 0;    /* a downgrade is not atomic */
		else
			f->held = op;
	}
	nfslock_prune(f);
	return result;
}

static struct nfslock_held* nfslock_entry(struct nfslock_file* f, int fd, off_t pos, off_t len, bool share)
{
	size_t i;

	for (i = 0; i < f->locks; i++) {
		if (f->lock[i].fd == fd && f->lock[i].share == share
		    && f->lock[i].pos == pos && f->lock[i].len == len)
			return &f->lock[i];
	}
	return NULL;
}

/* Called, and returns, with the mutex held */
static int nfslock_lock(int fd, const struct stat* st, off_t pos, off_t len
                        , bool exclusive, bool share, bool block)
{
	struct nfslock_file* f;
	struct nfslock_held* l;
	struct nfslock_held  prev;
	int                  wait_ms;
	int                  op;
	int                  result;
	int                  err;

	if (nfslock_claim(fd) != 0)
		return -1;
	for (;;) {
		f = nfslock_find(st, /* create: */ true);
		if (f == NULL) {
			errno = ENOMEM;
			return -1;
		}
		if (f->busy == 0 && !nfslock_conflict(f, fd, pos, len, exclusive))
			break;
		if (!block && (f->busy == 0 || f->busy == 2)) {
			nfslock_prune(f);
			errno = EAGAIN;
			return -1;
		}
		wait_ms = f->busy ? 1 : 10;
		FLOCK_LEAVE();
		SLEEP(wait_ms);
		FLOCK_ENTER();
	}
	/* Locking a range that is already locked replaces it, as with fcntl() */
	l = nfslock_entry(f, fd, pos, len, share);
	if (l == NULL) {
		if (f->locks == f->max_locks) {
			l = realloc(f->lock, (f->max_locks + 4) * sizeof *l);
			if (l == NULL) {
				nfslock_prune(f);
				errno = ENOMEM;
				return -1;
			}
			f->lock = l;
			f->max_locks += 4;
		}
		l = &f->lock[f->locks++];
		prev.fd = -1;   /* marks a new lock */
	} else
		prev = *l;
	l->fd = fd;
	l->pos = pos;
	l->len = len;
	l->exclusive = exclusive;
	l->share = share;
	/* Always flock(): a close elsewhere in the process may have released it */
	nfslock_sweep(f);
	op = nfslock_wanted(f);
	f->busy = block ? 2 : 1;
	FLOCK_LEAVE();
	result = flock(fd, block ? op : (op | LOCK_NB));
	err = errno;
	FLOCK_ENTER();
	f->busy = 0;
	if (result == 0 || err == EOPNOTSUPP) {
		f->held = op;
		result = 0;
	} else {
		/* Either another host holds a conflicting lock, so this process
		   doesn't hold the one it had, or a failed conversion (not atomic)
		   dropped it */
		if (f->held != 0 && flock(fd, f->held | LOCK_NB) != 0 && errno != EOPNOTSUPP)
			f->held = 0;
		l = nfslock_entry(f, fd, pos, len, share);
		if (l != NULL) {
			if (prev.fd == -1)
				*l = f->lock[--f->locks];
			else
				*l = prev;
		}
		if (err == EWOULDBLOCK)
			err = EAGAIN;
		result = -1;
	}
	nfslock_settle(fd, f);
	errno = err;
	return result;
}

/* Called, and returns, with the mutex held */
static int nfslock_unlock(int fd, const struct stat* st, off_t pos, off_t len)
{
	struct nfslock_file* f = nfslock_find(st, /* create: */ false);
	struct flock_range   r;
	size_t               i;
	bool                 found = false;

	if (f == NULL)
		return 0;
	for (i = 0; i < f->locks;) {
		r.pos = f->lock[i].pos;
		r.len = f->lock[i].len;
		if (f->lock[i].fd == fd && !f->lock[i].share && flock_overlap(&r, pos, len)) {
			f->lock[i] = f->lock[--f->locks];
			found = true;
		} else
			i++;
	}
	if (!found)
		return 0;
	return nfslock_settle(fd, f);
}
#endif /* USE_NFS_LOCK_TABLE */

static int flock_range_lock(int fd, off_t pos, off_t len, bool exclusive, bool block)
{
	struct stat         st;
	struct flock_fd*    f = NULL;
	struct flock_range* r;
	struct flock_range  prev;
	size_t              i;
	int                 op;
	int                 result;
	int                 err;
	bool                known = fstat(fd, &st) == 0;

	FLOCK_ENTER();
#if defined USE_NFS_LOCK_TABLE
	if (known && nfslock_is_nfs(fd, st.st_dev)) {
		result = nfslock_lock(fd, &st, pos, len, exclusive, /* share: */ false, block);
		err = errno;
		FLOCK_LEAVE();
		errno = err;
		return result;
	}
#endif
	if (known)
		f = flock_lookup(fd, &st, /* create: */ true);
	if (f == NULL) {
		FLOCK_LEAVE();
		op = exclusive ? LOCK_EX : LOCK_SH;
		if (flock(fd, block ? op : (op | LOCK_NB)) != 0 && errno != EOPNOTSUPP)
			return -1;
		return 0;
	}
	/* Locking a range that is already locked replaces it, as with fcntl() */
	for (i = 0; i < f->ranges; i++) {
		if (f->range[i].pos == pos && f->range[i].len == len)
			break;
	}
	if (i == f->ranges) {
		if (f->ranges == f->max_ranges) {
			r = realloc(f->range, (f->max_ranges + 4) * sizeof *r);
			if (r == NULL) {
				FLOCK_LEAVE();
				errno = ENOMEM;
				return -1;
			}
			f->range = r;
			f->max_ranges += 4;
		}
		f->ranges++;
		prev.pos = 0;
		prev.len = -1;  /* marks a new range */
		prev.exclusive = false;
	} else
		prev = f->range[i];
	f->range[i].pos = pos;
	f->range[i].len = len;
	f->range[i].exclusive = exclusive;
	op = flock_wanted(f);
	if (block) {
		/* Don't wait for another process while holding the mutex */
		FLOCK_LEAVE();
		result = flock(fd, op);
		err = errno;
		FLOCK_ENTER();
		f = flock_lookup(fd, &st, /* create: */ true);
		if (f != NULL) {
			if (result == 0 || err == EOPNOTSUPP) {
				f->held = op;
				result = 0;
			} else
				flock_failed(fd, f, op, err);
		}
	} else {
		result = flock_take(fd, f, op);
		err = errno;
	}
	if (result != 0 && f != NULL && i < f->ranges) {
		if (prev.len == -1)
			f->range[i] = f->range[--f->ranges];
		else
			f->range[i] = prev;
	}
	FLOCK_LEAVE();
	errno = err;
	return result;
}

static int flock_range_unlock(int fd, off_t pos, off_t len)
{
	struct stat      st;
	struct flock_fd* f = NULL;
	size_t           i;
	bool             found = false;
	int              result;
#if defined USE_NFS_LOCK_TABLE
	int              err;
#endif
	bool             known = fstat(fd, &st) == 0;

	FLOCK_ENTER();
#if defined USE_NFS_LOCK_TABLE
	if (known && nfslock_is_nfs(fd, st.st_dev)) {
		result = nfslock_unlock(fd, &st, pos, len);
		err = errno;
		FLOCK_LEAVE();
		errno = err;
		return result;
	}
#endif
	if (known)
		f = flock_lookup(fd, &st, /* create: */ false);
	if (f == NULL) {
		FLOCK_LEAVE();
		if (flock(fd, LOCK_UN) != 0 && errno != EOPNOTSUPP)
			return -1;
		return 0;
	}
	for (i = 0; i < f->ranges;) {
		if (flock_overlap(&f->range[i], pos, len)) {
			f->range[i] = f->range[--f->ranges];
			found = true;
		} else
			i++;
	}
	/* Unlocking a range that isn't locked changes nothing, as with fcntl() */
	result = found ? flock_release(fd, f) : 0;
	FLOCK_LEAVE();
	return result;
}

/* Locks a descriptor sopen() just opened in its share mode: LOCK_SH, LOCK_EX
   or 0 (SH_DENYNO) */
static int flock_share(int fd, int share)
{
	struct stat      st;
	struct flock_fd* f;
	bool             known = fstat(fd, &st) == 0;
#if defined USE_NFS_LOCK_TABLE
	int              result = 0;
	int              err;

	if (known) {
		FLOCK_ENTER();
		if (nfslock_is_nfs(fd, st.st_dev)) {
			if (share != 0)
				result = nfslock_lock(fd, &st, 0, 0, share == LOCK_EX, /* share: */ true, /* block: */ false);
			err = errno;
			FLOCK_LEAVE();
			errno = err;
			return result;
		}
		FLOCK_LEAVE();
	}
#endif
	if (share != 0 && flock(fd, share | LOCK_NB) != 0 && errno != EOPNOTSUPP)
		return -1;
	if (!known)
		return 0;
	FLOCK_ENTER();
	f = flock_lookup(fd, &st, /* create: */ share != 0);
	if (f != NULL) {
		f->share = share;
		f->held = share;
		f->ranges = 0;
	}
	FLOCK_LEAVE();
	return 0;
}
#endif /* USE_FLOCK_LOCKS */

/* Sets a lock on a portion of a file */
int xp_lockfile(int fd, off_t pos, off_t len, bool block)
{
#if defined USE_FCNTL_LOCKS
	struct flock alock = {0};

	// fcntl() will return EBADF if we try to set a write lock a file opened O_RDONLY
	int          flags;
	if ((flags = fcntl(fd, F_GETFL)) == -1)
		return -1;
	if ((flags & (O_RDONLY | O_RDWR | O_WRONLY)) == O_RDONLY)
		alock.l_type = F_RDLCK; /* set read lock to prevent writes */
	else
		alock.l_type = F_WRLCK; /* set write lock to prevent all access */
	alock.l_whence = L_SET;     /* SEEK_SET */
	alock.l_start = pos;
	alock.l_len = len;

	int result = fcntl(fd, block ? F_SETLKW : F_SETLK, &alock);
	if (result == -1 && errno != EINVAL) {
		undo_failed_lock(fd, &alock, errno);
		return -1;
	}
#elif defined USE_FLOCK_LOCKS
	/* flock() isn't forced to a lock type by the fd's access mode the way
	   fcntl() is, so mirror the fcntl path: a read-only fd takes a shared
	   lock, so concurrent readers don't serialize. */
	int  flags = fcntl(fd, F_GETFL);
	bool exclusive = flags == -1 || (flags & (O_RDONLY | O_RDWR | O_WRONLY)) != O_RDONLY;
#if defined USE_OFD_LOCKS
	int  result = ofdlock_set(fd, exclusive ? F_WRLCK : F_RDLCK, pos, len, block);

	if (result <= 0)
		return result;
#endif
	return flock_range_lock(fd, pos, len, exclusive, block);
#endif
	return 0;
}

/* Removes a lock from a file record */
int unlock(int fd, off_t pos, off_t len)
{

#if defined USE_FCNTL_LOCKS
	struct flock alock = {0};

	alock.l_type = F_UNLCK;   /* remove the lock */
	alock.l_whence = L_SET;
	alock.l_start = pos;
	alock.l_len = len;
	int result = fcntl(fd, F_SETLK, &alock);
	if (result == -1 && errno != EINVAL)
		return -1;
#elif defined USE_FLOCK_LOCKS
#if defined USE_OFD_LOCKS
	int result = ofdlock_set(fd, F_UNLCK, pos, len, /* block: */ false);

	if (result <= 0)
		return result;
#endif
	return flock_range_unlock(fd, pos, len);
#endif

	return 0;
}

/* Sets a shared (read) lock on a portion of a file: allows concurrent readers,
   conflicting only with an exclusive (write) lock.  Non-blocking, like lock(). */
int rdlock(int fd, off_t pos, off_t len)
{
#if defined USE_FCNTL_LOCKS
	struct flock alock = {0};

	alock.l_type = F_RDLCK;     /* shared/read lock */
	alock.l_whence = L_SET;     /* SEEK_SET */
	alock.l_start = pos;
	alock.l_len = len;

	int result = fcntl(fd, F_SETLK, &alock);
	if (result == -1 && errno != EINVAL) {
		undo_failed_lock(fd, &alock, errno);
		return -1;
	}
#elif defined USE_FLOCK_LOCKS
#if defined USE_OFD_LOCKS
	int result = ofdlock_set(fd, F_RDLCK, pos, len, /* block: */ false);

	if (result <= 0)
		return result;
#endif
	return flock_range_lock(fd, pos, len, /* exclusive: */ false, /* block: */ false);
#endif
	return 0;
}

/* Opens a file in specified sharing (file-locking) mode */
/*
 * This is how it *SHOULD* work:
 * Values of DOS 2-6.22 file sharing behavior:
 *          | Second and subsequent Opens
 * First    |Compat Deny   Deny   Deny   Deny
 * Open     |       All    Write  Read   None
 *          |R W RW R W RW R W RW R W RW R W RW
 * - - - - -| - - - - - - - - - - - - - - - - -
 * Compat R |Y Y Y  N N N  1 N N  N N N  1 N N
 *        W |Y Y Y  N N N  N N N  N N N  N N N
 *        RW|Y Y Y  N N N  N N N  N N N  N N N
 * - - - - -|
 * Deny   R |C C C  N N N  N N N  N N N  N N N
 * All    W |C C C  N N N  N N N  N N N  N N N
 *        RW|C C C  N N N  N N N  N N N  N N N
 * - - - - -|
 * Deny   R |2 C C  N N N  Y N N  N N N  Y N N
 * Write  W |C C C  N N N  N N N  Y N N  Y N N
 *        RW|C C C  N N N  N N N  N N N  Y N N
 * - - - - -|
 * Deny   R |C C C  N N N  N Y N  N N N  N Y N
 * Read   W |C C C  N N N  N N N  N Y N  N Y N
 *        RW|C C C  N N N  N N N  N N N  N Y N
 * - - - - -|
 * Deny   R |2 C C  N N N  Y Y Y  N N N  Y Y Y
 * None   W |C C C  N N N  N N N  Y Y Y  Y Y Y
 *        RW|C C C  N N N  N N N  N N N  Y Y Y
 *
 * Legend:
 * Y = open succeeds,
 * N = open fails with error code 05h.
 * C = open fails, INT 24 generated.
 * 1 = open succeeds if file read-only, else fails with error code.
 * 2 = open succeeds if file read-only, else fails with INT 24
 */
#if !defined(__QNX__)
int sopen(const char *fn, int sh_access, int share, ...)
{
	int     fd;
#ifdef S_IREAD
	int     pmode = S_IREAD;
#else
	int     pmode = 0;
#endif
	va_list ap;

	if (sh_access & O_CREAT) {
		va_start(ap, share);
		pmode = va_arg(ap, unsigned int);
		va_end(ap);
	}

	if ((fd = open(fn, sh_access, pmode)) < 0)
		return -1;

	if (share == SH_DENYNO || share == SH_COMPAT) { /* no lock needed */
#if defined USE_FLOCK_LOCKS
		(void)flock_share(fd, 0);
#endif
		return fd;
	}

#if defined USE_FCNTL_LOCKS

	struct flock alock = {0}; // lock entire file from offset 0

	if (share == SH_DENYWR)
		alock.l_type = F_RDLCK; /* set read lock to prevent writes */
	else
		alock.l_type = F_WRLCK; /* set write lock to prevent all access */

	if (fcntl(fd, F_SETLK, &alock) != 0) {
		int err = errno;
		close(fd);
		/* POSIX allows EACCES or EAGAIN for a conflicting lock: report
		   EAGAIN, so EACCES from here always means a permission error */
		errno = (err == EACCES) ? EAGAIN : err;
		return -1;
	}

#elif defined USE_FLOCK_LOCKS

#if defined USE_OFD_LOCKS
	switch (ofdlock_set(fd, (share == SH_DENYWR) ? F_RDLCK : F_WRLCK, 0, 0, /* block: */ false)) {
		case 0:
			return fd;
		case -1:
		{
			int err = errno;
			close(fd);
			errno = err;
			return -1;
		}
	}
#endif
	if (flock_share(fd, (share == SH_DENYRW) ? LOCK_EX : LOCK_SH) != 0) { /* else SH_DENYWR */
		int err = errno;
		close(fd);
		errno = (err == EWOULDBLOCK) ? EAGAIN : err;
		return -1;
	}
#endif
	return fd;
}
#endif /* !QNX */

#elif defined(_MSC_VER) || defined(__MINGW32__) || defined(__DMC__)

#include <io.h>             /* tell, _get_osfhandle */
#include <stdio.h>          /* SEEK_SET */
#include <sys/locking.h>    /* _locking */
#include <errno.h>          /* errno, EACCES */
#include <stdarg.h>         /* va_list */
#include <windows.h>        /* LockFileEx/UnlockFileEx, HANDLE, OVERLAPPED */

/* Fix MinGW locking.h typo */
#if defined LK_UNLOCK && !defined LK_UNLCK
	#define LK_UNLCK LK_UNLOCK
#endif

int unlock(int file, off_t offset, off_t size)
{
	HANDLE h = (HANDLE)_get_osfhandle(file);
	if (h == INVALID_HANDLE_VALUE)
		return -1;

	LARGE_INTEGER off, len;
	off.QuadPart = offset;
	len.QuadPart = size;
	OVERLAPPED ov = {0};
	ov.Offset = off.LowPart;
	ov.OffsetHigh = off.HighPart;
	/* UnlockFileEx releases the lock on this range whether it was taken
	   exclusively (lock/xp_lockfile) or shared (rdlock). */
	if (!UnlockFileEx(h, 0, len.LowPart, len.HighPart, &ov))
		return -1;
	return 0;
}

/* Sets a shared (read) lock on a portion of a file: allows concurrent readers,
   conflicting only with an exclusive (write) lock.  Non-blocking, like lock().
   Uses LockFileEx (the only Windows API offering shared byte-range locks;
   _locking() is exclusive-only). */
int rdlock(int fd, off_t pos, off_t len)
{
	HANDLE h = (HANDLE)_get_osfhandle(fd);
	if (h == INVALID_HANDLE_VALUE)
		return -1;

	LARGE_INTEGER off, sz;
	off.QuadPart = pos;
	sz.QuadPart = len;
	OVERLAPPED ov = {0};
	ov.Offset = off.LowPart;
	ov.OffsetHigh = off.HighPart;
	if (!LockFileEx(h, LOCKFILE_FAIL_IMMEDIATELY, 0, sz.LowPart, sz.HighPart, &ov)) {
		errno = EACCES;
		return -1;
	}
	return 0;
}

/* Whether an open file is on a network drive. If that can't be determined, no. */
static bool is_remote_file(HANDLE h)
{
	typedef LONG (WINAPI *query_volume_func_t)(HANDLE, void* iosb, void* info, ULONG len, int info_class);
	static query_volume_func_t query_volume;
	void*                      iosb[2] = {0};   /* IO_STATUS_BLOCK */
	struct { ULONG type, characteristics; } device = {0};   /* FILE_FS_DEVICE_INFORMATION */
	const int                  file_fs_device_information = 4;
	const ULONG                file_remote_device = 0x10;

	if (query_volume == NULL) {
		HMODULE ntdll = GetModuleHandleA("ntdll.dll");
		if (ntdll == NULL)
			return false;
		query_volume = (query_volume_func_t)GetProcAddress(ntdll, "NtQueryVolumeInformationFile");
		if (query_volume == NULL)
			return false;
	}
	return query_volume(h, iosb, &device, sizeof device, file_fs_device_information) == 0
	       && (device.characteristics & file_remote_device) != 0;
}

/* Opens a file in specified sharing (file-locking) mode, as the CRT's _sopen()
   does, and if it's on a network drive, locks the whole file to match, as
   sopen() does on Unix.
   Windows and SMB servers enforce the deny modes among themselves, but a host
   using the same file over NFS, or a process on the server, sees only locks.
   A local file needs no lock: Windows enforces the deny modes for every process
   and for SMB clients of this system.

   The lock is mandatory and lasts until the file is closed. Don't lock() a
   range of a file opened in a deny mode: Windows refuses an exclusive lock
   that overlaps another, even one held through the same handle. */
int xp_sopen(const char* fn, int sh_access, int share, ...)
{
	int     fd;
	int     pmode = 0;
	bool    writable = (sh_access & (O_WRONLY | O_RDWR)) != 0;
	bool    lockit = (share == SH_DENYRW || (share == SH_DENYWR && !writable));
	bool    truncate = lockit && writable && (sh_access & O_TRUNC);
	va_list ap;

	if (sh_access & O_CREAT) {
		va_start(ap, share);
		pmode = va_arg(ap, int);
		va_end(ap);
	}

	/* Truncating ignores other hosts' locks, so wait until we hold any lock needed */
	if (truncate)
		sh_access &= ~O_TRUNC;

	if ((fd = _sopen(fn, sh_access, share, pmode)) == -1)
		return -1;

	/* Note: a shared lock would block our own writes, so a writable file opened
	   SH_DENYWR isn't locked */
	if (lockit && is_remote_file((HANDLE)_get_osfhandle(fd))) {
		OVERLAPPED ov = {0};
		DWORD      flags = LOCKFILE_FAIL_IMMEDIATELY;

		if (share == SH_DENYRW)
			flags |= LOCKFILE_EXCLUSIVE_LOCK;
		/* From offset 0 to the maximum file offset, so appends are covered.
		   Any other failure means that this file system has no locks */
		if (!LockFileEx((HANDLE)_get_osfhandle(fd), flags, 0, MAXDWORD, MAXLONG, &ov)
		    && GetLastError() == ERROR_LOCK_VIOLATION) {
			_close(fd);
			errno = EACCES;
			_doserrno = ERROR_LOCK_VIOLATION; /* for FILE_OPEN_RETRY_ERRNO() */
			return -1;
		}
	}

	/* As O_TRUNC does, update the time stamp of a file that's already empty:
	   changing its length does, setting the same length doesn't */
	if (truncate && _filelengthi64(fd) == 0)
		(void)chsize(fd, 1);
	if (truncate && chsize(fd, 0) != 0) {
		int   err = errno;
		DWORD doserr = _doserrno;
		_close(fd);
		errno = err;
		_doserrno = doserr;
		return -1;
	}
	return fd;
}

#endif  /* !__unix__ && (_MSC_VER || __MINGW32__ || __DMC__) */

int lock(int fd, off_t pos, off_t len)
{
	return xp_lockfile(fd, pos, len, /* block */ false);
}

#if defined(NEEDS_GETDELIM)
static size_t
p2roundup(size_t n)
{
	if (n & (n - 1)) { // If n isn't a power of two already...
		n--;
		n |= n >> 1;
		n |= n >> 2;
		n |= n >> 4;
		n |= n >> 8;
		n |= n >> 16;
#if SIZE_T_MAX > 0xffffffffU
		n |= n >> 32;
#endif
		n++;
	}
	return n;
}

static int expandtofit(char **linep, size_t len, size_t *linecapp)
{
	char * newline;
	size_t newcap;

	if (len + 1 >= LONG_MAX)
		return -1;
	if (len > *linecapp) {
		if (len == LONG_MAX)
			newcap = LONG_MAX;
		else
			newcap = p2roundup(len);
		newline = (char *)realloc(*linep, newcap);
		if (newline == NULL)
			return -1;
		*linecapp = newcap;
		*linep = newline;
	}
	return 0;
}

ssize_t getdelim(char **linep, size_t *linecapp, int delimiter, FILE *stream)
{
	size_t linelen;
	int    ch;

	if (linep == NULL || linecapp == NULL)
		return -1;
	if (*linep == NULL)
		*linecapp = 0;
	if (feof(stream)) {
		if (expandtofit(linep, 1, linecapp))
			return -1;
		(*linep)[0] = 0;
		return -1;
	}

	linelen = 0;
	for (;;) {
		ch = fgetc(stream);
		if (ch == EOF)
			break;
		if (expandtofit(linep, linelen + 2, linecapp))
			return -1;
		(*linep)[linelen++] = ch;
		if (ch == delimiter)
			break;
	}
	(*linep)[linelen] = 0;
	if (linelen == 0)
		return -1;
	return linelen;
}
#endif

#ifdef __unix__
FILE *_fsopen(const char *pszFilename, const char *pszMode, int shmode)
{
#ifdef __EMSCRIPTEN__
	fprintf(stderr, "%s not implemented\n", __func__);
	return NULL;
#else
	int         file;
	int         Mode = 0;
	const char *p;

	for (p = pszMode; *p; p++)  {
		switch (*p)  {
			case 'r':
				Mode |= 1;
				break;
			case 'w':
				Mode |= 2;
				break;
			case 'a':
				Mode |= 4;
				break;
			case '+':
				Mode |= 8;
				break;
			case 'b':
			case 't':
				break;
			default:
				errno = EINVAL;
				return NULL;
		}
	}
	switch (Mode)  {
		case 1:
			Mode = O_RDONLY;
			break;
		case 2:
			Mode = O_WRONLY | O_CREAT | O_TRUNC;
			break;
		case 4:
			Mode = O_APPEND | O_WRONLY | O_CREAT;
			break;
		case 9:
			Mode = O_RDWR | O_CREAT;
			break;
		case 10:
			Mode = O_RDWR | O_CREAT | O_TRUNC;
			break;
		case 12:
			Mode = O_RDWR | O_APPEND | O_CREAT;
			break;
		default:
			errno = EINVAL;
			return NULL;
	}
	if (Mode & O_CREAT)
		file = sopen(pszFilename, Mode, shmode, S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH);
	else
		file = sopen(pszFilename, Mode, shmode);
	if (file == -1)
		return NULL;
	return fdopen(file, pszMode);
#endif
}
#endif

#ifdef _WIN32
#include <sys/locking.h>    /* LK_LOCK */
#if defined __BORLANDC__
	#define _locking locking
#endif
int xp_lockfile(int file, off_t offset, off_t size, bool block)
{
#if defined(__BORLANDC__)
	/* Borland (legacy GUI builds) keeps the exclusive _locking()/locking()
	   implementation; the LockFileEx path below is for MSVC/MinGW/DMC. */
	int   i;
	off_t pos;

	pos = tell(file);
	if (offset != pos)
		(void)lseek(file, offset, SEEK_SET);
	do {
		i = _locking(file, block ? LK_LOCK : LK_NBLCK, (long)size);
	} while (block && i != 0 && errno == EDEADLOCK);
	if (offset != pos)
		(void)lseek(file, pos, SEEK_SET);
	return i;
#else
	/* Exclusive byte-range lock via LockFileEx so it pairs with UnlockFileEx
	   (unlock()) and so rdlock() can take a *shared* lock on the same ranges -
	   _locking() offers exclusive locks only, which serializes even read-only
	   record reads (a severe problem over SMB - see GitLab #1153). */
	HANDLE h = (HANDLE)_get_osfhandle(file);
	if (h == INVALID_HANDLE_VALUE)
		return -1;

	DWORD flags = LOCKFILE_EXCLUSIVE_LOCK;
	if (!block)
		flags |= LOCKFILE_FAIL_IMMEDIATELY;
	LARGE_INTEGER off, sz;
	off.QuadPart = offset;
	sz.QuadPart = size;
	OVERLAPPED ov = {0};
	ov.Offset = off.LowPart;
	ov.OffsetHigh = off.HighPart;
	if (!LockFileEx(h, flags, 0, sz.LowPart, sz.HighPart, &ov)) {
		errno = EACCES;
		return -1;
	}
	return 0;
#endif
}

/****************************************************************************/
/* Whether the last failed file call on this thread hit a file that was     */
/* deleted while still open (STATUS_DELETE_PENDING), which Win32 reports as */
/* ERROR_ACCESS_DENIED until the last handle to the file closes             */
/****************************************************************************/
bool xp_delete_pending(void)
{
	typedef LONG (WINAPI *rtl_status_func_t)(void);
	static rtl_status_func_t rtl_get_last_nt_status;
	HMODULE                  ntdll;

	if (rtl_get_last_nt_status == NULL) {
		if ((ntdll = GetModuleHandleA("ntdll.dll")) == NULL)
			return false;
		rtl_get_last_nt_status = (rtl_status_func_t)GetProcAddress(ntdll, "RtlGetLastNtStatus");
		if (rtl_get_last_nt_status == NULL)
			return false;
	}
	return rtl_get_last_nt_status() == (LONG)0xC0000056; /* STATUS_DELETE_PENDING */
}
#endif // _WIN32


#ifndef _WIN32
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 34))
	#define XP_HAVE_CLOSEFROM
#elif defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) \
	|| defined(__DragonFly__) || defined(__solaris__)
	#define XP_HAVE_CLOSEFROM
#endif

/****************************************************************************/
/* Close every descriptor above stderr, except (optionally) one to be	    */
/* inherited deliberately.  For use between fork() and exec(): a child must  */
/* not inherit this process's sockets, message bases, or anything a library  */
/* opened where we never see the descriptor.  GitLab #1174.                 */
/*                                                                          */
/* Only async-signal-safe calls are legal here, since other threads are      */
/* still holding locks in the forked child - hence no /proc walk.           */
/****************************************************************************/
void xp_close_inherited_fds(int keep)
{
	const int first = STDERR_FILENO + 1;
	int       fd;

#ifdef XP_HAVE_CLOSEFROM
	/* Everything above the kept descriptor goes in one call; the handful below
	   it is a bounded loop, so no descriptor limit has to be consulted. */
	if (keep >= first) {
		for (fd = first; fd < keep; fd++)
			close(fd);
		closefrom(keep + 1);
	}
	else
		closefrom(first);
#else
	long max;

	if ((max = sysconf(_SC_OPEN_MAX)) < 0)
		max = 1024;
	for (fd = first; fd < max; fd++) {
		if (fd != keep)
			close(fd);
	}
#endif
}
#endif

/****************************************************************************/
/* Whether the last failed rename or removal was blocked by another process */
/* holding the file open (e.g. a virus scanner, or a host of an SMB share)  */
/****************************************************************************/
static bool file_busy(void)
{
#ifdef _WIN32
	return GetLastError() == ERROR_SHARING_VIOLATION;
#else
	return errno == EBUSY;
#endif
}

/****************************************************************************/
/* Renames 'src' to 'dest', replacing any existing 'dest' and retrying      */
/* (briefly) while another process holds either file open.                  */
/* Returns 0 on success, or -1 with errno (and the Windows last-error) set  */
/****************************************************************************/
int xp_replace_file(const char* src, const char* dest)
{
	int retry;

	for (retry = 0;; retry++) {
#ifdef _WIN32
		DWORD err;

		if (MoveFileExA(src, dest, MOVEFILE_REPLACE_EXISTING))
			return 0;
		err = GetLastError();
		switch (err) {
			case ERROR_FILE_NOT_FOUND:
			case ERROR_PATH_NOT_FOUND:
				errno = ENOENT;
				break;
			case ERROR_SHARING_VIOLATION:
			case ERROR_LOCK_VIOLATION:
			case ERROR_ACCESS_DENIED:
				errno = EACCES;
				break;
			default:
				errno = EIO;
				break;
		}
		SetLastError(err);
#else
		if (rename(src, dest) == 0)
			return 0;
#endif
		if (!file_busy() || retry >= XP_FILE_BUSY_RETRIES)
			return -1;
		SLEEP(XP_FILE_BUSY_DELAY);
	}
}

/****************************************************************************/
/* rename(), retrying (briefly) while another process holds either file     */
/* open. Whether an existing 'dest' is replaced varies by platform.         */
/****************************************************************************/
int xp_rename_file(const char* src, const char* dest)
{
	int retry;

	for (retry = 0; rename(src, dest) != 0; retry++) {
		if (!file_busy() || retry >= XP_FILE_BUSY_RETRIES)
			return -1;
		SLEEP(XP_FILE_BUSY_DELAY);
	}
	return 0;
}

/****************************************************************************/
/* Removes a file, retrying (briefly) while another process holds it open.  */
/* Returns 0 on success, or -1 with errno (and the Windows last-error) set  */
/****************************************************************************/
int xp_remove_file(const char* path)
{
	int retry;

	for (retry = 0; remove(path) != 0; retry++) {
		if (!file_busy() || retry >= XP_FILE_BUSY_RETRIES)
			return -1;
		SLEEP(XP_FILE_BUSY_DELAY);
	}
	return 0;
}
