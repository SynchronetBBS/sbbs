/* Synchronet configuration library routines */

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

#include "scfglib.h"
#include "load_cfg.h"
#include "nopen.h"
#include "password_change_io.h"
#include "ars_defs.h"
#include "findstr.h"
#include "ini_file.h"
#include "dirwrap.h"     // MKDIR
#include "sockwrap.h"    // IPPORT_MQTT
#include "str_util.h"

const char* scfg_addr_list_separator = ",";

static char* birthdate_precision_names[] = { "full", "month", "year", NULL };

/****************************************************************************/
/* The name of a birthdate precision (BIRTHDATE_*), as used in main.ini		*/
/* and JavaScript														*/
/****************************************************************************/
const char* birthdate_precision_name(int precision)
{
	if (precision < BIRTHDATE_FULL || precision > BIRTHDATE_YEAR_ONLY)
		return NULL;
	return birthdate_precision_names[precision];
}

/****************************************************************************/
/* Returns the BIRTHDATE_* value for a precision name, or -1 if unknown		*/
/****************************************************************************/
int birthdate_precision_from_name(const char* name)
{
	for (int i = BIRTHDATE_FULL; i <= BIRTHDATE_YEAR_ONLY; i++) {
		if (stricmp(name, birthdate_precision_names[i]) == 0)
			return i;
	}
	return -1;
}

bool allocerr(char* error, size_t maxerrlen, const char* fname, const char *item, size_t size)
{
	snprintf(error, maxerrlen, "%s: allocating %u bytes of memory for %s"
	              , fname, (uint)size, item);
	return false;
}

/****************************************************************************/
/* Reads in node .ini and initializes the associated variables				*/
/****************************************************************************/
bool read_node_cfg(scfg_t* cfg, char* error, size_t maxerrlen)
{
	char        errstr[256];
	FILE*       fp;
	str_list_t  ini;
	bool        result = false;

	const char* fname = "node.ini";
	SAFEPRINTF2(cfg->filename, "%s%s", cfg->node_dir, fname);
	if ((fp = fnopen(NULL, cfg->filename, O_RDONLY)) == NULL) {
		snprintf(error, maxerrlen, "ERROR %d (%s) opening %s", errno, safe_strerror(errno, errstr, sizeof(errstr)), cfg->filename);
		return false;
	}
	ini = iniReadFile(fp);
	fclose(fp);

	if (ini == NULL) {
		snprintf(error, maxerrlen, "Read no contents from %s", cfg->filename);
		result = false;
	} else
		result = true;

	INI_GET_STR(cfg->node_phone, ini, ROOT_SECTION, "phone", "");
	INI_GET_STR(cfg->node_daily_cmd, ini, ROOT_SECTION, "daily", "");
	cfg->node_daily_misc = iniGetUInteger(ini, ROOT_SECTION, "daily_settings", 0);
	INI_GET_STR(cfg->temp_dir, ini, ROOT_SECTION, "temp_dir", "temp");
	INI_GET_STR(cfg->node_arstr, ini, ROOT_SECTION, "ars", "");
	arstr(NULL, cfg->node_arstr, cfg, cfg->node_ar);

	cfg->node_misc = iniGetUInteger(ini, ROOT_SECTION, "settings", 0);

	iniFreeStringList(ini);

	return result;
}

/****************************************************************************/
/* The Text Directory from node 1's node.ini, for a main.ini without one	*/
/****************************************************************************/
static void read_legacy_text_dir(scfg_t* cfg)
{
	char       path[MAX_PATH + 1];
	FILE*      fp;
	str_list_t ini = NULL;

	if (cfg->sys_nodes > 0) {
		SAFECOPY(path, cfg->node_path[0]);
		prep_dir(cfg->ctrl_dir, path, sizeof path);
		SAFECAT(path, "node.ini");
		if ((fp = fnopen(NULL, path, O_RDONLY)) != NULL) {
			ini = iniReadFile(fp);
			fclose(fp);
		}
	}
	INI_GET_STR(cfg->text_dir, ini, ROOT_SECTION, "text_dir", "../text/");
	iniFreeStringList(ini);
}

/* What happens when no loadable module is run for an operation */
enum loadmod_class {
	LOADMOD_REQUIRED,   /* The BBS can't work without one: a blank value means the default module */
	LOADMOD_OPTIONAL,   /* Nothing built in: a blank value means none (nothing is run) */
	LOADMOD_BUILTIN     /* Replaces built-in code, used for a blank value or a missing module file */
};

/* The loadable modules: their main.ini [module] keys, names (in log messages),
   default command lines (used when the key is missing) and classes */
static const struct loadable_module_def {
	const char* key;
	const char* name;
	const char* default_cmd;
	size_t offset;
	enum loadmod_class mod_class;
} loadable_module_defs[] = {
	{ "logon",           "logon",                           "logon",            offsetof(scfg_t, logon_mod), LOADMOD_REQUIRED },
	{ "logoff",          "logoff",                          "",                 offsetof(scfg_t, logoff_mod), LOADMOD_OPTIONAL },
	{ "newuser_prompts", "new user prompts",                "newuser_prompts",  offsetof(scfg_t, newuser_prompts_mod), LOADMOD_REQUIRED },
	{ "newuser_info",    "new user info",                   "newuser_info",     offsetof(scfg_t, newuser_info_mod), LOADMOD_OPTIONAL },
	{ "setpassword",     "set password",                    "setpassword",      offsetof(scfg_t, setpassword_mod), LOADMOD_BUILTIN },
	{ "newuser",         "new user",                        "newuser",          offsetof(scfg_t, newuser_mod), LOADMOD_OPTIONAL },
	{ "usercfg",         "user configuration",              "user_settings",    offsetof(scfg_t, usercfg_mod), LOADMOD_REQUIRED },
	{ "login",           "login",                           "login",            offsetof(scfg_t, login_mod), LOADMOD_REQUIRED },
	{ "logout",          "logout",                          "",                 offsetof(scfg_t, logout_mod), LOADMOD_OPTIONAL },
	{ "sync",            "sync",                            "",                 offsetof(scfg_t, sync_mod), LOADMOD_OPTIONAL },
	{ "expire",          "expired user",                    "",                 offsetof(scfg_t, expire_mod), LOADMOD_OPTIONAL },
	{ "emailsec",        "email section",                   "email_sec",        offsetof(scfg_t, emailsec_mod), LOADMOD_REQUIRED },
	{ "readmail",        "read mail",                       "",                 offsetof(scfg_t, readmail_mod), LOADMOD_BUILTIN },
	{ "scanposts",       "scan messages",                   "",                 offsetof(scfg_t, scanposts_mod), LOADMOD_BUILTIN },
	{ "scansubs",        "scan sub-boards",                 "",                 offsetof(scfg_t, scansubs_mod), LOADMOD_BUILTIN },
	{ "scancfg",         "scan configuration",              "",                 offsetof(scfg_t, scancfg_mod), LOADMOD_BUILTIN },
	{ "listmsgs",        "list messages",                   "",                 offsetof(scfg_t, listmsgs_mod), LOADMOD_BUILTIN },
	{ "textsec",         "text section",                    "text_sec",         offsetof(scfg_t, textsec_mod), LOADMOD_OPTIONAL },
	{ "chatsec",         "chat section",                    "chat_sec",         offsetof(scfg_t, chatsec_mod), LOADMOD_OPTIONAL },
	{ "automsg",         "auto message",                    "automsg",          offsetof(scfg_t, automsg_mod), LOADMOD_OPTIONAL },
	{ "feedback",        "send feedback",                   "",                 offsetof(scfg_t, feedback_mod), LOADMOD_OPTIONAL },
	{ "xtrnsec",         "external program section",        "xtrn_sec",         offsetof(scfg_t, xtrnsec_mod), LOADMOD_OPTIONAL },
	{ "nodelist",        "list nodes",                      "nodelist",         offsetof(scfg_t, nodelist_mod), LOADMOD_BUILTIN },
	{ "userlist",        "user list",                       "",                 offsetof(scfg_t, userlist_mod), LOADMOD_BUILTIN },
	{ "whosonline",      "who's online",                    "nodelist -active", offsetof(scfg_t, whosonline_mod), LOADMOD_BUILTIN },
	{ "privatemsg",      "private message",                 "privatemsg",       offsetof(scfg_t, privatemsg_mod), LOADMOD_BUILTIN },
	{ "showimsgs",       "show telegrams",                  "",                 offsetof(scfg_t, showimsgs_mod), LOADMOD_BUILTIN },
	{ "shownodemsgs",    "show node messages",              "",                 offsetof(scfg_t, shownodemsgs_mod), LOADMOD_BUILTIN },
	// The built-in List Logons shows data/logon.lst: when that file is retired, so is
	// the built-in, and this module becomes LOADMOD_OPTIONAL
	{ "logonlist",       "list logons",                     "logonlist",        offsetof(scfg_t, logonlist_mod), LOADMOD_BUILTIN },
	{ "prextrn",         "pre external program execution",  "prextrn",          offsetof(scfg_t, prextrn_mod), LOADMOD_OPTIONAL },
	{ "postxtrn",        "post external program execution", "postxtrn",         offsetof(scfg_t, postxtrn_mod), LOADMOD_OPTIONAL },
	{ "scandirs",        "scan directories",                "",                 offsetof(scfg_t, scandirs_mod), LOADMOD_BUILTIN },
	{ "listfiles",       "list files",                      "",                 offsetof(scfg_t, listfiles_mod), LOADMOD_BUILTIN },
	{ "fileinfo",        "view file info",                  "",                 offsetof(scfg_t, fileinfo_mod), LOADMOD_BUILTIN },
	{ "extfileinfo",     "extended file info",              "",                 offsetof(scfg_t, extfileinfo_mod), LOADMOD_BUILTIN },
	{ "batxfer",         "batch transfer",                  "batchxfer",        offsetof(scfg_t, batxfer_mod), LOADMOD_OPTIONAL },
	{ "qwksec",          "QWK section",                     "qwk_sec",          offsetof(scfg_t, qwksec_mod), LOADMOD_OPTIONAL },
	{ "tempxfer",        "temp transfer",                   "tempxfer",         offsetof(scfg_t, tempxfer_mod), LOADMOD_OPTIONAL },
	{ "uselect",         "select item",                     "",                 offsetof(scfg_t, uselect_mod), LOADMOD_BUILTIN },
	{ "ballot",          "cast ballot",                     "",                 offsetof(scfg_t, ballot_mod), LOADMOD_BUILTIN },
	{ "confirm",         "confirm prompt",                  "",                 offsetof(scfg_t, confirm_mod), LOADMOD_BUILTIN },
	{ "deny",            "deny prompt",                     "",                 offsetof(scfg_t, deny_mod), LOADMOD_BUILTIN },
	{ "msgavatar",       "message avatar",                  "showmsgavatar",    offsetof(scfg_t, msgavatar_mod), LOADMOD_OPTIONAL },
	{ "fileavatar",      "file avatar",                     "showfileavatar",   offsetof(scfg_t, fileavatar_mod), LOADMOD_OPTIONAL },
	{ NULL, NULL, NULL, 0 }
};

