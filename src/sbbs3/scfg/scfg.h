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

#include <stdio.h>
#include <stdlib.h>
#include <limits.h> /* USHRT_MAX */

#include "scfgsave.h"
#include "scfglib.h"
#include "date_str.h"
#include "str_util.h"
#include "gen_defs.h"
#include "smblib.h"
#include "load_cfg.h"
#include "ini_file.h"
#include "uifc.h"
#include "nopen.h"

/**********/
/* Macros */
/**********/

#define SETHELP(where)  uifc.sethelp(where)

#define ARS_KEYWORDS_HELP \
		"`Keyword    Symbol Description`\n"                                           \
		"\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4"    \
		"\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4"    \
		"\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4"    \
		"\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\n"  \
		"`Logic:`\n"                                                                  \
		"AND        &      All requirements must be met (the default, optional)\n"    \
		"OR         |      Any one of the requirements may be met\n"                  \
		"NOT        !      Negation: not equal, or less than (e.g. NOT AGE 18)\n"     \
		"EQUAL      =      Exact equality required (also EQUALS or EQUAL TO)\n"       \
		"           ( )    Nested requirements (needed to mix AND with OR)\n"         \
		"\n"                                                                          \
		"`Value parameters` (met by the value or higher, unless EQUAL or NOT):\n"     \
		"LEVEL      $L     Security level (0-99), the default parameter\n"            \
		"FLAG       $F     Security flag (A-Z), optionally after flag set (1-4)\n"    \
		"EXEMPT     $X     Exemption flag (A-Z)\n"                                    \
		"REST       $Z     Restriction flag (A-Z)\n"                                  \
		"AGE        $A     Age (years since birth date, 0-255)\n"                     \
		"SEX        $S     Sex/gender (e.g. M, F)\n"                                  \
		"USER       $U     User number (1-xxxx) or name/alias (no spaces)\n"          \
		"CREDIT     $C     Available credits, in kilobytes\n"                         \
		"EXPIRE     $E     Days until account expiration (not met if none set)\n"     \
		"LASTON     $Y     Days since last logon\n"                                   \
		"LOGONS     $V     Total number of logons\n"                                  \
		"PCR        $P     Post/call ratio (percentage, 0-100)\n"                     \
		"UDR        $K     Upload/download byte ratio (percentage, 0-100)\n"          \
		"UDFR       $D     Upload/download file ratio (percentage, 0-100)\n"          \
		"ULS ULK ULM       Total files, kilobytes, or megabytes uploaded\n"           \
		"DLS DLK DLM       Total files, kilobytes, or megabytes downloaded\n"         \
		"DLT               Files downloaded today\n"                                  \
		"TLEFT      $R     Time left online (minutes, 0-255)\n"                       \
		"TUSED      $O     Time online this call (minutes, 0-255)\n"                  \
		"MAIN_CMDS         Main menu commands executed this call\n"                   \
		"FILE_CMDS         File menu commands executed this call\n"                   \
		"SHELL             Command shell (internal code, wildcards allowed)\n"        \
		"LANG              Language (blank for the default language)\n"               \
		"PROP              User property is true (key or [section]key)\n"             \
		"TIME       $T     Time of day (HH:MM, 00:00-23:59)\n"                        \
		"DAY        $W     Day of week (Sun, Mon, Tue, etc. or 0-6)\n"                \
		"NODE       $N     Node number\n"                                             \
		"BPS        $B     Connection rate (bits per second)\n"                       \
		"PROT              Connection protocol (e.g. Telnet, SSH, RLogin)\n"          \
		"HOST              Client hostname (wildcards allowed)\n"                     \
		"IP                Client IP address (wildcards allowed)\n"                   \
		"TERM              Terminal type (wildcards allowed)\n"                       \
		"COLS              Terminal columns (e.g. 80)\n"                              \
		"ROWS              Terminal rows (e.g. 24)\n"                                 \
		"CTERM             CTerm version, major * 1000 + minor (e.g. 1332)\n"         \
		"GROUP      $M     Current message group (number)\n"                          \
		"SUB        $H     Current message sub-board (internal code or number)\n"     \
		"LIB        $I     Current file library (number)\n"                           \
		"DIR        $J     Current file directory (internal code or number)\n"        \
		"RANDOM     $Q     Random chance: RANDOM N is met 1 time in N+1\n"            \
		"\n"                                                                          \
		"`Boolean parameters` (no value):\n"                                          \
		"SYSOP             Sysop (level 90+ or temporary sysop)\n"                    \
		"GUEST             Guest (G restriction) or not logged-in\n"                  \
		"SUBOP             Operator of the current sub-board, or a sysop\n"           \
		"DIROP             Operator of the current file directory, or a sysop\n"      \
		"QNODE             QWK network node (Q restriction)\n"                        \
		"EXPERT            Expert menu mode\n"                                        \
		"QUIET             Quiet mode\n"                                              \
		"LOCAL      $G     Local logon (no remote user)\n"                            \
		"ANSI       $[     ANSI terminal\n"                                           \
		"COLOR             Terminal color is enabled\n"                               \
		"RIP        $*     RIPscrip terminal\n"                                       \
		"SOUND             Terminal plays sounds and the user allows them\n"          \
		"MOUSE             Terminal supports mouse hot-spots\n"                       \
		"SIXEL             Terminal supports Sixel graphics\n"                        \
		"JXL               Terminal displays JPEG XL images\n"                        \
		"MIDI              Terminal plays MIDI files and the user allows sounds\n"    \
		"DUMB              Terminal can't move the cursor (no ANSI or PETSCII)\n"     \
		"ACTIVE INACTIVE DELETED     User account status\n"                           \
		"PETSCII ASCII CP437 UTF8    Terminal character set\n"                        \
		"DOS OS2 WIN32 UNIX LINUX    Operating system the BBS is running on\n"        \
		"\n"                                                                          \
		"Full syntax and examples: `https://wiki.synchro.net/access:requirements`\n"

