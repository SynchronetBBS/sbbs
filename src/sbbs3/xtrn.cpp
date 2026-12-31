/* Synchronet external program support routines */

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

#include "sbbs.h"
#include "cmdshell.h"
#include "filedat.h"
#include "telnet.h"
#include "unicode.h"
#include "utf8.h"

#include <signal.h>         // kill()

#ifdef __unix__
	#include <sys/wait.h>   // WEXITSTATUS

	#include <sys/ttydefaults.h>    // Linux - it's motherfucked.
#if defined(__FreeBSD__)
	#include <libutil.h>    // forkpty()
#elif defined(__OpenBSD__) || defined(__NetBSD__) || defined(__DARWIN__)
	#include <util.h>
#elif defined(__linux__)
	#include <pty.h>
#elif defined(__QNX__)
#if 0
	#include <unix.h>
#else
	#define NEEDS_FORKPTY
#endif
#endif

	#ifdef NEEDS_FORKPTY
	#include <grp.h>
	#endif

	#include <termios.h>

/*
 * Control Character Defaults
 */
#ifdef _POSIX_VDISABLE
#define XTRN_VDISABLE _POSIX_VDISABLE
#else
#define XTRN_VDISABLE 0xff
#endif
#ifndef CTRL
	#define CTRL(x) (x & 037)
#endif
#ifndef CEOF
	#define CEOF        CTRL('d')
#endif
#ifndef CEOL
	#define CEOL        XTRN_VDISABLE
#endif
#ifndef CERASE
	#define CERASE      0177
#endif
#ifndef CERASE2
	#define CERASE2     CTRL('h')
#endif
#ifndef CINTR
	#define CINTR       CTRL('c')
#endif
#ifndef CSTATUS
	#define CSTATUS     CTRL('t')
#endif
#ifndef CKILL
	#define CKILL       CTRL('u')
#endif
#ifndef CMIN
	#define CMIN        1
#endif
#ifndef CQUIT
	#define CQUIT       034     /* FS, ^\ */
#endif
#ifndef CSUSP
	#define CSUSP       CTRL('z')
#endif
#ifndef CTIME
	#define CTIME       0
#endif
#ifndef CDSUSP
	#define CDSUSP      CTRL('y')
#endif
#ifndef CSTART
	#define CSTART      CTRL('q')
#endif
#ifndef CSTOP
	#define CSTOP       CTRL('s')
#endif
#ifndef CLNEXT
	#define CLNEXT      CTRL('v')
#endif
#ifndef CDISCARD
	#define CDISCARD    CTRL('o')
#endif
#ifndef CWERASE
	#define CWERASE     CTRL('w')
#endif
#ifndef CREPRINT
	#define CREPRINT    CTRL('r')
#endif
#ifndef CEOT
	#define CEOT        CEOF
#endif
/* compat */
#ifndef CBRK
	#define CBRK        CEOL
#endif
#ifndef CRPRNT
	#define CRPRNT      CREPRINT
#endif
#ifndef CFLUSH
	#define CFLUSH      CDISCARD
#endif

#ifndef TTYDEF_IFLAG
	#define TTYDEF_IFLAG    (BRKINT | ICRNL | IMAXBEL | IXON | IXANY)
#endif
#ifndef TTYDEF_OFLAG
	#define TTYDEF_OFLAG    (OPOST | ONLCR)
#endif
#ifndef TTYDEF_LFLAG
	#define TTYDEF_LFLAG    (ECHO | ICANON | ISIG | IEXTEN | ECHOE | ECHOKE | ECHOCTL)
#endif
#ifndef TTYDEF_CFLAG
	#define TTYDEF_CFLAG    (CREAD | CS8 | HUPCL)
#endif

#endif  /* __unix__ */

#define XTRN_IO_BUF_LEN 10000   /* 50% of IO_THREAD_BUF_SIZE */
#define XTRN_DRAIN_MAX 0x20000   // More than a pty or pipe normally holds
#define WWIV_ANSI_SEQ_LEN 32     // Most that wwiv_expand() can turn one byte into

/*****************************************************************************/
/* Interrupt routine to expand WWIV Ctrl-C# codes into ANSI escape sequences */
/*****************************************************************************/
static BYTE* wwiv_expand(const BYTE* buf, uint buflen, BYTE* outbuf, size_t& newlen
                         , uint user_misc, bool& ctrl_c)
{
	char ansi_seq[WWIV_ANSI_SEQ_LEN];
	uint i, j, k;

	for (i = j = 0; i < buflen; i++) {
		if (buf[i] == CTRL_C) {    /* WWIV color escape char */
			ctrl_c = true;
			continue;
		}
		if (!ctrl_c) {
			outbuf[j++] = buf[i];
			continue;
		}
		ctrl_c = false;
		if (user_misc & ANSI) {
			switch (buf[i]) {
				default:
					strcpy(ansi_seq, "\x1b[0m");          /* low grey */
					break;
				case '1':
					strcpy(ansi_seq, "\x1b[0;1;36m");     /* high cyan */
					break;
				case '2':
					strcpy(ansi_seq, "\x1b[0;1;33m");     /* high yellow */
					break;
				case '3':
					strcpy(ansi_seq, "\x1b[0;35m");       /* low magenta */
					break;
				case '4':
					strcpy(ansi_seq, "\x1b[0;1;44m");     /* white on blue */
					break;
				case '5':
					strcpy(ansi_seq, "\x1b[0;32m");       /* low green */
					break;
				case '6':
					strcpy(ansi_seq, "\x1b[0;1;5;31m");   /* high blinking red */
					break;
				case '7':
					strcpy(ansi_seq, "\x1b[0;1;34m");     /* high blue */
					break;
				case '8':
					strcpy(ansi_seq, "\x1b[0;34m");       /* low blue */
					break;
				case '9':
					strcpy(ansi_seq, "\x1b[0;36m");       /* low cyan */
					break;
			}
			for (k = 0; ansi_seq[k]; k++)
				outbuf[j++] = ansi_seq[k];
		}
	}
	newlen = j;
	return outbuf;
}

// Send a program's output, with its WWIV color codes expanded
static void wwiv_out(sbbs_t* sbbs, const BYTE* buf, size_t len, int mode, bool& ctrl_c)
{
	BYTE expanded[XTRN_IO_BUF_LEN];

	while (len > 0) {
		size_t chunk = MIN(len, sizeof expanded / WWIV_ANSI_SEQ_LEN);
		size_t expanded_len;
		wwiv_expand(buf, chunk, expanded, expanded_len, sbbs->useron.misc, ctrl_c);
		if (mode & EX_BIN)
			sbbs->outcom_all(expanded, expanded_len);
		else
			sbbs->xtrn_out((char*)expanded, expanded_len);
		buf += chunk;
		len -= chunk;
	}
}

bool native_executable(scfg_t* cfg, const char* cmdline, int mode)
{
	char* p;
	char  str[MAX_PATH + 1];
	char  name[64];
	char  base[64];
	int   i;

	if (mode & EX_NATIVE)
		return true;

	if (*cmdline == '?' || *cmdline == '*')
		return true;

	SAFECOPY(str, cmdline);              /* Set str to program name only */
	truncstr(str, " ");
	SAFECOPY(name, getfname(str));
	SAFECOPY(base, name);
	if ((p = getfext(base)) != NULL)
		*p = 0;

	for (i = 0; i < cfg->total_natvpgms; i++)
		if (stricmp(name, cfg->natvpgm[i]->name) == 0
		    || stricmp(base, cfg->natvpgm[i]->name) == 0)
			break;
	return i < cfg->total_natvpgms;
}

#define XTRN_LOADABLE_MODULE(cmdline, startup_dir)           \
		if (cmdline[0] == '*') /* Baja module or JavaScript */ \
		return exec_bin(cmdline + 1, &main_csi, startup_dir);
#ifdef JAVASCRIPT
	#define XTRN_LOADABLE_JS_MODULE(cmdline, mode, startup_dir)   \
			if (cmdline[0] == '?' && (mode & EX_SH))                     \
			return js_execxtrn(cmdline + 1, startup_dir);        \
			if (cmdline[0] == '?')                                     \
			return js_execfile(cmdline + 1, startup_dir);
#else
	#define XTRN_LOADABLE_JS_MODULE
#endif

#ifdef _WIN32

#include "vdd_func.h"   /* DOSXTRN.EXE API */

extern SOCKET node_socket[];

/*****************************************************************************/
// Expands Single CR to CRLF
/*****************************************************************************/
BYTE* cr_expand(BYTE* inbuf, size_t inlen, BYTE* outbuf, size_t& newlen)
{
	uint i, j;

	for (i = j = 0; i < inlen; i++) {
		outbuf[j++] = inbuf[i];
		if (inbuf[i] == '\r')
			outbuf[j++] = '\n';
	}
	newlen = j;
	return outbuf;
}

static void add_env_var(str_list_t* list, const char* var, const char* val)
{
	char str[MAX_PATH * 2];
	SetEnvironmentVariable(var, NULL);   /* Delete in current process env */
	SAFEPRINTF2(str, "%s=%s", var, val);
	strListPush(list, str);
}

/* Clean-up resources while preserving current LastError value */
#define XTRN_CLEANUP                                                \
		last_error = GetLastError();                                      \
		if (rdslot != INVALID_HANDLE_VALUE)    CloseHandle(rdslot);        \
		if (wrslot != INVALID_HANDLE_VALUE)    CloseHandle(wrslot);        \
		if (start_event != NULL)               CloseHandle(start_event);   \
		if (hungup_event != NULL)              CloseHandle(hungup_event);  \
		if (hangup_event != NULL)              CloseHandle(hangup_event);  \
		SetLastError(last_error)