/****************************************************************************/
/****************************************************************************/
static struct loadable_module read_loadable_mod(scfg_t* cfg, str_list_t ini, const char* name, const char* default_cmd
                                                , enum loadmod_class mod_class)
{
	struct loadable_module mod = {};
	uint count = 0;
	char* cmd;
	char cmd_key[INI_MAX_VALUE_LEN];
	char ars_key[INI_MAX_VALUE_LEN];
	char value[INI_MAX_VALUE_LEN];

	// A missing key means the default module. A blank one means none (the
	// built-in code, or nothing), unless the operation requires a module.
	if (mod_class != LOADMOD_REQUIRED && iniKeyExists(ini, NULL, name))
		default_cmd = "";
	mod.cmd = strListInit();
	mod.ars = strListInit();
	while(1) {
		if (count < 1) {
			SAFECOPY(cmd_key, name);
			snprintf(ars_key, sizeof ars_key, "%s.ars", name);
		} else {
			snprintf(cmd_key, sizeof cmd_key, "%s.%u", name, count);
			snprintf(ars_key, sizeof ars_key, "%s.%u.ars", name, count);
			default_cmd = NULL;
		}
		if ((cmd = iniGetString(ini, NULL, cmd_key, default_cmd, value)) == NULL)
			break;
		++count;
		if (*cmd == '\0')   // none
			continue;
		strListPush(&mod.cmd, cmd);
		strListPush(&mod.ars, iniGetString(ini, NULL, ars_key, "", value));
	}
	return mod;
}

/****************************************************************************/
/* The loadable module with main.ini [module] key 'key', or NULL if none		*/
/****************************************************************************/
struct loadable_module* get_loadable_module(scfg_t* cfg, const char* key)
{
	const struct loadable_module_def* def;

	for (def = loadable_module_defs; def->key != NULL; ++def) {
		if (stricmp(def->key, key) == 0)
			return (struct loadable_module*)((char*)cfg + def->offset);
	}
	return NULL;
}

/****************************************************************************/
/* The main.ini [module] key of loadable module 'mod' (one of cfg's)		*/
/****************************************************************************/
const char* loadable_module_key(scfg_t* cfg, const struct loadable_module* mod)
{
	const struct loadable_module_def* def;

	for (def = loadable_module_defs; def->key != NULL; ++def) {
		if ((const char*)mod == (const char*)cfg + def->offset)
			return def->key;
	}
	return NULL;
}

/****************************************************************************/
/* Whether loadable module 'mod' (one of cfg's) replaces built-in code		*/
/****************************************************************************/
bool loadable_module_replaces_builtin(scfg_t* cfg, const struct loadable_module* mod)
{
	const struct loadable_module_def* def;

	for (def = loadable_module_defs; def->key != NULL; ++def) {
		if ((const char*)mod == (const char*)cfg + def->offset)
			return def->mod_class == LOADMOD_BUILTIN;
	}
	return false;
}

/****************************************************************************/
/* The name of loadable module 'mod' (one of cfg's), for log messages		*/
/****************************************************************************/
const char* loadable_module_name(scfg_t* cfg, const struct loadable_module* mod)
{
	const struct loadable_module_def* def;

	for (def = loadable_module_defs; def->key != NULL; ++def) {
		if ((const char*)mod == (const char*)cfg + def->offset)
			return def->name;
	}
	return "unknown";
}

/****************************************************************************/
/****************************************************************************/
static fevent_t read_fixed_event(scfg_t* cfg, str_list_t ini, const char* name)
{
	fevent_t event = {};
	uint count = 0;
	char* cmd;
	char section[INI_MAX_VALUE_LEN];
	char value[INI_MAX_VALUE_LEN];

	while(1) {
		if (count < 1)
			snprintf(section, sizeof section, "%s_event", name);
		else
			snprintf(section, sizeof section, "%s_event.%u", name, count);
		if ((cmd = iniGetString(ini, section, "cmd", NULL, value)) == NULL)
			break;
		/* Every command must have a misc element, so allocate that first */
		uint32_t* misc = realloc(event.misc, (count + 1) * sizeof (*event.misc));
		if (misc == NULL)
			break;
		event.misc = misc;
		strListPush(&event.cmd, cmd);
		event.misc[count] = iniGetUInteger(ini, section, "settings", 0);
		strListPush(&event.ars, iniGetString(ini, section, "ars", "", value));
		++count;
	}
	return event;
}

/****************************************************************************/
/* Reads in main.ini and initializes the associated variables				*/
/****************************************************************************/
int lprintf(int level, const char *fmt, ...);   /* log output */

/****************************************************************************/
/* Copies an .ini string value into a fixed-size config field, as SAFECOPY	*/
/* does, but logs a warning when the value had to be truncated: a value can	*/
/* reach the file by many paths (SCFG, scripts, hand editing), and SCFG's	*/
/* own input limit is not the only one in play.								*/
/****************************************************************************/
char* scfg_strcpy(char* dst, size_t dstlen, const char* src, const char* key)
{
	size_t len = strlen(src);

	if (len >= dstlen)
		lprintf(LOG_WARNING, "!Config value '%s' truncated from %lu to %lu chars: %s"
		        , key, (ulong)len, (ulong)(dstlen - 1), src);
	strncpy(dst, src, dstlen);
	dst[dstlen - 1] = '\0';
	return dst;
}

/****************************************************************************/
/* Reads an .ini string value (as iniGetString() does) into a fixed-size	*/
/* config field, logging a warning when the value had to be truncated		*/
/****************************************************************************/
char* scfg_ini_get_str(char* dst, size_t dstlen, str_list_t list, const char* section, const char* key, const char* dflt)
{
	char value[INI_MAX_VALUE_LEN];

	return scfg_strcpy(dst, dstlen, iniGetString(list, section, key, dflt, value), key);
}

