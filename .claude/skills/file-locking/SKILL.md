---
name: file-locking
description: Use when writing or reviewing C/C++ code that locks shared files through xpdev — sopen() share modes (SH_DENYNO/SH_DENYWR/SH_DENYRW), nopen(), lock(), rdlock(), unlock(), xp_lockfile() — or that opens, locks and closes files other nodes, servers or hosts use at the same time (node.dab, user.tab, message bases, file bases, any data/ file). Covers what each call really does on Windows, Linux, macOS (local disk, NFS, smbfs) and other Unixes, how locks behave between threads, processes and hosts sharing an install over SMB or NFS, and the rules code must follow to stay correct on all of them. Trigger on "add record locking", "lock this file", "why does unlock fail on Windows", "lock works on Linux but not the Mac", "share the install between hosts", "NFS/SMB locking", or any change to src/xpdev/filewrap.c.
---

# File and record locking with xpdev

Synchronet nodes and servers are threads of one process, several processes
can share one install (sbbs, jsexec, smbutil, scfg, ...), and one install can
be shared by several hosts over SMB or NFS. xpdev's locking calls behave
differently on each platform and filesystem. Code that is correct on one can
corrupt data, deadlock, or fail every time on another. The implementation is
in `src/xpdev/filewrap.c`.

## The calls

| Call | Does | Blocks? |
|---|---|---|
| `sopen(path, access, share[, mode])` | open, then lock the whole file in the share mode | no |
| `nopen(path, access)` (sbbs3) | `sopen()`: `SH_DENYWR` if `O_RDONLY`, `SH_DENYNO` with `O_DENYNONE`, else `SH_DENYRW`; retries | retries |
| `lock(fd, pos, len)` | `xp_lockfile(fd, pos, len, false)` | no |
| `xp_lockfile(fd, pos, len, block)` | lock a byte range: exclusive, but **shared on Unix if `fd` is read-only** | if `block` |
| `rdlock(fd, pos, len)` | shared lock on a byte range; `fd` must be readable | no |
| `unlock(fd, pos, len)` | release a range | — |

A conflict returns -1 with `errno` `EAGAIN` from Unix `sopen()`, `EACCES` from
Windows. Retry with `FILE_RETRY_ERRNO()` / `FILE_OPEN_RETRY_ERRNO()` and
`FILE_RETRY_DELAY()` (`filewrap.h`), as `nopen()` and `getnodedat()` do.

## What a lock really is, by platform

