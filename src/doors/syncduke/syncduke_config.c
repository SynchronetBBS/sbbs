/*
 * syncduke_config.c -- syncduke.ini parsing, GRP directory resolution, and routing
 * the engine's diagnostics to stderr for a door.
 *
 * Kept separate from syncduke_door.c so the door/socket and input layers stay free of
 * the xpdev link dependency (the keymap unit test links those directly).
 *
 * A glibc .init_array constructor runs before the engine's main():
 *  1. Resolve the read-only GRP directory to an ABSOLUTE path (exported as
 *     syncduke_grpdir, which the engine's findGRPToUse() consults) and chdir into
 *     the user's per-user -home dir so Duke's config (duke3d.cfg) and savegames land
 *     THERE, not in the GRP dir shared by every player -- mirrors syncdoom's -home.
 *     GRP order: -grpdir <path> arg, then syncduke.ini [grp] dir (xpdev ini_file,
 *     the same parser syncdoom uses), else the launch dir.  No -home => keep the GRP
 *     dir as CWD (the old single-location behavior).
 *  2. When running as a door, point stdout at stderr. The Duke engine logs
 *     everything (banner, "Scanning directory ...", and Error()'s "Could not
 *     initialize ... GRP") via printf/vprintf to STDOUT, which Synchronet does
 *     not log -- but it DOES intercept the door's stderr and write it to syslog /
 *     sbbs.log. Routing stdout to stderr makes a GRP/permission error visible to
 *     the sysop in the BBS logs, no separate file needed. (For a socket-I/O door,
 *     fd 0/1/2 are not the client socket, so this never touches our sixel, which
 *     goes out the door socket fd in syncduke_io.c.) Dev/tty mode is left alone.
 */

#include <stdio.h>
#include <stdlib.h>     /* realpath / _fullpath */
#include <string.h>
#include <limits.h>     /* PATH_MAX */

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN   /* keep winsock.h out: sockwrap.h needs winsock2.h */
  #include <windows.h>  /* FreeConsole, GetConsoleProcessList */
  #include <direct.h>   /* chdir / _fullpath */
  #include <io.h>       /* dup2 */
  #define strcasecmp _stricmp
  #ifndef STDOUT_FILENO
	#define STDOUT_FILENO 1
  #endif
  #ifndef STDERR_FILENO
	#define STDERR_FILENO 2
  #endif
#else
  #include <unistd.h>   /* chdir, dup2, realpath, STD*_FILENO */
#endif

#ifndef PATH_MAX
  #define PATH_MAX 1024
#endif

#ifdef _WIN32
/* realpath(path, resolved) -> _fullpath(resolved, path, max) (note arg order). */
  #define realpath(path, resolved) _fullpath((resolved), (path), PATH_MAX)
#endif

#include "ini_file.h"   /* xpdev: iniReadFile / iniGetString */

/* syncduke.ini [idle]. The default is the shipped POLICY, not merely a
 * fallback: unset is NOT off; `timeout = 0` disables. Keep in step with the
 * sibling doors. */
#define SYNCDUKE_IDLE_DEFAULT_S 600    /* 10 minutes */
static unsigned syncduke_idle_timeout = SYNCDUKE_IDLE_DEFAULT_S;
static unsigned syncduke_idle_warn    = 60;

unsigned syncduke_config_idle_timeout(void) { return syncduke_idle_timeout; }
unsigned syncduke_config_idle_warn(void)    { return syncduke_idle_warn; }
#include "dirwrap.h"    /* xpdev: mkpath() (recursive mkdir) */
#include "sbbs_node.h"  /* termgfx: sbbs_my_node() -- current node # from SBBSNNUM */
#include "audio_mgr.h"  /* termgfx: TERMGFX_MUSIC_QUALITY_DEFAULT */
#include "syncduke.h"

/* A duplicate of the ORIGINAL stdout, taken before it is overwritten with stderr
 * (see syncduke_config_apply). -1 = never taken, i.e. fd 1 is still the terminal. */
static int g_stdout_dup = -1;

#ifdef _WIN32
  #define sd_dup(fd)   _dup(fd)
#else
  #define sd_dup(fd)   dup(fd)
#endif

/* Shared, read-only GRP directory (absolute), consulted by the engine's findGRPToUse()
 * (Game/src/game.c).  Deliberately separate from the process CWD: when launched as a door
 * with -home, we chdir into the user's per-user storage dir so Duke's config (duke3d.cfg)
 * and savegames land THERE, not in the GRP dir shared by every player.  Empty => the engine
 * keeps its stock CWD scan (standalone/dev runs). */