bool read_main_cfg(scfg_t* cfg, char* error, size_t maxerrlen)
{
	bool        result = false;
	char        errstr[256];
	FILE*       fp;
	str_list_t  ini = NULL;
	char        value[INI_MAX_VALUE_LEN];
	str_list_t  section;
	const struct loadable_module_def* def;

	if (cfg->size != sizeof(scfg_t)) {
		safe_snprintf(error, maxerrlen, "cfg->size (%" PRIu32 ") != sizeof(scfg_t) (%" XP_PRIsize_t "d)"
		              , cfg->size, sizeof(scfg_t));
		return false;
	}

	const char* fname = "main.ini";
	SAFEPRINTF2(cfg->filename, "%s%s", cfg->ctrl_dir, fname);
	if ((fp = open_main_after_password_change(cfg->filename, cfg->ctrl_dir)) == NULL) {
		snprintf(error, maxerrlen, "ERROR %d (%s) opening %s", errno, safe_strerror(errno, errstr, sizeof(errstr)), cfg->filename);
	} else {
		ini = iniReadFile(fp);
		fclose(fp);
		if (ini == NULL) {
			snprintf(error, maxerrlen, "No contents read from %s", cfg->filename);
			result = false;
		} else
			result = true;
	}

	INI_GET_STR(cfg->sys_name, ini, ROOT_SECTION, "name", "");
	INI_GET_STR(cfg->sys_op, ini, ROOT_SECTION, "operator", "");
	INI_GET_STR(cfg->sys_pass, ini, ROOT_SECTION, "password", "");
	cfg->sys_pass_timeout = iniGetUInt32(ini, ROOT_SECTION, "password_timeout", 15 /* minutes */);
	INI_GET_STR(cfg->sys_id, ini, ROOT_SECTION, "qwk_id", "");
	INI_GET_STR(cfg->sys_guru, ini, ROOT_SECTION, "guru", "");
	INI_GET_STR(cfg->sys_location, ini, ROOT_SECTION, "location", "");
	INI_GET_STR(cfg->sys_phonefmt, ini, ROOT_SECTION, "phonefmt", "");
	INI_GET_STR(cfg->sys_chat_arstr, ini, ROOT_SECTION, "chat_ars", "");
	arstr(NULL, cfg->sys_chat_arstr, cfg, cfg->sys_chat_ar);

	cfg->sys_timezone = iniGetInt16(ini, ROOT_SECTION, "timezone", 0);
	cfg->sys_misc = iniGetUInteger(ini, ROOT_SECTION, "settings", 0);
	cfg->sys_date_fmt = iniGetInteger(ini, ROOT_SECTION, "date_fmt", cfg->sys_misc & SM_EURODATE ? DDMMYY : MMDDYY);
	cfg->sys_date_sep = *iniGetString(ini, NULL, "date_sep", "/", value);
	cfg->sys_vdate_sep = *iniGetString(ini, NULL, "vdate_sep", "'", value);
	cfg->sys_date_verbal = iniGetBool(ini, NULL, "date_verbal", false);
	cfg->sys_login = iniGetUInteger(ini, ROOT_SECTION, "login", 0);
	cfg->sys_pwdays = iniGetInteger(ini, ROOT_SECTION, "pwdays", 0);
	cfg->sys_deldays = iniGetInteger(ini, ROOT_SECTION, "deldays", 0);
	cfg->sys_exp_warn = iniGetInteger(ini, ROOT_SECTION, "exp_warn", 0);
	cfg->sys_autodel = iniGetInteger(ini, ROOT_SECTION, "autodel", 0);
	cfg->cdt_min_value =  iniGetUInt16(ini, ROOT_SECTION, "cdt_min_value", 0);
	cfg->max_minutes = iniGetInteger(ini, ROOT_SECTION, "max_minutes", 0);
	cfg->cdt_per_dollar = (uint32_t)iniGetBytes(ini, ROOT_SECTION, "cdt_per_dollar", 1, 0);
	cfg->max_sound_file_size = (uint32_t)iniGetBytes(ini, ROOT_SECTION, "max_sound_file_size", 1, 256 * 1024);
	cfg->max_cache_file_size = (uint32_t)iniGetBytes(ini, ROOT_SECTION, "max_cache_file_size", 1, 4 * 1024 * 1024);
	cfg->guest_msgscan_init = iniGetInteger(ini, ROOT_SECTION, "guest_msgscan_init", 0);
	cfg->hq_password = iniGetBool(ini, ROOT_SECTION, "hq_password", false);
	cfg->min_pwlen = iniGetInteger(ini, ROOT_SECTION, "min_password_length", 0);
	if (cfg->min_pwlen < MIN_PASS_LEN)
		cfg->min_pwlen = MIN_PASS_LEN;
	if (cfg->min_pwlen > LEN_PASS)
		cfg->min_pwlen = LEN_PASS;
	cfg->max_log_size = iniGetBytes(ini, ROOT_SECTION, "max_log_size", 1, 0);
	cfg->max_logs_kept = iniGetUInt16(ini, ROOT_SECTION, "max_logs_kept", 0);
	cfg->timestamp_rotated_logs = iniGetBool(ini, ROOT_SECTION, "timestamp_rotated_logs", false);
	cfg->ctrlkey_passthru = iniGetInteger(ini, ROOT_SECTION, "ctrlkey_passthru", 0);
	cfg->max_getkey_inactivity = (uint)iniGetDuration(ini, ROOT_SECTION, "max_getkey_inactivity", 300);
	cfg->inactivity_warn = (uchar)iniGetUInteger(ini, ROOT_SECTION, "inactivity_warn", 75);
	cfg->animation = iniGetBool(ini, ROOT_SECTION, "animation"
	                            , iniGetBool(ini, ROOT_SECTION, "spinning_pause_prompt", true));
	cfg->lightbar_sounds = iniGetBool(ini, ROOT_SECTION, "lightbar_sounds", false);
	cfg->create_self_signed_cert = iniGetBool(ini, ROOT_SECTION, "create_self_signed_cert", true);

	cfg->user_backup_level = iniGetUInteger(ini, ROOT_SECTION, "user_backup_level", 5);
	cfg->mail_backup_level = iniGetUInteger(ini, ROOT_SECTION, "mail_backup_level", 5);
	cfg->config_backup_level = iniGetUInteger(ini, ROOT_SECTION, "config_backup_level", 5);
	cfg->new_install = iniGetBool(ini, ROOT_SECTION, "new_install", true);
	cfg->valuser = iniGetUInteger(ini, ROOT_SECTION, "valuser", 0);
	cfg->erruser = iniGetUInteger(ini, ROOT_SECTION, "erruser", 0);
	cfg->errlevel = (uchar)iniGetUInteger(ini, ROOT_SECTION, "errlevel", LOG_CRIT);
	cfg->stats_interval = iniGetUInteger(ini, ROOT_SECTION, "stats_interval", 5);
	cfg->cache_filter_files = iniGetUInteger(ini, ROOT_SECTION, "cache_filter_files", 5);
	cfg->totals_interval = iniGetUInteger(ini, ROOT_SECTION, "totals_interval", 600);

	// fixed events
	cfg->sys_newuser = read_fixed_event(cfg, ini, "newuser");
	cfg->sys_logon = read_fixed_event(cfg, ini, "logon");
	cfg->sys_logoff = read_fixed_event(cfg, ini, "logoff");
	cfg->sys_logout = read_fixed_event(cfg, ini, "logout");
	cfg->sys_daily = read_fixed_event(cfg, ini, "daily");
	cfg->sys_monthly = read_fixed_event(cfg, ini, "monthly");
	cfg->sys_weekly = read_fixed_event(cfg, ini, "weekly");

	named_str_list_t** sections = iniParseSections(ini);

	section = iniGetParsedSection(sections, "node_dir", /* cut: */ true);

	str_list_t         node_dirs = iniGetKeyList(section, NULL);
	cfg->sys_nodes = (uint16_t)strListCount(node_dirs);
	for (size_t i = 0; i < cfg->sys_nodes; i++) {
		INI_GET_STR(cfg->node_path[i], section, NULL, node_dirs[i], "");
#if defined(__unix__)
		strlwr(cfg->node_path[i]);
#endif
	}
	iniFreeStringList(node_dirs);

	cfg->sys_lastnode = iniGetInteger(ini, ROOT_SECTION, "lastnode", cfg->sys_nodes);

	section = iniGetParsedSection(sections, "dir", /* cut: */ true);
	INI_GET_STR(cfg->data_dir, section, NULL, "data", "../data/");
	INI_GET_STR(cfg->exec_dir, section, NULL, "exec", "../exec/");
	INI_GET_STR(cfg->mods_dir, section, NULL, "mods", "../mods/");
	INI_GET_STR(cfg->logs_dir, section, NULL, "logs", cfg->data_dir);
	INI_GET_STR(cfg->logs_archive_dir, section, NULL, "logs_archive", "");
	if (iniKeyExists(section, NULL, "text"))
		INI_GET_STR(cfg->text_dir, section, NULL, "text", "../text/");
	else    /* configured per node before v3.22: use node 1's */
		read_legacy_text_dir(cfg);

	/*********************/
	/* New User Settings */
	/*********************/
	section = iniGetParsedSection(sections, "newuser", /* cut: */ true);
	cfg->uq = iniGetUInteger(section, NULL, "questions", DEFAULT_NEWUSER_QS);
	cfg->uq_optional = iniGetUInteger(section, NULL, "questions_optional", 0) & UQ_OPTIONAL_QS;
	cfg->birthdate_precision = iniGetEnum(section, NULL, "birthdate_precision", birthdate_precision_names, BIRTHDATE_FULL);
	if (cfg->birthdate_precision > BIRTHDATE_YEAR_ONLY)
		cfg->birthdate_precision = BIRTHDATE_FULL;

	INI_GET_STR(cfg->new_genders, section, NULL, "gender_options", "MFX");
	INI_GET_STR(cfg->new_pass, section, NULL, "password", "");
	INI_GET_STR(cfg->new_magic, section, NULL, "magic_word", "");
	INI_GET_STR(cfg->new_sif, section, NULL, "sif", "");
	INI_GET_STR(cfg->new_sof, section, NULL, "sof", cfg->new_sif);
	cfg->new_prot = *iniGetString(section, NULL, "download_protocol", " ", value);
	char new_shell[LEN_CODE + 1];
	INI_GET_STR(new_shell, section, NULL, "command_shell", "default");
	INI_GET_STR(cfg->new_xedit, section, NULL, "editor", "");

	cfg->new_level = iniGetInteger(section, NULL, "level", 50);
	cfg->new_flags1 = iniGetUInt32(section, NULL, "flags1", 0);
	cfg->new_flags2 = iniGetUInt32(section, NULL, "flags2", 0);
	cfg->new_flags3 = iniGetUInt32(section, NULL, "flags3", 0);
	cfg->new_flags4 = iniGetUInt32(section, NULL, "flags4", 0);
	cfg->new_exempt = iniGetUInt32(section, NULL, "exemptions", 0);
	cfg->new_rest = iniGetUInt32(section, NULL, "restrictions", 0);
	cfg->new_cdt = (uint32_t)iniGetBytes(section, NULL, "credits", 1, 0);
	cfg->new_min = iniGetUInteger(section, NULL, "minutes", 0);
	cfg->new_expire = iniGetInteger(section, NULL, "expiration_days", 0);
	cfg->new_misc = iniGetUInt32(section, NULL, "settings", 0);
	cfg->new_chat = iniGetUInt32(section, NULL, "chat_settings", CHAT_DEFAULT);
	cfg->new_qwk = iniGetUInt32(section, NULL, "qwk_settings", QWK_DEFAULT);
	cfg->new_msgscan_init = iniGetInteger(section, NULL, "msgscan_init", 0);

	/*************************/
	/* Expired User Settings */
	/*************************/
	section = iniGetParsedSection(sections, "expired", /* cut: */ true);
	cfg->expired_level = iniGetInteger(section, NULL, "level", 0);
	cfg->expired_flags1 = iniGetUInt32(section, NULL, "flags1", 0);
	cfg->expired_flags2 = iniGetUInt32(section, NULL, "flags2", 0);
	cfg->expired_flags3 = iniGetUInt32(section, NULL, "flags3", 0);
	cfg->expired_flags4 = iniGetUInt32(section, NULL, "flags4", 0);
	cfg->expired_exempt = iniGetUInt32(section, NULL, "exemptions", 0);
	cfg->expired_rest = iniGetUInt32(section, NULL, "restrictions", 0);

	/*****************/
	/* MQTT Settings */
	/*****************/
	section = iniGetParsedSection(sections, "mqtt", /* cut: */ true);
	cfg->mqtt.enabled = iniGetBool(section, NULL, "enabled", false);
	cfg->mqtt.internal_broker = iniGetBool(section, NULL, "InternalBroker", false);
	cfg->mqtt.verbose = iniGetBool(section, NULL, "verbose", true);
	INI_GET_STR(cfg->mqtt.username, section, NULL, "username", "");
	INI_GET_STR(cfg->mqtt.password, section, NULL, "password", "");
	INI_GET_STR(cfg->mqtt.broker_addr, section, NULL, "broker_addr", "127.0.0.1");
	cfg->mqtt.broker_port = iniGetUInt16(section, NULL, "broker_port", IPPORT_MQTT);
	cfg->mqtt.keepalive = iniGetIntInRange(section, NULL, "keepalive", 5, 60, INT_MAX); // seconds
	cfg->mqtt.publish_qos = iniGetIntInRange(section, NULL, "publish_qos", 0, 0, 2);
	cfg->mqtt.subscribe_qos = iniGetIntInRange(section, NULL, "subscribe_qos", 0, 2, 2);
	cfg->mqtt.protocol_version = iniGetIntInRange(section, NULL, "protocol_version", 3, 4, 5);
	cfg->mqtt.log_level = iniGetLogLevel(section, NULL, "LogLevel", LOG_INFO);
	cfg->mqtt.tls.mode = iniGetIntInRange(section, NULL, "tls_mode", MQTT_TLS_DISABLED, MQTT_TLS_DISABLED, MQTT_TLS_SBBS);
	INI_GET_STR(cfg->mqtt.tls.cafile, section, NULL, "tls_cafile", "");
	INI_GET_STR(cfg->mqtt.tls.certfile, section, NULL, "tls_certfile", "");
	INI_GET_STR(cfg->mqtt.tls.keyfile, section, NULL, "tls_keyfile", "");
	INI_GET_STR(cfg->mqtt.tls.keypass, section, NULL, "tls_keypass", "");
	INI_GET_STR(cfg->mqtt.tls.psk, section, NULL, "tls_psk", "");
	INI_GET_STR(cfg->mqtt.tls.identity, section, NULL, "tls_identity", "");

	/***********/
	/* Modules */
	/***********/
	section = iniGetParsedSection(sections, "module", /* cut: */ true);
	for (def = loadable_module_defs; def->key != NULL; ++def)
		*(struct loadable_module*)((char*)cfg + def->offset) = read_loadable_mod(cfg, section, def->key, def->default_cmd, def->mod_class);

	/*******************/
	/* Validation Sets */
	/*******************/

	for (uint i = 0; i < 10; i++) {
		char name[128];
		SAFEPRINTF(name, "valset:%u", i);
		section = iniGetParsedSection(sections, name, /* cut: */ true);
		cfg->val_level[i] = iniGetInteger(section, NULL, "level", 0);
		cfg->val_expire[i] = iniGetInteger(section, NULL, "expire", 0);
		cfg->val_flags1[i] = iniGetUInt32(section, NULL, "flags1", 0);
		cfg->val_flags2[i] = iniGetUInt32(section, NULL, "flags2", 0);
		cfg->val_flags3[i] = iniGetUInt32(section, NULL, "flags3", 0);
		cfg->val_flags4[i] = iniGetUInt32(section, NULL, "flags4", 0);
		cfg->val_cdt[i] = (uint32_t)iniGetBytes(section, NULL, "credits", 1, 0);
		cfg->val_exempt[i] = iniGetUInt32(section, NULL, "exemptions", 0);
		cfg->val_rest[i] = iniGetUInt32(section, NULL, "restrictions", 0);
	}

	/***************************/
	/* Security Level Settings */
	/***************************/

	for (uint i = 0; i < 100; i++) {
		char name[128];
		SAFEPRINTF(name, "level:%u", i);
		section = iniGetParsedSection(sections, name, /* cut: */ true);
		cfg->level_timeperday[i] = iniGetInteger(section, NULL, "timeperday", i);
		cfg->level_timepercall[i] = iniGetInteger(section, NULL, "timepercall", i);
		cfg->level_callsperday[i] = iniGetInteger(section, NULL, "callsperday", i);
		cfg->level_linespermsg[i] = iniGetClampedInt(section, NULL, "linespermsg", 1, i, UINT16_MAX);
		cfg->level_postsperday[i] = iniGetInteger(section, NULL, "postsperday", i);
		cfg->level_emailperday[i] = iniGetInteger(section, NULL, "emailperday", i);
		cfg->level_misc[i] = iniGetUInteger(section, NULL, "settings", 0);
		cfg->level_expireto[i] = iniGetClampedInt(section, NULL, "expireto", 0, 0, 99);
		cfg->level_freecdtperday[i] = iniGetBytes(section, NULL, "freecdtperday", 1, 0);
		cfg->level_downloadsperday[i] = iniGetUInt32(section, NULL, "downloadsperday", 0);
	}

	str_list_t shell_list = iniGetParsedSectionList(sections, "shell:");
	str_list_t dated_log_list = NULL;
	cfg->total_shells = strListCount(shell_list);

	if ((cfg->shell = (shell_t **)malloc(sizeof(shell_t *) * cfg->total_shells)) == NULL) {
		result = allocerr(error, maxerrlen, fname, "shells", sizeof(shell_t *) * cfg->total_shells);
		goto cleanup;
	}

	cfg->new_shell = 0;
	for (int i = 0; i < cfg->total_shells; i++) {
		if ((cfg->shell[i] = (shell_t *)malloc(sizeof(shell_t))) == NULL) {
			cfg->total_shells = i; /* free_main_cfg() frees only these */
			result = allocerr(error, maxerrlen, fname, "shell", sizeof(shell_t));
			goto cleanup;
		}
		memset(cfg->shell[i], 0, sizeof(shell_t));

		const char* name = shell_list[i];
		section = iniGetParsedSection(sections, name, /* cut: */ true);
		SAFECOPY(cfg->shell[i]->code, name + 6);
		INI_GET_STR(cfg->shell[i]->name, section, NULL, "name", name + 6);
		INI_GET_STR(cfg->shell[i]->arstr, section, NULL, "ars", "");
		arstr(NULL, cfg->shell[i]->arstr, cfg, cfg->shell[i]->ar);
		cfg->shell[i]->misc = iniGetUInteger(section, NULL, "settings", 0);
		if (stricmp(cfg->shell[i]->code, new_shell) == 0)
			cfg->new_shell = i;
	}

	dated_log_list = iniGetParsedSectionList(sections, "dated_log:");
	cfg->total_dated_logs = strListCount(dated_log_list);

	if ((cfg->dated_log = (dated_log_t **)malloc(sizeof(dated_log_t *) * cfg->total_dated_logs)) == NULL) {
		result = allocerr(error, maxerrlen, fname, "dated_logs", sizeof(dated_log_t *) * cfg->total_dated_logs);
		goto cleanup;
	}

	for (int i = 0; i < cfg->total_dated_logs; i++) {
		if ((cfg->dated_log[i] = (dated_log_t *)malloc(sizeof(dated_log_t))) == NULL) {
			cfg->total_dated_logs = i; /* free_main_cfg() frees only these */
			result = allocerr(error, maxerrlen, fname, "dated_log", sizeof(dated_log_t));
			goto cleanup;
		}
		memset(cfg->dated_log[i], 0, sizeof(dated_log_t));

		const char* name = dated_log_list[i];
		section = iniGetParsedSection(sections, name, /* cut: */ true);
		SAFECOPY(cfg->dated_log[i]->pattern, name + 10);
		INI_GET_STR(cfg->dated_log[i]->format, section, NULL, "format", "");
		cfg->dated_log[i]->archive_days = iniGetUInt16(section, NULL, "archive", 0);
		cfg->dated_log[i]->remove_days = iniGetUInt16(section, NULL, "remove", 0);
	}

cleanup:
	iniFreeParsedSections(sections);
	iniFreeStringList(shell_list);
	iniFreeStringList(dated_log_list);
	iniFreeStringList(ini);

	return result;
}