/****************************************************************************/
/* Runs an external program (on Windows) 									*/
/****************************************************************************/
int sbbs_t::external(const char* cmdline, int mode, const char* startup_dir, const char* drop_var, const char* drop_path)
{
	char                str[MAX_PATH + 1];
	char*               env_block = NULL;
	char*               env_strings;
	const char*         p_startup_dir;
	char                path[MAX_PATH + 1];
	char                fullcmdline[MAX_PATH + 1];
	char                realcmdline[MAX_PATH + 1];
	char                comspec_str[MAX_PATH + 1];
	char                title[MAX_PATH + 1];
	BYTE                buf[XTRN_IO_BUF_LEN], *bp;
	BYTE                telnet_buf[XTRN_IO_BUF_LEN * 2];
	BYTE                output_buf[XTRN_IO_BUF_LEN * 2];
	bool                wwiv_flag = false;
	bool                native = false; // DOS program by default
	bool                was_online = true;
	bool                rio_abortable_save = rio_abortable;
	bool                use_pipes = false; // NT-compatible console redirection
	BOOL                success;
	BOOL                processTerminated = false;
	bool				input_thread_mutex_locked = false;
	uint                i;
	time_t              hungup = 0;
	HANDLE              rdslot = INVALID_HANDLE_VALUE;
	HANDLE              wrslot = INVALID_HANDLE_VALUE;
	HANDLE              start_event = NULL;
	HANDLE              hungup_event = NULL;
	HANDLE              hangup_event = NULL;
	char                vdd_instance[32] = ""; // suffix for VDD object names
	HANDLE              rdoutpipe;
	HANDLE              wrinpipe;
	PROCESS_INFORMATION process_info;
	size_t              rd;
	DWORD               wr;
	DWORD               len;
	DWORD               avail;
	DWORD               msglen;
	DWORD               retval;
	DWORD               last_error;
	DWORD               loop_since_io = 0;
	struct  tm          tm;
	str_list_t          env_list;

	xtrn_mode = mode;
	lprintf(LOG_DEBUG, "Executing external: %s", cmdline);
	SetEnvironmentVariable("BBSDEV_DRP", NULL);
	SetEnvironmentVariable("DOORDROP_INI", NULL);

	if (startup_dir != NULL && startup_dir[0] && !isdir(startup_dir)) {
		errormsg(WHERE, ERR_CHK, startup_dir, 0);
		return -1;
	}

	term->clear_hotspots();
	term->marquees.clear();  // the program draws on the screen without the BBS knowing where
	if (drop_path != NULL && (*cmdline == '*' || *cmdline == '?')) {
		lprintf(LOG_ERR, "%s cannot be passed to an in-process module: %s", drop_var, cmdline);
		return -1;
	}

	XTRN_LOADABLE_MODULE(cmdline, startup_dir);
	XTRN_LOADABLE_JS_MODULE(cmdline, mode, startup_dir);

	if (!(mode & EX_OFFLINE))
		term->row_known = false;    // until find_cursor()

	attr(cfg.color[clr_external]);      /* setup default attributes */

	native = native_executable(&cfg, cmdline, mode);

	if (!native && (startup->options & BBS_OPT_NO_DOS)) {
		lprintf((mode & EX_OFFLINE) ? LOG_ERR : LOG_WARNING, "DOS programs not supported: %s", cmdline);
		bputs(text[NoDOS]);
		return -1;
	}
	if (mode & EX_OFFLINE)
		native = true;  // We don't need to invoke our virtual UART/FOSSIL driver

	comspec_str[0] = 0;
	bool   use_console = (mode & EX_CONIO) && !(mode & EX_OFFLINE);
	if (use_console) {
		// A process can have only one console, so each program needs its own CIOXTRN
		mode |= EX_STDIO;
		SAFEPRINTF(path, "%scioxtrn.exe", cfg.exec_dir);
		if (fexist(path)) {
			native = true;
			mode |= EX_NOECHO;
			SAFEPRINTF3(comspec_str, "\"%s\" -k -s%ux%u ", path, term->cols, term->rows);
		} else {
			use_console = false;
			lprintf(LOG_WARNING, "%s not found, using standard I/O instead of a console for: %s", path, cmdline);
		}
	}
	if (mode & EX_SH || strcspn(cmdline, "<>|") != strlen(cmdline)) {
		SAFECAT(comspec_str, comspec);
		SAFECAT(comspec_str, " /C ");
	}

	bool   prefix_startup_dir = (startup_dir && cmdline[1] != ':' && cmdline[0] != '/'
	                             && cmdline[0] != '\\' && cmdline[0] != '.');
	// What the assembled command line WOULD be, measured rather than taken from
	// snprintf()'s return value -- and that is deliberate, however backwards it
	// looks. C99 says snprintf() returns the length it WANTED, which is exactly
	// what a truncation check needs, but genwrap.h redefines snprintf() to
	// xpdev's safe_snprintf() unless USE_SNPRINTF is defined, and that wrapper
	// deliberately CLAMPS its return to size-1 (31 callers accumulate with
	// `d += snprintf(...)` and would run off the end of the buffer otherwise).
	// USE_SNPRINTF is set only for darwin and freebsd (xpdev/Common.gmake), so
	// the return value means the would-be length there and the truncated length
	// on Linux and Windows. Measuring the inputs is the only form that behaves
	// the same on all four.
	size_t cmdline_len = strlen(comspec_str) + strlen(cmdline)
	                     + (prefix_startup_dir ? strlen(startup_dir) : 0);

	if (prefix_startup_dir)
		SAFEPRINTF3(fullcmdline, "%s%s%s", comspec_str, startup_dir, cmdline);
	else
		SAFEPRINTF2(fullcmdline, "%s%s", comspec_str, cmdline);

	// SAFEPRINTF truncates SILENTLY, and this string IS the child's entire
	// command line -- so an over-long one loses its trailing arguments and the
	// program runs with a different invocation than the sysop configured. The
	// evidence then disagrees with the symptom: the log above prints the command
	// we MEANT to run, so a door can report its content missing while the log
	// shows that content's full path. Say so instead.
	if (cmdline_len >= sizeof fullcmdline)
		lprintf(LOG_ERR, "!Command line TRUNCATED to %u of %u characters"
		        " (trailing arguments lost): %s"
		        , (uint)(sizeof fullcmdline - 1), (uint)cmdline_len, fullcmdline);

	SAFECOPY(realcmdline, fullcmdline); // for errormsg if failed to execute

	now = time(NULL);
	if (localtime_r(&now, &tm) == NULL)
		memset(&tm, 0, sizeof(tm));

	if (native && mode & EX_STDOUT && !(mode & EX_OFFLINE))
		use_pipes = true;

	if (native) { // Native (not MS-DOS) external

		if ((env_list = strListInit()) == NULL) {
			XTRN_CLEANUP;
			errormsg(WHERE, ERR_CREATE, "env_list", 0);
			return errno;
		}

		// Current environment passed to child process
		sprintf(str, "%sprotocol.log", cfg.node_dir);
		add_env_var(&env_list, "DSZLOG", str);
		add_env_var(&env_list, "SBBSNODE", cfg.node_dir);
		add_env_var(&env_list, "SBBSCTRL", cfg.ctrl_dir);
		add_env_var(&env_list, "SBBSDATA", cfg.data_dir);
		add_env_var(&env_list, "SBBSEXEC", cfg.exec_dir);
		if (drop_path != NULL)
			add_env_var(&env_list, drop_var, drop_path);
		sprintf(str, "%d", cfg.node_num);
		add_env_var(&env_list, "SBBSNNUM", str);
		/* date/time env vars */
		sprintf(str, "%02u", tm.tm_mday);
		add_env_var(&env_list, "DAY", str);
		add_env_var(&env_list, "WEEKDAY", wday[tm.tm_wday]);
		add_env_var(&env_list, "MONTHNAME", mon[tm.tm_mon]);
		sprintf(str, "%02u", tm.tm_mon + 1);
		add_env_var(&env_list, "MONTH", str);
		sprintf(str, "%u", 1900 + tm.tm_year);
		add_env_var(&env_list, "YEAR", str);

		env_strings = GetEnvironmentStrings();
		env_block = strListCopyBlock(env_strings);
		if (env_strings != NULL)
			FreeEnvironmentStrings(env_strings);
		env_block = strListAppendBlock(env_block, env_list);
		strListFree(&env_list);
		if (env_block == NULL) {
			XTRN_CLEANUP;
			errormsg(WHERE, ERR_CREATE, "env_block", 0);
			return errno;
		}

	} else { // DOS external

		// DOS-compatible (short) paths
		char node_dir[MAX_PATH + 1];
		char ctrl_dir[MAX_PATH + 1];
		char data_dir[MAX_PATH + 1];
		char exec_dir[MAX_PATH + 1];

		// in case GetShortPathName fails
		SAFECOPY(node_dir, cfg.node_dir);
		SAFECOPY(ctrl_dir, cfg.ctrl_dir);
		SAFECOPY(data_dir, cfg.data_dir);
		SAFECOPY(exec_dir, cfg.exec_dir);

		GetShortPathName(cfg.node_dir, node_dir, sizeof(node_dir));
		GetShortPathName(cfg.ctrl_dir, ctrl_dir, sizeof(node_dir));
		GetShortPathName(cfg.data_dir, data_dir, sizeof(data_dir));
		GetShortPathName(cfg.exec_dir, exec_dir, sizeof(exec_dir));

		SAFEPRINTF(path, "%sDOSXTRN.RET", cfg.node_dir);
		(void)remove(path);
		SAFEPRINTF(path, "%sDOSXTRN.ERR", cfg.node_dir);
		(void)remove(path);

		// Create temporary environment file
		SAFEPRINTF(path, "%sDOSXTRN.ENV", node_dir);
		FILE* fp = fopen(path, "w");
		if (fp == NULL) {
			XTRN_CLEANUP;
			errormsg(WHERE, ERR_CREATE, path, 0);
			return errno;
		}
		fprintf(fp, "%s\n", fullcmdline);
		fprintf(fp, "DSZLOG=%sPROTOCOL.LOG\n", node_dir);
		fprintf(fp, "SBBSNODE=%s\n", node_dir);
		fprintf(fp, "SBBSCTRL=%s\n", ctrl_dir);
		fprintf(fp, "SBBSDATA=%s\n", data_dir);
		fprintf(fp, "SBBSEXEC=%s\n", exec_dir);
		if (drop_path != NULL)
			fprintf(fp, "%s=%s\n", drop_var, drop_path);
		fprintf(fp, "SBBSNNUM=%d\n", cfg.node_num);
		fprintf(fp, "PCBNODE=%d\n", cfg.node_num);
		fprintf(fp, "PCBDRIVE=%.2s\n", node_dir);
		fprintf(fp, "PCBDIR=%s\n", node_dir + 2);
		/* date/time env vars */
		fprintf(fp, "DAY=%02u\n", tm.tm_mday);
		fprintf(fp, "WEEKDAY=%s\n", wday[tm.tm_wday]);
		fprintf(fp, "MONTHNAME=%s\n", mon[tm.tm_mon]);
		fprintf(fp, "MONTH=%02u\n", tm.tm_mon + 1);
		fprintf(fp, "YEAR=%u\n", 1900 + tm.tm_year);
		fclose(fp);

		SAFEPRINTF2(fullcmdline, "%sDOSXTRN.EXE %s", cfg.exec_dir, path);

		if (!(mode & EX_OFFLINE)) {
			i = SBBSEXEC_MODE_UNSPECIFIED;
			if (mode & EX_UART)
				i |= SBBSEXEC_MODE_UART;
			if (mode & EX_FOSSIL)
				i |= SBBSEXEC_MODE_FOSSIL;
			if (mode & EX_STDIN)
				i |= SBBSEXEC_MODE_DOS_IN;
			if (mode & EX_STDOUT)
				i |= SBBSEXEC_MODE_DOS_OUT;
			BOOL x64 = FALSE;
			IsWow64Process(GetCurrentProcess(), &x64);
			sprintf(str, " %s %u %u"
			        , x64 ? "x64" : "NT", cfg.node_num, i);
			strcat(fullcmdline, str);

			// Another BBS host on this system may hold these names for the same
			// node number: try the legacy names first, then process-unique ones.
			// The mailslot goes first since its name is machine-global and
			// CreateMailslot() fails atomically when it exists (events are
			// session-local, so can't arbitrate across sessions).
			for (int attempt = 0;; attempt++) {
				bool collision = false;
				sprintf(str, SBBSEXEC_RD_MAILSLOT_FMT, cfg.node_num, vdd_instance);
				rdslot = CreateMailslot(str
				                        , sizeof(buf) / 2 // Maximum message size (0=unlimited)
				                        , 0 // Read time-out
				                        , NULL); // Security
				if (rdslot == INVALID_HANDLE_VALUE) {
					if (GetLastError() != ERROR_ALREADY_EXISTS || attempt > 0) {
						XTRN_CLEANUP;
						errormsg(WHERE, ERR_CREATE, str, 0);
						return GetLastError();
					}
					collision = true;
				}

				if (!collision) {
					sprintf(str, SBBSEXEC_HUNGUP_EVENT_FMT, cfg.node_num, vdd_instance);
					if ((hungup_event = CreateEvent(
							 NULL // pointer to security attributes
							 , TRUE // flag for manual-reset event
							 , FALSE // flag for initial state
							 , str // pointer to event-object name
							 )) == NULL) {
						XTRN_CLEANUP;
						errormsg(WHERE, ERR_CREATE, str, 0);
						return GetLastError();
					}
					if (GetLastError() == ERROR_ALREADY_EXISTS)
						collision = true;
				}

				if (!collision) {
					sprintf(str, SBBSEXEC_HANGUP_EVENT_FMT, cfg.node_num, vdd_instance);
					if ((hangup_event = CreateEvent(
							 NULL // pointer to security attributes
							 , TRUE // flag for manual-reset event
							 , FALSE // flag for initial state
							 , str // pointer to event-object name
							 )) == NULL) {
						XTRN_CLEANUP;
						errormsg(WHERE, ERR_CREATE, str, 0);
						return GetLastError();
					}
					if (GetLastError() == ERROR_ALREADY_EXISTS)
						collision = true;
				}

				if (!collision)
					break;

				if (attempt > 0) {
					XTRN_CLEANUP;
					errormsg(WHERE, ERR_CREATE, str, 0);
					return GetLastError();
				}
				lprintf(LOG_NOTICE, "VDD object (%s) already exists, using instance-specific names"
				        , str);
				XTRN_CLEANUP;
				rdslot = INVALID_HANDLE_VALUE;
				hungup_event = NULL;
				hangup_event = NULL;
				SAFEPRINTF(vdd_instance, ".%u", (unsigned)GetCurrentProcessId());
			}

			if (vdd_instance[0] != '\0') {
				// Tell the VDD (loaded by the VDM we're about to create) which suffix to use
				if ((env_list = strListInit()) == NULL) {
					XTRN_CLEANUP;
					errormsg(WHERE, ERR_CREATE, "env_list", 0);
					return errno;
				}
				add_env_var(&env_list, SBBSEXEC_INSTANCE_ENVVAR, vdd_instance + 1);
				env_strings = GetEnvironmentStrings();
				env_block = strListCopyBlock(env_strings);
				if (env_strings != NULL)
					FreeEnvironmentStrings(env_strings);
				env_block = strListAppendBlock(env_block, env_list);
				strListFree(&env_list);
				if (env_block == NULL) {
					XTRN_CLEANUP;
					errormsg(WHERE, ERR_CREATE, "env_block", 0);
					return errno;
				}
			}
		}
	}

	if (startup_dir != NULL && startup_dir[0])
		p_startup_dir = startup_dir;
	else
		p_startup_dir = NULL;
	STARTUPINFO startup_info = {0};
	startup_info.cb = sizeof(startup_info);
	if (mode & EX_OFFLINE)
		startup_info.lpTitle = NULL;
	else {
		SAFEPRINTF3(title, "%s running %s on node %d"
		            , useron.number ? useron.alias : "Event"
		            , realcmdline
		            , cfg.node_num);
		startup_info.lpTitle = title;
	}
	if (startup->options & BBS_OPT_XTRN_MINIMIZED) {
		startup_info.wShowWindow = SW_SHOWMINNOACTIVE;
		startup_info.dwFlags |= STARTF_USESHOWWINDOW;
	}
	if (use_pipes) {
		// Set up the security attributes struct.
		SECURITY_ATTRIBUTES sa;
		memset(&sa, 0, sizeof(sa));
		sa.nLength = sizeof(SECURITY_ATTRIBUTES);
		sa.lpSecurityDescriptor = NULL;
		sa.bInheritHandle = TRUE;

		// Create the child output pipe (override default 4K buffer size)
		if (!CreatePipe(&rdoutpipe, &startup_info.hStdOutput, &sa, sizeof(buf))) {
			errormsg(WHERE, ERR_CREATE, "stdout pipe", 0);
			strListFreeBlock(env_block);
			return GetLastError();
		}
		startup_info.hStdError = startup_info.hStdOutput;

		// Create the child input pipe.
		if (!CreatePipe(&startup_info.hStdInput, &wrinpipe, &sa, sizeof(buf))) {
			errormsg(WHERE, ERR_CREATE, "stdin pipe", 0);
			CloseHandle(rdoutpipe);
			strListFreeBlock(env_block);
			return GetLastError();
		}

		DuplicateHandle(
			GetCurrentProcess(), rdoutpipe,
			GetCurrentProcess(), &rdslot, 0, FALSE, DUPLICATE_SAME_ACCESS);

		DuplicateHandle(
			GetCurrentProcess(), wrinpipe,
			GetCurrentProcess(), &wrslot, 0, FALSE, DUPLICATE_SAME_ACCESS);

		CloseHandle(rdoutpipe);
		CloseHandle(wrinpipe);

		startup_info.dwFlags |= STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
		startup_info.wShowWindow = SW_HIDE;
	}
	if (native && !(mode & (EX_OFFLINE | EX_STDIN))) {
		if (passthru_thread_running)
			passthru_socket_activate(true);
		else
			input_thread_mutex_locked = (pthread_mutex_lock(&input_thread_mutex) == 0);
	}

	// The child only needs to inherit handles when we're actually sharing one
	// with it: the redirected stdio pipes (use_pipes), or the duplicated
	// passthru/client socket that a native socket-door talks over.  Inheriting
	// when we don't need to (e.g. a timed event running jsexec) leaks every
	// server's listen socket into the child, which can outlive us and hold the
	// ports open.  See GitLab #1151.
	bool inherit_handles = use_pipes
	    || (native && passthru_thread_running && client_socket_dup != INVALID_SOCKET);

	DWORD creation_flags = (mode & EX_NODISPLAY) ? CREATE_NO_WINDOW : CREATE_NEW_CONSOLE;
	success = CreateProcess(
		NULL,           // pointer to name of executable module
		fullcmdline,    // pointer to command line string
		NULL,           // process security attributes
		NULL,           // thread security attributes
		inherit_handles,               // handle inheritance flag
		creation_flags, // creation flags
		env_block,      // pointer to new environment block
		p_startup_dir,  // pointer to current directory name
		&startup_info,  // pointer to STARTUPINFO
		&process_info   // pointer to PROCESS_INFORMATION
		);

	strListFreeBlock(env_block);

	if (!success) {
		XTRN_CLEANUP;
		if (native && !(mode & (EX_OFFLINE | EX_STDIN))) {
			if (passthru_thread_running)
				passthru_socket_activate(false);
			else if (input_thread_mutex_locked)
				pthread_mutex_unlock(&input_thread_mutex);
		}
		SetLastError(last_error);   /* Restore LastError */
		errormsg(WHERE, ERR_EXEC, realcmdline, mode);
		SetLastError(last_error);   /* Restore LastError */
		return GetLastError();
	}

#if 0
	char dbgstr[256];
	sprintf(dbgstr, "Node %d created: hProcess %X hThread %X processID %X threadID %X\n"
	        , cfg.node_num
	        , process_info.hProcess
	        , process_info.hThread
	        , process_info.dwProcessId
	        , process_info.dwThreadId);
	OutputDebugString(dbgstr);
#endif

	CloseHandle(process_info.hThread);

	/* Disable Ctrl-C checking */
	if (!(mode & EX_OFFLINE))
		rio_abortable = false;

	// Executing app in foreground?, monitor
	retval = STILL_ACTIVE;
	while (!(mode & EX_BG)) {
		if (mode & EX_CHKTIME)
			gettimeleft();
		if (!online && !(mode & EX_OFFLINE)) { // Tell VDD and external that user hung-up
			if (was_online) {
				logline(LOG_NOTICE, "X!", "hung-up in external program");
				hungup = time(NULL);
				if (!native) {
					SetEvent(hungup_event);
				}
				was_online = false;
			}
			if (hungup && time(NULL) - hungup > 5 && !processTerminated) {
				lprintf(LOG_INFO, "Terminating process from line %d", __LINE__);
				processTerminated = TerminateProcess(process_info.hProcess, 2112);
			}
		}
		if (terminated && !processTerminated) {
			lprintf(LOG_NOTICE, "Terminating %s: thread terminated", cmdline);
			processTerminated = TerminateProcess(process_info.hProcess, 2112);
		}
		if ((native && !use_pipes) || mode & EX_OFFLINE) {
			/* Monitor for process termination only */
			if (WaitForSingleObject(process_info.hProcess, 1000) == WAIT_OBJECT_0)
				break;
		} else {

			/* Write to VDD */

			wr = RingBufPeek(&inbuf, buf, sizeof(buf));
			if (wr) {
				const DWORD peeked = wr;
				if (!use_pipes && wrslot == INVALID_HANDLE_VALUE) {
					sprintf(str, SBBSEXEC_WR_MAILSLOT_FMT, cfg.node_num, vdd_instance);
					wrslot = CreateFile(str
					                    , GENERIC_WRITE
					                    , FILE_SHARE_READ
					                    , NULL
					                    , OPEN_EXISTING
					                    , FILE_ATTRIBUTE_NORMAL
					                    , (HANDLE) NULL);
					if (wrslot == INVALID_HANDLE_VALUE)
						lprintf(LOG_DEBUG, "!ERROR %u (%s) opening %s", GetLastError(), strerror(errno), str);
					else
						lprintf(LOG_DEBUG, "CreateFile(%s)=0x%x", str, wrslot);
				}

				/* CR expansion */
				if (use_pipes && !use_console) {
					size_t sz;
					bp = cr_expand(buf, wr, output_buf, sz);
					wr = sz;
				} else
					bp = buf;

				len = 0;
				if (wrslot == INVALID_HANDLE_VALUE) {
					if (WaitForSingleObject(process_info.hProcess, 0) != WAIT_OBJECT_0)  // Process still running?
						lprintf(LOG_WARNING, "VDD Open failed (not loaded yet?)");
				} else if (!WriteFile(wrslot, bp, wr, &len, NULL)) {
					if (WaitForSingleObject(process_info.hProcess, 0) != WAIT_OBJECT_0) { // Process still running?
						lprintf(LOG_ERR, "!VDD WriteFile(0x%x, %u) FAILURE (Error=%u)", wrslot, wr, GetLastError());
						if (GetMailslotInfo(wrslot, &wr, NULL, NULL, NULL))
							lprintf(LOG_DEBUG, "!VDD MailSlot max_msg_size=%u", wr);
						else
							lprintf(LOG_DEBUG, "!GetMailslotInfo(0x%x)=%u", wrslot, GetLastError());
					}
				} else {
					if (len != wr)
						lprintf(LOG_WARNING, "VDD short write (%u instead of %u)", len, wr);
					RingBufRead(&inbuf, NULL, bp == buf ? len : peeked); // not the LFs added
					if (use_pipes && !(mode & EX_NOECHO)) {
						/* echo */
						RingBufWrite(&outbuf, bp, len);
					}
				}
				wr = len;
			}

			/* Read from VDD */

			rd = 0;
			len = sizeof(buf);
			avail = RingBufFree(&outbuf) / 2;   // leave room for telnet expansion
#if 0
			if (avail == 0)
				lprintf("Node %d !output buffer full (%u bytes)"
				        , cfg.node_num, RingBufFull(&outbuf));
#endif
			if (len > avail)
				len = avail;

			while (rd < len) {
				unsigned long waiting = 0;

				if (use_pipes)
					PeekNamedPipe(
						rdslot,             // handle to pipe to copy from
						NULL,               // pointer to data buffer
						0,                  // size, in bytes, of data buffer
						NULL,               // pointer to number of bytes read
						&waiting,           // pointer to total number of bytes available
						NULL                // pointer to unread bytes in this message
						);
				else
					GetMailslotInfo(
						rdslot,             // mailslot handle
						NULL,               // address of maximum message size
						NULL,               // address of size of next message
						&waiting,           // address of number of messages
						NULL                // address of read time-out
						);
				if (!waiting)
					break;
				if (ReadFile(rdslot, buf + rd, len - rd, &msglen, NULL) == FALSE || msglen < 1)
					break;
				rd += msglen;
			}

			if (rd) {
				if (mode & EX_WWIV) {
					wwiv_out(this, buf, rd, mode, wwiv_flag);
				} else {
					if ((mode & EX_BIN) && telnet_active())
						rd = telnet_expand(buf, rd, telnet_buf, sizeof(telnet_buf), /* expand_cr: */ false, &bp);
					else
						bp = buf;
					if (mode & EX_BIN)
						outcom_all(bp, rd); // #1569
					else
						xtrn_out((char*)bp, rd);
				}
			}
#if defined(_DEBUG) && 0
			if (rd > 1) {
				sprintf(str, "Node %d read %5d bytes from xtrn", cfg.node_num, rd);
				OutputDebugString(str);
			}
#endif
			if ((!rd && !wr) || hungup) {

				loop_since_io++;    /* number of loop iterations with no I/O */

				/* only check process termination after 300 milliseconds of no I/O */
				/* to allow for last minute reception of output from DOS programs */
				if (loop_since_io >= 3) {

					if (online && hangup_event != NULL
					    && WaitForSingleObject(hangup_event, 0) == WAIT_OBJECT_0) {
						lputs(LOG_NOTICE, "External program requested hangup (dropped DTR)");
						hangup();
					}

					if (WaitForSingleObject(process_info.hProcess, 0) == WAIT_OBJECT_0)
						break;  /* Process Terminated */
				}

				/* only check node for interrupt flag every 3 seconds of no I/O */
				if ((loop_since_io % 30) == 0) {
					// Check if the node has been interrupted
					getnodedat(cfg.node_num, &thisnode);
					if (thisnode.misc & NODE_INTR)
						break;
				}

				/* only send telnet GA every 30 seconds of no I/O */
				if ((loop_since_io % 300) == 0) {
#if defined(_DEBUG)
					sprintf(str, "Node %d xtrn idle\n", cfg.node_num);
					OutputDebugString(str);
#endif
					// Let's make sure the socket is up
					// Sending will trigger a socket d/c detection
					if (!(startup->options & BBS_OPT_NO_TELNET_GA))
						send_telnet_cmd(TELNET_GA, 0);
				}
				if (use_console) {
					// The echo of a key comes from the program, so don't be late with it
					for (int ms = 0; ms < 100; ms += 10) {
						DWORD waiting = 0;
						if (WaitForEvent(inbuf.data_event, 10) == WAIT_OBJECT_0)
							break;
						if (PeekNamedPipe(rdslot, NULL, 0, NULL, &waiting, NULL) && waiting)
							break;
					}
				} else
					WaitForEvent(inbuf.data_event, 100);
			} else
				loop_since_io = 0;
		}
	}

	if (!(mode & EX_BG)) {         /* !background execution */

		if (GetExitCodeProcess(process_info.hProcess, &retval) == FALSE)
			errormsg(WHERE, ERR_CHK, "ExitCodeProcess", (DWORD)process_info.hProcess);

		if (retval == STILL_ACTIVE) {
			lprintf(LOG_INFO, "Terminating process from line %d", __LINE__);
			processTerminated = TerminateProcess(process_info.hProcess, GetLastError());
		}

		// Get return value
		if (!native && !processTerminated) {
			SAFEPRINTF(path, "%sDOSXTRN.RET", cfg.node_dir);
			FILE* fp = fopen(path, "r");
			if (fp == NULL) {
				lprintf(LOG_ERR, "Error %d opening %s after running %s", errno, path, cmdline);
			} else {
				if (fscanf(fp, "%d", &retval) != 1) {
					lprintf(LOG_ERR, "Error reading return value from %s", path);
					retval = -2;
				}
				fclose(fp);
			}
			if (retval == -1) {
				SAFEPRINTF(path, "%sDOSXTRN.ERR", cfg.node_dir);
				fp = fopen(path, "r");
				if (fp == NULL) {
					lprintf(LOG_ERR, "Error %d opening %s after DOSXTRN.RET contained -1", errno, path);
				} else {
					char errstr[256] = "";
					int  errval = 0;
					if (fscanf(fp, "%d\n", &errval) == 1) {
						fgets(errstr, sizeof(errstr), fp);
						truncsp(errstr);
						lprintf(LOG_ERR, "DOSXTRN Error %d (%s) executing: %s", errval, errstr, cmdline);
					} else
						lprintf(LOG_ERR, "DOSXTRN.RET contained -1 and we failed to parse: %s", path);
					fclose(fp);
				}
			}
		}
	}

	XTRN_CLEANUP;
	CloseHandle(process_info.hProcess);

	if (!(mode & EX_OFFLINE)) {    /* !off-line execution */

		if (!WaitForOutbufEmpty(5000))
			lprintf(LOG_WARNING, "%s Timeout waiting for output buffer to empty", __FUNCTION__);

		if (use_console && processTerminated && online)
			putcom("\x1b[=1l\x1b[<u");    // The key reports that CIOXTRN may have enabled

		if (native && !(mode & EX_STDIN)) {
			if (passthru_thread_running)
				passthru_socket_activate(false);
			else if (input_thread_mutex_locked)
				pthread_mutex_unlock(&input_thread_mutex);
		}

		curatr = ~0;          // Can't guarantee current attributes
		attr(LIGHTGRAY);    // Force to "normal"

		rio_abortable = rio_abortable_save;   // Restore abortable state

		if (!(mode & EX_BG) && !(sys_status & SS_FILEXFER)) // protocol() discards leftover input first
			term->find_cursor();
	}

//	lprintf("%s returned %d",realcmdline, retval);

	errorlevel = retval; // Baja or JS retrievable error value

	return retval;
}