#define SCFG_CMDLINE_PREFIX_HELP "\n"                                                                               \
		"Command lines may begin with a special `prefix` character to indicate:\n"          \
		"\n"                                                                                \
		"  `*`   Program is either a JavaScript (`.js`) or Baja (`.bin`) module\n"          \
		"  `?`   Program is a JavaScript (`.js`) module\n"

#define SCFG_CMDLINE_SPEC_HELP  "\n"                                                                                \
		"The following is a list of commonly-used command line specifiers:\n"               \
		"\n"                                                                                \
		"  `%f`  The path/filename of the file to act upon or door/game `drop file`\n"      \
		"  `%s`  File specification (e.g. `*.txt`) or the current `Startup Directory`\n"    \
		"  `%.`  Executable file extension (`.exe`, or blank for Unix systems)\n"           \
		"  `%!`  The Synchronet `exec directory` (use `%@` for non-Unix only)\n"            \
		"  `%g`  The Synchronet `temp directory`\n"                                         \
		"  `%j`  The Synchronet `data directory`\n"                                         \
		"  `%k`  The Synchronet `ctrl directory`\n"                                         \
		"  `%z`  The Synchronet `text directory`\n"                                         \
		"  `%n`  The current `node directory`\n"                                            \
		"  `%#`  The current `node number`\n"                                               \
		"  `%a`  The current `user's alias`\n"                                              \
		"  `%1`  The current `user's number` (use `%2`, `%3`, etc. for 0-padded values)\n"  \
		"  `%h`  The current TCP/IP `socket` descriptor (handle) value\n"                   \
		"  `%p`  The current connection type (protocol, e.g. `telnet`, `rlogin`, etc.)\n"   \
		"  `%r`  The current user's terminal height (`rows`)\n"                             \
		"  `%w`  The current user's terminal width (`columns`)\n"                           \
		"\n"                                                                                \
		"`%f`, `%a` and `%o` are double-quoted when the value contains a space or\n"        \
		"shell character; `%s` and the upper-case forms (`%F`, `%A`) are not.\n"           \
		"\n"                                                                                \
		"For a complete list of the supported command-line specifiers, see:\n"              \
		"`http://wiki.synchro.net/config:cmdline`\n"

#define strInvalidCode          "Invalid Internal Code Rejected!"
#define strInvalidCodePrefix    "Invalid Internal Code Prefix Rejected!"
#define strDuplicateCode        "Duplicate Internal Code Rejected!"
#define strDuplicateCodePrefix  "Duplicate Internal Code Prefix Rejected!"

/*************/
/* Constants */
/*************/

#define SUB_HDRMOD  (1U << 31)        /* Modified sub-board header info */

#define MAX_UNIQUE_CODE_ATTEMPTS (36 * 36 * 36)

enum import_list_type {
	IMPORT_LIST_TYPE_QWK_CONTROL_DAT,
	IMPORT_LIST_TYPE_GENERIC_AREAS_BBS,
	IMPORT_LIST_TYPE_SBBSECHO_AREAS_BBS,
	IMPORT_LIST_TYPE_SUBS_INI,
	IMPORT_LIST_TYPE_SUBS_TXT,
	IMPORT_LIST_TYPE_BACKBONE_NA,
	IMPORT_LIST_TYPE_BAD_AREAS,
	IMPORT_LIST_TYPE_ECHOSTATS,
	IMPORT_LIST_TYPE_NEWSGROUPS
};