void read_sub_ini_section(scfg_t* cfg, str_list_t ini, const char* section, sub_t* sub, const char* code)
{
	char value[INI_MAX_VALUE_LEN];

	SAFECOPY(sub->code_suffix, code);
	INI_GET_STR(sub->lname, ini, section, "description", code);
	INI_GET_STR(sub->sname, ini, section, "name", code);
	INI_GET_STR(sub->qwkname, ini, section, "qwk_name", code);
	INI_GET_STR(sub->data_dir, ini, section, "data_dir", "");

	INI_GET_STR(sub->arstr, ini, section, "ars", "");
	INI_GET_STR(sub->read_arstr, ini, section, "read_ars", "");
	INI_GET_STR(sub->post_arstr, ini, section, "post_ars", "");
	INI_GET_STR(sub->op_arstr, ini, section, "operator_ars", "");
	INI_GET_STR(sub->mod_arstr, ini, section, "moderated_ars", "");

	arstr(NULL, sub->arstr, cfg, sub->ar);
	arstr(NULL, sub->read_arstr, cfg, sub->read_ar);
	arstr(NULL, sub->post_arstr, cfg, sub->post_ar);
	arstr(NULL, sub->op_arstr, cfg, sub->op_ar);
	arstr(NULL, sub->mod_arstr, cfg, sub->mod_ar);

	sub->misc = iniGetUInteger(ini, section, "settings", 0);
	if ((sub->misc & (SUB_FIDO | SUB_INET)) && !(sub->misc & SUB_QNET))
		sub->misc |= SUB_NOVOTING;

	INI_GET_STR(sub->tagline, ini, section, "qwknet_tagline", "");
	INI_GET_STR(sub->origline, ini, section, "fidonet_origin", "");
	INI_GET_STR(sub->post_sem, ini, section, "post_sem", "");
	INI_GET_STR(sub->newsgroup, ini, section, "newsgroup", "");
	INI_GET_STR(sub->area_tag, ini, section, "area_tag", "");

	sub->faddr = smb_atofaddr(NULL, iniGetString(ini, section, "fidonet_addr", "", value));
	sub->maxmsgs = iniGetInteger(ini, section, "max_msgs", 0);
	sub->maxcrcs = iniGetInteger(ini, section, "max_crcs", 0);
	sub->maxage = iniGetInteger(ini, section, "max_age", 0);
	sub->ptridx = iniGetInteger(ini, section, "ptridx", 0);

	sub->qwkconf = iniGetUInt16(ini, section, "qwk_conf", 0);
	sub->pmode = iniGetUInteger(ini, section, "print_mode", 0);
	sub->n_pmode = iniGetUInteger(ini, section, "print_mode_neg", 0);
	if (!(sub->pmode & P_NOXATTRS)) {
		sub->pmode |= (cfg->sys_misc & SM_XATTR_SUPPORT) << P_XATTR_SHIFT;
		sub->pmode |= P_NOXATTRS; // mark as "upgraded" to new scheme
	}
}

