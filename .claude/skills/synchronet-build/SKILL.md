---
name: synchronet-build
description: Use whenever you need to build Synchronet C/C++ binaries on Windows or Linux/Unix — invoking MSBuild on `sbbs3.sln` / `.vcxproj` on Windows, `gmake`/`make` on the `GNUmakefile` on Linux, or **CMake for anything under `src/doors/`** (syncdoom, syncduke, syncmoo1, syncretro, syncrpg, syncconquer, termgfx — where an installed door may be a symlink into `build/`, so building in place can hot-swap the live door); recompiling one source file fast, producing Debug or Release builds, finding where the build artifacts land, running a freshly-built debug binary against a live install, building a one-off/variant binary (at a different commit, with a commit reverted, or a quick probe) in an isolated git worktree, or diagnosing build/runtime mismatches like the `total_text != TOTAL_TEXT` error. ALWAYS invoke this skill BEFORE running any `make`/`gmake`/`MSBuild`/`cmake` in the sbbs tree — even a single throwaway compile — because it documents make-target traps (bare `make <name>` falls through to a builtin rule and dies on a missing `-I`/sibling lib; just run plain `make`) that otherwise cost real detours. Trigger phrases: "build sbbs.dll", "build libsbbs.so", "compile this file", "rebuild jsexec", "build jsexec/sbbscon/a server .so/a util", "make a debug/release build", "test a fresh build of X", "build it at commit Y / with Z reverted", "build a variant to A/B a fix", "worktree build", "run my debug build against the install", "make install into /sbbs/exec", "build syncdoom/syncduke/syncmoo1/termgfx", "rebuild the door", "cmake --build build", or any other Synchronet C/C++ compile/link work. Covers Windows, Linux, macOS and the BSDs.
---

# Synchronet build (Windows / MSBuild, Linux / GNU make, doors / CMake)

Synchronet's Windows builds are driven by **MSBuild** from **Visual Studio 2022** (Community, Professional or Build Tools) — the core source tree ships `.sln` and `.vcxproj` files, with no configure step.

On **Linux, macOS and the BSDs** those same sources build with **GNU make** against the `GNUmakefile` in each source dir. No autotools/configure — invoke `make` (or `gmake` — same thing) directly. See the "Linux/Unix build" section below, and "macOS" and "FreeBSD and other BSDs" after it.