char syncduke_grpdir[PATH_MAX] = "";

/* Net role/port/peer from the command line (the lobby's path), consumed by
 * syncduke_net.c (which falls back to the SYNCDUKE_NET* env vars when unset).
 * Defined in syncduke_net.c; we fill them here in the pre-main arg pass. */
extern char syncduke_net_role[16];
extern char syncduke_net_port[16];
extern char syncduke_net_peer[128];

/* Whether the in-game RECORD (demo) menu option is offered + actually records.
 * Default OFF: a demo file (demo1.dmo) is useless to a BBS user who can't download
 * it and just wastes disk. Enable with syncduke.ini [game] record = true. */
static int syncduke_allow_record;
int syncduke_record_enabled(void) { return syncduke_allow_record; }

/* Whether Duke's title-screen attract demos (the DEMO*.DMO lumps) play when idle.
 * Default OFF: the Atomic/Full GRPs ship demo lumps (the shareware GRP does not), so
 * without this a remote user picking single-player watches a demo stream instead of
 * landing on the menu. Enable with syncduke.ini [game] attract_demos = true.
 * Consumed by playback() in Game/src/game.c. */
static int syncduke_play_attract;
int syncduke_attract_demos(void) { return syncduke_play_attract; }

/* Max emitted JXL image width in px (the tier scales Duke's frame up to fill the
 * canvas, capped here so a huge window can't produce an enormous frame).  0 =
 * uncapped.  syncduke.ini [video] scale_max; default matches SyncDOOM's 1280. */
static int syncduke_scale_max = 1280;
int syncduke_jxl_scale_max(void) { return syncduke_scale_max; }

/* Max width (px) of the SIXEL image.  The door fits Duke's frame into the terminal's
 * probed window up to this; a larger window fills more but costs more wire bytes (sixel
 * is RLE).  syncduke.ini [video] sixel_max_width; default 1024 (fills a large-font 80-col
 * window).  Clamped to [320, 1024] (the encoded buffer's hard ceiling). */
static int syncduke_sixel_w = 1024;
int syncduke_sixel_max_w(void) { return syncduke_sixel_w; }

/* Ogg/Opus VBR quality (0..1) for encoded music -- higher = fuller/cleaner + larger
 * upload. syncduke.ini [audio] music_quality; default TERMGFX_MUSIC_QUALITY_DEFAULT.
 * Applied to the termgfx audio manager at init (syncduke_io.c). */
static double syncduke_music_q = TERMGFX_MUSIC_QUALITY_DEFAULT;
double syncduke_music_quality(void) { return syncduke_music_q; }

/* [video] use_cell_size (default true): when the terminal didn't report exact pixels
 * (ESC[14t), estimate its window from the reported cell size (ESC[16t) instead of an
 * 8x16 font.  Defined in syncduke_input.c; we set it here from the ini. */
extern int syncduke_use_cell_size;

/* Client charset (UTF-8 vs CP437).  The door is run "Translate Character Set: No" (EX_BIN),
 * so whatever bytes the tiers emit reach the terminal untranslated -- the door owns the charset.
 * On a UTF-8 terminal the block tiers emit native Unicode glyphs (U+2580 etc.) and the Unicode-
 * only quadrant/sextant tiers become available; on CP437 they stay CP437 bytes.  Sourced from
 * Synchronet's <node>/terminal.ini 'chars' field (mirrors SyncDOOM's read_terminal_ini), which
 * is reachable via $SBBSNODE even under the lobby launch (no DOOR32.SYS).  Overridable, highest
 * first: a -charset utf8|cp437|auto command-line arg (for non-Synchronet/other-BBS DOOR32.SYS
 * installs with no terminal.ini), then syncduke.ini [video] charset.  Default CP437 (safe). */
static int syncduke_utf8;                                /* 1 = client terminal charset is UTF-8 */
int syncduke_term_is_utf8(void) { return syncduke_utf8; }

/* The -home value (per-user storage dir, e.g. data/user/####/duke/) and the -eventlog
 * path (events.jsonl activity log, "" = off), stashed here so other modules (usernum
 * derivation, syncduke_events.c) can read them without re-parsing argv. */