/****************************************************************************/
/* Transitional fallback: while msgs.ini has no max_msgs_waiting key, the	*/
/* limit is the mail server's old MaxMsgsWaiting setting in sbbs.ini (until	*/
/* 'jsexec update' or SCFG stores it in msgs.ini)							*/
/****************************************************************************/
static uint32_t sbbs_ini_max_msgs_waiting(scfg_t* cfg)
{
	char     path[MAX_PATH + 1];
	uint32_t value = MAX_MSGS_WAITING_DEFAULT;
	FILE*    fp;

	iniFileName(path, sizeof path, cfg->ctrl_dir, "sbbs.ini");
	if ((fp = iniOpenFile(path, /* for_modify: */ false)) != NULL) {
		value = iniReadUInteger(fp, "Mail", "MaxMsgsWaiting", value);
		iniCloseFile(fp);
	}
	return value;
}

/****************************************************************************/
/* Transitional fallback: when msgs.ini has no [domain:] section and its	*/
/* [Internet] section does not say domains_converted = true, read the		*/
/* additional domains from the old ctrl/domains.cfg (until 'jsexec		*/
/* update.js' converts it), so that the list matches every host exactly	*/
/* as findstr() on the file did. exec/load/domains_cfg_upgrade.js converts	*/
/* the file by the same rules (keep the two in agreement):					*/
/* - a line is what fgets() reads into FINDSTR_MAX_LINE_LEN + 1 bytes (a	*/
/*   longer line continues as the next "line"), as in find2strs();			*/
/* - leading IS_WHITESPACE is skipped and an empty line is not evaluated;	*/
/* - c_unescape_str() is applied, the text from the first tab is cut, and	*/
/*   trailing IS_WHITESPACE is removed (truncsp);							*/
/* - a line that is then empty or begins with ';' is inert (evaluates to	*/
/*   "no match" and never ends the search), as is a later case-insensitive */
/*   duplicate of an earlier line (it can only evaluate as that earlier		*/
/*   line did, which did not end the search);								*/
/* - an inert line is dropped, since for a host that no line decides the	*/
/*   result is the value of the LAST line evaluated, unless it is the last	*/
/*   line and its value ("no match" for a comment or a duplicate of a plain */
/*   entry, "match" for a duplicate of a negated entry) differs from that	*/
/*   of the entry that would otherwise be last; then it is kept (a comment	*/
/*   as is, an empty line as ";");										*/
/* - a name that cannot be a section name (255 characters or more,			*/
/*   containing CR or LF, or beginning with white space after unescaping)	*/
/*   is an inert ";" entry: exact only for host names without these.		*/
/* Each entry gets send_from = false and a blank send_ars. At most			*/
/* DOMAINS_CFG_MAX_LINES lines are read.									*/
/****************************************************************************/
#define DOMAINS_CFG_MAX_LINES 10000

static bool domains_cfg_entry_negated(const char* name)
{
	return *name == '!';
}

static bool read_domains_cfg_file(scfg_t* cfg, char* error, size_t maxerrlen)
{
	const char* fname = "domains.cfg";
	char        path[MAX_PATH + 1];
	char        line[FINDSTR_MAX_LINE_LEN + 1];
	char        last_line[FINDSTR_MAX_LINE_LEN + 1] = "";
	bool        last_inert = false;
	bool        last_dupe_negated = false;
	bool        have_last = false;
	str_list_t  names;
	FILE*       fp;
	int         lines = 0;

	SAFEPRINTF2(path, "%s%s", cfg->ctrl_dir, fname);
	if ((fp = fnopen(NULL, path, O_RDONLY)) == NULL)
		return true;
	if ((names = strListInit()) == NULL) {
		fclose(fp);
		// coverity[SIZEOF_MISMATCH:SUPPRESS] the size of the failed allocation (an empty list), not of error
		return allocerr(error, maxerrlen, fname, "domain list", sizeof(char*));
	}
	while (fgets(line, sizeof line, fp) != NULL) {
		if (++lines > DOMAINS_CFG_MAX_LINES) {
			snprintf(error, maxerrlen, "%s: only the first %d lines were read", path, DOMAINS_CFG_MAX_LINES);
			break;
		}
		char* p = line;
		SKIP_WHITESPACE(p);
		if (*p == '\0')
			continue;
		c_unescape_str(p);
		char* tab = strchr(p, '\t');
		if (tab != NULL)
			*tab = '\0';
		truncsp(p);
		bool  inert = (*p == '\0' || *p == ';');
		bool  dupe = false;
		bool  dupe_negated = false;
		/* A name that cannot be a section name (as update.js would convert	*/
		/* it): an inert entry, exact for host names without such characters	*/
		if (!inert && (strlen(p) > INET_DOMAIN_NAME_LEN || strpbrk(p, "\r\n") != NULL || IS_WHITESPACE(*p))) {
			inert = true;
			p = (char*)";";
		}
		if (!inert) {
			for (size_t i = 0; names[i] != NULL; i++) {
				if (stricmp(names[i], p) == 0) {
					dupe = true;
					dupe_negated = domains_cfg_entry_negated(names[i]);
					break;
				}
			}
		}
		have_last = true;
		last_inert = inert || dupe;
		last_dupe_negated = dupe && dupe_negated;
		if (*p == '\0' || strlen(p) > INET_DOMAIN_NAME_LEN || strpbrk(p, "\r\n") != NULL)
			SAFECOPY(last_line, ";");
		else
			SAFECOPY(last_line, p);
		if (!inert && !dupe)
			strListPush(&names, p);
	}
	fclose(fp);

	/* Keep a last inert line when its value differs from that of the last	*/
	/* entry kept: an empty list or a plain entry evaluates to "no match",	*/
	/* a negated entry to "match"											*/
	if (have_last && last_inert) {
		size_t count = strListCount(names);
		bool   kept_value = count > 0 && domains_cfg_entry_negated(names[count - 1]);
		if (kept_value != last_dupe_negated)
			strListPush(&names, last_line);
	}

	int count = strListCount(names);
	if (count > 0) {
		if ((cfg->inet_domain = (inet_domain_t **)malloc(sizeof(inet_domain_t *) * count)) == NULL) {
			strListFree(&names);
			return allocerr(error, maxerrlen, fname, "domains", sizeof(inet_domain_t *) * count);
		}
		for (int i = 0; i < count; i++) {
			inet_domain_t* domain;
			if ((domain = (inet_domain_t *)malloc(sizeof(inet_domain_t))) == NULL) {
				strListFree(&names);
				return allocerr(error, maxerrlen, fname, "domain", sizeof(inet_domain_t));
			}
			memset(domain, 0, sizeof(*domain));
			SAFECOPY(domain->name, names[i]);
			arstr(NULL, domain->send_arstr, cfg, domain->send_ar);
			cfg->inet_domain[cfg->total_inet_domains++] = domain;
		}
		cfg->inet_domains_from_cfg_file = true;
	}
	strListFree(&names);
	return true;
}