#else   /* !WIN32 */

/*****************************************************************************/
// Expands Unix LF to CRLF
/*****************************************************************************/
BYTE* lf_expand(BYTE* inbuf, uint inlen, BYTE* outbuf, size_t& newlen)
{
	uint i, j;

	for (i = j = 0; i < inlen; i++) {
		if (inbuf[i] == '\n' && (!i || inbuf[i - 1] != '\r'))
			outbuf[j++] = '\r';
		outbuf[j++] = inbuf[i];
	}
	newlen = j;
	return outbuf;
}

#define MAX_ARGS 1000

#ifdef NEEDS_SETENV
static int setenv(const char *name, const char *value, int overwrite)
{
	char *envstr;
	char *oldenv;
	if (overwrite || getenv(name) == NULL) {
		envstr = (char *)malloc(strlen(name) + strlen(value) + 2);
		if (envstr == NULL) {
			errno = ENOMEM;
			return -1;
		}
		/* Note, on some platforms, this can be free()d... */
		sprintf(envstr, "%s=%s", name, value);
		putenv(envstr);
	}
	return 0;
}
#endif

#ifdef NEEDS_CFMAKERAW
void
cfmakeraw(struct termios *t)
{
	t->c_iflag &= ~(IMAXBEL | IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
	t->c_oflag &= ~OPOST;
	t->c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
	t->c_cflag &= ~(CSIZE | PARENB);
	t->c_cflag |= CS8;
}
#endif

#ifdef NEEDS_FORKPTY
static int login_tty(int fd)
{
	(void) setsid();
	if (!isatty(fd))
		return -1;
	(void) dup2(fd, 0);
	(void) dup2(fd, 1);
	(void) dup2(fd, 2);
	if (fd > 2)
		(void) close(fd);
	return 0;
}

#ifdef NEEDS_DAEMON
/****************************************************************************/
/* Daemonizes the process                                                   */
/****************************************************************************/
int
daemon(int nochdir, int noclose)
{
	int fd;

	switch (fork()) {
		case -1:
			return -1;
		case 0:
			break;
		default:
			_exit(0);
	}

	if (setsid() == -1)
		return -1;

	if (!nochdir)
		(void)chdir("/");

	if (!noclose && (fd = open(_PATH_DEVNULL, O_RDWR, 0)) != -1) {
		(void)dup2(fd, STDIN_FILENO);
		(void)dup2(fd, STDOUT_FILENO);
		(void)dup2(fd, STDERR_FILENO);
		if (fd > 2)
			(void)close(fd);
	}
	return 0;
}
#endif

static int openpty(int *amaster, int *aslave, char *name, struct termios *termp, winsize *winp)
{
	char          line[] = "/dev/ptyXX";
	const char *  cp1, *cp2;
	int           master, slave, ttygid;
	struct group *gr;

	if ((gr = getgrnam("tty")) != NULL)
		ttygid = gr->gr_gid;
	else
		ttygid = -1;

	for (cp1 = "pqrsPQRS"; *cp1; cp1++) {
		line[8] = *cp1;
		for (cp2 = "0123456789abcdefghijklmnopqrstuv"; *cp2; cp2++) {
			line[5] = 'p';
			line[9] = *cp2;
			if ((master = open(line, O_RDWR, 0)) == -1) {
				if (errno == ENOENT)
					break; /* try the next pty group */
			} else {
				line[5] = 't';
				(void) chown(line, getuid(), ttygid);
				(void) chmod(line, S_IRUSR | S_IWUSR | S_IWGRP);
				/* Hrm... SunOS doesn't seem to have revoke
				(void) revoke(line); */
				if ((slave = open(line, O_RDWR, 0)) != -1) {
					*amaster = master;
					*aslave = slave;
					if (name)
						strcpy(name, line);
					if (termp)
						(void) tcsetattr(slave,
						                 TCSAFLUSH, termp);
					if (winp)
						(void) ioctl(slave, TIOCSWINSZ,
						             (char *)winp);
					return 0;
				}
				(void) close(master);
			}
		}
	}
	errno = ENOENT; /* out of ptys */
	return -1;
}

static int forkpty(int *amaster, char *name, termios *termp, winsize *winp)
{
	int master, slave, pid;

	if (openpty(&master, &slave, name, termp, winp) == -1)
		return -1;
	switch (pid = FORK()) {
		case -1:
			return -1;
		case 0:
			/*
			 * child
			 */
			(void) close(master);
			login_tty(slave);
			return 0;
	}
	/*
	 * parent
	 */
	*amaster = master;
	(void) close(slave);
	return pid;
}
#endif /* NEED_FORKPTY */

static int
xtrn_waitpid(pid_t wpid, int *status, int options)
{
	int ret;

	do {
		ret = waitpid(wpid, status, options);
	} while(ret == -1 && errno == EINTR);

	return ret;
}

// Stop a child that is still running: SIGHUP (as for a caller who hung up),
// then SIGTERM, then SIGKILL, waiting up to 5 seconds after each for it to
// exit. Returns true when the child was reaped (*status is then its wait
// status) or had been already.
static bool
xtrn_stop_child(pid_t pid, int* status)
{
	static const int sig[] = { SIGHUP, SIGTERM, SIGKILL };

	for (size_t n = 0; n < sizeof sig / sizeof sig[0]; n++) {
		if (xtrn_waitpid(pid, status, WNOHANG) != 0)
			return true;
		kill(pid, sig[n]);
		time_t start = time(NULL);
		while (time(NULL) - start < 5) {
			if (xtrn_waitpid(pid, status, WNOHANG) != 0)
				return true;
			mswait(500);
		}
	}
	return false;
}

/****************************************************************************/
/* Runs an external program (on *nix) 										*/
/****************************************************************************/
int sbbs_t::external(const char* cmdline, int mode, const char* startup_dir, const char* drop_var, const char* drop_path)
{
	char          str[MAX_PATH + 1];
	char          fname[MAX_PATH + 1];
	char          fullpath[MAX_PATH + 1];
	char          fullcmdline[MAX_PATH + 1];
	char*         argv[MAX_ARGS + 1];
	BYTE*         bp;
	BYTE          buf[XTRN_IO_BUF_LEN];
	BYTE          output_buf[XTRN_IO_BUF_LEN * 2];
	uint          avail;
	size_t        output_len;
	bool          native = false;   // DOS program by default
	bool          rio_abortable_save = rio_abortable;
	int           i;
	bool          stopped = false;   // The child was still running, so it was signaled to stop
	bool          reaped = false;    // ... and then reaped
	bool          data_waiting;
	int           rd;
	int           wr;
	int           argc;
	pid_t         pid;
	int           in_pipe[2];
	int           out_pipe[2];
	int           err_pipe[2];
	bool          wwiv_flag = false;
	bool          input_thread_mutex_locked = false;
	char*         p;
#ifdef PREFER_POLL
	struct pollfd fds[2];
#else
#error select() implementation was removed in 3971ef4d
#endif

	if (mode & EX_CONIO)
		mode |= EX_STDIO;   // A pty is a console
	xtrn_mode = mode;
	lprintf(LOG_DEBUG, "Executing external: %s", cmdline);

	term->clear_hotspots();
	term->marquees.clear();  // the program draws on the screen without the BBS knowing where
	if (drop_path != NULL && (*cmdline == '*' || *cmdline == '?')) {
		lprintf(LOG_ERR, "%s cannot be passed to an in-process module: %s", drop_var, cmdline);
		return -1;
	}

	if (startup_dir == NULL)
		startup_dir = nulstr;

	XTRN_LOADABLE_MODULE(cmdline, startup_dir);
	XTRN_LOADABLE_JS_MODULE(cmdline, mode, startup_dir);

	if (!(mode & EX_OFFLINE))
		term->row_known = false;    // until find_cursor()

	attr(cfg.color[clr_external]);  /* setup default attributes */

	native = native_executable(&cfg, cmdline, mode);

	SAFECOPY(str, cmdline);          /* Set fname to program name only */
	truncstr(str, " ");
	SAFECOPY(fname, getfname(str));

	snprintf(fullpath, sizeof fullpath, "%s%s", startup_dir, fname);
	// Measured, not snprintf()'s return: that return is the would-be length here
	// (darwin/freebsd define USE_SNPRINTF) but the CLAMPED length on Linux, where
	// genwrap.h redirects snprintf() to xpdev's safe_snprintf(). See the Windows
	// branch of external() for the whole story.
	size_t cmdline_len = strlen(cmdline);
	if (cmdline[0] != '/' && cmdline[0] != '.' && fexist(fullpath)) {
		cmdline_len += strlen(startup_dir);
		snprintf(fullcmdline, sizeof fullcmdline, "%s%s", startup_dir, cmdline);
	} else
		SAFECOPY(fullcmdline, cmdline);

	// Truncated SILENTLY otherwise, and this string IS the child's entire
	// command line: over-long, it loses its trailing arguments and the program
	// runs with a different invocation than the sysop configured, while the log
	// above still shows the command we MEANT to run. (Below, an over-long line
	// is either split into argv or handed to the shell -- both inherit the
	// truncation.)
	if (cmdline_len >= sizeof fullcmdline)
		lprintf(LOG_ERR, "!Command line TRUNCATED to %u of %u characters"
		        " (trailing arguments lost): %s"
		        , (uint)(sizeof fullcmdline - 1), (uint)cmdline_len, fullcmdline);

	if (native) { // Native (not MS-DOS) external

		if (startup_dir[0] && !isdir(startup_dir)) {
			errormsg(WHERE, ERR_CHK, startup_dir, 0);
			return -1;
		}

		// Current environment passed to child process
		snprintf(dszlog, sizeof dszlog, "%sPROTOCOL.LOG", cfg.node_dir);
		setenv("DSZLOG", dszlog, 1);      /* Makes the DSZ LOG active */
		setenv("SBBSNODE", cfg.node_dir, 1);
		setenv("SBBSCTRL", cfg.ctrl_dir, 1);
		setenv("SBBSDATA", cfg.data_dir, 1);
		setenv("SBBSEXEC", cfg.exec_dir, 1);
		snprintf(str, sizeof str, "%u", cfg.node_num);
		setenv("SBBSNNUM", str, 1);

		/* date/time env vars */
		now = time(NULL);
		struct  tm tm;
		if (localtime_r(&now, &tm) == NULL)
			memset(&tm, 0, sizeof(tm));
		snprintf(str, sizeof str, " %02u", tm.tm_mday);
		setenv("DAY", str, /* overwrite */ TRUE);
		setenv("WEEKDAY", wday[tm.tm_wday], /* overwrite */ TRUE);
		setenv("MONTHNAME", mon[tm.tm_mon], /* overwrite */ TRUE);
		snprintf(str, sizeof str, "%02u", tm.tm_mon + 1);
		setenv("MONTH", str, /* overwrite */ TRUE);
		snprintf(str, sizeof str, "%u", 1900 + tm.tm_year);
		if (setenv("YEAR", str, /* overwrite */ TRUE) != 0)
			errormsg(WHERE, ERR_WRITE, "environment", 0);

	} else {
		if (startup->options & BBS_OPT_NO_DOS) {
			lprintf((mode & EX_OFFLINE) ? LOG_ERR : LOG_WARNING, "DOS programs not supported: %s", cmdline);
			bputs(text[NoDOS]);
			return -1;
		}
#if defined(__FreeBSD__)
		/* ToDo: This seems to work for every door except Iron Ox
		   ToDo: Iron Ox is unique in that it runs perfectly from
		   ToDo: tcsh but not at all from anywhere else, complaining
		   ToDo: about corrupt files.  I've ruled out the possibilty
		   ToDo: of it being a terminal mode issue... no other ideas
		   ToDo: come to mind. */

		FILE * doscmdrc;

		snprintf(str, sizeof str, "%s.doscmdrc", cfg.node_dir);
		if ((doscmdrc = fopen(str, "w+")) == NULL)  {
			errormsg(WHERE, ERR_CREATE, str, 0);
			return -1;
		}
		if (startup_dir[0])
			fprintf(doscmdrc, "assign %s %s\n", DOSCMD_XTRN_DRIVE, startup_dir);
		else
			fprintf(doscmdrc, "assign %s .\n", DOSCMD_XTRN_DRIVE);

		fprintf(doscmdrc, "assign %s %s\n", DOSCMD_NODE_DRIVE, cfg.node_dir);
		SAFECOPY(str, cfg.exec_dir);
		if ((p = strrchr(str, '/')) != NULL)
			*p = 0;
		if ((p = strrchr(str, '/')) != NULL)
			*p = 0;
		fprintf(doscmdrc, "assign %s %s\n", DOSCMD_ROOT_DRIVE, str);

		/* setup doscmd env here */
		/* ToDo Note, this assumes that the BBS uses standard dir names */
		fprintf(doscmdrc, "DSZLOG=%snode%d\\PROTOCOL.LOG\n", DOSCMD_ROOT_DIR, cfg.node_num);
		fprintf(doscmdrc, "SBBSNODE=%s\n", DOSCMD_NODE_DIR);
		fprintf(doscmdrc, "SBBSCTRL=%sctrl\\\n", DOSCMD_ROOT_DIR);
		fprintf(doscmdrc, "SBBSDATA=%sdata\\\n", DOSCMD_ROOT_DIR);
		fprintf(doscmdrc, "SBBSEXEC=%sexec\\\n", DOSCMD_ROOT_DIR);
		if (drop_path != NULL)
			fprintf(doscmdrc, "%s=%s\n", drop_var, drop_path);
		fprintf(doscmdrc, "SBBSNNUM=%d\n", cfg.node_num);
		fprintf(doscmdrc, "PCBNODE=%d\n", cfg.node_num);
		fprintf(doscmdrc, "PCBDRIVE=%s\n", DOSCMD_NODE_DRIVE);
		fprintf(doscmdrc, "PCBDIR=\\\n");

		fclose(doscmdrc);
		SAFECOPY(str, fullcmdline);
		snprintf(fullcmdline, sizeof fullcmdline, "%s -F %s", startup->dosemu_path, str);

#elif defined(__linux__)

		/* dosemu integration  --  originally by Ryan Underwood, <nemesis @ icequake.net> */

		FILE *      dosemubatfp;
		FILE *      externalbatfp;
		FILE *      de_launch_inifp;
		char        tok[MAX_PATH + 1];
		char        buf[1024];
		char        bufout[1024];

		char        cmdlinebatch[MAX_PATH + 1];
		char        externalbatsrc[MAX_PATH + 1];
		char        externalbat[MAX_PATH + 1];
		char        dosemuconf[MAX_PATH + 1];
		char        de_launch_cmd[INI_MAX_VALUE_LEN];
		char        dosemubinloc[MAX_PATH + 1];
		char        virtualconf[75];
		char        dosterm[15];
		char        log_external[MAX_PATH + 1];
		const char* runtype;
		str_list_t  de_launch_ini;

		/*  on the Unix side. xtrndir is the parent of the door's startup dir. */
		char        xtrndir[MAX_PATH + 1];

		/*  on the DOS side.  */
		char        xtrndir_dos[MAX_PATH + 1];
		char        ctrldir_dos[MAX_PATH + 1];
		char        datadir_dos[MAX_PATH + 1];
		char        execdir_dos[MAX_PATH + 1];
		char        nodedir_dos[MAX_PATH + 1];

		/* Default locations that can be overridden by
		 * the sysop in emusetup.bat */

		const char ctrldrive[] = DOSEMU_CTRL_DRIVE;
		const char datadrive[] = DOSEMU_DATA_DRIVE;
		const char execdrive[] = DOSEMU_EXEC_DRIVE;
		const char nodedrive[] = DOSEMU_NODE_DRIVE;

		const char external_bat_fn[] = "external.bat";
		const char dosemu_cnf_fn[] = "dosemu.conf";

		SAFECOPY(str, startup_dir);
		if (*(p = lastchar(str)) == '/')     /* kill trailing slash */
			*p = 0;
		if ((p = strrchr(str, '/')) != NULL)  /* kill the last element of the path */
			*p = 0;

		SAFECOPY(xtrndir, str);

		SAFECOPY(xtrndir_dos, xtrndir);
		REPLACE_CHARS(xtrndir_dos, '/', '\\', p);

		SAFECOPY(ctrldir_dos, cfg.ctrl_dir);
		REPLACE_CHARS(ctrldir_dos, '/', '\\', p);

		p = lastchar(ctrldir_dos);
		if (*p == '\\')
			*p = 0;

		SAFECOPY(datadir_dos, cfg.data_dir);
		REPLACE_CHARS(datadir_dos, '/', '\\', p);

		p = lastchar(datadir_dos);
		if (*p == '\\')
			*p = 0;

		SAFECOPY(execdir_dos, cfg.exec_dir);
		REPLACE_CHARS(execdir_dos, '/', '\\', p);

		p = lastchar(execdir_dos);
		if (*p == '\\')
			*p = 0;

		SAFECOPY(nodedir_dos, cfg.node_dir);
		REPLACE_CHARS(nodedir_dos, '/', '\\', p);

		p = lastchar(nodedir_dos);
		if (*p == '\\')
			*p = 0;

		/* must have sbbs.ini bbs useDOSemu=1 (or empty), cannot be =0 */
		if (!startup->usedosemu) {
			lprintf((mode & EX_OFFLINE) ? LOG_ERR : LOG_WARNING, "DOSEMU disabled, program not run");
			bputs(text[NoDOS]);
			return -1;
		}

		/* must have sbbs.ini bbs DOSemuPath set to valid path */
		SAFECOPY(dosemubinloc, (cmdstr(startup->dosemu_path, nulstr, nulstr, tok)));
		if (dosemubinloc[0] == '\0') {
			lprintf((mode & EX_OFFLINE) ? LOG_ERR : LOG_WARNING, "DOSEMU invalid DOSEmuPath, program not run");
			bputs(text[NoDOS]);
			return -1;
		}

		if (!fexist(dosemubinloc)) {
			lprintf((mode & EX_OFFLINE) ? LOG_ERR : LOG_WARNING, "DOSEMU not found: %s", dosemubinloc);
			bputs(text[NoDOS]);
			return -1;
		}

		/* check for existence of a dosemu.conf in the door directory.
		 * It is a good idea to be able to use separate configs for each
		 * door.
		 *
		 * First check startup_dir, then check cfg.ctrl_dir
		 */
		SAFEPRINTF2(str, "%s%s", startup_dir, dosemu_cnf_fn);
		if (!fexist(str)) {
			/* If we can't find it in the door dir, look for the configured one */
			SAFECOPY(str, startup->dosemuconf_path);
			if (!isabspath(str)) {
				SAFEPRINTF2(str, "%s%s", cfg.ctrl_dir, startup->dosemuconf_path);
			}
			if (!fexist(str)) {
				/* If we couldn't find either, try for the system one, then
				 * error out. */
				SAFEPRINTF(str, "/etc/dosemu/%s", dosemu_cnf_fn);
				if (!fexist(str)) {
					SAFEPRINTF(str, "/etc/%s", dosemu_cnf_fn);
					if (!fexist(str)) {
						errormsg(WHERE, ERR_READ, str, 0);
						return -1;
					}
					else
						SAFECOPY(dosemuconf, str);  /* using system conf */
				}
				else
					SAFECOPY(dosemuconf, str);  /* using system conf */
			}
			else
				SAFECOPY(dosemuconf, str);   /* using global conf */
		}
		else
			SAFECOPY(dosemuconf, str);  /* using door-specific conf */

		/* Create the external bat here to be placed in the node dir. */
		SAFEPRINTF2(str, "%s%s", cfg.node_dir, external_bat_fn);
		if (!(dosemubatfp = fopen(str, "w+"))) {
			errormsg(WHERE, ERR_CREATE, str, 0);
			return -1;
		}

		fprintf(dosemubatfp, "@ECHO OFF\r\n");
		fprintf(dosemubatfp, "SET DSZLOG=%s\\PROTOCOL.LOG\r\n", nodedrive);
		fprintf(dosemubatfp, "SET SBBSNODE=%s\r\n", nodedrive);
		fprintf(dosemubatfp, "SET SBBSNNUM=%d\r\n", cfg.node_num);
		fprintf(dosemubatfp, "SET SBBSCTRL=%s\r\n", ctrldrive);
		fprintf(dosemubatfp, "SET SBBSDATA=%s\r\n", datadrive);
		fprintf(dosemubatfp, "SET SBBSEXEC=%s\r\n", execdrive);
		if (drop_path != NULL)
			fprintf(dosemubatfp, "SET %s=%s\r\n", drop_var, drop_path);
		fprintf(dosemubatfp, "SET PCBNODE=%d\r\n", cfg.node_num);
		fprintf(dosemubatfp, "SET PCBDRIVE=%s\r\n", nodedrive);
		fprintf(dosemubatfp, "SET PCBDIR=\\\r\n");

		char gamedir[MAX_PATH + 1]{};
		if (startup_dir[0]) {
			SAFECOPY(str, startup_dir);
			*lastchar(str) = 0;
			SAFECOPY(gamedir, getfname(str));
		}

		if (*gamedir == 0) {
			lprintf(LOG_ERR, "No startup directory configured for DOS command-line: %s", cmdline);
			fclose(dosemubatfp);
			return -1;
		}

		/* external editors use node dir so unset this */
		if (startup_dir == cfg.node_dir) {
			*gamedir = '\0';
		}

		fprintf(dosemubatfp, "SET STARTDIR=%s\r\n", gamedir);

		/* Check the "Stdio Interception" flag from scfg for this door.  If it's
		 * enabled, we enable doorway mode.  Else, it's vmodem for us, unless
		 * it's a timed event.
		 */

		if (!(mode & (EX_STDIO)) && online != ON_LOCAL) {
			SAFECOPY(virtualconf, "-I\"serial { virtual com 1 }\"");
			runtype = "FOSSIL";
		} else {
			virtualconf[0] = '\0';
			runtype = "STDIO";
		}

		/* now append external.bat (which is sysop-editable) to this generated
		 * file: the door's own copy, else ctrl/external.bat, else
		 * exec/external.bat (where it was kept before v3.22) */
		SAFEPRINTF2(str, "%s%s", startup_dir, external_bat_fn);

		if ((startup_dir == cfg.node_dir) || !fexist(str)) {
			SAFEPRINTF2(str, "%s%s", cfg.ctrl_dir, external_bat_fn);
			if (!fexist(str)) {
				SAFEPRINTF2(str, "%s%s", cfg.exec_dir, external_bat_fn);
				if (!fexist(str)) {
					SAFEPRINTF2(str, "%s%s", cfg.ctrl_dir, external_bat_fn);
					errormsg(WHERE, ERR_READ, str, 0);
					fclose(dosemubatfp);
					return -1;
				}
			}
		}

		SAFECOPY(externalbatsrc, str);

		if (!(externalbatfp = fopen(externalbatsrc, "r"))) {
			errormsg(WHERE, ERR_OPEN, externalbatsrc, 0);
			fclose(dosemubatfp);
			return -1;
		}

		/* append the command line to the batch file */
		SAFECOPY(tok, cmdline);
		truncstr(tok, " ");
		p = getfext(tok);
		/*  check if it's a bat file  */
		if (p != NULL && stricmp(p, ".bat") == 0) {
			SAFEPRINTF(cmdlinebatch, "CALL %s", cmdline);
		} else {
			SAFECOPY(cmdlinebatch, cmdline);
		}

		named_string_t externalbat_replacements[] = {
			{(char*)"CMDLINE", cmdlinebatch},
			{(char*)"DSZLOG", (char*)nodedrive},
			{(char*)"SBBSNODE", (char*)nodedrive},
			{(char*)"SBBSCTRL", (char*)ctrldrive},
			{(char*)"SBBSDATA", (char*)datadrive},
			{(char*)"SBBSEXEC", (char*)execdrive},
			{(char*)"XTRNDIR", xtrndir_dos},
			{(char*)"CTRLDIR", ctrldir_dos},
			{(char*)"DATADIR", datadir_dos},
			{(char*)"EXECDIR", execdir_dos},
			{(char*)"NODEDIR", nodedir_dos},
			{(char*)"STARTDIR", (char*)gamedir},
			{(char*)"RUNTYPE", (char *)runtype},
			{NULL, NULL}
		};

		named_long_t    externalbat_int_replacements[] = {
			{(char*)"SBBSNNUM", cfg.node_num },
			{NULL}
		};

		while (!feof(externalbatfp)) {
			if (fgets(buf, sizeof(buf), externalbatfp) != NULL) {
				replace_named_values(buf, bufout, sizeof(bufout), "$", NULL, externalbat_replacements,
				                     externalbat_int_replacements, FALSE);
				fprintf(dosemubatfp, "%s", bufout);
			}
		}

		fclose(externalbatfp);

		/* Set the interception bits, since we are always going to want Synchronet
		 * to intercept dos programs under Unix.
		 */

		mode |= EX_STDIO;

		/* Attempt to keep dosemu from prompting for a disclaimer. */

		snprintf(str, sizeof str, "%s/.dosemu", cfg.ctrl_dir);
		if (!isdir(str)) {
			if (mkdir(str, 0755) != 0) {
				errormsg(WHERE, ERR_MKDIR, str, 0755);
				fclose(dosemubatfp);
				return -1;
			}
		}
		strcat(str, "/disclaimer");
		ftouch(str);

		/* Set up the command for dosemu to execute with 'unix -e'. */
		SAFEPRINTF2(externalbat, "%s%s", nodedrive, external_bat_fn);

		/* need TERM=linux for maintenance programs to work
		 * (dosemu won't start with no controlling terminal)
		 * Also, redirect stdout to a log if it's a timed event.
		 */

		if (online == ON_LOCAL) {
			SAFECOPY(dosterm, "TERM=linux");
			safe_snprintf(log_external, sizeof(log_external), ">> %sdosevent_%s.log", cfg.logs_dir, fname);
		}
		else {
			dosterm[0] = '\0';
			log_external[0] = '\0';
		}

		/*
		 * Get the emu launch command: the door's own dosemu.ini, else
		 * ctrl/dosemu.ini, else exec/dosemu.ini (where it was kept before v3.22)
		 */
		SAFEPRINTF(str, "%sdosemu.ini", startup_dir);
		if (!fexist(str)) {
			SAFEPRINTF(str, "%sdosemu.ini", cfg.ctrl_dir);
			if (!fexist(str)) {
				SAFEPRINTF(str, "%sdosemu.ini", cfg.exec_dir);
				if (!fexist(str)) {
					SAFEPRINTF(str, "%sdosemu.ini", cfg.ctrl_dir);
					errormsg(WHERE, ERR_OPEN, str, 0);
					fclose(dosemubatfp);
					return -1;
				}
			}
		}

		/* if file found, then open and process it */
		if ((de_launch_inifp = iniOpenFile(str, false)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, 0);
			fclose(dosemubatfp);
			return -1;
		}
		de_launch_ini = iniReadFile(de_launch_inifp);
		iniCloseFile(de_launch_inifp);
		SAFECOPY(de_launch_cmd, "");
		iniGetString(de_launch_ini, ROOT_SECTION, "cmd", nulstr, de_launch_cmd);
		if (virtualconf[0] == '\0') {
			iniGetString(de_launch_ini, "stdio", "cmd", de_launch_cmd, de_launch_cmd);
		}
		iniFreeStringList(de_launch_ini);

		named_string_t de_ini_replacements[] =
		{
			{(char*)"TERM", dosterm},
			{(char*)"CTRLDIR", cfg.ctrl_dir},
			{(char*)"NODEDIR", cfg.node_dir},
			{(char*)"EXECDIR", cfg.exec_dir},
			{(char*)"DATADIR", cfg.data_dir},
			{(char*)"XTRNDIR", xtrndir},
			{(char*)"DOSEMUBIN", dosemubinloc},
			{(char*)"VIRTUALCONF", virtualconf},
			{(char*)"DOSEMUCONF", dosemuconf},
			{(char*)"EXTBAT", externalbat},
			{(char*)"EXTLOG", log_external},
			{(char*)"RUNTYPE", (char *)runtype},
			{NULL, NULL}
		};
		named_long_t    de_ini_int_replacements[] = {
			{(char*)"NNUM", cfg.node_num },
			{NULL}
		};
		replace_named_values(de_launch_cmd, fullcmdline, sizeof(fullcmdline), (char*)"$", NULL,
		                     de_ini_replacements, de_ini_int_replacements, FALSE);

		/* Drum roll. */
		fprintf(dosemubatfp, "REM For debugging: %s\r\n", fullcmdline);
		fclose(dosemubatfp);

#else
		lprintf((mode & EX_OFFLINE) ? LOG_ERR : LOG_WARNING, "DOS programs not supported: %s", cmdline);
		bputs(text[NoDOS]);

		return -1;
#endif
	}

	if (!(mode & (EX_STDIN | EX_OFFLINE))) {
		if (passthru_thread_running)
			passthru_socket_activate(true);
		else
			input_thread_mutex_locked = (pthread_mutex_lock(&input_thread_mutex) == 0);
	}

	/* The one descriptor the child is meant to inherit: a native socket-door is
	   given this socket by number (the %H command-line specifier). */
	int sock_dup_to_keep = -1;
	if (native && passthru_thread_running && client_socket_dup != INVALID_SOCKET
	    && !(mode & EX_STDIO))
		sock_dup_to_keep = client_socket_dup;

	if (!(mode & EX_NOLOG) && pipe(err_pipe) != 0) {
		errormsg(WHERE, ERR_CREATE, "err_pipe", 0);
		return -1;
	}

	if ((mode & EX_STDIO) == EX_STDIO)  {
		struct winsize winsize;
		struct termios termio;
		memset(&termio, 0, sizeof(termio));
		cfsetispeed(&termio, B19200);
		cfsetospeed(&termio, B19200);
		if (mode & EX_BIN)
			cfmakeraw(&termio);
		else {
			termio.c_iflag = TTYDEF_IFLAG;
			termio.c_oflag = TTYDEF_OFLAG;
			termio.c_lflag = TTYDEF_LFLAG;
			termio.c_cflag = TTYDEF_CFLAG;
			/*
			 * On Linux, ttydefchars is in the wrong order, so
			 * it's completely useless for anything.
			 * Instead, set any value we've ever heard of
			 * to a value we may have made up.
			 * TODO: We can set stuff from the user term here...
			 */
			for (unsigned noti = 0; noti < (sizeof(termio.c_cc) / sizeof(termio.c_cc[0])); noti++)
				termio.c_cc[noti] = _POSIX_VDISABLE;
#ifdef VEOF
			termio.c_cc[VEOF] = CEOF;
#endif
#ifdef VEOL
			termio.c_cc[VEOL] = CEOL;
#endif
#ifdef VEOL2
#ifdef CEOL2
			termio.c_cc[VEOL2] = CEOL2;
#else
			termio.c_cc[VEOL2] = CEOL;
#endif
#endif
#ifdef VERASE
			termio.c_cc[VERASE] = CERASE;
#endif
#ifdef VKILL
			termio.c_cc[VKILL] = CKILL;
#endif
#ifdef VREPRINT
			termio.c_cc[VREPRINT] = CREPRINT;
#endif
#ifdef VINTR
			termio.c_cc[VINTR] = CINTR;
#endif
#ifdef VERASE2
#ifdef CERASE2
			termio.c_cc[VERASE2] = CERASE2;
#else
			termio.c_cc[VERASE2] = CERASE;
#endif
#endif
#ifdef VQUIT
			termio.c_cc[VQUIT] = CQUIT;
#endif
#ifdef VSUSP
			termio.c_cc[VSUSP] = CSUSP;
#endif
#ifdef VDSUSP
			termio.c_cc[VDSUSP] = CDSUSP;
#endif
#ifdef VSTART
			termio.c_cc[VSTART] = CSTART;
#endif
#ifdef VSTOP
			termio.c_cc[VSTOP] = CSTOP;
#endif
#ifdef VLNEXT
			termio.c_cc[VLNEXT] = CLNEXT;
#endif
#ifdef VDISCARD
			termio.c_cc[VDISCARD] = CDISCARD;
#endif
#ifdef VMIN
			termio.c_cc[VMIN] = CMIN;
#endif
#ifdef VTIME
			termio.c_cc[VTIME] = CTIME;
#endif
#ifdef VSTATUS
			termio.c_cc[VSTATUS] = CSTATUS;
#endif
#ifdef VWERASE
			termio.c_cc[VWERASE] = CWERASE;
#endif
#ifdef VEOT
			termio.c_cc[VEOT] = CEOT;
#endif
#ifdef VBRK
			termio.c_cc[VBRK] = CBRK;
#endif
#ifdef VRPRNT
			termio.c_cc[VRPRNT] = CRPRNT;
#endif
#ifdef VFLUSH
			termio.c_cc[VFLUSH] = CFLUSH
#endif
		}
		winsize.ws_row = term->rows;
		winsize.ws_col = term->cols;
		if ((pid = forkpty(&in_pipe[1], NULL, &termio, &winsize)) == -1) {
			if (!(mode & (EX_STDIN | EX_OFFLINE))) {
				if (passthru_thread_running)
					passthru_socket_activate(false);
				else if (input_thread_mutex_locked)
					pthread_mutex_unlock(&input_thread_mutex);
			}
			errormsg(WHERE, ERR_EXEC, fullcmdline, 0);
			return -1;
		}
		out_pipe[0] = in_pipe[1];
	}
	else  {
		if (mode & EX_STDIN)
			if (pipe(in_pipe) != 0) {
				errormsg(WHERE, ERR_CREATE, "in_pipe", 0);
				return -1;
			}
		if (mode & EX_STDOUT)
			if (pipe(out_pipe) != 0) {
				errormsg(WHERE, ERR_CREATE, "out_pipe", 0);
				return -1;
			}


		if ((pid = FORK()) == -1) {
			if (!(mode & (EX_STDIN | EX_OFFLINE))) {
				if (passthru_thread_running)
					passthru_socket_activate(false);
				else if (input_thread_mutex_locked)
					pthread_mutex_unlock(&input_thread_mutex);
			}
			errormsg(WHERE, ERR_EXEC, fullcmdline, 0);
			return -1;
		}
	}
	if (pid == 0) {    /* child process */
		unsetenv("BBSDEV_DRP");
		unsetenv("DOORDROP_INI");
		if (drop_path != NULL)
			setenv(drop_var, drop_path, /* overwrite */ TRUE);
		/* Give away all privs for good now */
		if (startup->setuid != NULL)
			startup->setuid(TRUE);

		sigset_t sigs;
		sigfillset(&sigs);
		sigprocmask(SIG_UNBLOCK, &sigs, NULL);
		if (!(mode & EX_BIN))  {
			if (term->supports(ANSI))
				SAFEPRINTF(term_env, "TERM=%s", startup->xtrn_term_ansi);
			else
				SAFEPRINTF(term_env, "TERM=%s", startup->xtrn_term_dumb);
			putenv(term_env);
			if (term->supports(ANSI) && term->colors >= 16777216)
				setenv("COLORTERM", "truecolor", /* overwrite: */ 1);
			else
				unsetenv("COLORTERM");
		}
#ifdef __FreeBSD__
		if (!native)
			chdir(cfg.node_dir);
		else
#endif
		if (startup_dir[0])
			if (chdir(startup_dir) != 0) {
				errormsg(WHERE, ERR_CHDIR, startup_dir, 0);
				return -1;
			}

		if (mode & EX_SH || strcspn(fullcmdline, "<>|;\"") != strlen(fullcmdline)) {
			argv[0] = comspec;
			argv[1] = (char*)"-c";
			argv[2] = fullcmdline;
			argv[3] = NULL;
		} else {
			// Break the command line up into arguments at spaces; a line with
			// a double-quote never gets here (it is run through sh, above).
			// Runs of spaces are collapsed rather than yielding empty arguments.
			char* rp = fullcmdline;
			argc = 0;
			while (*rp != '\0' && argc < MAX_ARGS) {
				while (*rp == ' ')
					rp++;
				if (*rp == '\0')
					break;
				argv[argc++] = rp;
				while (*rp != '\0' && *rp != ' ')
					rp++;
				if (*rp != '\0')
					*rp++ = '\0';
			}
			argv[argc] = NULL;
		}

		if (mode & EX_STDIN && !(mode & EX_STDOUT))  {
			close(in_pipe[1]);      /* close write-end of pipe */
			dup2(in_pipe[0], 0);     /* redirect stdin */
			close(in_pipe[0]);      /* close excess file descriptor */
		}

		if (mode & EX_STDOUT && !(mode & EX_STDIN)) {
			close(out_pipe[0]);     /* close read-end of pipe */
			dup2(out_pipe[1], 1);    /* stdout */
			if (!(mode & EX_NOLOG))
				dup2(out_pipe[1], 2);   /* stderr */
			close(out_pipe[1]);     /* close excess file descriptor */
		}

		if (!(mode & EX_STDIO) && !(drop_path != NULL && online == ON_LOCAL)) {
			int fd;

			/* Redirect stdio to /dev/null */
			if ((fd = open(_PATH_DEVNULL, O_RDWR, 0)) != -1) {
				dup2(fd, STDIN_FILENO);
				dup2(fd, STDOUT_FILENO);
				if (!(mode & EX_NOLOG))
					dup2(fd, STDERR_FILENO);
				if (fd > 2)
					close(fd);
			}
			// coverity[RESOURCE_LEAK:SUPPRESS] an fd of 0-2 is now one of the child's standard streams
		}

		if (mode & EX_BG)  /* background execution, detach child */
		{
			if (xp_daemon(TRUE, FALSE) != 0)
				lprintf(LOG_ERR, "!ERROR %d (%s) daemonizing: %s", errno, strerror(errno), argv[0]);
		}

		if (!(mode & EX_NOLOG)) {
			close(err_pipe[0]);     /* close read-end of pipe */
			dup2(err_pipe[1], 2);    /* stderr */
		}

		/* Last thing before exec, once every descriptor the child is meant to
		   have is in place: a native socket-door is handed client_socket_dup by
		   number (%H), everything else goes.  GitLab #1174. */
		xp_close_inherited_fds(sock_dup_to_keep);

		execvp(argv[0], argv);
		/* stderr is the pipe the parent reads and logs; lprintf() is not usable
		   here, having neither its descriptors nor fork safety. */
		snprintf(str, sizeof(str), "!ERROR %d (%s) executing: %s\n"
		         , errno, strerror(errno), argv[0]);
		if (write(STDERR_FILENO, str, strlen(str)) < 0)
			; /* nothing left to report it with */
		_exit(-1);  /* should never get here */
	}

	if (strcmp(cmdline, fullcmdline) != 0)
		lprintf(LOG_DEBUG, "Executing cmd-line: %s", fullcmdline);

	/* Disable Ctrl-C checking */
	if (!(mode & EX_OFFLINE))
		rio_abortable = false;

	if (!(mode & EX_NOLOG))
		close(err_pipe[1]); /* close write-end of pipe */

	if (mode & EX_STDOUT) {
		if (!(mode & EX_STDIN))
			close(out_pipe[1]); /* close write-end of pipe */
		fds[0].fd = out_pipe[0];
		fds[0].events = POLLIN;
		if (!(mode & EX_NOLOG)) {
			fds[1].fd = err_pipe[0];
			fds[1].events = POLLIN;
		}
		time_t lastnodechk = 0;
		bool exited = false;
		int status = 0;
		size_t drained = 0; // read since the child exited
		uint64_t last_drain = 0;
		while (!terminated) {
			if (!exited && xtrn_waitpid(pid, &status, WNOHANG) != 0) {
				exited = true;
				last_drain = xp_timer64();
			}
			// A process that the child left running may still be writing
			if (exited && (!online || !output_thread_running || drained >= XTRN_DRAIN_MAX))
				break;

			if (mode & EX_CHKTIME)
				gettimeleft();

			if (!online && !(mode & EX_OFFLINE)) {
				logline(LOG_NOTICE, "X!", "hung-up in external program");
				break;
			}

			/* Input */
			if (mode & EX_STDIN && !exited && RingBufFull(&inbuf)) {
				if ((wr = RingBufRead(&inbuf, buf, sizeof(buf))) != 0) {
					if (write(in_pipe[1], buf, wr) != wr)
						lprintf(LOG_ERR, "ERROR %d writing to pipe", errno);
				}
			}

			/* Output */
			bp = buf;
			i = 0;
			if (mode & EX_NOLOG)
				(void)poll(fds, 1, 1);
			else {
				while (poll(fds, 2, 1) > 0 && (fds[1].revents)
				       && (i < (int)sizeof(buf) - 1))  {
					if (read(err_pipe[0], bp, 1) == 1)  {
						i++;
						bp++;
						if (*(bp - 1) == '\n')
							break;
					}
					else
						break;
				}
				if (i > 0) {
					// buf is sent to the user below, so trim a copy for the log
					char errline[sizeof buf];
					memcpy(errline, buf, i);
					errline[i] = '\0';
					p = errline;
					truncsp(p);
					SKIP_WHITESPACE(p);
					if (*p)
						lprintf(LOG_NOTICE, "%s: %s", fname, p);
				}

				/* Eat stderr if mode is EX_BIN */
				if (mode & EX_BIN)  {
					bp = buf;
					i = 0;
				}
			}

			data_waiting = fds[0].revents;
			if (i == 0 && data_waiting == 0) {
				if (exited)
					break;
				// only check node for interrupt flag every 3 seconds of no I/O
				if (difftime(time(NULL), lastnodechk) >= 3) {
					if (getnodedat(cfg.node_num, &thisnode)) {
						if (thisnode.misc & NODE_INTR)
							break;
						lastnodechk = time(NULL);
					}
				}
				continue;
			}

			avail = (RingBufFree(&outbuf) - i) / 2;   // Leave room for LF/telnet expansion
			if (avail == 0) {
#if 0
				lprintf("Node %d !output buffer full (%u bytes)"
				        , cfg.node_num, RingBufFull(&outbuf));
#endif
				if (exited && xp_timer64() - last_drain >= (uint64_t)outcom_max_attempts * OUTCOM_RETRY_DELAY) {
					lprintf(LOG_NOTICE, "%s: timeout sending the last output (%d bytes in transmit buffer)"
					        , fname, RingBufFull(&outbuf));
					break;
				}
				YIELD();
				continue;
			}

			rd = avail;

			if (rd > ((int)sizeof(buf) - i))
				rd = sizeof(buf) - i;

			if (data_waiting)  {
				// A pty master can report POLLIN for output the door then
				// discards (tcflush, ^O, a signal character): a blocking read
				// would wait for its next output, never seeing a hang-up.
				// Not left non-blocking: on a pty this is also the input fd.
				int flags = fcntl(out_pipe[0], F_GETFL);
				fcntl(out_pipe[0], F_SETFL, flags | O_NONBLOCK);
				rd = read(out_pipe[0], bp, rd);
				(void)fcntl(out_pipe[0], F_SETFL, flags);
				if (rd < 1 && i == 0) {
					if (exited)
						break;
					continue;
				}
				if (rd < 0)
					rd = 0;
			}
			else
				rd = 0;

			rd += i;
			if (exited) {
				drained += rd;
				last_drain = xp_timer64();
			}

			if (mode & EX_BIN) {
				if (!telnet_active()) {
					bp = buf;
					output_len = rd;
				}
				else
					output_len = telnet_expand(buf, rd, output_buf, sizeof(output_buf), /* expand_cr: */ false, &bp);
			} else {
				if ((mode & EX_STDIO) != EX_STDIO) {
					/* LF to CRLF expansion */
					bp = lf_expand(buf, rd, output_buf, output_len);
				} else if (mode & EX_WWIV) {
					wwiv_out(this, buf, rd, mode, wwiv_flag);
					continue;
				} else {
					bp = buf;
					output_len = rd;
				}
			}
			/* Did expansion overrun the output buffer? */
			if (output_len > sizeof(output_buf)) {
				lprintf(LOG_ERR, "OUTPUT_BUF OVERRUN");
				output_len = sizeof(output_buf);
			}

			if (mode & EX_BIN)
				outcom_all(bp, output_len); // #1569
			else
				xtrn_out((char*)bp, output_len);

		}
		if (exited)
			i = status;

		if (xtrn_waitpid(pid, &i, WNOHANG) == 0) {      // Child still running?
			if (terminated)
				lprintf(LOG_NOTICE, "Terminating %s: thread terminated", fname);
			stopped = true;
			reaped = xtrn_stop_child(pid, &i);
		}
		/* close unneeded descriptors */
		if (mode & EX_STDIN)
			close(in_pipe[1]);
		close(out_pipe[0]);
	}
	if (mode & EX_NOLOG) {
		unsigned delay = 1;
		while (!stopped && xtrn_waitpid(pid, &i, WNOHANG) == 0) {
			if (terminated) {
				lprintf(LOG_NOTICE, "Terminating %s: thread terminated", fname);
				stopped = true;
				reaped = xtrn_stop_child(pid, &i);
				break;
			}
			mswait(delay);
			if (delay < 100)
				delay *= 2;
		}
	} else {
		while (!stopped && xtrn_waitpid(pid, &i, WNOHANG) == 0)  {
			if (terminated) {
				lprintf(LOG_NOTICE, "Terminating %s: thread terminated", fname);
				stopped = true;
				reaped = xtrn_stop_child(pid, &i);
				break;
			}
			bp = buf;
			i = 0;
			while (socket_readable(err_pipe[0], 1000) && (i < XTRN_IO_BUF_LEN - 1))  {
				if ((rd = read(err_pipe[0], bp, 1)) > 0)  {
					i += rd;
					if (*bp == '\n') {
						buf[i] = '\0';
						p = (char*)buf;
						truncsp(p);
						SKIP_WHITESPACE(p);
						if (*p)
							lprintf(LOG_NOTICE, "%s: %s", fname, p);
						i = 0;
						bp = buf;
					}
					else
						bp++;
				}
				else
					break;
			}
			if (i > 0) {
				buf[i] = '\0';
				p = (char*)buf;
				truncsp(p);
				SKIP_WHITESPACE(p);
				if (*p)
					lprintf(LOG_NOTICE, "%s: %s", fname, p);
			}
		}
	}
	if (!(mode & EX_OFFLINE)) {    /* !off-line execution */

		if (!WaitForOutbufEmpty(5000))
			lprintf(LOG_WARNING, "%s Timeout waiting for output buffer to empty", __FUNCTION__);

		if (!(mode & EX_STDIN)) {
			if (passthru_thread_running)
				passthru_socket_activate(false);
			else if (input_thread_mutex_locked)
				pthread_mutex_unlock(&input_thread_mutex);
		}

		curatr = ~0;          // Can't guarantee current attributes
		attr(LIGHTGRAY);    // Force to "normal"

		rio_abortable = rio_abortable_save;   // Restore abortable state

		if (!(mode & EX_BG) && !(sys_status & SS_FILEXFER)) // protocol() discards leftover input first
			term->find_cursor();
	}

	if (!(mode & EX_NOLOG))
		close(err_pipe[0]);

	if (stopped && !reaped) {
		lprintf(LOG_ERR, "%s (pid %d) did not exit after SIGKILL", fname, (int)pid);
		i = 0;  // no wait status
	}
	if (stopped && terminated) {    // Report what stopped it, as a shell does
		if (!reaped)
			return errorlevel = 128 + SIGKILL;
		if (WIFSIGNALED(i))
			return errorlevel = 128 + WTERMSIG(i);
	}
	return errorlevel = WEXITSTATUS(i);
}

#endif  /* !WIN32 */

#define QUOTED_STRING(ch, sh_escape, str, buf, maxlen) \
		((IS_ALPHA(ch) && IS_UPPERCASE(ch)) ? str : quoted_cmdarg(str, buf, maxlen, sh_escape))

/* Wrap the argument at cmd[start..end) in double-quotes, unless it contains one already.
 * With 'escape', trailing backslashes are doubled so a Windows C run-time (argv) parser
 * doesn't read the closing quote as an escaped one. Returns the new end of the argument.
 */
static int quote_arg(char* cmd, int start, int end, int maxlen, bool escape)
{
	int len = end - start;
	int backslashes = 0;

	if (len < 1 || memchr(cmd + start, '"', len) != NULL)
		return end;
	if (escape) {
		while (backslashes < len && cmd[end - 1 - backslashes] == '\\')
			backslashes++;
	}
	if (end + 2 + backslashes > maxlen)
		return end;
	memmove(cmd + start + 1, cmd + start, len);
	cmd[start] = '"';
	end++;
	while (backslashes-- > 0)
		cmd[end++] = '\\';
	cmd[end++] = '"';
	return end;
}

static bool needs_quotes(const char* str)
{
	return strcspn(str, SHELL_QUOTE_CHARS) != strlen(str);
}

/*****************************************************************************/
/* Returns command line generated from instr with %c replacements            */
/*****************************************************************************/
char* sbbs_t::cmdstr(const char *instr, const char *fpath, const char *fspec, char *outstr, int mode)
{
	/* An unsized caller-supplied buffer must be at least as large as the member buffer */
	return cmdstr(instr, fpath, fspec, outstr, sizeof(cmdstr_output), mode);
}

char* sbbs_t::cmdstr(const char *instr, const char *fpath, const char *fspec, char *outstr, size_t outlen, int mode)
{
	char str[MAX_PATH + 1], *cmd;
	int  i, j, len;
	bool native = (mode == EX_UNSPECIFIED) || native_executable(&cfg, instr, mode);
	bool escape_backslash = false;
	bool sh_escape = false;
#ifdef _WIN32
	escape_backslash = native && *instr != '?' && *instr != '*';
#endif
#ifdef __unix__
	sh_escape = native && *instr != '?' && *instr != '*';
#endif
	int  arg_start = 0;
	bool quote_arg_needed = false;

	if (outstr == NULL) {
		cmd = cmdstr_output;
		outlen = sizeof(cmdstr_output);
	}
	else
		cmd = outstr;
	if (outlen < 1)
		return cmd;
	len = strlen(instr);
	int maxlen = (int)outlen - 1;
	for (i = j = 0; i < len && j < maxlen; i++) {
		if (instr[i] == '%') {
			i++;
			cmd[j] = 0;
			int  avail = maxlen - j;
			char ch = instr[i];
			const char* dir = NULL;
			if (IS_ALPHA(ch))
				ch = TO_UPPERCASE(ch);
			switch (ch) {
				case 'A':   /* User alias */
					strncat(cmd, QUOTED_STRING(instr[i], sh_escape, useron.alias, str, sizeof(str)), avail);
					break;
				case 'B':   /* Baud (DTE) Rate */
					strncat(cmd, ultoa(dte_rate, str, 10), avail);
					break;
				case 'C':   /* Connect Description */
					strncat(cmd, connection, avail);
					break;
				case 'D':   /* Connect (DCE) Rate */
					strncat(cmd, ultoa((uint)cur_rate, str, 10), avail);
					break;
				case 'E':   /* Estimated Rate */
					strncat(cmd, ultoa((uint)cur_cps * 10, str, 10), avail);
					break;
				case 'F':   /* File path */
#if defined(__linux__)
					if (!native && startup->usedosemu && strncmp(fpath, cfg.node_dir, strlen(cfg.node_dir)) == 0) {
						strncat(cmd, DOSEMU_NODE_DIR, avail);
						strncat(cmd, fpath + strlen(cfg.node_dir), avail);
					}
					else
#endif
					strncat(cmd, QUOTED_STRING(instr[i], sh_escape, fpath, str, sizeof(str)), avail);
					break;
				case 'G':   /* Temp directory */
#if defined(__linux__)
					if (!native && startup->usedosemu)
						strncat(cmd, DOSEMU_TEMP_DIR, avail);
					else
#endif
					strncat(cmd, dir = cfg.temp_dir, avail);
					break;
				case 'H':   /* Socket Handle */
					strncat(cmd, ultoa(client_socket_dup, str, 10), avail);
					break;
				case 'I':   /* IP address */
					strncat(cmd, cid, avail);
					break;
				case 'J':
#if defined(__linux__)
					if (!native && startup->usedosemu)
						strncat(cmd, DOSEMU_DATA_DIR, avail);
					else
#endif
					strncat(cmd, dir = cfg.data_dir, avail);
					break;
				case 'K':
#if defined(__linux__)
					if (!native && startup->usedosemu)
						strncat(cmd, DOSEMU_CTRL_DIR, avail);
					else
#endif
					strncat(cmd, dir = cfg.ctrl_dir, avail);
					break;
				case 'L':   /* Lines per message */
					strncat(cmd, ultoa(cfg.level_linespermsg[useron.level], str, 10), avail);
					break;
				case 'M':   /* Minutes (credits) for user */
					strncat(cmd, ultoa(useron.min, str, 10), avail);
					break;
				case 'N':   /* Node Directory (same as SBBSNODE environment var) */
#if defined(__linux__)
					if (!native && startup->usedosemu)
						strncat(cmd, DOSEMU_NODE_DIR, avail);
					else
#endif
					strncat(cmd, dir = cfg.node_dir, avail);
					break;
				case 'O':   /* SysOp */
					strncat(cmd, QUOTED_STRING(instr[i], sh_escape, cfg.sys_op, str, sizeof(str)), avail);
					break;
				case 'P':   /* Client protocol */
					strncat(cmd, passthru_thread_running ? "raw" : client.protocol, avail);
					break;
				case 'Q':   /* QWK ID */
					strncat(cmd, cfg.sys_id, avail);
					break;
				case 'R':   /* Rows */
					strncat(cmd, ultoa(term->rows, str, 10), avail);
					break;
				case 'S':   /* File Spec (or Baja command str) or startup-directory */
					strncat(cmd, fspec, avail);
					break;
				case 'T':   /* Time left in seconds */
					gettimeleft();
					strncat(cmd, ultoa(timeleft, str, 10), avail);
					break;
				case 'U':   /* UART I/O Address (in hex) */
					strncat(cmd, ultoa(cfg.com_base, str, 16), avail);
					break;
				case 'V':   /* Synchronet Version */
					snprintf(str, sizeof str, "%s%c", VERSION, REVISION);
					strncat(cmd, str, avail);
					break;
				case 'W':   /* Columns (width) */
					strncat(cmd, ultoa(term->cols, str, 10), avail);
					break;
				case 'X':
					strncat(cmd, cfg.shell[useron.shell]->code, avail);
					break;
				case '&':   /* Address of msr */
					break;
				case 'Y':
					strncat(cmd, comspec, avail);
					break;
				case 'Z':
#if defined(__linux__)
					if (!native && startup->usedosemu)
						strncat(cmd, DOSEMU_TEXT_DIR, avail);
					else
#endif
					strncat(cmd, dir = cfg.text_dir, avail);
					break;
				case '~':   /* DOS-compatible (8.3) filename */
#ifdef _WIN32
					char sfpath[MAX_PATH + 1];
					SAFECOPY(sfpath, fpath);
					GetShortPathName(fpath, sfpath, sizeof(sfpath));
					strncat(cmd, strpbrk(sfpath, " \t") != NULL ? quoted_cmdarg(sfpath, str, sizeof(str), sh_escape) : sfpath, avail);
#else
					strncat(cmd, QUOTED_STRING(instr[i], sh_escape, fpath, str, sizeof(str)), avail);
#endif
					break;
				case '!':   /* EXEC Directory */
#if defined(__linux__)
					if (!native && startup->usedosemu)
						strncat(cmd, DOSEMU_EXEC_DIR, avail);
					else
#endif
					strncat(cmd, dir = cfg.exec_dir, avail);
					break;
				case '@':   /* EXEC Directory for DOS/OS2/Win32, blank for Unix */
#ifndef __unix__
					strncat(cmd, dir = cfg.exec_dir, avail);
#endif
					break;

				case '#':   /* Node number (same as SBBSNNUM environment var) */
					snprintf(str, sizeof str, "%d", cfg.node_num);
					strncat(cmd, str, avail);
					break;
				case '*':
					snprintf(str, sizeof str, "%03d", cfg.node_num);
					strncat(cmd, str, avail);
					break;
				case '$':   /* Credits */
					strncat(cmd, _ui64toa(user_available_credits(&useron), str, 10), avail);
					break;
				case '%':   /* %% for percent sign */
					strncat(cmd, "%", avail);
					break;
				case '.':   /* .exe for DOS/OS2/Win32, blank for Unix */
#ifndef __unix__
					strncat(cmd, ".exe", avail);
#endif
					break;
				case '?':   /* Platform */
#ifdef __OS2__
					strcpy(str, "OS2");
#else
					strcpy(str, PLATFORM_DESC);
#endif
					strlwr(str);
					strncat(cmd, str, avail);
					break;
				case '^':   /* Architecture */
					strncat(cmd, ARCHITECTURE_DESC, avail);
					break;
				case '+':   /* Real name */
					strncat(cmd, quoted_cmdarg(useron.name, str, sizeof(str), sh_escape), avail);
					break;
				case '-':   /* Chat handle */
					strncat(cmd, quoted_cmdarg(useron.handle, str, sizeof(str), sh_escape), avail);
					break;
				case '<':	/* Terminal type */
					SAFECOPY(str, term_type());
					strlwr(str);
					strncat(cmd, str, avail);
					break;
				case '>':	/* Character set/encoding */
					SAFECOPY(str, term->charset_str());
					strlwr(str);
					strncat(cmd, str, avail);
					break;
				default:    /* unknown specification */
					if (IS_DIGIT(instr[i])) {
						snprintf(str, sizeof str, "%0*d", instr[i] & 0xf, useron.number);
						strncat(cmd, str, avail);
					}
					break;
			}
			j = strlen(cmd);
			if (dir != NULL && native && !IS_UPPERCASE(instr[i]) && needs_quotes(dir))
				quote_arg_needed = true;
		}
		else {
			if (instr[i] == ' ') {
				if (quote_arg_needed)
					j = quote_arg(cmd, arg_start, j, maxlen, escape_backslash);
				quote_arg_needed = false;
				arg_start = j + 1;
				if (j >= maxlen)
					break;
			}
			cmd[j++] = instr[i];
		}
	}
	if (quote_arg_needed)
		j = quote_arg(cmd, arg_start, j, maxlen, escape_backslash);
	cmd[j] = 0;
	if (i < len)
		lprintf(LOG_WARNING, "cmdstr() output truncated at %d chars: %s", maxlen, instr);

	return cmd;
}