static char g_home_path[PATH_MAX];
static char g_eventlog_path[PATH_MAX];
const char *syncduke_home(void)          { return g_home_path; }
const char *syncduke_eventlog_path(void) { return g_eventlog_path; }

static void syncduke_read_terminal_charset(void)
{
	const char *node = getenv("SBBSNODE");
	char        path[PATH_MAX], chars[INI_MAX_VALUE_LEN] = "";
	FILE *      f;

	if (node == NULL || *node == '\0')
		return;
	snprintf(path, sizeof path, "%s/terminal.ini", node);
	if ((f = fopen(path, "r")) == NULL)
		return;
	{
		str_list_t ini = iniReadFile(f);
		fclose(f);
		iniGetString(ini, ROOT_SECTION, "chars", "", chars);
		strListFree(&ini);
	}
	if (strcasecmp(chars, "utf-8") == 0 || strcasecmp(chars, "utf8") == 0)
		syncduke_utf8 = 1;
}

/* True if argv looks like a door launch: a DOOR32.SYS drop file (Synchronet %f)
 * or a -s<fd> socket arg. */
static int syncduke_is_door(int argc, char **argv)
{
	int i;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];
		const char *b;
		if (a[0] == '-' && a[1] == 's' && a[2] >= '0' && a[2] <= '9')
			return 1;
		b = a + strlen(a);
		while (b > a && b[-1] != '/' && b[-1] != '\\')
			b--;
		if (strcasecmp(b, "door32.sys") == 0)
			return 1;
	}
	return 0;
}

/* Close the door's own console window (Windows). A BBS that spawns a native door
 * with CREATE_NEW_CONSOLE gets one console window per session on the BBS machine;
 * the door draws to the CLIENT's terminal and prints nothing there, so the window
 * is pure noise. Synchronet can suppress it host-side (the xtrn's XTRN_NODISPLAY
 * setting -> CREATE_NO_WINDOW, which also avoids the brief flash before we get
 * here) -- this is the equivalent for a BBS with no such setting. The two compose:
 * CREATE_NO_WINDOW still gives the process a console, so the test below holds and
 * this just frees an already-invisible one.
 *
 * Only detach from a console we OWN: GetConsoleProcessList() reporting exactly 1
 * means the console was created for this process and freeing it closes the window;
 * more means we inherited a shell's console (a developer running the door by hand)
 * and detaching would silently discard their output. Socket doors only -- on a
 * stdio door fd 0/1 ARE the player, and pointing them at NUL would cut the
 * session off.
 *
 * FreeConsole() invalidates all three std streams, so re-point them at NUL: the
 * vendored engine printf()s on plenty of paths. Must run before the stdout->stderr
 * dup2() below, whose descriptors would otherwise be closed underneath it; the
 * file log is a plain file handle and survives. No-op on *nix, which has no such
 * window. */
static void syncduke_console_detach(int hide)
{
#ifdef _WIN32
	DWORD pids[2];

	if (!hide || syncduke_door_socket() < 0)
		return;                     /* opted out, or no door socket (stdio / dev launch) */
	if (GetConsoleProcessList(pids, (DWORD)(sizeof pids / sizeof pids[0])) != 1)
		return;                     /* no console (0), or shared with a shell (>1) */
	fflush(stdout);
	fflush(stderr);
	if (!FreeConsole())
		return;
	(void)freopen("NUL", "r", stdin);
	(void)freopen("NUL", "w", stdout);
	(void)freopen("NUL", "w", stderr);
#else
	(void)hide;
#endif
}