/****************************************************************************/
/* Reads in msgs.ini and initializes the associated variables				*/
/****************************************************************************/
bool read_msgs_cfg(scfg_t* cfg, char* error, size_t maxerrlen)
{
	char        errstr[256];
	FILE*       fp;
	str_list_t  ini;
	bool        result = false;

	const char* fname = "msgs.ini";
	SAFEPRINTF2(cfg->filename, "%s%s", cfg->ctrl_dir, fname);
	if ((fp = fnopen(NULL, cfg->filename, O_RDONLY)) == NULL) {
		snprintf(error, maxerrlen, "ERROR %d (%s) opening %s", errno, safe_strerror(errno, errstr, sizeof(errstr)), cfg->filename);
		return false;
	}
	ini = iniReadFile(fp);
	fclose(fp);

	if (ini == NULL) {
		snprintf(error, maxerrlen, "Read no contents from %s", cfg->filename);
		result = false;
	} else
		result = true;

	/*************************/
	/* General Message Stuff */
	/*************************/
	cfg->msg_misc = iniGetUInteger(ini, ROOT_SECTION, "settings", 0xffff0000);
	cfg->smb_retry_time = iniGetInteger(ini, ROOT_SECTION, "smb_retry_time", 30);

	named_str_list_t** sections = iniParseSections(ini);

	/* QWK stuff */
	str_list_t         section = iniGetParsedSection(sections, "QWK", /* cut: */ true);
	cfg->max_qwkmsgs = iniGetInteger(section, NULL, "max_msgs", 0);
	cfg->max_qwkmsgage = iniGetInteger(section, NULL, "max_age", 0);
	INI_GET_STR(cfg->qnet_tagline, section, NULL, "default_tagline", "");

	/* E-Mail stuff */
	section = iniGetParsedSection(sections, "mail", /* cut: */ true);
	cfg->mail_maxcrcs = iniGetInteger(section, NULL, "max_crcs", 0);
	cfg->mail_maxage = iniGetInteger(section, NULL, "max_age", 0);
	cfg->max_spamage = iniGetInteger(section, NULL, "max_spam_age", 0);
	cfg->max_trashage = iniGetInteger(section, NULL, "max_trash_age", 30);
	cfg->mailbox_quota = iniGetBytes(section, NULL, "mailbox_quota", 1, 1073741824);
	cfg->max_msgs_waiting_from_sbbs_ini = !iniKeyExists(section, NULL, "max_msgs_waiting");
	if (cfg->max_msgs_waiting_from_sbbs_ini)
		cfg->max_msgs_waiting = sbbs_ini_max_msgs_waiting(cfg);
	else
		cfg->max_msgs_waiting = iniGetUInteger(section, NULL, "max_msgs_waiting", MAX_MSGS_WAITING_DEFAULT);

	/******************/
	/* Message Groups */
	/******************/

	str_list_t grp_list = iniGetParsedSectionList(sections, "grp:");
	cfg->total_grps = strListCount(grp_list);

	if ((cfg->grp = (grp_t **)malloc(sizeof(grp_t *) * cfg->total_grps)) == NULL)
		return allocerr(error, maxerrlen, fname, "groups", sizeof(grp_t *) * cfg->total_grps);

	for (int i = 0; i < cfg->total_grps; i++) {

		const char* name = grp_list[i];
		if ((cfg->grp[i] = (grp_t *)malloc(sizeof(grp_t))) == NULL)
			return allocerr(error, maxerrlen, fname, "group", sizeof(grp_t));
		section = iniGetParsedSection(sections, name, /* cut: */ true);
		memset(cfg->grp[i], 0, sizeof(grp_t));
		SAFECOPY(cfg->grp[i]->sname, name + 4);
		INI_GET_STR(cfg->grp[i]->lname, section, NULL, "description", name + 4);
		INI_GET_STR(cfg->grp[i]->code_prefix, section, NULL, "code_prefix", "");
		INI_GET_STR(cfg->grp[i]->arstr, section, NULL, "ars", "");
		arstr(NULL, cfg->grp[i]->arstr, cfg, cfg->grp[i]->ar);
		cfg->grp[i]->sort = iniGetInteger(section, NULL, "sort", 0);
	}
	iniFreeStringList(grp_list);

	/**********************/
	/* Message Sub-boards */
	/**********************/

	str_list_t sub_list = iniGetParsedSectionList(sections, "sub:");
	cfg->total_subs = strListCount(sub_list);

	if ((cfg->sub = (sub_t **)malloc(sizeof(sub_t *) * cfg->total_subs)) == NULL)
		return allocerr(error, maxerrlen, fname, "subs", sizeof(sub_t *) * cfg->total_subs);

	cfg->total_subs = 0;
	for (uint i = 0; sub_list[i] != NULL; i++) {

		char        group[INI_MAX_VALUE_LEN];
		const char* name = sub_list[i];
		SAFECOPY(group, name + 4);
		char*       p = strrchr(group, ':');
		if (p == NULL)
			continue;
		*p = '\0';
		char*       code = p + 1;
		int         grpnum = getgrpnum_from_name(cfg, group);
		if (!grpnum_is_valid(cfg, grpnum))
			continue;
		if ((cfg->sub[i] = (sub_t *)malloc(sizeof(sub_t))) == NULL)
			return allocerr(error, maxerrlen, fname, "sub", sizeof(sub_t));
		section = iniGetParsedSection(sections, name, /* cut: */ true);
		memset(cfg->sub[i], 0, sizeof(sub_t));

		cfg->sub[i]->subnum = i;
		cfg->sub[i]->grp = grpnum;
		read_sub_ini_section(cfg, section, NULL, cfg->sub[i], code);
#ifdef SBBS
		for (uint j = 0; j < i; j++)
			if (cfg->sub[i]->ptridx == cfg->sub[j]->ptridx) {
				snprintf(error, maxerrlen, "%s: Duplicate pointer index for subs %s and %s"
				              , fname
				              , cfg->sub[i]->code_suffix, cfg->sub[j]->code_suffix);
				return false;
			}
#endif
		++cfg->total_subs;
	}
	iniFreeStringList(sub_list);

	/***********/
	/* FidoNet */
	/***********/
	section = iniGetParsedSection(sections, "fidonet", /* cut: */ true);
	str_list_t faddr_list = iniGetStringList(section, NULL, "addr_list", scfg_addr_list_separator, "");
	cfg->total_faddrs = strListCount(faddr_list);

	if ((cfg->faddr = (faddr_t *)malloc(sizeof(faddr_t) * cfg->total_faddrs)) == NULL)
		return allocerr(error, maxerrlen, fname, "fido_addrs", sizeof(faddr_t) * cfg->total_faddrs);

	for (int i = 0; i < cfg->total_faddrs; i++)
		cfg->faddr[i] = smb_atofaddr(NULL, faddr_list[i]);
	iniFreeStringList(faddr_list);

	// Sanity-check each sub's FidoNet-style address
	for (int i = 0; i < cfg->total_subs; i++)
		cfg->sub[i]->faddr = *nearest_sysfaddr(cfg, &cfg->sub[i]->faddr);

	INI_GET_STR(cfg->origline, section, NULL, "default_origin", "");
	INI_GET_STR(cfg->netmail_sem, section, NULL, "netmail_sem", "");
	INI_GET_STR(cfg->echomail_sem, section, NULL, "echomail_sem", "");
	INI_GET_STR(cfg->netmail_dir, section, NULL, "netmail_dir", "");
	cfg->netmail_misc = iniGetUInt16(section, NULL, "netmail_settings", 0);
	cfg->netmail_cost = iniGetUInt32(section, NULL, "netmail_cost", 0);

	/**********/
	/* QWKnet */
	/**********/
	str_list_t qhub_list = iniGetParsedSectionList(sections, "qhub:");
	cfg->total_qhubs = strListCount(qhub_list);

	if ((cfg->qhub = (qhub_t **)malloc(sizeof(qhub_t *) * cfg->total_qhubs)) == NULL)
		return allocerr(error, maxerrlen, fname, "qhubs", sizeof(qhub_t*) * cfg->total_qhubs);

	cfg->total_qhubs = 0;
	for (uint i = 0; qhub_list[i] != NULL; i++) {
		const char* name = qhub_list[i];
		if ((cfg->qhub[i] = (qhub_t *)malloc(sizeof(qhub_t))) == NULL)
			return allocerr(error, maxerrlen, fname, "qhub", sizeof(qhub_t));
		section = iniGetParsedSection(sections, name, /* cut: */ true);
		memset(cfg->qhub[i], 0, sizeof(qhub_t));

		SAFECOPY(cfg->qhub[i]->id, name + 5);
		cfg->qhub[i]->enabled = iniGetBool(section, NULL, "enabled", true);
		cfg->qhub[i]->time = iniGetUInt16(section, NULL, "time", 0);
		cfg->qhub[i]->freq = iniGetUInt16(section, NULL, "freq", 0);
		cfg->qhub[i]->days = (uint8_t)iniGetUInteger(section, NULL, "days", 0);
		cfg->qhub[i]->node = iniGetUInteger(section, NULL, "node_num", 0);
		INI_GET_STR(cfg->qhub[i]->call, section, NULL, "call", "");
		INI_GET_STR(cfg->qhub[i]->pack, section, NULL, "pack", "");
		INI_GET_STR(cfg->qhub[i]->unpack, section, NULL, "unpack", "");
		INI_GET_STR(cfg->qhub[i]->fmt, section, NULL, "format", "zip");
		cfg->qhub[i]->misc = iniGetUInteger(section, NULL, "settings", 0);

		char       str[128];
		SAFEPRINTF(str, "qhubsub:%s:", cfg->qhub[i]->id);
		str_list_t qsub_list = iniGetParsedSectionList(sections, str);
		uint       k = strListCount(qsub_list);
		if (k) {
			if ((cfg->qhub[i]->sub = (sub_t**)malloc(sizeof(sub_t*) * k)) == NULL)
				return allocerr(error, maxerrlen, fname, "qhub sub", sizeof(sub_t) * k);
			if ((cfg->qhub[i]->conf = (uint16_t *)malloc(sizeof(uint16_t) * k)) == NULL)
				return allocerr(error, maxerrlen, fname, "qhub conf", sizeof(uint16_t) * k);
			if ((cfg->qhub[i]->mode = (uchar *)malloc(sizeof(uchar) * k)) == NULL)
				return allocerr(error, maxerrlen, fname, "qhub mode", sizeof(uchar) * k);
		}

		for (uint j = 0; j < k; j++) {
			uint16_t   confnum;
			int        subnum;
			char       subcode[LEN_EXTCODE + 1];
			uint       mode;
			confnum = atoi(qsub_list[j] + strlen(str));
			str_list_t subsection = iniGetParsedSection(sections, qsub_list[j], /* cut: */ true);
			INI_GET_STR(subcode, subsection, NULL, "sub", "");
			subnum = getsubnum(cfg, subcode);
			mode = iniGetUInteger(subsection, NULL, "mode", 0);
			if (subnum_is_valid(cfg, subnum)) {
				cfg->sub[subnum]->misc |= SUB_QNET;
				cfg->qhub[i]->sub[cfg->qhub[i]->subs]   = cfg->sub[subnum];
				cfg->qhub[i]->mode[cfg->qhub[i]->subs]  = mode;
				cfg->qhub[i]->conf[cfg->qhub[i]->subs]  = confnum;
				cfg->qhub[i]->subs++;
			}
		}
		iniFreeStringList(qsub_list);
		++cfg->total_qhubs;
	}
	iniFreeStringList(qhub_list);

	/************/
	/* Internet */
	/************/
	section = iniGetParsedSection(sections, "Internet", /* cut: */ true);
	INI_GET_STR(cfg->sys_inetaddr, section, NULL, "addr", "");
	INI_GET_STR(cfg->inetmail_sem, section, NULL, "netmail_sem", "");
	INI_GET_STR(cfg->smtpmail_sem, section, NULL, "smtp_sem", "");
	cfg->inetmail_misc = iniGetUInteger(section, NULL, "netmail_settings", 0);
	cfg->inetmail_cost = iniGetUInt32(section, NULL, "cost", 0);
	/* Set once the additional domains are kept in msgs.ini (by update.js	*/
	/* or SCFG): domains.cfg is then never read, even for an empty list	*/
	bool domains_converted = iniGetBool(section, NULL, "domains_converted", false);

	/*******************************/
	/* Additional Internet domains */
	/*******************************/
	str_list_t domain_list = iniGetParsedSectionList(sections, "domain:");
	cfg->total_inet_domains = 0;
	int        domain_count = strListCount(domain_list);
	if (domain_count < 1)
		cfg->inet_domain = NULL;
	else if ((cfg->inet_domain = (inet_domain_t **)malloc(sizeof(inet_domain_t *) * domain_count)) == NULL) {
		iniFreeStringList(domain_list);
		iniFreeStringList(ini);
		iniFreeParsedSections(sections);
		return allocerr(error, maxerrlen, fname, "domains", sizeof(inet_domain_t *) * domain_count);
	}
	for (int i = 0; i < domain_count; i++) {
		const char*    name = domain_list[i] + 7;
		inet_domain_t* domain;
		SKIP_WHITESPACE(name);
		if (*name == '\0')
			continue;
		if ((domain = (inet_domain_t *)malloc(sizeof(inet_domain_t))) == NULL) {
			iniFreeStringList(domain_list);
			iniFreeStringList(ini);
			iniFreeParsedSections(sections);
			return allocerr(error, maxerrlen, fname, "domain", sizeof(inet_domain_t));
		}
		memset(domain, 0, sizeof(*domain));
		section = iniGetParsedSection(sections, domain_list[i], /* cut: */ true);
		SAFECOPY(domain->name, name);
		domain->send_from = iniGetBool(section, NULL, "send_from", false);
		INI_GET_STR(domain->send_arstr, section, NULL, "send_ars", "");
		arstr(NULL, domain->send_arstr, cfg, domain->send_ar);
		cfg->inet_domain[cfg->total_inet_domains++] = domain;
	}
	iniFreeStringList(domain_list);
	cfg->inet_domains_from_cfg_file = false;
	if (domain_count < 1 && !domains_converted) {
		if (!read_domains_cfg_file(cfg, error, maxerrlen)) {
			iniFreeStringList(ini);
			iniFreeParsedSections(sections);
			return false;
		}
	}

	iniFreeStringList(ini);
	iniFreeParsedSections(sections);

	return result;
}