/************/
/* Typedefs */
/************/

/********************/
/* Global Variables */
/********************/
extern scfg_t      cfg;
extern uifcapi_t   uifc;
extern char        item;
extern char **     opt;
extern char        tmp[MAX_PATH + 1];
extern char        error[256];
extern const char *nulstr;
extern char *      invalid_code, *num_flags;
extern bool        new_install;
extern char*       area_sort_desc[AREA_SORT_TYPES + 1];

/***********************/
/* Function Prototypes */
/***********************/

void bail(int code);
void errormsg(int line, const char* function, const char *source, const char* action, const char *object, ulong access);
void clearptrs(int subnum);
int  save_changes(int mode);
int  opt_width(char** opt, int min_width);
void node_menu(void);
void node_cfg(void);
void results(int i);
void sys_cfg(void);
void net_cfg(void);
void msgs_cfg(void);
void msg_opts(void);
void sub_cfg(int grpnum);
void xfer_cfg(void);
void xfer_opts(void);
void libs_cfg(void);
void dir_cfg(int libnum);
void xprogs_cfg(void);
void fevents_cfg(void);
void tevents_cfg(void);
void xtrn_cfg(int section);
void swap_cfg(void);
void xtrnsec_cfg(void);
int  natvpgm_cfg(void);
void page_cfg(void);
void xedit_cfg(void);
void txt_cfg(void);
void shell_cfg(void);
void guru_cfg(void);
void actsets_cfg(void);
void chan_cfg(void);
void server_cfg(void);
bool edit_str_list(const char* title, const char* item_prompt, const char* help
                   , str_list_t* list, bool (*validator)(const char* item));
void wizard_msg(int page, int total, const char* text);
int edit_sys_name(int page, int total);
int edit_sys_id(int page, int total);
int edit_sys_location(int page, int total);
int edit_sys_operator(int page, int total);
int edit_sys_password(int page, int total);
int edit_sys_inetaddr(int page, int total);
int edit_sys_timezone(int page, int total);
int edit_sys_timefmt(int page, int total);
int edit_sys_datefmt(int page, int total);
int edit_sys_date_verbal(int page, int total);
int edit_sys_newuser_policy(int page, int total);
int edit_sys_alias_policy(int page, int total);
int edit_sys_delmsg_policy(int page, int total);
int edit_sys_newuser_fback_policy(int page, int total);
bool edit_fixed_event(const char* name, char* cmd, uint32_t* misc, char* ars, bool term_ctrl, const char* help);
bool code_ok(char *str);
int  bits(long l);
void getar(const char *desc, char *ar, const char* helpbuf);
void* new_item(void* list, size_t size, int index, int* total);
bool new_sub(int new_subnum, int group_num, sub_t* pasted_sub, long misc);
void sub_networked_defaults(sub_t*, uint32_t net);
bool new_qhub_sub(qhub_t*, int qsubnum, sub_t*, unsigned confnum);
void remove_sub(scfg_t*, int subnum, bool cut);
void sort_subs(int grpnum);
void sort_dirs(int libnum);
int subs_in_group(int grpnum);
char random_code_char(void);
void fevent_cfg(const char* name, fevent_t* event, const char* help);
const char* io_method(uint32_t mode);
void choose_io_method(uint32_t* misc);
int  toggle_flag(const char* title, uint* misc, uint flag, bool invert, const char* help);
void toggle_xattr_support(const char* title, uint32_t* val, int shift);
bool load_main_cfg(scfg_t*, char*, size_t);
bool load_node_cfg(scfg_t*, char*, size_t);
bool load_msgs_cfg(scfg_t*, char*, size_t);
bool load_file_cfg(scfg_t*, char*, size_t);
bool load_chat_cfg(scfg_t*, char*, size_t);
bool load_xtrn_cfg(scfg_t*, char*, size_t);
bool save_main_cfg(scfg_t*);
bool save_node_cfg(scfg_t*);
bool save_msgs_cfg(scfg_t*);
bool save_file_cfg(scfg_t*);
bool save_chat_cfg(scfg_t*);
bool save_xtrn_cfg(scfg_t*);

long import_msg_areas(enum import_list_type, FILE*, int grpnum, int min_confnum, int max_confnum
                      , qhub_t*, const char* pkt_orig, faddr_t* faddr, uint32_t misc, long* added);

/* Prepare a string to be used as an internal code; Note: use the return value, Luke */
char* prep_code(char *str, const char* prefix);

/* scfgnet.h */
faddr_t atofaddr(char *str);