/* The pre-main initializer body; registered as a constructor below (portably). */
static void syncduke_config_init(int argc, char **argv)
{
	char  dir[INI_MAX_VALUE_LEN] = "";
	char  home[PATH_MAX] = "";
	char  eventlog[PATH_MAX] = "";
	char  logpath[INI_MAX_VALUE_LEN] = "";
	char  abs[PATH_MAX];
	int   i;
	int   charset_force = -1;                                /* -1 = auto (terminal.ini); 0 = cp437; 1 = utf8 */
	int   console_arg = -1;                                  /* -show/-hideconsole; -1 = unset ([debug] decides) */
	int   hide_console = 1;                                  /* [debug] hide_console, default on */
	FILE *f;

	/* Value-less flags: scanned separately from the flag/value pairs below, whose
	 * loop stops one short of the end. */
	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-showconsole") == 0)
			console_arg = 0;
		else if (strcmp(argv[i], "-hideconsole") == 0)
			console_arg = 1;
	}

	/* --- GRP dir (-grpdir <path> / [grp] dir), per-user -home <path>, debug -log <path> --- */
	for (i = 1; i + 1 < argc; i++) {
		if (strcmp(argv[i], "-grpdir") == 0)
			strncpy(dir, argv[i + 1], sizeof(dir) - 1);
		else if (strcmp(argv[i], "-home") == 0)
			strncpy(home, argv[i + 1], sizeof(home) - 1);
		else if (strcmp(argv[i], "-eventlog") == 0)
			strncpy(eventlog, argv[i + 1], sizeof(eventlog) - 1);
		else if (strcmp(argv[i], "-log") == 0)
			strncpy(logpath, argv[i + 1], sizeof(logpath) - 1);
		else if (strcmp(argv[i], "-netrole") == 0)
			strncpy(syncduke_net_role, argv[i + 1], sizeof(syncduke_net_role) - 1);
		else if (strcmp(argv[i], "-netport") == 0)
			strncpy(syncduke_net_port, argv[i + 1], sizeof(syncduke_net_port) - 1);
		else if (strcmp(argv[i], "-netpeer") == 0)
			strncpy(syncduke_net_peer, argv[i + 1], sizeof(syncduke_net_peer) - 1);
		else if (strcmp(argv[i], "-charset") == 0) {   /* -charset utf8|cp437|auto (non-Synchronet installs) */
			if (strcasecmp(argv[i + 1], "utf8") == 0 || strcasecmp(argv[i + 1], "utf-8") == 0)
				charset_force = 1;
			else if (strcasecmp(argv[i + 1], "cp437") == 0)
				charset_force = 0;                      /* "auto" leaves -1 (config / terminal.ini decide) */
		}
	}
	snprintf(g_home_path, sizeof(g_home_path), "%s", home);
	snprintf(g_eventlog_path, sizeof(g_eventlog_path), "%s", eventlog);
	f = fopen("syncduke.ini", "r");
	if (f == NULL) {
		/* No syncduke.ini -> the [debug] log default below never runs, and a stock
		 * install is exactly the case that most needs a log: with the console hidden
		 * (XTRN_NODISPLAY) it would have no diagnostics sink at all. Seed the default
		 * here; an ini present overrides it (including a blank `log =`, which
		 * disables), and the -log arg -- parsed above -- wins over both. */
		if (!logpath[0])
			strncpy(logpath, "syncduke.log", sizeof(logpath) - 1);
	}
	if (f != NULL) {
		str_list_t ini = iniReadFile(f);
		fclose(f);
		if (!dir[0])
			iniGetString(ini, "grp", "dir", "", dir);
		/* Defaults ON ("syncduke.log" -> <SBBSDATA>/syncduke/syncduke_n<node>.log).
		 * The door's diagnostics otherwise exist ONLY on its local console, and on
		 * Windows a native socket door's stderr is not captured by the BBS at all --
		 * so with the console hidden (the door's XTRN_NODISPLAY setting,
		 * xtrn/syncduke/install-xtrn.ini) a stock install had nowhere to record a
		 * hangup, clean exit, or crash. A blank `log =` opts out.
		 *
		 * iniGetString() returns its default for a blank value AND for a missing key
		 * alike (xpdev ini_file.c), so a non-empty default there would make `log =`
		 * impossible to honor. iniGetExistingString() returns NULL (leaving the
		 * buffer untouched) only when the key is truly absent, which is the one case
		 * that should get the default. */
		if (!logpath[0] && iniGetExistingString(ini, "debug", "log", "", logpath) == NULL)
			strncpy(logpath, "syncduke.log", sizeof(logpath) - 1);
		/* [debug] hide_console -- close the door's own console window on Windows
		 * (syncduke_console_detach). Default on; -show/-hideconsole override it. */
		hide_console = iniGetBool(ini, "debug", "hide_console", TRUE);
		syncduke_allow_record = iniGetBool(ini, "game", "record", FALSE);   /* demos off by default */
		/* [idle] -- iniGetDuration() so "15m"/"900"/"1h" all parse, and so a bare
		 * number means SECONDS here exactly as it does in the sibling doors. */
		syncduke_idle_timeout = (unsigned)iniGetDuration(ini, "idle", "timeout",
		                                                 SYNCDUKE_IDLE_DEFAULT_S);
		syncduke_idle_warn    = (unsigned)iniGetDuration(ini, "idle", "warn", 60);
		syncduke_play_attract = iniGetBool(ini, "game", "attract_demos", FALSE);   /* title attract demos off by default */
		syncduke_scale_max = iniGetInteger(ini, "video", "scale_max", syncduke_scale_max);
		syncduke_sixel_w = iniGetInteger(ini, "video", "sixel_max_width", syncduke_sixel_w);
		if (syncduke_sixel_w < 320)
			syncduke_sixel_w = 320;                             /* never below native-ish width */
		if (syncduke_sixel_w > 1024)
			syncduke_sixel_w = 1024;                            /* the encoded buffer's hard ceiling */
		syncduke_use_cell_size = iniGetBool(ini, "video", "use_cell_size", TRUE);
		syncduke_music_q = iniGetFloat(ini, "audio", "music_quality", TERMGFX_MUSIC_QUALITY_DEFAULT);
		if (charset_force < 0) {                            /* -charset on the command line takes precedence */
			char cs[INI_MAX_VALUE_LEN];
			iniGetString(ini, "video", "charset", "auto", cs);   /* auto | utf8 | cp437 */
			if (strcasecmp(cs, "utf8") == 0 || strcasecmp(cs, "utf-8") == 0)
				charset_force = 1;
			else if (strcasecmp(cs, "cp437") == 0)
				charset_force = 0;
		}
		strListFree(&ini);
	}

	/* Client charset precedence: -charset arg, then [video] charset, else auto-detect from
	 * <node>/terminal.ini (Synchronet).  All three feed charset_force; -1 here means "still auto". */
	if (charset_force >= 0)
		syncduke_utf8 = charset_force;
	else
		syncduke_read_terminal_charset();

	/* Resolve the GRP dir to an ABSOLUTE path NOW, while CWD is still the launch dir, so it
	 * keeps resolving after we chdir into the per-user home below.  Blank => the launch dir. */
	if (realpath(dir[0] ? dir : ".", abs) != NULL)
		strncpy(syncduke_grpdir, abs, sizeof(syncduke_grpdir) - 1);
	else if (dir[0])
		strncpy(syncduke_grpdir, dir, sizeof(syncduke_grpdir) - 1);

	/* Per-user storage: chdir into -home so Duke's config/saves land there (mirrors syncdoom;
	 * the BBS passes e.g. data/user/####/duke/).  No -home => keep the GRP dir as CWD, the old
	 * single-location behavior. */
	if (home[0]) {
		mkpath(home);
		if (chdir(home) != 0)
			fprintf(stderr, "syncduke: cannot enter per-user dir '%s'\n", home);
	}
	else if (syncduke_grpdir[0] && chdir(syncduke_grpdir) != 0)
		fprintf(stderr, "syncduke: cannot chdir to GRP dir '%s'\n", syncduke_grpdir);

	/* --- file debug log (ON by default: [debug] log = syncduke.log; blank disables it.
	 * Env SYNCDUKE_LOG / the -log arg override).
	 * Set the path + install the crash handler now, before the engine runs, so a fault or
	 * hangup is recorded to a plain file (we get neither stderr capture nor WER dumps here).
	 * Location: a BARE filename is placed in <SBBSDATA>/syncduke/ (the door's shared data
	 * dir, alongside the games registry) -- NOT the per-user dir -- so co-op logs sit
	 * together and don't clutter user storage. SBBSDATA is set by SBBS; absent (dev run), or
	 * an explicit path containing a separator, is used as-is (relative -> CWD). Then tag with
	 * the node number (sbbs_my_node, from SBBSNNUM) so concurrent co-op nodes don't share a
	 * file: syncduke.log -> <data>/syncduke/syncduke_n<node>.log. */
	if (logpath[0]) {
		const char *data = getenv("SBBSDATA");
		char        resolved[PATH_MAX];
		int         node = sbbs_my_node();
		int         bare = (strchr(logpath, '/') == NULL);
#ifdef _WIN32
		if (strchr(logpath, '\\') != NULL)
			bare = 0;
#endif
		if (bare && data != NULL && data[0]) {
			size_t dl = strlen(data);
			char   dir[PATH_MAX];
			snprintf(dir, sizeof dir, "%s%ssyncduke", data,
			         (dl && (data[dl - 1] == '/' || data[dl - 1] == '\\')) ? "" : "/");
			mkpath(dir);
			snprintf(resolved, sizeof resolved, "%s/%s", dir, logpath);
		} else {
			snprintf(resolved, sizeof resolved, "%s", logpath);
		}
		if (node > 0) {                         /* node-tag: "_n<node>" before the extension --
		                                         * NOT ".<node>", which collides with Synchronet's
		                                         * "<name>.<digit>.log" rolled-over-log convention */
			char *dot = strrchr(resolved, '.');
			char *sep = strrchr(resolved, '/');
#ifdef _WIN32
			char *bs = strrchr(resolved, '\\');
			if (bs > sep)
				sep = bs;
#endif
			if (dot != NULL && dot > sep)
				snprintf(logpath, sizeof logpath, "%.*s_n%d%s",
				         (int)(dot - resolved), resolved, node, dot);
			else
				snprintf(logpath, sizeof logpath, "%s_n%d", resolved, node);
		} else {
			strncpy(logpath, resolved, sizeof(logpath) - 1);
			logpath[sizeof(logpath) - 1] = '\0';
		}
	}
	syncduke_log_set_path(logpath);
	syncduke_log_init();
	syncduke_log("start: argc=%d socket=%d grpdir='%s' home='%s'",
	             argc, syncduke_door_socket(), syncduke_grpdir, home[0] ? home : ".");

	/* Both sources are known now (ini, then the overriding args), the log file is
	 * open, and the std streams have not been rearranged yet -- see
	 * syncduke_console_detach() on that ordering. */
	if (console_arg >= 0)
		hide_console = console_arg;
	syncduke_console_detach(hide_console);

	/* --- route the engine's stdout diagnostics to stderr (Synchronet logs it) --- */
	if (syncduke_is_door(argc, argv)) {
		fflush(stdout);
		/* SAVE THE REAL STDOUT FIRST. On a socket door fd 1 is unused and this dup2
		 * is exactly right: Chocolate Duke's printf/Error() chatter goes to the BBS
		 * log instead of the player. But on a STDIO door -- where the BBS redirected
		 * our stdin/stdout instead of handing us a socket -- fd 1 IS the player, and
		 * replacing it with stderr sends every sixel frame into the log and nothing
		 * to the terminal. So keep a duplicate of the original descriptor; the I/O
		 * layer writes to THAT, and the engine still cannot reach it. */
		g_stdout_dup = sd_dup(STDOUT_FILENO);
		dup2(STDERR_FILENO, STDOUT_FILENO);   /* engine printf/Error() -> stderr -> BBS log */
#ifdef _WIN32
		/* MSVC's CRT rejects setvbuf(_IOLBF) with size 0 (it requires size >= 2 for
		 * line/full buffering) -> invalid-parameter fast-fail (c0000409). Use unbuffered:
		 * valid with size 0, and each write flushes immediately -- the same goal. */
		setvbuf(stdout, NULL, _IONBF, 0);
#else
		setvbuf(stdout, NULL, _IOLBF, 0);     /* line-buffered so lines flush promptly */
#endif
	}
}