void free_node_cfg(scfg_t* cfg)
{
}

void free_main_cfg(scfg_t* cfg)
{
	int i;

	if (cfg->shell != NULL) {
		for (i = 0; i < cfg->total_shells; i++) {
			FREE_AND_NULL(cfg->shell[i]);
		}
		FREE_AND_NULL(cfg->shell);
	}
	cfg->total_shells = 0;

	if (cfg->dated_log != NULL) {
		for (i = 0; i < cfg->total_dated_logs; i++) {
			FREE_AND_NULL(cfg->dated_log[i]);
		}
		FREE_AND_NULL(cfg->dated_log);
	}
	cfg->total_dated_logs = 0;
}

void free_msgs_cfg(scfg_t* cfg)
{
	int i;

	if (cfg->grp != NULL) {
		for (i = 0; i < cfg->total_grps; i++) {
			FREE_AND_NULL(cfg->grp[i]);
		}
		FREE_AND_NULL(cfg->grp);
	}
	cfg->total_grps = 0;

	if (cfg->sub != NULL) {
		for (i = 0; i < cfg->total_subs; i++) {
			FREE_AND_NULL(cfg->sub[i]);
		}
		FREE_AND_NULL(cfg->sub);
	}
	cfg->total_subs = 0;

	FREE_AND_NULL(cfg->faddr);
	cfg->total_faddrs = 0;

	if (cfg->qhub != NULL) {
		for (i = 0; i < cfg->total_qhubs; i++) {
			FREE_AND_NULL(cfg->qhub[i]->mode);
			FREE_AND_NULL(cfg->qhub[i]->conf);
			FREE_AND_NULL(cfg->qhub[i]->sub);
			FREE_AND_NULL(cfg->qhub[i]);
		}
		FREE_AND_NULL(cfg->qhub);
	}
	cfg->total_qhubs = 0;

	if (cfg->phub != NULL) {
		for (i = 0; i < cfg->total_phubs; i++) {
			FREE_AND_NULL(cfg->phub[i]);
		}
		FREE_AND_NULL(cfg->phub);
	}
	cfg->total_phubs = 0;

	if (cfg->inet_domain != NULL) {
		for (i = 0; i < cfg->total_inet_domains; i++) {
			FREE_AND_NULL(cfg->inet_domain[i]);
		}
		FREE_AND_NULL(cfg->inet_domain);
	}
	cfg->total_inet_domains = 0;
	cfg->inet_domains_from_cfg_file = false;
}

/****************************************************************************/
/* Is 'host' one of this system's additional Internet domains?				*/
/* The configured names are matched in order as findstr() patterns (the	*/
/* same rules as the lines of a filter file), so wildcards and negation	*/
/* work. The system's own Internet address is not part of this list.		*/
/****************************************************************************/
bool inet_domain_listed(scfg_t* cfg, const char* host)
{
	bool   result;
	char** list;

	if (host == NULL || *host == '\0' || cfg->total_inet_domains < 1 || cfg->inet_domain == NULL)
		return false;
	if ((list = (char**)malloc(sizeof(char*) * (cfg->total_inet_domains + 1))) == NULL)
		return false;
	for (int i = 0; i < cfg->total_inet_domains; i++)
		list[i] = cfg->inet_domain[i]->name;
	list[cfg->total_inet_domains] = NULL;
	result = findstr_in_list(host, list, NULL);
	free(list);
	return result;
}

/****************************************************************************/
/* Is 'name' a plain domain name, i.e. one a user may send from? Only		*/
/* letters, digits, dots and hyphens, with at least one dot that is not	*/
/* the first or last character; anything else (a wildcard, negation,		*/
/* sub-string, prefix or CIDR pattern, a comment) counts as a pattern.	*/
/****************************************************************************/
bool inet_domain_is_plain(const char* name)
{
	size_t len;
	bool   dot = false;

	if (name == NULL)
		return false;
	len = strlen(name);
	if (len < 3 || name[0] == '.' || name[len - 1] == '.')
		return false;
	for (size_t i = 0; i < len; i++) {
		if (name[i] == '.')
			dot = true;
		else if (!IS_ALPHANUMERIC(name[i]) && name[i] != '-')
			return false;
	}
	return dot;
}

/****************************************************************************/
/* Does the additional domain list end with a negated ('!') entry? Then	*/
/* every host not matched by an earlier entry counts as one of the		*/
/* domains (the filter-file matching rules), which is almost never meant.	*/
/****************************************************************************/
bool inet_domain_list_ends_negated(scfg_t* cfg)
{
	if (cfg->total_inet_domains < 1 || cfg->inet_domain == NULL)
		return false;
	return cfg->inet_domain[cfg->total_inet_domains - 1]->name[0] == '!';
}

/* Strip a trailing slash/backslash from path in-place. */
static char* trim_trailing_slash(char* path)
{
	char* p = lastchar(path);
	if (*p == '\\' || *p == '/')
		*p = '\0';
	return path;
}

/* Faster variant of md() for the make_data_dirs() hot path.
   The common case (directory already exists from a prior boot)
   becomes a single MKDIR() syscall returning EEXIST instead of
   stat() + isdir(), which on Windows avoids the file-attribute
   fetch and Defender's "file opened" introspection that stat()
   triggers. We trust EEXIST without re-stat'ing — the cost is
   that a non-directory file at this path won't be diagnosed
   here; the BBS will report it later when it tries to open
   files inside the supposed directory. Callers who need that
   diagnostic should keep using md(). */
static int md_fast(const char* inpath)
{
	char path[MAX_PATH + 1];

	if (inpath[0] == 0)
		return EINVAL;

	SAFECOPY(path, inpath);
	trim_trailing_slash(path);

	if (MKDIR(path) == 0)
		return 0;
	if (errno == EEXIST)
		return 0;
	/* Parent missing or other failure — fall back to mkpath() via md(). */
	return md(inpath);
}

/************************************************************/
/* Create data and sub-dirs off data if not already created */
/************************************************************/
void make_data_dirs(scfg_t* cfg)
{
	char       str[MAX_PATH + 1];
	str_list_t seen_data_dirs = strListInit();

	md_fast(cfg->data_dir);
	SAFEPRINTF(str, "%ssubs", cfg->data_dir);
	md_fast(str);
	SAFEPRINTF(str, "%sdirs", cfg->data_dir);
	if (md_fast(str) == 0) {
		/* Seed the dedup set: dir[i]->data_dir defaults to this path
		   (see load_cfg.c:308), so most entries in the loop below
		   would otherwise re-stat the directory we just created.
		   Only seed on success — if creation failed, let the loop
		   retry per entry instead of skipping silently. */
		strListPush(&seen_data_dirs, str);
	}
	SAFEPRINTF(str, "%stext", cfg->data_dir);
	md_fast(str);
	SAFEPRINTF(str, "%smsgs", cfg->data_dir);
	md_fast(str);
	SAFEPRINTF(str, "%suser", cfg->data_dir);
	md_fast(str);
	SAFEPRINTF(str, "%sqnet", cfg->data_dir);
	md_fast(str);
	SAFEPRINTF(str, "%sfile", cfg->data_dir);
	md_fast(str);

	md_fast(cfg->logs_dir);
	SAFEPRINTF(str, "%slogs", cfg->logs_dir);
	md_fast(str);

	if (cfg->mods_dir[0])
		md_fast(cfg->mods_dir);

	for (int i = 0; i < cfg->total_dirs; i++) {
		/* prep_dir() (load_cfg.c:520) always leaves a trailing slash;
		   drop it so the lookup matches the seed string. */
		char key[MAX_PATH + 1];
		SAFECOPY(key, cfg->dir[i]->data_dir);
		trim_trailing_slash(key);
		if (strListFind(seen_data_dirs, key, /* case_sensitive: */ false) < 0) {
			if (md_fast(cfg->dir[i]->data_dir) == 0)
				strListPush(&seen_data_dirs, key);
		}
		if (cfg->dir[i]->misc & DIR_FCHK)
			md_fast(cfg->dir[i]->path);
	}

	strListFree(&seen_data_dirs);
}