| Platform / filesystem | Record locks | Owned by | `sopen()` share mode |
|---|---|---|---|
| **Windows** (MSVC/MinGW) | `LockFileEx()` byte ranges, **mandatory** | handle (+ process) | real deny modes, enforced by Windows or the SMB server, plus, on a network drive only, a whole-file `LockFileEx()` lock (`xp_sopen()`, #1583); none for a writable `SH_DENYWR` open. Borland builds: deny modes only |
| **Linux**, any filesystem | OFD `fcntl()` byte ranges, advisory | open file description | whole-file OFD read/write lock |
| **macOS, local disk** | OFD `fcntl()` byte ranges, advisory (#1580) | open file description | whole-file OFD read/write lock |
| **macOS, NFS** | `flock()`: **whole file**, owned by the **process**, plus a process-wide table that gives byte-range exclusion between threads (#1579) | process | whole-file `flock()` + table |
| **macOS, smbfs** | `flock()`: **whole file**, always exclusive, with per-descriptor range tracking (#1578); **no exclusion between threads** | process | whole-file `flock()`; `SH_DENYWR` readers in different processes refuse each other |
| **FreeBSD and other Unixes** | `flock()`: **whole file**, with per-descriptor range tracking (#1578) | open file description | whole-file `flock()` |

How they meet across hosts sharing an install:

- **Samba** (`posix locking`, the default) maps Windows clients' byte-range
  locks to POSIX locks on the server, so Windows hosts, Linux hosts and NFS
  clients see each other's **record locks**.
- **Windows `sopen()` also locks the whole file if it's on a network drive**
  (#1583), so there its share mode does keep Linux and Mac lockers out. A
  local file isn't locked: Windows enforces its deny modes for local
  processes and its own SMB clients (NFS clients of a Windows server aren't covered). `_sopen()`, `_fsopen()`, `CreateFile()`
  and Borland builds (sbbsctrl, useredit) don't.
- **Truncating ignores locks over SMB**, whether by `chsize()` or `O_TRUNC`:
  lock first (Windows `sopen()` does), and don't truncate after a failed write.
- **Windows share/deny modes exist only inside smbd.** An NFS client or a
  process on the server doesn't see them. A deny mode without the lock above
  doesn't keep a Linux or Mac host out.
- **A Mac on NFS locks whole files** as far as other hosts can see: while any
  thread in that process holds any record lock on a file, other hosts can't
  lock any part of it.
- Advisory locks only stop other lockers: `fopen()`, `open()` and plain
  `read()`/`write()` ignore them on Unix, while on Windows a locked range
  makes other handles' reads and writes fail.

## Rules for code that locks

1. **Unlock exactly the range you locked.** Windows requires each
   `UnlockFileEx()` to match one earlier lock exactly: no partial unlocks, no
   single unlock spanning two locks. POSIX would allow either, so this only
   breaks on Windows.
2. **Pair every lock with exactly one unlock, and don't lock a range you
   already hold.** POSIX replaces the old lock (one unlock releases it);
   Windows refuses an overlapping exclusive lock and stacks shared ones (each
   needs its own unlock).
3. **Lock before reading a record another writer may change, and don't read or
   write through one descriptor a range you locked through another.** Windows
   locks are mandatory: I/O through a different handle (even in the same
   process) to an exclusively locked range fails, and a shared lock blocks
   writes by everyone, the locker included.
4. **Assume a record lock may lock the whole file.** On macOS NFS and smbfs and
   on the BSDs it does, at least as other processes or hosts see it. Keep
   critical sections short, and don't hold a lock while waiting on a user,
   the network, or another lock.
5. **Don't hold locks on one file through two descriptors at once.** With
   per-descriptor whole-file locks (BSD), a second descriptor's lock on
   a different record conflicts with the first. Lock through one descriptor.
6. **Unlock before closing; never rely on `close()` to release.** Windows may
   release a closed handle's locks late. On macOS NFS, closing a descriptor
   that called `flock()` releases the **whole process's** lock on that file,
   including locks other threads still hold, until the next lock call on the
   file. On macOS smbfs, closing **any** descriptor of the file does, even one
   that never locked.
7. **Prefer one long-lived descriptor to open/lock/close churn** on hot shared
   files (as `sbbs_t::nodefile` does for `node.dab`). Each such close is the
   macOS NFS gap in rule 6.
8. **Lock type follows the access mode on Unix.** `lock()`/`xp_lockfile()` on
   an `O_RDONLY` descriptor take a shared lock (POSIX can't write-lock a
   read-only descriptor); on Windows they're always exclusive. `rdlock()` and
   `sopen(SH_DENYWR)` need a readable descriptor; on Linux and macOS local
   disks they fail with `EBADF` on `O_WRONLY`.
9. **A record lock inside a share-mode lock is not nested.** On Linux and
   macOS local disks, unlocking a record within a region that
   `sopen(SH_DENYWR/SH_DENYRW)` locked unlocks that range of the share-mode
   lock too. Don't depend on the share mode surviving record unlocks. On
   Windows, an exclusive record lock there fails on a network drive. JavaScript's `File.lock()`
   and Baja's file lock skip the record lock for a file opened that way.
10. **Don't depend on share modes to keep out other hosts or non-xpdev code.**
   On Unix they're advisory whole-file locks; on Windows only
   `sopen()` of a file on a network drive adds a lock that NFS clients see. Use record locks for data other hosts write.

## macOS NFS details (filewrap.c `nfslock_*`)

- NFS files are recognized with `fstatfs()` (`f_fstypename` "nfs"), cached per
  device. OFD calls return `ENOTSUP` there and fall back.
- The table records each descriptor's ranges and share mode by (device,
  inode). A conflicting request from another descriptor is refused, or waits
  (polling) if blocking. The process's `flock()` is the strongest any entry
  needs, re-taken on every lock call and released when none needs it.
- Each descriptor that takes a lock gets its open file description marked
  with `F_SETNOSIGPIPE` (no effect on regular files). An entry whose
  descriptor is closed or unmarked was left by a closed descriptor whose
  number was reused, and is dropped.
- Closing a descriptor that never called `flock()` doesn't release the
  process's lock; closing one that did, or `flock(LOCK_UN)` on any, does.

## macOS smbfs details

Tested on macOS 15.8.3 with a Samba server and two processes on one Mac:

- `fcntl()` locks (`F_SETLK` and `F_OFD_SETLK`) fail with `ENOTSUP`, so xpdev
  uses `flock()`. The `nfslock_*` table covers only NFS.
- A second descriptor in the process is granted a lock the first one holds.
- A shared lock keeps out other processes' shared locks too.
- Holding a `dup()` of the locked descriptor doesn't keep the lock when another
  descriptor of the file is closed.
- Don't run multithreaded servers on an smbfs mount: use NFS. A macOS update
  can bring an NFS mount back as smbfs, so check `mount` afterward.

## Testing a locking change

Run the change on every row of the platform table you can reach, with:
two descriptors in one process (thread exclusion), a forked child probing
with `flock(LOCK_EX|LOCK_NB)` (process exclusion; it conflicts with OFD and
NLM locks), and, for shared installs, a lock attempt from another host
(e.g. `python3 -c 'import fcntl; fcntl.lockf(open(p, "r+"), fcntl.LOCK_EX|fcntl.LOCK_NB, 1, 5)'`
on the Linux server). Include nested ranges, unlock-then-close, close without
unlock, a descriptor number reused for the same file, and a blocking lock
waiting on another thread. Run a multithreaded stress test under
ThreadSanitizer (`-fsanitize=thread`, compiling `filewrap.c` directly).
`src/xpdev/wraptest.c` covers basic `sopen()`/lock cases but is interactive.