**`src/doors/` is the exception on both platforms**: the modern doors (syncdoom, syncduke, syncmoo1, …) are **CMake** projects, not part of `sbbs3.sln` and with no `GNUmakefile`. They have their own section — ["Doors (`src/doors/`) — CMake"](#doors-srcdoors--cmake) — and their own live-deploy trap. Read it before building one.

## Source-tree layout

The Windows examples assume the default install at `C:\sbbs`, with the source in `C:\sbbs\src\` (or `/c/sbbs/src/` from Git Bash); substitute your own paths. Sub-trees with their own solutions/projects:

| Tree | Solution | Notable projects |
|------|----------|------------------|
| `src/sbbs3/` | `sbbs3.sln` | `sbbs.vcxproj` (the main DLL), servers (`ftpsrvr`, `mailsrvr`, `websrvr`, `services`), `ntsvcs` (NT service host), `sbbscon`, `jsexec`, `scfg`, `sbbsecho`, plus utilities (`smbutil`, `chksmb`, `fixsmb`, `textgen`, `baja`/`unbaja`, `ans2asc`/`asc2ans`, `dupefind`, `echocfg`, `makeuser`, `node`, `qwknodes`, `sexyz`, `slog`). Cross-references `..\xpdev`, `..\smblib`, `..\uifc`, `..\conio` projects. |
| `src/xpdev/` | `xpdev.vcxproj` (no .sln) | `xpdev.lib` / `xpdev_mt.lib` (also referenced from sbbs3.sln) |
| `src/syncterm/` | `syncterm.sln` | `syncterm.exe` |
| `src/sftp/` | `sftp.vcxproj` | `sftp.exe` |
| `src/sbbs3/ctrl/` | `sbbsctrl.bpr` (Borland C++ Builder) | `sbbsctrl.exe` — the Synchronet Control Panel GUI. **Not in sbbs3.sln**. See "Sub-projects" below. |
| `src/sbbs3/useredit/` | `UserEdit.bpr` (Borland C++ Builder) | `UserEdit.exe` — sysop user editor GUI. **Not in sbbs3.sln**. See "Sub-projects" below. |

Most builds you'll do are in `src/sbbs3/`. Other MSBuild trees follow the same conventions; the Borland sub-projects need a separate toolchain.

## Locating MSBuild

MSBuild **is not on `PATH`** by default in a normal shell. Always invoke by absolute path:

```
/c/Program Files/Microsoft Visual Studio/2022/<Edition>/MSBuild/Current/Bin/MSBuild.exe
```

`<Edition>` is `Community`, `Professional`, `Enterprise` or `BuildTools`; see which is installed with:

```bash
ls "/c/Program Files/Microsoft Visual Studio/2022/"
```

The examples below use `Professional`.

`build.bat` (in `src/sbbs3/`) wraps this — it `call`s `VsMSBuildCmd.bat` (sets up env including MSBuild on PATH) before running `msbuild sbbs3.sln /p:Platform=Win32 /p:XPDeprecationWarning=false %*`. Use it for "build everything":

```cmd
cd C:\sbbs\src\sbbs3
build.bat                              :: defaults to Debug Win32
build.bat /p:Configuration=Release     :: extra args pass through
clean.bat                              :: companion clean
release.bat                            :: gitinfo headers + build.bat /p:Configuration=Release
```

`release.bat` runs `build/gitinfo.bat` first to regenerate `git_hash.h` / `git_branch.h` (used by version banners) before delegating to `build.bat` with `Configuration=Release`. Use it for any Release build you intend to ship.

## Calling MSBuild from Git Bash

Two gotchas when invoking MSBuild from Git Bash (vs. `cmd`):

1. **Forward-slash switches**: use `//p:` / `//t:` (doubled), not `/p:` / `/t:`. Bash's MSYS path translation otherwise rewrites the single-slash arg into a Windows path. This is unique to Git Bash; `cmd` and PowerShell take single-slash.
2. **Quote paths with spaces**: the MSBuild path itself contains "Program Files".

Template:

```bash
"/c/Program Files/Microsoft Visual Studio/2022/Professional/MSBuild/Current/Bin/MSBuild.exe" \
  "C:/sbbs/src/sbbs3/sbbs3.sln" \
  //p:Configuration=Debug //p:Platform=Win32 \
  //v:minimal
```

## Configurations and platforms

| Property | Values |
|----------|--------|
| `Configuration` | `Debug`, `Release` |
| `Platform` | `Win32`, `x64` |

Pass via `//p:Configuration=...` and `//p:Platform=...`. Defaults vary per project — be explicit.

The Synchronet release build also uses `//p:XPDeprecationWarning=false` to suppress noise from XP-era APIs that the codebase still pins (sbbsctrl.exe is Borland-built, outside `sbbs3.sln`, and rebuilt separately — see the `STARTUP_COMMON_ELEMENTS` note below).

## Output directories

Build artifacts land in `src/<tree>/msvc.<Platform>.<Output>.<Configuration>/`, e.g.:

| Path | Contents |
|------|----------|
| `src/sbbs3/msvc.win32.dll.debug/` | `sbbs.dll` (the main runtime DLL) |
| `src/sbbs3/msvc.win32.exe.debug/` | `jsexec.exe`, `sbbscon.exe`, `mailsrvr.exe`, etc. |
| `src/sbbs3/msvc.win32.lib.debug/` | static libs |
| `src/sbbs3/msvc.x64.dll.release/` | release x64 DLL |

(Lowercase here on disk — directory names are case-insensitive on Windows but reproduce as-shown.)

These outputs are **not auto-copied** to the installed `exec\` directory. To run your fresh debug build against the live data tree, see "Running a debug binary" below.

## Build a single file (fast typecheck / iteration)

The killer feature for editing one `.c` or `.cpp` file: target `ClCompile` with `SelectedFiles=<basename>`. Skips link, ~5–10× faster than a full project build.

```bash
"/c/Program Files/Microsoft Visual Studio/2022/Professional/MSBuild/Current/Bin/MSBuild.exe" \
  "C:/sbbs/src/sbbs3/sbbs.vcxproj" \
  //p:Configuration=Debug //p:Platform=Win32 \
  //t:ClCompile //p:SelectedFiles=mqtt.c \
  //v:minimal
```

Constraints:
- **One filename**, no path. Just `mqtt.c`, not `src/sbbs3/mqtt.c`.
- **No semicolon-separated lists.** Multiple files get `MSB1006: Property is not valid.` — chain MSBuild calls with `&&` instead.
- After a successful single-file compile, the `.obj` is in the build's intermediate dir but the final `.dll`/`.exe` is **not relinked** — for that, drop the `//t:ClCompile //p:SelectedFiles=...` flags and re-run on the project.
- **A clean single-file compile is not a verified change.** It proves nothing about linking, and a whole class of breakage here is link-only: a new dependency in a file that several projects share resolves in some link sets and not others (see "Unresolved `pthread_*` externals"). Don't report a change as verified on the strength of compiling it.

## Sub-projects not in `sbbs3.sln` (Borland C++ Builder)

A few GUI sub-projects under `src/sbbs3/` are **not** part of the MSBuild solution — they're Borland C++ Builder projects (`.bpr` / `.bpf`) that link against the VCL framework. They have their own `build.bat` per directory.

| Sub-project | Source dir | Project file | Output |
|-------------|------------|--------------|--------|
| sbbsctrl.exe (Synchronet Control Panel GUI) | `src/sbbs3/ctrl/` | `sbbsctrl.bpr` | `sbbsctrl.exe` |
| UserEdit.exe (sysop user editor GUI) | `src/sbbs3/useredit/` | `UserEdit.bpr` | `UserEdit.exe` |

`scfg/scfg.bpr` is **deprecated** — build `scfg` via the MSVC `scfg.vcxproj` (already in `sbbs3.sln`).

### Toolchain requirements

You need a Borland C++ Builder install on PATH providing:

- `bcc32` — Borland C++ compiler
- `make` — Borland make (NOT GNU make — it understands `!include`, etc.)
- `bpr2mak` — converts `.bpr` Builder project → `.mak` makefile
- `implib` — generates Borland-format import libs from a DLL
- `coff2omf` — converts MSVC COFF `.lib` to Borland OMF format

These ship with C++ Builder (any modern edition). If `bcc32` isn't on PATH, source the BCB env script for your install.

### Build order

Borland sub-projects link against `sbbs.dll` (and `mailsrvr.dll`/`ftpsrvr.dll`/etc. for `ctrl/`), so **build the MSBuild solution first** so a matching DLL exists. The sub-project's `build.bat` auto-detects the most recently produced DLL output dir, preferring (in this order):

1. `..\bcc.win32.lib.release`
2. `..\bcc.win32.lib.debug`
3. `..\msvc.win32.dll.release`
4. `..\msvc.win32.dll.debug`

Override by passing the dir as `%1`:

```cmd
cd C:\sbbs\src\sbbs3\useredit
build.bat ..\msvc.win32.dll.debug
```

What `build.bat` does, in order:

1. Locates `sbbs.dll` (and friends, for `ctrl/` via `makelibs.bat`).
2. Runs `coff2omf` to translate the MSVC `sbbs.lib` into a Borland-compatible `sbbs.lib` in the sub-project dir; `implib` generates the per-DLL import libs.
3. `bpr2mak <name>.bpr` produces `<name>.mak`.
4. `make -f <name>.mak %*` does the actual compile/link.

Pass any extra args (e.g. `-DDEBUG`, target names) through `build.bat` — they're forwarded to `make`.

### Why these aren't migrated to MSBuild

`sbbsctrl.exe` (and to some degree `useredit.exe`) is a VCL GUI app, and the VCL is Borland-only. A migration to a different UI toolkit would be needed to drop the BCB dependency.

`STARTUP_COMMON_ELEMENTS` / `*_startup_t` are shared with `sbbsctrl.exe`: an MSBuild-only Synchronet rebuild leaves `sbbsctrl.exe` untouched, and on the next launch its struct-`sizeof()` check against the new `sbbs.dll` fails. So after changing those structs, rebuild `ctrl/` too. That is a routine step, done regularly on Windows, not a reason to avoid the change.

### Editing the Borland VCL sub-projects (sbbsctrl / useredit)

Building these is covered above; *editing* the GUI has its own traps because it's VCL/Borland C++ Builder code, not MSVC, and there's no Builder IDE in this workflow — you hand-edit the form files as text. Lessons from adding sbbsctrl features (e.g. the "Log to Disk" option, commit `d0252720e`):

- **Each form is a three-file triple that must be kept in sync by hand.** `XxxFormUnit.dfm` (the form layout), `XxxFormUnit.h` (the `class TXxxForm` — `__published:` control declarations and user fields like `bool WebLogFile;`), and `XxxFormUnit.cpp` (the `__fastcall` event handlers). Adding a control means coordinated edits across all three: the control's `object` block in `.dfm`, its declaration in the `.h`, and its use in the `.cpp`. A name mismatch between `.dfm` and `.h` fails the build (or silently no-ops at runtime).

- **`.dfm` controls carry absolute pixel geometry and a manual `TabOrder` sequence** — there is no auto-layout. Inserting one control mid-panel ripples: you must manually re-flow every sibling's `Top=` (and sometimes `Left=`/`Height=`) coordinate and renumber every `TabOrder=` on the panel. Budget for this; it's the bulk of the diff when adding a control to a populated tab.

- **Match `ctrl/` VCL idioms, not the rest-of-tree MSVC style.** Use `AnsiString` (not `std::string`), `__fastcall` for handlers, `TRegistry` for persistence, `SystemTimeToDateTime(...).FormatString("mmddyy")`, `_fsopen(name, "a", SH_DENYNONE)`, etc. These files **predate and do not follow `../uncrustify.cfg`** (mixed tabs/spaces, Borland brace style), so the sbbs3/CLAUDE.md "defer to uncrustify" rule does *not* apply here — match the surrounding code in the file you're editing.

- **sbbsctrl GUI options persist to the Windows registry, not SCFG / `sbbs.ini`.** They're read in `TMainForm::StartupTimerTick()` via `Registry->ValueExists(...)` / `Registry->ReadBool(...)`, often with a complementary `.ini` key (e.g. `[WebForm] LogFile`). These are sbbsctrl-local prefs — do **not** wire them into `scfg/scfgsrvr.c`. (The "expose new settings in SCFG" rule applies only to server/startup options, not Control Panel UI prefs.)

- **The Borland `build.bat` litters `ctrl/`.** It leaves a `MAKE0001.@@@` temp file and copies of `sbbs.dll`/`mailsrvr.dll`/`ftpsrvr.dll`/`websrvr.dll`/`services.dll`/`cl32.dll` (the import-lib sources `makelibs.bat` produces). Expected byproducts — don't commit them.

## Running a debug binary against a live install

A freshly-built debug `sbbs.dll` lives in `src/sbbs3/msvc.win32.dll.debug/`. The matching debug exes live in `src/sbbs3/msvc.win32.exe.debug/`. They are **not** copied into the installed `exec/`.

Windows DLL search order checks the **current directory before PATH**, so to load the freshly-built `sbbs.dll` (instead of the installed release one) the cwd must be the dll output dir:

```bash
cd /c/sbbs/src/sbbs3/msvc.win32.dll.debug && \
  /c/sbbs/src/sbbs3/msvc.win32.exe.debug/jsexec.exe \
    -c C:/sbbs/ctrl/ -n -r 'print(system.version);'
```

Same pattern for `sbbscon.exe`, `mailsrvr.exe`, etc. — invoke the exe by absolute path from the dll dir, point at the live `ctrl/` with the binary's appropriate flag.

Use `<binary>.exe -v` to confirm the build date matches your recent compile. (Also see the `jsexec` skill for jsexec-specific run details.)

## Common build-time / runtime errors

### `total_text (X) != TOTAL_TEXT (Y)` at startup

The Synchronet runtime library (`sbbs.dll` on Windows, `libsbbs.so` on Linux) and the application binary that loaded it (`sbbs`, `sbbscon`, `jsexec`, a server `.exe`/`.so`, …) were **built from different versions of the source** — specifically different `text.h` / `text_defaults.c`. Each side bakes in its own `TOTAL_TEXT` constant; if they don't match, you get this assertion at startup.

This is a build/link-set mismatch, **not** a data-file (`ctrl/text.dat`) issue. The fix is to rebuild both halves from the same source tree and reinstall them together:

- Don't mix a freshly-built debug `sbbs.dll` / `libsbbs.so` with a release `jsexec`/`sbbs` from the install (or vice versa) — always run them from a consistent build output dir, or do a full rebuild + reinstall.
- On Linux, `make RELEASE=1 symlinks` (or `install`) covers both: it ships the new `libsbbs.so` and the new app binaries in lockstep. Same with `make -f install-sbbs.mk SYMLINK=1`.
- On Windows, rebuild the whole `sbbs3.sln` rather than just `sbbs.vcxproj` — or be sure to `cd` to the matching DLL output dir before running the app (see "Running a debug binary" below).
- If you're partway through a rebuild and only some object files are new, finish the build for **both** the lib and the consumer before launching.

`-U` does not reliably bypass this check.

### After changing a `*_startup_t` struct, rebuild sbbsctrl.exe

`STARTUP_COMMON_ELEMENTS` (in `startup.h`) and the per-server `*_startup_t` structs (`bbs_startup_t`, `mail_startup_t`, etc.) are shared with `sbbsctrl.exe`, which does a `sizeof()` check against the DLL it loads and refuses a mismatch. An MSBuild run does not rebuild it (it is Borland-built, outside `sbbs3.sln`), and on a *nix host it is not built at all.

Adding a field is fine: a new server setting belongs in the startup struct when that is where it fits. The cost is one deploy step, rebuilding `sbbsctrl.exe` on Windows (see "Sub-projects" above), which is routine and done regularly. Don't route settings through side channels to avoid it, and don't cite "no sbbsctrl rebuild" as a design advantage. Don't mention the rebuild in the commit message either: it is routine, and a deploy note there is noise.

### Unresolved `pthread_*` externals when linking a utility

```
getstats.obj : error LNK2019: unresolved external symbol _pthread_mutex_lock
  referenced in function _get_cached_total [C:\sbbs\src\sbbs3\dupefind.vcxproj]
```

Many files under `src/sbbs3` are compiled into **both** `sbbs.vcxproj` (the
multi-threaded library) **and** the stand-alone utilities, which have different
symbols available. Check *before* adding any dependency to a shared file:

```bash
grep -l "getstats.c" src/sbbs3/*.vcxproj
# dupefind, sbbsecho, makeuser, upgrade_to_v319, upgrade_to_v320,
# sbbs.jsdocs, sbbs   <- only the last is multi-threaded
```

`sbbs.vcxproj` imports **both** `..\xpdev\xpdev.props` and
`..\xpdev\xpdev_mt.props`; the utilities import only `xpdev.props`. The
`pthread_*` wrappers and the `XPDEV_THREAD_SAFE` define both come from the
**_mt** props — `threadwrap.c` is not in `xpdev.vcxproj` at all. So a
`pthread_mutex_lock()` added to a shared file compiles everywhere and links only
in the BBS, breaking the five utility exes.

Guard threading in shared files with the codebase's own flag:

```c
#ifdef XPDEV_THREAD_SAFE
static void lock_x(void)   { pthread_mutex_lock(&mtx); }
static void unlock_x(void) { pthread_mutex_unlock(&mtx); }
#else   /* single-threaded utility build: nothing to serialize against */
static void lock_x(void)   { }
static void unlock_x(void) { }
#endif
```

**GCC will not catch this**, and neither will any amount of compiling. On Linux
every link set has pthread available, so the dependency is invisible there —
the reverse of the usual "MSVC is the permissive one" rule (see the portability
notes in `src/sbbs3/CLAUDE.md`, which cover only the other direction). You can
still verify it from Linux without a Windows build, by comparing the object's
undefined symbols in both flavors:

```bash
cc <flags> -c getstats.c -o /tmp/mt.o                       # as built
cc <flags> -UXPDEV_THREAD_SAFE -c getstats.c -o /tmp/util.o # utility build
nm -u /tmp/util.o | grep pthread     # must print nothing
```

### `XPDeprecationWarning` floods the log

Pass `//p:XPDeprecationWarning=false`. Same flag `build.bat` uses.

## Project conventions worth knowing

These aren't strictly build issues but they bite at compile time. See `CONTRIBUTING.md` at repo root for the full set; the highlights:

- Comment style by file extension: `//` in `.cpp`, `/* */` in `.c`. The compiler accepts both, but the project prefers consistency per file.
- Avoid `long` / `ulong` in new code — width varies across platforms. Use `int32_t` / `uint32_t` from `<stdint.h>` instead. Only use `long` when matching a 3rd-party API signature.
- C/C++ must not read, write or delete a JS module's private files (caches, journals, state under `data/`), e.g. WebMail's `mailbox.summary.json`. A file the module writes for the servers and documents as such (`mailbox.usage.ini`) is the allowed form. See `src/sbbs3/CLAUDE.md`.
- A SpiderMonkey 1.8.5 → 128 migration is in progress. Hold off on large new JS bindings/features until SM128 lands; small tweaks are fine.

## Windows pitfalls

- `MSB1006: Property "SelectedFiles" is not valid` → you passed multiple semicolon-separated filenames, or included a path. One basename per call.
- "Cannot open input file `cl32.lib`" / cryptlib link errors → the cryptlib `.lib` for your Configuration/Platform combo isn't built. Build `cryptlib` first (its own .vcxproj in `src/`) or check that the right one was produced.
- Forgot `//p:Platform=Win32` from Git Bash → MSBuild may default to `Mixed Platforms` and pick the wrong project configurations. Always be explicit.
- `build.bat` ignores `Configuration` if you pass it before the `%*` because it sets `Platform` first. Pass extra `/p:` args at the end of the `build.bat` command line.
- Running the freshly-built debug `jsexec.exe` from any cwd other than the dll output dir silently loads the installed **release** `sbbs.dll` from `exec\` — your patched code runs nothing. Always `cd` first, or copy the new dll into the install (and remember to put the release one back later).

---

# Linux/Unix build (GNU make)

The examples assume the install directory is `/sbbs` and the source checkout is `/sbbs/repo` (the layout `install-sbbs.mk` creates); substitute your own paths. All *nix build work happens via `GNUmakefile`s — there is no autotools / cmake / configure step.

`make` and `gmake` are the same GNU make on Linux and macOS — use either; this skill uses `make`. On the BSDs `make` is BSD make: use `gmake` there (see "FreeBSD and other BSDs").

## Prerequisites (one-time, per host)

Per [`install:nix:prerequisites`](https://wiki.synchro.net/install:nix:prerequisites).

**Required** to build at all: GNU make, gcc/g++ (or clang/clang++), system libc headers (`linux-libc-dev` / `glibc-headers`), `libarchive`, `libncurses` (wide-char variant), `libnspr4`, `perl`, `python3`, `pkg-config`, `unzip`/`zip`, plus `patch` on non-x86.

**Recommended** for features (low-port bind, systemd, MQTT, GUI utils, git workflow): `libcap-dev` (for `setcap` low-port binding), `libsystemd-dev`, `libmosquitto-dev`, `xorg-dev`, `libsdl2-dev`, `libgtk-3-dev`, `libglade2-dev`, `git`, `gdb`, `wget`.

**Optional run-time helpers:** `lrzsz` (or use bundled `sexyz`), `gkermit`, `net-tools`/`iproute2`.

Canonical Debian/Ubuntu install (covers Required + Recommended + optional helpers):

```bash
sudo apt install build-essential perl zip git gdb \
  libarchive-dev libncursesw5-dev libnspr4-dev \
  libmosquitto-dev libsystemd-dev libcap-dev \
  xorg-dev libsdl2-dev libgtk-3-dev libglade2-dev \
  python3 python-is-python3 lrzsz gkermit
```

CentOS 7 — **EPEL repo first** (mosquitto-devel lives there):
```bash
yum -y install epel-release
yum group install "Development Tools"
yum install libarchive-devel nspr-devel ncurses-devel libcap-devel systemd-devel \
  xorg-x11-server-devel SDL-devel lrzsz gkermit mosquitto-devel
```

macOS: see "macOS" below.

**Arch Linux gotcha (from wiki):** do **not** install the `autoconf2-13` package — it makes the SpiderMonkey configure scripts fail. This may apply to other distros that ship `autoconf-2.13` separately.

## Two install paths

The wiki documents **two** install methods. Which one you should use depends on whether you're setting up a fresh box or rebuilding an existing checkout.

### `install-sbbs.mk` (recommended for fresh installs)

A bootstrap makefile that fetches the repo, builds, and symlinks/installs into the run-time tree in one shot. Run **from the parent install dir** (e.g. `/sbbs` or `~/sbbs`), not from the source tree:

```bash
cd /sbbs    # or ~/sbbs
wget https://gitlab.synchro.net/main/sbbs/-/raw/master/install/install-sbbs.mk
make -f install-sbbs.mk SYMLINK=1             # release build, symlinks into exec/
make -f install-sbbs.mk SYMLINK=1 DEBUG=1     # debug build
make -f install-sbbs.mk SYMLINK=1 NOCAP=1     # skip sudo setcap (no sudo available)
make -f install-sbbs.mk SYMLINK=1 TAG=sbbs321e  # build a release tag (>= 319b)
```

Will prompt for `sudo` near the end to run `setcap cap_net_bind_service=+ep` on the `sbbs` binary so it can bind ports <1024 as non-root. Pass `NOCAP=1` to skip.

**Important caveats from the wiki:**
- Parallel builds (`make -j`) **are not supported** by `install-sbbs.mk`. Don't pass `-j`.
- It builds a **release** by default. Add `DEBUG=1` if you want a debug build.

### Rebuild via `src/sbbs3/GNUmakefile` (for an existing checkout)

For an install that already has a checkout (`/sbbs/repo`, or wherever yours is). From the source tree:

```bash
cd /sbbs/repo/src/sbbs3
make RELEASE=1 symlinks    # rebuild + symlink results into $SBBSEXEC
make RELEASE=1 setcap symlinks   # also re-set the bind-low-port capability
```

Both `symlinks` and `install` targets require `SBBSCTRL` or `SBBSEXEC` in the environment (see below).

The top-level build orchestrates sub-makes of dependent libraries (cryptlib + SpiderMonkey under `../../3rdp/build`, plus `../xpdev`, `../smblib`, `../uifc`, `../conio`, `../encode`, `../hash`, `../sftp`). You don't normally need to invoke those sub-makes by hand — `make` in `sbbs3/` will recurse — but you can target one if you know it's stale:

```bash
make -C /sbbs/repo/src/xpdev mtlib
make -C /sbbs/repo/src/smblib lib
make -C /sbbs/repo/3rdp/build cryptlib
```

## `make help` lists the menu

`make help` in `src/sbbs3/` prints the canonical target list. Highlights:

| Target | Effect |
|--------|--------|
| `all` (default) | Build libs, utils, and sbbs |
| `gitinfo` | Regenerate `git_hash.h` / `git_branch.h` only |
| `utils` | Console/TUI sysop utilities only |
| `gtkutils` | GTK GUI sysop utilities |
| `setcap` (Linux) | `sudo setcap cap_net_bind_service=+ep` on `sbbs` so it can bind <1024 without root |
| `symlinks` | `ln -sf` built outputs into `$(SBBSEXEC)` — **recommended for dev** |
| `install` | `install`-copy outputs into `$(SBBSEXEC)` |
| `clean` | Delete this dir's build output |
| `sexyz`, `scfg`, `uedit`, `umonitor`, `jsdoor` | Sub-builds in their own directories |

Build options (CLI or persisted in `../build/localdefs.mk`):
- `DEBUG=1` (default) / `RELEASE=1` — mutually exclusive
- `SYMBOLS=1` — keep symbols in a RELEASE build
- `GIT=NO` — don't regenerate git info headers (use when not in a git checkout)
- `JSLIB=path`, `JSINCLUDE=path` — override SpiderMonkey location
- `SBBS_OFFICIAL=` (empty) — turn off the official-tree rules, e.g. `text.h` auto-regen from `$(SBBSCTRL)/text.dat`

## Output directory layout

Outputs land in `<srcdir>/<compiler>.<os>.<arch>.<kind>.<config>/` (e.g. `gcc.linux.x64.exe.debug`, `clang.darwin.arm64.lib.release`, `clang.freebsd.amd64.exe.debug`). On Linux with GCC:

| Path (in `src/sbbs3/`) | Contents |
|------------------------|----------|
| `gcc.linux.x64.exe.debug/` | Standalone binaries: `sbbs` (console wrapper), `jsexec`, `smbutil`, `chksmb`, `fixsmb`, `sbbsecho`, `echocfg`, `node`, `baja`, `unbaja`, `sexyz`, `qwknodes`, `slog`, `addfiles`, `filelist`, `makeuser`, `delfiles`, `dupefind`, `readsauce`, `pktdump`, `fmsgdump`, `trashman`, `ans2asc`, `asc2ans`, `upgrade_to_v319`, `upgrade_to_v320` |
| `gcc.linux.x64.lib.debug/` | Loadable server modules: `libsbbs.so`, `libftpsrvr.so`, `libmailsrvr.so`, `libwebsrvr.so`, `libservices.so` |
| `gcc.linux.x64.obj.debug/` | `.o` files |
| `gcc.linux.x64.exe.release/`, `gcc.linux.x64.lib.release/`, … | Same layout for RELEASE builds |

The Linux `sbbs` binary in `exe.*/` is roughly equivalent to `sbbscon.exe` on Windows; the `lib*.so`s are the equivalent of the Windows `sbbs.dll` / `mailsrvr.dll` / etc.

`libsbbs.so` and friends are linked with `rpath` set to `$ORIGIN`, `$ORIGIN/../<libodir>`, and `$SBBSDIR/exec` (when `SBBSDIR` is set at build time). So a freshly-built `jsexec` in `gcc.linux.x64.exe.debug/` finds the matching `libsbbs.so` in `../gcc.linux.x64.lib.debug/` automatically — no `LD_LIBRARY_PATH` games needed.

## Installing into the live tree

`make install` and `make symlinks` need either `SBBSEXEC` (the exec dir) or `SBBSCTRL` (the ctrl dir — `SBBSEXEC` is derived as `$SBBSCTRL/../exec`) set in the environment. Many installs already export `SBBSCTRL=/sbbs/ctrl` in the BBS user's shell profile.

```bash
cd /sbbs/repo/src/sbbs3
make
SBBSEXEC=/sbbs/exec make install     # copies binaries + .so files into /sbbs/exec
# or for dev iteration:
SBBSEXEC=/sbbs/exec make symlinks    # symlinks them in instead
```

`make install` copies, `make symlinks` `ln -sf`s. Symlinks are how the wiki recommends installing — that's how `install-sbbs.mk SYMLINK=1` ends up. **But:** because the install is symlinks back into the build tree, a `make clean` (or wiping the `gcc.linux.x64.*` dirs) breaks the live install until you rebuild. Don't clean without immediately rebuilding.

### On an already-symlinked install, a plain `make` IS a live deployment

Deploying into a running BBS is the sysop's call: don't run `make install` / `make symlinks` unless asked. But on an install where `symlinks` was **already** run once (including every `install-sbbs.mk SYMLINK=1` install), not running them is not enough: the live `exec/` entries are symlinks *into the build output dir*, so a bare `make` rewrites the very files the running BBS resolves to. No install step is involved — the relink **is** the deploy.

Check before building:

```bash
ls -l /sbbs/exec/{sbbs,jsexec,libsbbs.so}
```

Symlinks pointing at `<checkout>/src/sbbs3/gcc.linux.x64.{exe,lib}.debug/` mean the live install tracks a DEBUG build of the checkout, and `make` in `src/sbbs3` hot-swaps production. Check on the host that owns the files: an SMB client's view of `exec/` can show the symlinks as plain files.

To compile-check a change without touching the live install, build only the library that owns the file — the static libs aren't deployed and don't relink `libsbbs.so`:

```bash
make -C /sbbs/repo/src/smblib lib      # or ../xpdev, ../uifc, ../conio, ../encode, ../hash
```

For anything larger, build in a throwaway git worktree (see "Isolated variant builds" below) — its `rpath` points at its own `libsbbs.so`, so it can neither load nor clobber the deployed binaries.

If you switch between DEBUG and RELEASE builds, the `symlinks` target needs to be re-run — the symlinks point at whichever `gcc.linux.x64.{exe,lib}.{debug,release}/` dir was last symlinked.

Files installed: everything in `$(EXEODIR)/*`, `$(LIBODIR)/*`, and `*/$(EXEODIR)/*` (i.e. sub-project exes like `scfg/gcc.linux.x64.exe.debug/scfg`).

## Clean rebuild

Per the wiki, run from `src/` (not `src/sbbs3/`):

```bash
cd /sbbs/repo/src
./cleanall.sh RELEASE=1     # match the build flavor you're using
./cleanall.sh               # for DEBUG builds
```

If you `cleanall.sh RELEASE=1` while running debug binaries, you'll clean the wrong output dirs and your install will still be live (and confusingly so). Either match the flavor or set `RELEASE=1` permanently in `src/build/localdefs.mk`:

```make
# src/build/localdefs.mk
RELEASE=1
```

## Post-install: run-time files

After a rebuild — especially across a pull — the run-time files in `ctrl/`, `text/`, `xtrn/`, `web/`, `webv4/` may need to be refreshed against the source tree. The canonical way is `jsexec update.js`:

```bash
SBBSCTRL=/sbbs/ctrl /sbbs/exec/jsexec update.js
```

This is what `install-sbbs.mk` does automatically. It's about run-time data merges (new prompts, new scripts, schema migrations) — **not** about fixing the `total_text != TOTAL_TEXT` error, which is a binary/lib build-mismatch (see Common errors below).

## Single-file (fast) compile

**Don't bother with a single-file target on this tree — just run a plain incremental `make`.** It only recompiles the sources you touched and relinks the affected `.so`/exe, which is what you want anyway. The "fast" bare-basename target is a trap here (verified May 2026):

- `make execfunc.o` (bare basename, cwd `src/sbbs3`) does **not** hit a project rule — it falls through to GNU make's *builtin* `%.o: %.cpp` recipe (`g++ -c -o execfunc.o execfunc.cpp`, no `-I` flags) and dies on `fatal error: genwrap.h: No such file`. Objects don't live in cwd; they build to `$(OBJODIR)/` (e.g. `gcc.linux.x64.obj.debug/execfunc.o`).
- Targeting the full object path — `make gcc.linux.x64.obj.debug/execfunc.o` — *does* invoke the project's "Compiling" rule, but still misses include dirs that only the full build chain accumulates (e.g. `-I../sftp`), failing on `fatal error: sftp.h: No such file`.

So the reliable iteration loop is:

```bash
cd /sbbs/repo/src/sbbs3
make -j4            # incremental: recompiles changed files, relinks libsbbs.so + affected binaries
```

A full `make` after a one-line edit takes seconds (it skips unchanged objects) and produces a correctly-linked `gcc.linux.x64.lib.debug/libsbbs.so`. After building, **stop** — deployment into the live `/sbbs/exec` is the sysop's job; don't run `make install` or `make symlinks` unless asked (and see the symlinked-install trap above).

**Compiling individual files to a scratch `.o` is a useful way to check a change without touching a symlinked live install (see above), but it is only a syntax check.** It never links, so it cannot see a missing symbol — and on Linux it cannot see a Windows-only link break at all, because every link set here has pthread. If a change adds a dependency to a file that more than one project compiles, check the undefined symbols per flavor with `nm -u` (see "Unresolved `pthread_*` externals").

**Gotcha:** the object extension is just `.o`, not `.do` or `.dox`. `make mailsrvr.do` → `No rule to make target 'mailsrvr.do'`.

**Gotcha:** there is no `sbbs` phony target. `make sbbs` → `No rule to make target 'sbbs'`. Use default `make` (= `all`), or target the actual file path if you need to be specific.

**Gotcha (same trap, binary names):** `make jsexec` (or any bare *binary* name) does **not** hit the project's link rule — the real target is the full output path `$(EXEODIR)/jsexec` (e.g. `gcc.linux.x64.exe.debug/jsexec`). A bare `make jsexec` falls through to GNU make's builtin `%: %.cpp` recipe (`g++ … jsexec.cpp -o jsexec`, no `-I` flags) and dies on the first project include, `fatal error: comio.h: No such file`. Exactly the `.o`/`genwrap.h` story one level up. **Prefer plain `make`** (`all`), which builds everything in dependency order; only target the full path if you have a specific reason, and only after the sibling libs it links (`libsbbs.so`, `libuifc_mt.a`, `libciolib_mt`, …) already exist.

## Isolated variant builds (git worktree)

To build a **variant** of a binary — at a different commit, with a commit
reverted, or with a one-off source tweak — to A/B against the deployed build
**without** disturbing the live install or your main checkout, use a detached
git worktree. The worktree builds into its **own** `gcc.*` output dirs, and the
`rpath` baked into each binary points at the *worktree's* `libsbbs.so`, so the
variant can neither load nor clobber the deployed `/sbbs/exec` binaries.

```bash
MAIN=/sbbs/repo                                 # your main checkout
git worktree add --detach /tmp/sbbs-wt HEAD     # or a specific <sha>
cd /tmp/sbbs-wt
git revert --no-edit <sha>...                   # or apply a patch / edit a file
# reuse the main tree's prebuilt cryptlib/mozjs instead of rebuilding them:
# do this BEFORE the first make of anything in the worktree, scfg included.
# Link the two library dirs, NOT the whole output dir (see notes below):
mkdir 3rdp/gcc.linux.x64.debug
ln -s $MAIN/3rdp/gcc.linux.x64.debug/mozjs 3rdp/gcc.linux.x64.debug/mozjs
ln -s $MAIN/3rdp/gcc.linux.x64.debug/cl 3rdp/gcc.linux.x64.debug/cl
test -L 3rdp/gcc.linux.x64.debug/mozjs || echo 'NOT a symlink -- see notes below'
touch $MAIN/3rdp/gcc.linux.x64.debug/{cl/libcl.a,cl/cryptlib.h,mozjs/lib/libmozjs185-1.0.a}
cd /tmp/sbbs-wt/src/sbbs3
make gitinfo                                    # serial, BEFORE any -j build
make -j$(nproc)                                 # plain 'all' — builds in dep order
# run the variant; rpath finds the worktree's own libsbbs.so:
gcc.linux.x64.exe.debug/jsexec -c /sbbs/ctrl -r 'print(system.version)'
```

Notes:
- **Use plain `make` (`all`)**, not a single binary target. `all` = `dlls utils
  console …`, which builds `utils` (→ `uifc-mt`, `ciolib-mt`) before `console`
  (→ `jsexec`), so the link finds every sibling lib on the first pass. Targeting
  `make console` alone fails at the jsexec link with `cannot find -luifc_mt` (it
  doesn't build the threaded uifc lib); hand-picking the full jsexec path fails
  the same way until those libs exist. (And under `-j`, the server `.so` links in
  `dlls` can race ahead of `libsbbs.so` → transient `cannot find -lsbbs`, or
  `libsbbs.so: file not recognized: file format not recognized` when the linker
  reads it half-written. Re-run the same `make`; the second pass links clean.)
- **A fresh worktree rebuilds cryptlib and SpiderMonkey from source unless you
  point it at prebuilt copies.** The 3rd-party libs live outside `src/` in
  `3rdp/gcc.linux.x64.debug/` (`cl/libcl.a`, `mozjs/lib/libmozjs185-1.0.a`,
  the mozjs headers), which a checkout doesn't contain, and `make` rebuilds
  them from the vendored tarballs in `3rdp/dist/`. That takes minutes, and
  under `-j` the cryptlib unzip races its own compile (`cc1: fatal error:
  cert/comp_pkiuser.c: No such file`, or `mkdir: cannot create directory
  '…/3rdp/src': File exists`). The mozjs step logs `autoconf-2.13: not
  found … Error 127 (ignored)`; configure has run on regardless and built the
  lib, but another attempt died later with `sbbs.h:101: fatal
  error: jsversion.h: No such file`. The symlink in the recipe above reuses
  the main tree's output.
- **Link `mozjs` and `cl`, not the whole `3rdp/gcc.linux.x64.debug/`.** That
  directory also holds the CMake build trees for xptls and DeuceSSH
  (`xptls-*-build/`, `deucessh-*-build/`), whose caches record the main
  tree's source paths. Through a whole-directory link the worktree's build
  reuses them and stops at once (seen 2026-12-23):

  ```
  CMake Error: The source ".../wt/src/xptls/CMakeLists.txt" does not match
  the source "/home/rswindell/sbbs/src/xptls/CMakeLists.txt" used to
  generate cache.
  make: *** [GNUmakefile:35: deucessh] Error 1
  ```

  With only the two library dirs linked, the worktree builds xptls and
  DeuceSSH into its own `3rdp/gcc.linux.x64.debug/` (a minute or two) and
  leaves the main tree's caches alone. If a whole-directory link already
  exists, `rm` the link (not `rm -r`: that follows into the main tree) and
  make the real directory.
- **The `touch` is not optional, and must be redone for every new worktree.**
  The worktree's files all carry checkout time, so the prebuilt libs look
  *older* than the `3rdp/dist/` tarballs and `3rdp/build/*.patch` files they
  depend on, and make rebuilds them. **Through the symlink, that rebuild writes
  into the MAIN tree's `3rdp/gcc.linux.x64.debug/`**, not the worktree: once
  a skipped `touch` replaced the main tree's
  `libmozjs185-1.0.a` with one whose debug info points at the (then deleted)
  worktree's `3rdp/src/`, and restamped `libcl.a`. Repair: `rm` the lib in the
  main tree and run `make libmozjs` (or `make cryptlib`) serially in
  `$MAIN/3rdp/build`. RELEASE builds use `3rdp/gcc.linux.x64.release/`.
  Touching the three files costs the main tree one rebuild on its next `make`:
  `src/sbbs3/extdeps.mk` makes the `js_*`/crypt objects depend on those libs,
  so they recompile and everything relinks. If a first attempt already
  started the source build, run `rm -rf 3rdp/src/{cl,mozjs}
  3rdp/gcc.linux.x64.debug/{cl,mozjs}` in the worktree before retrying: the
  half-built library directories exist by then, and `ln -s` onto an existing
  directory creates the link *inside* it instead of replacing it.
- **Sub-project builds need the same setup, and fail in a way that springs
  the trap above.** `scfg` (and the other `sbbs3/` sub-projects) compile
  against `cryptlib.h`, so a bare `make` in a fresh worktree's
  `src/sbbs3/scfg` dies at once with `scfg.c:29:10: fatal error:
  cryptlib.h: No such file or directory`. By then it has already created
  the worktree's `3rdp/gcc.linux.x64.debug/cl/` as a real directory, so an
  `ln -s` that follows lands *inside* it (`…/cl/cl -> …`; with the older
  whole-directory link, `3rdp/gcc.linux.x64.debug/gcc.linux.x64.debug -> …`),
  and the next
  `make` quietly built cryptlib from source into the worktree. That did no
  harm because the link was never used, but the build was slower and it
  wasn't testing against the main tree's libraries. The `test -L` line in
  the recipe catches this. Also, a worktree `rm` of that path then fails
  with `Is a directory`. `git worktree remove --force` is safe there because
  it deletes the nested link without following it. Check the main tree's
  libs afterwards anyway: their mtimes should equal your `touch` time, and
  `readelf --debug-dump=info …/libmozjs185-1.0.a | grep -m1 comp_dir`
  should name `$MAIN/3rdp/src`, not the worktree.
- **A fresh worktree has no `git_hash.h` / `git_branch.h` — always run
  `make gitinfo` first, serially.** Those headers are build-generated and
  untracked, so they don't come across with the checkout. A serial plain `make`
  generates them in time, but **`make -j` does not**: the utilities (`chksmb`,
  `smbutil`, `fixsmb`, `sbbsecho`) compile in parallel with the `gitinfo` step
  and die before the header exists:

  ```
  chksmb.c:30:10: fatal error: git_hash.h: No such file or directory
  ```

  A sub-target like `make RELEASE=1 sexyz` never generates them at all, and
  dies the same way (`sexyz.c:78:10: fatal error: git_branch.h`).
  When you do need the sub-target (much faster — `sexyz` links against
  `xpdev`/`smblib`/`hash` only, not the whole tree), the working sequence is:

  ```bash
  cd <worktree>/src/sbbs3
  make RELEASE=1 gitinfo && make RELEASE=1 sexyz
  ```
- **Don't diagnose a worktree build failure under `-j`.** Parallel make prints
  the failing compile far above the tail of the log and keeps going in other
  directories, so the last lines are innocuous sibling-lib output
  (`Nothing to be done for 'mtlib'`) and the run looks like it merely no-op'd —
  while the binary silently isn't there. Re-run serially to see the actual
  error, then restore `-j`.
- **Verify the binary exists and identifies itself** rather than trusting a
  clean-looking log — most Synchronet binaries print their version and the
  commit they were built from when run with no arguments (or `-v`):

  ```
  $ gcc.linux.x64.exe.release/sexyz
  Synchronet External X/Y/ZMODEM  v3.5  HEAD/9e7bbc3092  ...
  ```

  That banner is what confirms a worktree A/B is actually comparing the two
  commits you think it is — the whole point of building there.
- A `git revert` may conflict only in unrelated **test** `.js` files (e.g.
  `exec/tests/`); those aren't compiled into the binaries — resolve and continue.
- `git worktree remove /tmp/sbbs-wt` when done (it won't auto-clean if it has
  build output). The reverted-commit branch lives only in that worktree.
- This is the clean way to reproduce/validate a fix against a real data set: pair
  it with a read-only **copy** of the base (e.g. `cp -p /sbbs/data/mail.* /tmp/…`,
  opened by path) so nothing touches the live base either.

## Sub-projects with their own build

| Sub-project | Build |
|-------------|-------|
| `scfg` (sysop config TUI) | `make -C src/sbbs3/scfg` |
| `uedit` (sysop user editor TUI) | `make -C src/sbbs3/uedit` |
| `umonitor` (node monitor TUI) | `make -C src/sbbs3/umonitor` |
| `gtkmonitor`, `gtkchat`, `gtkuseredit`, `gtkuserlist` | `make -C src/sbbs3/<name>` (or `make gtkutils` from `sbbs3/`) |
| `syncterm` | `make -C src/syncterm` |
| `sftp` | `make -C src/sftp` (also auto-built by sbbs3) |

`scfg`, `uedit`, etc. depend on `uifc-mt` / `ciolib-mt` which the parent build also produces — if you build them standalone make sure those libs exist (`make -C ../../uifc mtlib`, `make -C ../../conio mtlib`).

**On a symlinked install, building `scfg` in the main tree is a live deploy too.** `exec/scfg` is then a symlink to `src/sbbs3/scfg/gcc.linux.x64.exe.debug/scfg` (or the release dir), the same arrangement as `libsbbs.so`. To try a help-text or menu change without replacing the sysop's `scfg`, build it in a worktree (see "Isolated variant builds", including the sub-project note). Run that build with `SBBSCTRL=<copy of ctrl>`: `-id` for the stdio interface, or `-iA` under a pty with a screen emulator such as `pyte` to see the rendered curses help. `-id` prints help text without bytes >= 0x80 (`uputs()` in `uifcx.c` drops negative `char`s), so CP437 rules and box characters show only in the rendered view.

`scfg` specifically uses `SBBS_OFFICIAL`-gated rules to regenerate `scfgindex.h` from comments in `scfg/*.c` — building unofficial (`SBBS_OFFICIAL=`) skips that step. Set `SBBS_OFFICIAL=` when running from a clone outside the canonical sysop tree if those regen rules misbehave.

## Running a freshly-built binary against the live install

The rpath baked into binaries means you can run a freshly-built `jsexec` directly from the build tree and it will pick up the matching `libsbbs.so`:

```bash
/sbbs/repo/src/sbbs3/gcc.linux.x64.exe.debug/jsexec -c /sbbs/ctrl -r 'print(system.version);'
```

That's the Linux equivalent of the Windows "cd to dll dir then exec" dance. If you instead `make install`ed or `make symlinks`ed into `/sbbs/exec/`, the live `/sbbs/exec/jsexec` is your fresh build.

For utilities that don't load `libsbbs.so` (smbutil, chksmb, fixsmb, sbbsecho, etc.) you can run them straight from `gcc.linux.x64.exe.debug/` from any cwd.

## Running a throwaway test server (web, ftp, mail…) beside the live one

To A/B a server change end-to-end (old vs. fixed binary, a fake FastCGI backend, a webctrl.ini probe), run a second `sbbs` on loopback ports against a **copy** of `ctrl/`. The trap is how that copy gets selected.

**The positional `ctrl_dir | path/sbbs.ini` argument does NOT select the configuration.** It only names the `.ini` to read for ports and options. `sbbscon.c` takes the config directory from `get_ctrl_dir()`, i.e. **`$SBBSCTRL`**, unless that `.ini`'s `[Global] CtrlDirectory=` is set, and many installs export `SBBSCTRL=/sbbs/ctrl`. So `sbbs nd w! /copy/ctrl` reads the copy's `sbbs.ini` (or `sbbs.<hostname>.ini`) (ports and web root behave as edited) but **loads `main.ini` and the rest from the live `/sbbs/ctrl`**. Edits to the copy's `main.ini` silently do nothing, and the test server:

- writes logs into the live `data/` (access logs, `error.log`);
- sends the sysop **error notifications** for its errors (`erruser`/`errlevel`), even for a deliberate test error;
- connects to the **live MQTT broker** as that host's server and overwrites retained topics (`…/server/web/version`, `…/highwater`) until the real server republishes or is recycled.

All of that has happened in real test runs. Set `SBBSCTRL` to the copy instead:

```bash
T=$SCRATCH/srvtest; mkdir -p $T/data/logs $T/tmp $T/www
cp -a /sbbs/ctrl $T/ctrl; cp -a /sbbs/text $T/text  # text/ too: servers rewrite ip.can
# In the copies (edit only these):
#   ctrl/main.ini      [MQTT] Enabled=false; root erruser=0; [dir] exec=/sbbs/exec/ mods=/sbbs/mods/
#                      (data=../data/ and the default text dir then resolve inside $T)
#   ctrl/sbbs.ini      [Global] Interface=127.0.0.1, OutboundInterface=127.0.0.1, TempDirectory=$T/tmp/
#                      [Web] AutoStart=true Port=18080 TLSPort=18443 RootDirectory=$T/www Options=HTTP_LOGGING
SBBSCTRL=$T/ctrl <build>/gcc.linux.x64.exe.debug/sbbs nd ne w! > $T/srv.log 2>&1 &
```

**Before sending a single request, check the log** for `Loading configuration files from $T/ctrl`, and make sure there is **no** `MQTT connecting to broker` line. `Reading …/sbbs.ini` naming the copy proves nothing, since that line appeared during the bad runs too. Stop the server with `kill` and confirm nothing still listens on the test ports (`ss -ltn`, or `netstat -an` on macOS/BSD).

Other notes:
- `w!` runs only the web server (`t!`, `f!`, `m!`, `s!` likewise); `ne` disables the event thread; `nd` keeps it in the foreground.
- `main.ini`'s `erruser=` line can resist a `sed` edit (it did once, cause unknown). Re-read it after editing rather than trusting the command.
- `[Web] Options` without `VIRTUAL_HOSTS` serves `RootDirectory` directly. With it, create `$T/www/<host>/` and send `-H "Host: <host>"`. Without `ONE_HTTP_LOG`, the access log is per-vhost: `http-<host>-<date>.log`.
- Run the *old* binary (the main tree's build) and the *new* one (a worktree build, see "Isolated variant builds") against the same copy for a before/after comparison.

## Linux pitfalls and common errors

From experience plus the wiki's "Errors" section at `install:nix`:

- **`make: *** No rule to make target 'symlinks'.  Stop.`** / **`... 'install'.  Stop.`** → neither `SBBSCTRL` nor `SBBSEXEC` is exported. Set one. The install/symlinks rules are gated by `ifdef SBBSEXEC` (which is derived from `SBBSCTRL` if set).
- **`No rule to make target 'sbbs'`** → there is no `sbbs` phony target. Use plain `make` (default `all`).
- **`fatal error: genwrap.h: No such file`** from `make <basename>.o` → the bare-basename target fell through to make's builtin no-`-I` recipe. Don't use single-file targets on this tree; run plain incremental `make` (see "Single-file (fast) compile").
- **`fatal error: jsversion.h: No such file`** (from `sbbs.h`), or a worktree build that spends minutes patching and compiling `3rdp/src/mozjs` / `3rdp/src/cl`, or `cc1: fatal error: cert/comp_pkiuser.c: No such file` → the worktree has no prebuilt 3rd-party libs and is rebuilding cryptlib and SpiderMonkey from the vendored tarballs. Symlink the main tree's `3rdp/gcc.linux.x64.debug/{mozjs,cl}` into a real `3rdp/gcc.linux.x64.debug/` in the worktree and `touch` the prebuilt libs so they are newer than the checkout (see "Isolated variant builds").
- **`CMake Error: The source ".../src/xptls/CMakeLists.txt" does not match the source ... used to generate cache`** (or the same for `src/ssh`, then `Error 1` on `deucessh`/`xptls`) in a **worktree** → the worktree links the main tree's whole `3rdp/gcc.linux.x64.debug/`, CMake build trees included. Replace the link with a real directory that links only `mozjs` and `cl` (see "Isolated variant builds").
- **`fatal error: git_branch.h: No such file`** (or `git_hash.h`) in a **fresh worktree** → those headers are build-generated and untracked, so a checkout doesn't carry them. A serial plain `make` (`all`) generates them; `make -j` races them (the utilities compile before the header exists), and a sub-target such as `make RELEASE=1 sexyz` never generates them. Run **`make gitinfo`** (with the same `RELEASE=1`/`DEBUG=1` as the build) serially first. Under `-j` this error scrolls far above the tail and the run ends on innocuous sibling output — re-run serially before concluding the build "did nothing" (see "Isolated variant builds").
- **`make: *** No rule to make target 'js_archive.c', needed by '.../js_archive.o'`** (or any other `.c` source the make system can't find) → a source file was renamed or deleted upstream and stale dep info is referencing the old name. **`make clean` then rebuild** — this is the canonical fix from the wiki.
- **`fatal error: curses.h: No such file or directory`** → missing `libncurses-dev` / `libncursesw5-dev`.
- **`error: unknown type name 'wint_t'`** → you have `libncurses-dev` but need the **wide-char** variant `libncursesw5-dev`.
- **`configure: error: your don't have NSPR installed or your version is too old`** → missing `libnspr4-dev`.
- **`C++ cannot create executables`** and other linker/compile bootstrap errors → almost always a missing prerequisite. Install the full prereq list above.
- **`autoconf-2.13: not found`** during the SpiderMonkey (`libmozjs185-1.0.a`) build, followed by `Error 127 (ignored)` → **expected, ignore it** in a tree whose `3rdp/gcc.linux.x64.*` output already exists; the makefile marks the target as `(ignored)` and the prebuilt lib is used. In a fresh **worktree** with no prebuilt lib the same line means the mozjs build really is running and will fail downstream with `jsversion.h: No such file` (see that entry).
- **`sbbs: error while loading shared libraries: libsbbs.so: cannot open shared object file`** → rpath wasn't preserved or you're running `sbbs` from a path where `libsbbs.so` isn't reachable. Workaround: `LD_LIBRARY_PATH=/sbbs/exec` or add to `/etc/ld.so.conf` and `ldconfig`. **Per the wiki, this should never be necessary — file a bug if it happens.**
- **`total_text != TOTAL_TEXT`** at startup — `libsbbs.so` and the binary that loaded it (`sbbs` / `jsexec` / a server `.so`) were **built from different sources** and have different `TOTAL_TEXT` baked in. Rebuild the whole set and reinstall in one shot (`make RELEASE=1 symlinks`, or `install-sbbs.mk SYMLINK=1`). Not a `text.dat` issue.
- **Don't pass `-j`** to `install-sbbs.mk` — parallel builds aren't supported there. Plain `make` in `src/sbbs3/` does accept `-j`, but if anything misbehaves under parallel, drop back to serial before diagnosing.
- After switching between DEBUG and RELEASE, re-run the `symlinks` target so `/sbbs/exec/` points at the right `gcc.linux.x64.*` output dir.
- Don't run `make` as root unless installing into a root-owned tree. Object files in the source tree will then need root to clean.
- On OpenBSD i386 the SpiderMonkey 3rd-party build needs `EXTRA_JS_CONFIGURE_ARGS=--disable-tracejit` (per wiki).
- **TraceMonkey IS compiled in on Linux/gcc and Windows/MSVC builds.** The mozjs
  `js-confdefs.h` is **build-generated** (not git-tracked) under
  `3rdp/.../mozjs/js-1.8.5/js/src/`; on these toolchains it sets `JS_TRACER 1`
  (and `JS_METHODJIT`/`JS_MONOIC`/`JS_POLYIC`), so `libmozjs185-1.0.a` contains
  the trace recorder, and the default `JSOPTION_JIT` (`js.options` = `0x810`)
  **enables TraceMonkey at runtime**. Builds where the tracer is *not* compiled
  (e.g. FreeBSD/Clang, OpenBSD with `--disable-tracejit`) make that bit a no-op.
  This is a real cause of **platform-divergent JS behavior**: a bug that
  reproduces on Linux/Windows but not FreeBSD often comes down to the tracer
  being present or absent, not the C++ source. To confirm what's actually active
  at runtime, read it from the engine — `jsexec -r 'print(js.options.toString(16))'`
  — never infer from `jsexec.cpp` source (the active default is the `#ifndef
  JSDOOR` line, `jsexec.cpp:63` = `JAVASCRIPT_OPTIONS`; the `#ifdef JSDOOR`
  lines 66/68 are dead code for a normal jsexec, so editing them changes
  nothing). See the `jsexec` / `javascript` skills.

## macOS

The *nix build above works on macOS (Apple Silicon and Intel) with Xcode's command-line tools (`xcode-select --install`, which provides `clang` and GNU `make`) plus Homebrew packages: `brew install pkgconf nspr libarchive sdl2`. The makefiles add Homebrew's `include`/`lib` directories automatically when `brew` is on `PATH`. See the wiki's [`install:macos`](https://wiki.synchro.net/install:macos) page for running sbbs as a daemon.

- **Output dirs** are `clang.darwin.<arch>.*` (`arm64` or `x64`), and the shared libraries are `.dylib`, not `.so`: `libsbbs.dylib`, `libmailsrvr.dylib`, etc. Translate the `gcc.linux.x64.*` / `libsbbs.so` names above accordingly.
- **Privacy (TCC) permissions and code signing.** A daemon that reads files in protected places (an external or network volume, `~/Documents`, …) needs Full Disk Access, granted per executable. An unsigned or ad-hoc-signed binary gets a new identity at every relink, so the grant stops applying after each rebuild. Set `CODESIGN_IDENTITY` to a code-signing identity from the keychain (on the command line, or in the git-ignored `src/build/localdefs.mk`) and the build signs `sbbs` and `jsexec` after linking, so the grant survives rebuilds. `CODESIGN_FLAGS` adds `codesign` arguments.
- **Signing needs the keychain**, which a non-interactive session (SSH, or an agent's shell) usually can't unlock: the `codesign` step fails with "User interaction is not allowed" / `errSecInternalComponent`, and the makefile deletes the unsigned target so the next `make` retries. Run signing builds from the user's own Terminal. Check a result with `codesign -dv <binary>`: `Signature=adhoc` means it wasn't signed with the identity, so a daemon restarted on it may lose its file access.
- `ldd` doesn't exist: use `otool -L` to see which libraries a binary loads.

## FreeBSD and other BSDs

- **Use `gmake`**, not `make` (BSD make can't read the `GNUmakefile`s). Install it with the OS's package manager (`pkg install gmake` on FreeBSD), along with the prerequisites listed on the wiki's [`install:nix:prerequisites`](https://wiki.synchro.net/install:nix:prerequisites) page.
- FreeBSD's default compiler is Clang, so output dirs are `clang.freebsd.<arch>.*`.
- OpenBSD i386: see the `--disable-tracejit` note above.
- The SpiderMonkey tracer isn't compiled in on FreeBSD/Clang (see the TraceMonkey note above), a real source of JS behavior that differs from Linux and Windows.

## Reference: `update` / pull workflow

Standard rebuild after a `git pull`:

```bash
cd /sbbs/repo                       # wherever the clone lives
git pull
cd src/sbbs3
make RELEASE=1 symlinks             # or: make RELEASE=1 setcap symlinks
SBBSCTRL=/sbbs/ctrl /sbbs/exec/jsexec update.js
systemctl restart sbbs              # or: service sbbs restart
```

---

# Doors (`src/doors/`) — CMake

The doors under `src/doors/` are **not** in `sbbs3.sln` and have **no `GNUmakefile`**. The modern ones are self-contained **CMake** projects (3.13+), the same build on Linux and Windows. Nothing above about `make`/MSBuild targets applies to them.

| Build system | Doors |
|---|---|
| **CMake** | `syncdoom`, `syncduke`, `syncmoo1`, `syncretro`, `syncrpg`, `syncconquer`, `termgfx` (the shared library the others link), `smurfcombat` |
| GNU make / hand-written `Makefile` | `clans-src`, `timeport`, `top`, `knkgen`, `oxgen`, `sde`, `u32rr`, `ytgen` (older / vendored) |

Canonical build, per the door's own `COMPILING.md`:

```sh
cd src/doors/<door>
cmake -B build && cmake --build build -j      # -> build/<door>
```

```bat
:: Windows (MSVC, 32-bit — matches the shipped .exe)
cmake -S . -B build-msvc -G "Visual Studio 17 2022" -A Win32
cmake --build build-msvc --config Release     :: -> build-msvc\Release\<door>.exe
```

`CMakeLists.txt` sets no default `CMAKE_BUILD_TYPE`, so pass `-DCMAKE_BUILD_TYPE=Release` at configure time or you get an unoptimized no-flags build. The type is sticky in `CMakeCache.txt` — check it there before assuming (`grep CMAKE_BUILD_TYPE build/CMakeCache.txt`).

Optional tiers are detected at configure time and reported; read the configure output rather than assuming. For example, syncdoom reports "JPEG XL graphics tier ENABLED" when it finds `libjxl`. A door builds fine without it, just without that tier.

## The trap: `build/` may BE the live door

**If the installed door is a symlink into its build output, `cmake --build build` hot-swaps the running door.** That is a common arrangement for a sysop who builds doors from the checkout — exactly the hazard the "a plain `make` IS a live deployment" section describes for `exec/`, with no install step anywhere in sight:

```
/sbbs/xtrn/syncdoom/syncdoom     -> /sbbs/repo/src/doors/syncdoom/build/syncdoom
/sbbs/xtrn/syncdoom/syncdoom.exe -> /sbbs/repo/src/doors/syncdoom/build-msvc/Release/syncdoom.exe
```

On an install shared with Windows hosts, an **`.exe` symlink** like the second line means an MSVC build in `build-msvc/Release/` deploys to those hosts the same way. Check before building, on the host that owns the files (an SMB client's view shows a symlink as a plain file):

```bash
ls -l /sbbs/xtrn/<door>/<door>
```

**To build without deploying, configure a different build dir** — CMake keeps each one fully self-contained, so this costs nothing but a first-time reconfigure:

```bash
cmake -S . -B build-test -DCMAKE_BUILD_TYPE=Release
cmake --build build-test -j8                  # -> build-test/<door>, deploys nothing
```

Only `/build/` and `/build-msvc/` are in each door's `.gitignore`, so an alternate dir shows up as untracked in `git status` — delete it when done.

## Running a door by hand

A door runs standalone with no drop file if you give it the session options directly (`-name`, `-home`, `-iwad`, …). Two things to know:

- **It needs a tty.** Started from the Bash tool there is no terminal, so it takes a degraded path. Drive it through a pty (`python3 -c 'import pty…'`, `script -q`) and set the window size with `TIOCSWINSZ`, or the size probe falls back to 80×25.
- **It litters cwd.** syncdoom's default log is `syncdoom.log` **in the current directory** when there's no `SBBSDATA`/node dir — run it from a scratch dir, or you leave an untracked `<door>.log` in the source tree. `-home <dir>` only relocates Doom's own config/saves.

## Where the shared code lives

`src/doors/termgfx/` is the shared graphics/terminal/drop-file library every modern door links (`door32.c` parses `DOOR32.SYS`, `termgfx_termio.c` owns the I/O seam, `termgfx_plat.c` the platform wrappers). A change there rebuilds into **each** door's own build dir — so fixing a termgfx bug means rebuilding every door that ships it, not just the one you tested.