int getdirnum(scfg_t* cfg, const char* code)
{
	char fullcode[LEN_EXTCODE + 1];
	int  i;

	if (code == NULL || *code == '\0')
		return -1;

	for (i = 0; i < cfg->total_dirs; i++) {
		if (cfg->dir[i]->code[0] == '\0' && cfg->dir[i]->lib < cfg->total_libs) {
			SAFEPRINTF2(fullcode, "%s%s", cfg->lib[cfg->dir[i]->lib]->code_prefix, cfg->dir[i]->code_suffix);
			if (stricmp(fullcode, code) == 0)
				return i;
		} else {
			if (stricmp(cfg->dir[i]->code, code) == 0)
				return i;
		}
	}
	return -1;
}

int getlibnum(scfg_t* cfg, const char* code)
{
	int i = getdirnum(cfg, code);

	if (i >= 0)
		return cfg->dir[i]->lib;
	return i;
}

int getsubnum(scfg_t* cfg, const char* code)
{
	char fullcode[LEN_EXTCODE + 1];
	int  i;

	if (code == NULL || *code == '\0')
		return -1;

	for (i = 0; i < cfg->total_subs; i++) {
		if (cfg->sub[i]->code[0] == '\0' && cfg->sub[i]->grp < cfg->total_grps) {
			SAFEPRINTF2(fullcode, "%s%s", cfg->grp[cfg->sub[i]->grp]->code_prefix, cfg->sub[i]->code_suffix);
			if (stricmp(fullcode, code) == 0)
				return i;
		} else {
			if (stricmp(cfg->sub[i]->code, code) == 0)
				return i;
		}
	}
	return -1;
}

int getgrpnum(scfg_t* cfg, const char* code)
{
	int i = getdirnum(cfg, code);

	if (i >= 0)
		return cfg->sub[i]->grp;
	return i;
}

char* lib_name(scfg_t* cfg, int dirnum)
{
	if (!dirnum_is_valid(cfg, dirnum))
		return "<invalid dir>";
	int libnum = cfg->dir[dirnum]->lib;
	if (!libnum_is_valid(cfg, libnum))
		return "<invalid lib>";
	return cfg->lib[libnum]->sname;
}

char* dir_name(scfg_t* cfg, int dirnum)
{
	if (!dirnum_is_valid(cfg, dirnum))
		return "<invalid dir>";
	return cfg->dir[dirnum]->sname;
}

char* grp_name(scfg_t* cfg, int subnum)
{
	if (!subnum_is_valid(cfg, subnum))
		return "<invalid sub>";
	int grpnum = cfg->sub[subnum]->grp;
	if (!grpnum_is_valid(cfg, grpnum))
		return "<invalid grp>";
	return cfg->grp[grpnum]->sname;
}

char* sub_name(scfg_t* cfg, int subnum)
{
	if (!subnum_is_valid(cfg, subnum))
		return "<invalid sub>";
	return cfg->sub[subnum]->sname;
}

int getgrpnum_from_name(scfg_t* cfg, const char* name)
{
	int i;

	for (i = 0; i < cfg->total_grps; i++) {
		if (stricmp(cfg->grp[i]->sname, name) == 0)
			break;
	}
	return i;
}

int getlibnum_from_name(scfg_t* cfg, const char* name)
{
	int i;

	for (i = 0; i < cfg->total_libs; i++) {
		if (stricmp(cfg->lib[i]->sname, name) == 0)
			break;
	}
	return i;
}

int getxtrnnum(scfg_t* cfg, const char* code)
{
	int i;

	if (*code == '\0')
		return cfg->total_xtrns;
	for (i = 0; i < cfg->total_xtrns; i++) {
		if (stricmp(cfg->xtrn[i]->code, code) == 0)
			break;
	}
	return i;
}

int getxtrnsec(scfg_t* cfg, const char* code)
{
	int i;

	for (i = 0; i < cfg->total_xtrnsecs; i++) {
		if (stricmp(cfg->xtrnsec[i]->code, code) == 0)
			break;
	}
	return i;
}

int getgurunum(scfg_t* cfg, const char* code)
{
	int i;

	for (i = 0; i < cfg->total_gurus; i++) {
		if (stricmp(cfg->guru[i]->code, code) == 0)
			break;
	}
	return i;
}

int getchatactset(scfg_t* cfg, const char* name)
{
	int i;

	for (i = 0; i < cfg->total_actsets; i++) {
		if (stricmp(cfg->actset[i]->name, name) == 0)
			break;
	}
	return i;
}

// Returns 0 (internal editor) or 1-based external editor index
int getxeditnum(scfg_t* cfg, const char* code)
{
	int i;

	for (i = 0; i < cfg->total_xedits; ++i) {
		if (stricmp(cfg->xedit[i]->code, code) == 0)
			return i + 1;
	}
	return 0;
}

// Returns 0 (first shell) if shell code isn't valid
int getshellnum(scfg_t* cfg, const char* code, int dflt)
{
	int i;

	for (i = 0; i < cfg->total_shells; ++i) {
		if (stricmp(cfg->shell[i]->code, code) == 0)
			return i;
	}
	return dflt;
}

int gettextsec(scfg_t* cfg, const char* code)
{
	int i;

	for (i = 0; i < cfg->total_txtsecs; i++) {
		if (stricmp(cfg->txtsec[i]->code, code) == 0)
			break;
	}
	return i;
}

bool dirnum_is_valid(scfg_t* cfg, int dirnum)
{
	return (dirnum >= 0) && (cfg != NULL) && (dirnum < cfg->total_dirs);
}

bool libnum_is_valid(scfg_t* cfg, int libnum)
{
	return (libnum >= 0) && (cfg != NULL) && (libnum < cfg->total_libs);
}

bool subnum_is_valid(scfg_t* cfg, int subnum)
{
	return (subnum >= 0) && (cfg != NULL) && (subnum < cfg->total_subs);
}

bool grpnum_is_valid(scfg_t* cfg, int grpnum)
{
	return (grpnum >= 0) && (cfg != NULL) && (grpnum < cfg->total_grps);
}

bool xtrnnum_is_valid(scfg_t* cfg, int xtrnnum)
{
	return (xtrnnum >= 0) && (cfg != NULL) && (xtrnnum < cfg->total_xtrns);
}

bool xtrnsec_is_valid(scfg_t* cfg, int secnum)
{
	return (secnum >= 0) && (cfg != NULL) && (secnum < cfg->total_xtrnsecs);
}

bool shellnum_is_valid(scfg_t* cfg, int shellnum)
{
	return (shellnum >= 0) && (cfg != NULL) && (shellnum < cfg->total_shells);
}

bool textsec_is_valid(scfg_t* cfg, int secnum)
{
	return (secnum >= 0) && (cfg != NULL) && (secnum < cfg->total_txtsecs);
}

uint nearest_sysfaddr_index(scfg_t* cfg, faddr_t* addr)
{
	int  i;
	uint nearest = 0;
	int  min = INT_MAX;

	for (i = 0; i < cfg->total_faddrs; i++)
		if (memcmp(addr, &cfg->faddr[i], sizeof(*addr)) == 0)
			return i;
	for (i = 0; i < cfg->total_faddrs; i++)
		if (addr->zone == cfg->faddr[i].zone
		    && addr->net == cfg->faddr[i].net
		    && addr->node == cfg->faddr[i].node)
			return i;
	for (i = 0; i < cfg->total_faddrs; i++)
		if (addr->zone == cfg->faddr[i].zone
		    && addr->net == cfg->faddr[i].net)
			return i;
	for (i = 0; i < cfg->total_faddrs; i++) {
		int diff = abs((int)addr->zone - (int)cfg->faddr[i].zone);
		if (diff < min) {
			min = diff;
			nearest = i;
		}
	}
	return nearest;
}

faddr_t* nearest_sysfaddr(scfg_t* cfg, faddr_t* addr)
{
	int i = nearest_sysfaddr_index(cfg, addr);
	if (i < 0 || i >= cfg->total_faddrs)
		return addr;
	return &cfg->faddr[i];
}

char* sub_newsgroup_name(scfg_t* cfg, sub_t* sub, char* str, size_t size)
{
	if (sub->newsgroup[0])
		strlcpy(str, sub->newsgroup, size);
	else
		snprintf(str, size, "%s.%s", cfg->grp[sub->grp]->sname, sub->sname);
	return make_newsgroup_name(str);
}

char* sub_area_tag(scfg_t* cfg, sub_t* sub, char* str, size_t size)
{
	char* p;

	memset(str, 0, size);
	if (sub->area_tag[0])
		strncpy(str, sub->area_tag, size - 1);
	else if (sub->newsgroup[0])
		strncpy(str, sub->newsgroup, size - 1);
	else {
		strncpy(str, sub->sname, size - 1);
		REPLACE_CHARS(str, ' ', '_', p);
	}
	strupr(str);
	return str;
}

char* dir_area_tag(scfg_t* cfg, dir_t* dir, char* str, size_t size)
{
	char* p;

	memset(str, 0, size);
	if (dir->area_tag[0])
		strncpy(str, dir->area_tag, size - 1);
	else {
		strncpy(str, dir->sname, size - 1);
		REPLACE_CHARS(str, ' ', '_', p);
	}
	strupr(str);
	return str;
}

/****************************************************************************/
/* Returns virtual path for a file directory, without trailing slash		*/
/****************************************************************************/
char* dir_vpath(scfg_t* cfg, dir_t* dir, char* path, size_t size)
{
	if (dir->vshortcut[0] != '\0')
		return dir->vshortcut;
	else
		snprintf(path, size, "%s/%s"
		              , cfg->lib[dir->lib]->vdir, dir->vdir);
	return path;
}

/****************************************************************************/
/****************************************************************************/
bool dir_is_locked(scfg_t* cfg, int dirnum)
{
	smb_t smb;
	if (!smb_init_dir(cfg, &smb, dirnum))
		return false;
	return smb_islocked(&smb);
}