/* The player's real stdout, saved before the engine's chatter was routed over it
 * (above). -1 when we never did that -- a dev/tty run -- in which case fd 1 is
 * still the terminal and is the right answer. */
int syncduke_stdout_fd(void)
{
	return (g_stdout_dup >= 0) ? g_stdout_dup : STDOUT_FILENO;
}

/* Run syncduke_config_init() before the engine's main(). glibc passes
 * (argc, argv, envp) to .init_array constructors; MSVC has no such attribute, so
 * register a CRT initializer in the .CRT$XCU table (run during CRT startup, with
 * __argc/__argv already populated). See syncduke_door.c for the same pattern. */
#ifdef _MSC_VER
static void syncduke_config_ctor(void) { syncduke_config_init(__argc, __argv); }
#pragma section(".CRT$XCU", read)
__declspec(allocate(".CRT$XCU")) void (*syncduke_config_ctor_p)(void) = syncduke_config_ctor;
#if defined(_WIN64)
#pragma comment(linker, "/include:syncduke_config_ctor_p")
#else
#pragma comment(linker, "/include:_syncduke_config_ctor_p")
#endif
#else
__attribute__((constructor))
static void syncduke_config_ctor(int argc, char **argv, char **envp)
{
	(void)envp;
	syncduke_config_init(argc, argv);
}
#endif
