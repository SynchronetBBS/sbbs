/* Synchronet external program/door section and drop file routines */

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
#include "git_branch.h"
#include "git_hash.h"
#include "pcbdefs.hpp"
#include "qbbsdefs.hpp"
#include "uartdefs.h"

/****************************************************************************/
/* This is the external programs (doors) section of the bbs                 */
/* Return 1 if no externals available, 0 otherwise. 						*/
/****************************************************************************/
void sbbs_t::xtrn_sec(const char* section)
{
	bool invoked;
	exec_mod(&cfg.xtrnsec_mod, &invoked, "%s", section);
	if (!invoked)   // none configured, or no access
		bputs(text[ModuleNotAvailable]);
}

const char *hungupstr = "\1n\1h%s\1n hung up on \1h%s\1n %s\r\n";

static bool bbsdev_subtag_chars(const char* subtag, size_t len, int (*check)(int))
{
	for (size_t i = 0; i < len; i++)
		if (!check((unsigned char)subtag[i]))
			return false;
	return true;
}

static bool bbsdev_language_tag_valid(const char* tag)
{
	static const char* grandfathered[] = {
		"en-GB-oed", "i-ami", "i-bnn", "i-default", "i-enochian", "i-hak",
		"i-klingon", "i-lux", "i-mingo", "i-navajo", "i-pwn", "i-tao", "i-tay",
		"i-tsu", "sgn-BE-FR", "sgn-BE-NL", "sgn-CH-DE", "art-lojban", "cel-gaulish",
		"no-bok", "no-nyn", "zh-guoyu", "zh-hakka", "zh-min", "zh-min-nan", "zh-xiang",
		NULL
	};
	const char* parts[32];
	size_t lengths[32], count = 0, len, at = 0;
	const char* start;

	if (tag == NULL || (len = strlen(tag)) == 0 || len > 64)
		return false;
	for (size_t i = 0; grandfathered[i] != NULL; i++)
		if (stricmp(tag, grandfathered[i]) == 0)
			return true;
	start = tag;
	for (const char* p = tag;; p++) {
		if (*p != '-' && *p != 0) {
			if (!isalnum((unsigned char)*p))
				return false;
			continue;
		}
		if (p == start || (size_t)(p - start) > 8 || count >= 32)
			return false;
		parts[count] = start;
		lengths[count++] = (size_t)(p - start);
		if (*p == 0)
			break;
		start = p + 1;
	}
	if (lengths[0] == 1 && tolower((unsigned char)parts[0][0]) == 'x')
		return count > 1;
	if (!bbsdev_subtag_chars(parts[0], lengths[0], isalpha)
	    || lengths[0] < 2 || lengths[0] > 8)
		return false;
	at = 1;
	if (lengths[0] <= 3) {
		for (unsigned extlangs = 0; at < count && extlangs < 3 && lengths[at] == 3
		    && bbsdev_subtag_chars(parts[at], lengths[at], isalpha); extlangs++)
			at++;
	}
	if (at < count && lengths[at] == 4 && bbsdev_subtag_chars(parts[at], lengths[at], isalpha))
		at++;
	if (at < count && ((lengths[at] == 2 && bbsdev_subtag_chars(parts[at], lengths[at], isalpha))
	    || (lengths[at] == 3 && bbsdev_subtag_chars(parts[at], lengths[at], isdigit))))
		at++;
	while (at < count && ((lengths[at] >= 5 && bbsdev_subtag_chars(parts[at], lengths[at], isalnum))
	    || (lengths[at] == 4 && isdigit((unsigned char)parts[at][0])
	    && bbsdev_subtag_chars(parts[at] + 1, 3, isalnum))))
		at++;
	while (at < count && lengths[at] == 1
	    && tolower((unsigned char)parts[at][0]) != 'x') {
		at++;
		if (at == count || lengths[at] < 2)
			return false;
		while (at < count && lengths[at] >= 2)
			at++;
	}
	if (at < count && lengths[at] == 1 && tolower((unsigned char)parts[at][0]) == 'x')
		return at + 1 < count;
	return at == count;
}

static bool bbsdev_utf8_value_valid(const char* str)
{
	size_t len = strlen(str);
	enum unicode_codepoint first = UNICODE_UNDEFINED;
	enum unicode_codepoint last = UNICODE_UNDEFINED;
	for (size_t offset = 0; offset < len;) {
		enum unicode_codepoint cp;
		int char_len = utf8_getc(str + offset, len - offset, &cp);
		if (char_len < 1 || cp <= UNICODE_INFORMATION_SEPARATOR_ONE
		    || (cp >= UNICODE_DELETE && cp <= UNICODE_APPLICATION_PROGRAM_COMMAND))
			return false;
		if (first == UNICODE_UNDEFINED)
			first = cp;
		last = cp;
		offset += char_len;
	}
	return first != UNICODE_UNDEFINED
	    && !unicode_is_whitespace(first) && !unicode_is_whitespace(last);
}

static bool bbsdev_utf8_field(const char* src, char* dest, size_t size, bool allow_empty)
{
	if (src == NULL || size == 0)
		return false;
	if (*src == 0) {
		*dest = 0;
		return allow_empty;
	}
	if (strlen(src) >= size)
		return false;
	if (!str_is_ascii(src) && !utf8_str_is_valid(src)) {
		if (cp437_to_utf8_str(src, dest, size, /* min-char-val: */ '\x80') < 1)
			return false;
	} else
		strcpy(dest, src);
	return utf8_str_is_valid(dest) && bbsdev_utf8_value_valid(dest);
}

static bool bbsdev_write(FILE* fp, const char* const line[], size_t count)
{
	for (size_t i = 0; i < count; i++) {
		size_t len = strlen(line[i]);
		if (fwrite(line[i], 1, len, fp) != len || fwrite("\r\n", 1, 2, fp) != 2)
			return false;
	}
	if (fflush(fp) != 0)
		return false;
	return true;
}

/****************************************************************************/
/* DOORDROP.INI 1.0 (docs/doordrop_ini.md) value formatting					*/
/****************************************************************************/
#define DOORDROP_MAX_LINE   255

static bool doordrop_control(enum unicode_codepoint cp)
{
	return cp <= UNICODE_INFORMATION_SEPARATOR_ONE
	       || (cp >= UNICODE_DELETE && cp <= UNICODE_APPLICATION_PROGRAM_COMMAND)
	       || cp == UNICODE_LINE_SEPARATOR || cp == UNICODE_PARAGRAPH_SEPARATOR
	       || (cp >= UNICODE_LEFT_TO_RIGHT_EMBEDDING && cp <= UNICODE_RIGHT_TO_LEFT_OVERRIDE)
	       || (cp >= UNICODE_LEFT_TO_RIGHT_ISOLATE && cp <= UNICODE_POP_DIRECTIONAL_ISOLATE);
}

// Convert a stored (CP437 or UTF-8) string to a text value of at most 'max' bytes
static void doordrop_text(const char* src, char* dest, size_t max, bool utf8)
{
	size_t srclen = strlen(src);
	size_t len = 0;
	bool   src_utf8 = !str_is_ascii(src) && utf8_str_is_valid(src);

	for (size_t i = 0; i < srclen;) {
		enum unicode_codepoint cp;
		if (src_utf8) {
			int n = utf8_getc(src + i, srclen - i, &cp);
			if (n < 1)
				break;
			i += n;
		} else {
			uchar ch = src[i++];
			if (ch < 0x80)
				cp = (enum unicode_codepoint)ch;
			else
				cp = cp437_unicode_tbl[ch];
		}
		if (cp == UNICODE_NO_BREAK_SPACE)
			cp = UNICODE_SPACE;
		else if (doordrop_control(cp))
			cp = (enum unicode_codepoint)'?';
		char buf[UTF8_MAX_LEN];
		int  n = 1;
		if (cp < 0x80)
			buf[0] = (char)cp;
		else if (utf8) {
			n = utf8_putc(buf, sizeof buf, cp);
			if (n < 1) {
				buf[0] = '?';
				n = 1;
			}
		} else {
			uchar ch = (uchar)unicode_to_cp437(cp);
			// The CP437 glyphs that share the control code bytes aren't allowed in text values
			if (ch < ' ' || ch == (uchar)CP437_HOUSE || ch == (uchar)CP437_NO_BREAK_SPACE)
				ch = '?';
			buf[0] = (char)ch;
		}
		if (len + n > max)
			break;
		memcpy(dest + len, buf, n);
		len += n;
	}
	dest[len] = '\0';
	truncsp(dest);
	char* p = dest;
	SKIP_WHITESPACE(p);
	memmove(dest, p, strlen(p) + 1);
}

static bool doordrop_ascii(const char* str)
{
	if (*str == '\0')
		return false;
	for (; *str != '\0'; str++) {
		if (*str < 0x21 || *str > 0x7E)
			return false;
	}
	return true;
}

// Values that don't fit the line limit are left out
static void doordrop_put(FILE* fp, const char* key, const char* value)
{
	if (value == NULL || *value == '\0' || strlen(key) + 1 + strlen(value) > DOORDROP_MAX_LINE)
		return;
	fprintf(fp, "%s=%s\r\n", key, value);
}

static void doordrop_put_ascii(FILE* fp, const char* key, const char* value)
{
	if (value != NULL && doordrop_ascii(value))
		doordrop_put(fp, key, value);
}

static void doordrop_put_uint(FILE* fp, const char* key, uint64_t value)
{
	char str[32];
	snprintf(str, sizeof str, "%" PRIu64, value);
	doordrop_put(fp, key, str);
}

static void doordrop_put_text(FILE* fp, const char* key, const char* value, bool utf8, bool required = false)
{
	char str[DOORDROP_MAX_LINE + 1];
	doordrop_text(value == NULL ? "" : value, str, DOORDROP_MAX_LINE - strlen(key) - 1, utf8);
	if (*str == '\0' && required)
		SAFECOPY(str, "?");
	doordrop_put(fp, key, str);
}

static void doordrop_put_date(FILE* fp, const char* key, int year, int month, int day)
{
	char str[32];
	if (year < 1 || year > 9999 || month < 1 || month > 12 || day < 1 || day > 31)
		return;
	snprintf(str, sizeof str, "%04d-%02d-%02d", year, month, day);
	doordrop_put(fp, key, str);
}

static void doordrop_put_flags(FILE* fp, const char* key, uint32_t flags)
{
	char   str[64];
	size_t len = 0;
	for (int i = 0; i < 26; i++) {
		if (flags & (1UL << i))
			str[len++] = 'A' + i;
	}
	str[len] = '\0';
	doordrop_put(fp, key, str);
}

static const char* doordrop_charset(Terminal* term)
{
	switch (term->charset()) {
		case CHARSET_PETSCII:
			return "PETSCII";
		case CHARSET_UTF8:
			return "UTF-8";
		case CHARSET_ASCII:
			return "US-ASCII";
		default:
			return "CP437";
	}
}

// The start-up directory is shared by every node running a multiuser door
static uint32_t doordrop_misc(const scfg_t* cfg, const xtrn_t* xtrn)
{
	uint32_t misc = xtrn->misc;
	if (xtrn->type == XTRN_DOORDROP && (misc & XTRN_MULTIUSER) && cfg->sys_nodes > 1)
		misc &= ~XTRN_STARTUPDIR;
	return misc;
}

/****************************************************************************/
/* Convert from unix time (seconds since 1/70) to julian (days since 1900)	*/
/****************************************************************************/
int unixtojulian(time_t unix_time)
{
	int       days[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
	int       j;
	struct tm tm;

	if (localtime_r(&unix_time, &tm) == NULL)
		return 0;
	j = 36525L * (1900 + tm.tm_year);
	if (!(j % 100) && TM_MONTH(tm.tm_mon) < 3)
		j--;
	j = (j - (1900 * 36525)) / 100;
	j += tm.tm_mday + days[tm.tm_mon];
	return j;
}

/****************************************************************************/
/* Convert julian date into unix format 									*/
/****************************************************************************/
#ifdef __BORLANDC__
#pragma argsused
#endif
time_t juliantounix(uint j)
{
#if 0 /* julian time */
	int       days[2][12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334,
		                     0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335};
	long      temp;
	int       leap, counter;
	struct tm tm;

	if (!j)
		return 0L;

	tm.tm_year = ((100L * j) / 36525L) - 1900;
	temp = (long)date.da_year * 36525L;
	date.da_year += 1900;
	j -= temp / 100L;

	if (!(temp % 100)) {
		j++;
		leap = 1;
	}
	else
		leap = 0;

	for (date.da_mon = counter = 0; counter < 12; counter++)
		if (days[leap][counter] < j)
			date.da_mon = counter;

	date.da_day = j - days[leap][date.da_mon];
	date.da_mon++;  /* go from 0 to 1 based */

	curtime.ti_hour = curtime.ti_min = curtime.ti_sec = 0;
	return dostounix(&date, &curtime);
#else
	return (time_t)-1;
#endif
}

#ifdef __unix__
static void lfexpand(char *str, uint misc)
{
	char * p;
	char   newstr[1024];
	size_t len = 0;

	if (misc & XTRN_NATIVE)
		return;

	for (p = str; *p && len < sizeof(newstr) - 2; p++) {
		if (*p == '\n')
			newstr[len++] = '\r';
		newstr[len++] = *p;
	}

	newstr[len] = 0;
	strcpy(str, newstr);
}
#else
	#define lfexpand(str, misc)
#endif

/****************************************************************************/
/* Creates various types of xtrn (Doors, Chains, etc.) data (drop) files.	*/
/****************************************************************************/
bool sbbs_t::xtrndat(const char *name, const char *dropdir, uchar type, uint tleft
                     , uint misc, const xtrn_t* xtrn)
{
	char      str[1024], tmp2[128], *p;
	char      tmp[512];
	/* TODO: 16-bit i */
	int16_t   i;
	FILE*     fp;
	int32_t   l;
	struct tm tm;
	struct tm tl;
	uint max_files = user_downloads_per_day(&cfg, &useron);

	char      node_dir[MAX_PATH + 1];
	char      ctrl_dir[MAX_PATH + 1];
	char      data_dir[MAX_PATH + 1];
	char      exec_dir[MAX_PATH + 1];
	char      text_dir[MAX_PATH + 1];
	char      temp_dir[MAX_PATH + 1];

	SAFECOPY(node_dir, cfg.node_dir);
	SAFECOPY(ctrl_dir, cfg.ctrl_dir);
	SAFECOPY(data_dir, cfg.data_dir);
	SAFECOPY(exec_dir, cfg.exec_dir);
	SAFECOPY(text_dir, cfg.text_dir);
	SAFECOPY(temp_dir, cfg.temp_dir);

	if (!(misc & XTRN_NATIVE)) {
#ifdef _WIN32
		/* Put Micros~1 shortened paths in drop files when running 16-bit DOS programs */
		GetShortPathName(cfg.node_dir, node_dir, sizeof(node_dir));
		GetShortPathName(cfg.ctrl_dir, ctrl_dir, sizeof(ctrl_dir));
		GetShortPathName(cfg.data_dir, data_dir, sizeof(data_dir));
		GetShortPathName(cfg.exec_dir, exec_dir, sizeof(exec_dir));
		GetShortPathName(cfg.text_dir, text_dir, sizeof(text_dir));
		GetShortPathName(cfg.temp_dir, temp_dir, sizeof(temp_dir));
#elif defined(__linux__)
		if (startup->usedosemu) {
			/* These drive mappings must match the Linux/DOSEMU patch in xtrn.cpp: */
			SAFECOPY(node_dir, DOSEMU_NODE_DIR);
			SAFECOPY(ctrl_dir, DOSEMU_CTRL_DIR);
			SAFECOPY(data_dir, DOSEMU_DATA_DIR);
			SAFECOPY(exec_dir, DOSEMU_EXEC_DIR);
			SAFECOPY(text_dir, DOSEMU_TEXT_DIR);
			SAFECOPY(temp_dir, DOSEMU_TEMP_DIR);
		}
#endif
	}


	if (type == XTRN_SBBS) {   /* SBBS XTRN.DAT file */
		SAFECOPY(tmp, "XTRN.DAT");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT);
			return false;
		}

		safe_snprintf(str, sizeof(str), "%s\n%s\n%s\n%s\n"
		              , name                    /* User name */
		              , cfg.sys_name            /* System name */
		              , cfg.sys_op              /* Sysop name */
		              , cfg.sys_guru);          /* Guru name */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		safe_snprintf(str, sizeof(str), "%s\n%s\n%u\n%u\n%u\n%s\n%u\n%" PRIu64 "\n"
		              , ctrl_dir                /* Ctrl dir */
		              , data_dir                /* Data dir */
		              , cfg.sys_nodes           /* Total system nodes */
		              , cfg.node_num            /* Current node */
		              , tleft                   /* User Timeleft in seconds */
		              , (term->supports(ANSI))           /* User ANSI ? (Yes/Mono/No) */
		        ? (term->supports(COLOR))
		        ? "Yes":"Mono":"No"
		              , term->rows                    /* User Screen lines */
		              , user_available_credits(&useron)); /* User Credits */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		safe_snprintf(str, sizeof(str), "%u\n%u\n%s\n%c\n%u\n%s\n"
		              , useron.level            /* User main level */
		              , useron.level            /* User transfer level */
		              , getbirthmmddyy(&cfg, '/', useron.birth, tmp, sizeof(tmp)) /* User birthday (MM/DD/YY) */
		              , useron.gender ? useron.gender : '?' /* User gender (e.g. M, F) */
		              , useron.number           /* User number */
		              , useron.phone);          /* User phone number */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		safe_snprintf(str, sizeof(str), "%u\n%u\n%x\n%u\n%s\n%s\n"
		              "%s\n%s\n%s\n%s\n%s\n%s\n%lu\n"
		              , misc & (XTRN_STDIO | XTRN_CONIO) ? 0:cfg.com_port /* Com port or 0 if !FOSSIL */
		              , cfg.com_irq             /* Com IRQ */
		              , cfg.com_base            /* Com base in hex */
		              , dte_rate                /* Com rate */
		              , "Yes"                   /* Hardware flow ctrl Y/N */
		              , "Yes"                   /* Locked DTE rate Y/N */
		              , ""                      /* Modem initialization string */
		              , ""                      /* Modem special init string */
		              , ""                      /* Modem terminal mode init str */
		              , ""                      /* Modem dial string */
		              , ""                      /* Modem off-hook string */
		              , ""                      /* Modem answer string */
		              , 0L
		              );
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		SAFEPRINTF(str, "%u\n", cfg.total_xtrns);
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);           /* Total external programs */

		for (i = 0; i < cfg.total_xtrns; i++) {        /* Each program's name */
			if (useron_is_sysop() || chk_ar(cfg.xtrn[i]->ar, &useron, &client)) {
				SAFECOPY(str, cfg.xtrn[i]->name);
			} else
				str[0] = 0;                     /* Blank if no access */
			SAFECAT(str, "\n");
			lfexpand(str, misc);
			fwrite(str, strlen(str), 1, fp);
		}

		SAFEPRINTF2(str, "%s\n%s\n"
		            , u32toaf(useron.flags1, tmp) /* Main flags */
		            , u32toaf(useron.flags2, tmp2)  /* Transfer flags */
		            );
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		safe_snprintf(str, sizeof(str), "%s\n%s\n%x\n%s\n%s\n%s\n"
		              , u32toaf(useron.exempt, tmp) /* Exemptions */
		              , u32toaf(useron.rest, tmp2) /* Restrictions */
		              , useron.expire           /* Expiration date in unix form */
		              , useron.address          /* Address */
		              , useron.location         /* City/State */
		              , useron.zipcode          /* Zip/Postal code */
		              );
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		safe_snprintf(str, sizeof(str), "%s\n%s\n%d\n%s\n%u\n%s\n%s\n%s\n%s\n"
		              "%" PRIx32 "\n%d\n"
		              , u32toaf(useron.flags3, tmp) /* Flag set #3 */
		              , u32toaf(useron.flags4, tmp2) /* Flag set #4 */
		              , 0                       /* Time-slice type */
		              , useron.name             /* Real name/company */
		              , cur_rate                /* DCE rate */
		              , exec_dir
		              , text_dir
		              , temp_dir
		              , cfg.sys_id
		              , cfg.node_misc
		              , misc & (XTRN_STDIO | XTRN_CONIO) ? INVALID_SOCKET : client_socket_dup.load()
		              );
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		fclose(fp);
	}

	else if (type == XTRN_WWIV) {  /*	WWIV CHAIN.TXT File */
		SAFECOPY(tmp, "CHAIN.TXT");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT);
			return false;
		}

		safe_snprintf(str, sizeof(str), "%u\n%s\n%s\n%s\n%u\n%c\n"
		              , useron.number           /* User number */
		              , name                    /* User name */
		              , useron.name             /* User real name */
		              , nulstr                  /* User call sign */
		              , getage(&cfg, useron.birth) /* User age */
		              , useron.gender ? useron.gender : '?'); /* User gender (e.g. M, F) */
		strupr(str);
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		time_t t = useron.laston;
		localtime_r(&t, &tm);
		safe_snprintf(str, sizeof(str), "%" PRIu64 "\n%02u/%02u/%02u\n%u\n%d\n%u\n%u\n%u\n%d\n%u\n"
		              , user_available_credits(&useron) /* Gold */
		              , TM_MONTH(tm.tm_mon)     /* User last on date (MM/DD/YY) */
		              , tm.tm_mday, TM_YEAR(tm.tm_year)
		              , term->cols                    /* User screen width */
		              , term->rows                    /* User screen length */
		              , useron.level            /* User SL */
		              , 0                       /* Cosysop? */
		              , useron_is_sysop()       /* Sysop? (1/0) */
		              , term->supports(ANSI) /* ANSI ? (1/0) */
		              , online == ON_REMOTE);   /* Remote (1/0) */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		localtime_r(&logontime, &tm);
		safe_snprintf(str, sizeof(str), "%u\n%s\n%s\n%s\n%u\n%d\n%s\n%s\n"
		              "%u\n%u\n%" PRIu64 "\n%u\n%" PRIu64 "\n%u\n%s\n"
		              , MIN(tleft, INT16_MAX)   /* Time left in seconds */
		              , node_dir                /* Gfiles dir (log dir) */
		              , data_dir                /* Data dir */
		              , "node.log"              /* Name of log file */
		              , dte_rate                /* DTE rate */
		              , cfg.com_port            /* COM port number */
		              , cfg.sys_name            /* System name */
		              , cfg.sys_op              /* Sysop name */
		              , (tm.tm_hour * 60 * 60) + (tm.tm_min * 60) + tm.tm_sec /* Logon time (seconds past 12am) */
		              , timeon()                /* Time on this call (in seconds) */
		              , useron.ulb / 1024UL     /* User uploaded kbytes */
		              , useron.uls              /* User uploaded files */
		              , useron.dlb / 1024UL     /* User downloaded kbytes */
		              , useron.dls              /* User downloaded files */
		              , "8N1");                 /* Data, parity, stop bits */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		fclose(fp);
	}

	else if (type == XTRN_GAP || type == XTRN_DOOR_SYS) {    /* Gap DOOR.SYS File */
		SAFECOPY(tmp, "DOOR.SYS");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT);
			return false;
		}

		SAFEPRINTF(str, "COM%d:\n"
		           , online == ON_REMOTE ? cfg.com_port:0); /* 01: COM port - 0 if Local */

		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);
		/* Note about door.sys, line 2 (April-24-2005):
		   It *should* be the DCE rate (any number, including the popular modem
		   DCE rates of 14400, 28800, and 33600).  However, according to Deuce,
		   doors created with the DMlib door kit choke with "Error -25: Illegal
		   baud rate" if this isn't a valid FOSSIL baud (DTE) rate, so we're
		   changing this value to the DTE rate until/unless some other doors
		   have an issue with that. <sigh>
		*/
		safe_snprintf(str, sizeof(str), "%u\n%u\n%u\n%u\n%c\n%c\n%c\n%c\n"
		              , dte_rate /* was cur_rate */		/* 02: DCE rate, see note above */
		              , 8                       /* 03: Data bits */
		              , cfg.node_num            /* 04: Node number */
		              , dte_rate                /* 05: DTE rate */
		              , (misc & XTRN_NODISPLAY) ? 'N': 'Y' /* 06: Screen display */
		              , 'Y'                     /* 07: Printer toggle */
		              , 'Y'                     /* 08: Page bell */
		              , (startup->sound.answer[0] && !sound_muted(&cfg)) ? 'Y' : 'N'); /* 09: Caller alarm, as PCBOARD.SYS (#1251) */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		safe_snprintf(str, sizeof(str), "%s\n%s\n%s\n%s\n%s\n"
		              , name                    /* 10: User name */
		              , useron.location         /* 11: User location */
		              , useron.phone            /* 12: User home phone */
		              , useron.phone            /* 13: User work/data phone */
		              , useron.pass);           /* 14: User password */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		time_t t = useron.laston;
		localtime_r(&t, &tm);
		safe_snprintf(str, sizeof(str), "%u\n%u\n%02u/%02u/%02u\n%u\n%u\n%s\n"
		              , useron.level            /* 15: User security level */
		              , MIN(useron.logons, INT16_MAX) /* 16: User total logons */
		              , TM_MONTH(tm.tm_mon)     /* 17: User last on date */
		              , tm.tm_mday, TM_YEAR(tm.tm_year)
		              , MIN(tleft, INT16_MAX)   /* 18: User time left in sec */
		              , MIN((tleft / 60), INT16_MAX) /* 19: User time left in min */
		              , term->charset() == CHARSET_ASCII     /* 20: GR if ANSI */
		        ? "7E" : (term->supports(ANSI) ? "GR" : "NG"));
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		t = useron.expire;
		localtime_r(&t, &tm);
		safe_snprintf(str, sizeof(str), "%u\n%c\n%s\n%u\n%02u/%02u/%02u\n%u\n%c\n%u\n%u\n"
		              , term->rows                    /* 21: User screen length */
		              , (useron.misc & EXPERT) ? 'Y':'N' /* 22: Expert? (Y/N) */
		              , u32toaf(useron.flags1, tmp2) /* 23: Registered conferences */
		              , 0                       /* 24: Conference came from */
		              , TM_MONTH(tm.tm_mon)     /* 25: User expiration date (MM/DD/YY) */
		              , tm.tm_mday, TM_YEAR(tm.tm_year)
		              , useron.number           /* 26: User number */
		              , useron.prot             /* 27: Default protocol */
		              , useron.uls              /* 28: User total uploads */
		              , useron.dls);            /* 29: User total downloads */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		t = getnextevent(&cfg, NULL);
		localtime_r(&t, &tm);
		safe_snprintf(str, sizeof(str), "%" PRIu64 "\n%" PRIu64 "\n"
		              , useron.btoday / 1024                     /* 30: Kbytes downloaded today */
		              , user_available_credits(&useron) / 1024UL /* 31: Max Kbytes to download today */
		              );
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		if (type == XTRN_DOOR_SYS) { // 52-line variant
			safe_snprintf(str, sizeof(str), "%s\n%s\n%s\n%s"
			              "\n%s\n%02d:%02d\n%c\n"
			              , getbirthmmddyy(&cfg, '/', useron.birth, tmp, sizeof(tmp)) /* 32: User birthday (MM/DD/YY) */
			              , node_dir                /* 33: Path to MAIN directory */
			              , data_dir                /* 34: Path to GEN directory */
			              , cfg.sys_op              /* 35: Sysop name */
			              , useron.handle           /* 36: Alias name */
			              , tm.tm_hour              /* 37: Event time HH:MM */
			              , tm.tm_min
			              , 'Y');                   /* 38: Error correcting connection */
			lfexpand(str, misc);
			fwrite(str, strlen(str), 1, fp);

			localtime_r(&ns_time, &tm);
			safe_snprintf(str, sizeof(str), "%c\n%c\n%u\n%" PRIu32 "\n%02d/%02d/%02d\n"
			              , (term->flags() & (NO_EXASCII | ANSI | COLOR)) == ANSI
			        ? 'Y':'N'                       /* 39: ANSI supported but NG mode */
			              , 'Y'                     /* 40: Use record locking */
			              , cfg.color[clr_external] /* 41: BBS default color */
			              , MIN(useron.min, INT16_MAX) /* 42: Time credits in minutes */
			              , TM_MONTH(tm.tm_mon)     /* 43: File new-scan date */
			              , tm.tm_mday
			              , TM_YEAR(tm.tm_year));
			lfexpand(str, misc);
			fwrite(str, strlen(str), 1, fp);

			localtime_r(&logontime, &tm);
			localtime32(&useron.laston, &tl);
			safe_snprintf(str, sizeof(str), "%02d:%02d\n%02d:%02d\n%u\n%u\n%" PRIu64 "\n"
			              "%"  PRIu64 "\n%s\n%u\n%u\n"
			              , tm.tm_hour              /* 44: Time of this call */
			              , tm.tm_min
			              , tl.tm_hour              /* 45: Time of last call */
			              , tl.tm_min
			              , MIN(max_files, INT16_MAX) /* 46: Max daily files available */
			              , useron.ptoday           /* 47: Files downloaded so far today */
			              , useron.ulb / 1024UL     /* 48: Total Kbytes uploaded */
			              , useron.dlb / 1024UL     /* 49: Total Kbytes downloaded */
			              , useron.comment          /* 50: User comment */
			              , 0                       /* 51: Total doors opened */
			              , MIN(useron.posts, INT16_MAX)); /* 52: User message left */
			lfexpand(str, misc);
			fwrite(str, strlen(str), 1, fp);
		} else { // 31-line variant, followed by 21 blank lines
			for (i = 0; i < 21; ++i) {
				if (!(misc & XTRN_NATIVE))
					fputc('\r', fp);
				fputc('\n', fp);
			}
		}
		fclose(fp);
	}

	else if (type == XTRN_RBBS || type == XTRN_RBBS1) {
		if (type == XTRN_RBBS) {
			SAFEPRINTF(tmp, "DORINFO%X.DEF", cfg.node_num);   /* support 1-F */
		} else {
			SAFECOPY(tmp, "DORINFO1.DEF");
		}
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT);
			return false;
		}

		SAFECOPY(tmp, cfg.sys_op);
		p = strchr(tmp, ' ');
		if (p)
			*(p++) = 0;
		else
			p = (char*)nulstr;

		safe_snprintf(str, sizeof(str), "%s\n%s\n%s\nCOM%d\n%u BAUD,N,8,1\n%u\n"
		              , cfg.sys_name            /* Name of BBS */
		              , tmp                     /* Sysop's firstname */
		              , p                       /* Sysop's lastname */
		              , online == ON_REMOTE ? cfg.com_port:0 /* COM port number, 0 if local */
		              , dte_rate                /* DTE rate */
		              , 0);                     /* Network type */
		strupr(str);
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		SAFECOPY(tmp, name);
		p = strchr(tmp, ' ');
		if (p)
			*(p++) = 0;
		else
			p = (char*)nulstr;
		safe_snprintf(str, sizeof(str), "%s\n%s\n%s\n%d\n%u\n%u\n"
		              , tmp                     /* User's firstname */
		              , p                       /* User's lastname */
		              , useron.location         /* User's city */
		              , term->supports(ANSI)    /* 1=ANSI 0=ASCII */
		              , useron.level            /* Security level */
		              , MIN((tleft / 60), INT16_MAX)); /* Time left in minutes */
		strupr(str);
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		fclose(fp);

		SAFECOPY(tmp, "EXITINFO.BBS");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC);
			return false;
		}
		getstats_cached(&cfg, 0, &stats);
		QBBS::exitinfo exitinfo{};
		exitinfo.BaudRate = (uint16_t)dte_rate;
		exitinfo.SysInfo.CallCount = stats.logons;
		exitinfo.UserInfo.Name = name;
		exitinfo.UserInfo.Location = useron.location;
		exitinfo.UserInfo.DataPhone = useron.phone;
		exitinfo.UserInfo.HomePhone = useron.phone;
		localtime32(&useron.laston, &tm);
		SAFEPRINTF2(tmp, "%02d:%02d", tm.tm_hour, tm.tm_min);
		exitinfo.UserInfo.LastTime = tmp;
		SAFEPRINTF3(tmp, "%02u/%02u/%02u", TM_MONTH(tm.tm_mon), tm.tm_mday, TM_YEAR(tm.tm_year));
		exitinfo.UserInfo.LastDate = tmp;
		if (useron.misc & DELETED)
			exitinfo.UserInfo.Attrib |= QBBS::USER_ATTRIB_DELETED;
		if (useron.misc & CLRSCRN)
			exitinfo.UserInfo.Attrib |= QBBS::USER_ATTRIB_CLRSCRN;
		if (useron.misc & UPAUSE)
			exitinfo.UserInfo.Attrib |= QBBS::USER_ATTRIB_MORE;
		if (term->supports(ANSI))
			exitinfo.UserInfo.Attrib |= QBBS::USER_ATTRIB_ANSI;
		if (useron.gender == 'F')
			exitinfo.UserInfo.Attrib |= QBBS::USER_ATTRIB_FEMALE;
		exitinfo.UserInfo.Flags = useron.flags1;
		exitinfo.UserInfo.TimesPosted = useron.posts;
		exitinfo.UserInfo.SecLvl = useron.level;
		exitinfo.UserInfo.Ups = useron.uls;
		exitinfo.UserInfo.Downs = useron.dls;
		exitinfo.UserInfo.UpK = (uint16_t)(useron.ulb / 1024UL);
		exitinfo.UserInfo.DownK = (uint16_t)(useron.dlb / 1024UL);
		exitinfo.UserInfo.TodayK = (uint16_t)(logon_dlb / 1024UL);
		exitinfo.UserInfo.ScreenLength = (int16_t)term->rows;
		localtime_r(&logontime, &tm);
		SAFEPRINTF2(tmp, "%02d:%02d", tm.tm_hour, tm.tm_min);
		exitinfo.LoginTime = tmp;
		SAFEPRINTF3(tmp, "%02u/%02u/%02u", TM_MONTH(tm.tm_mon), tm.tm_mday, TM_YEAR(tm.tm_year));
		exitinfo.LoginDate = tmp;
		exitinfo.TimeLimit = cfg.level_timepercall[useron.level];
		exitinfo.Credit = (uint32_t)MIN(useron.cdt, UINT32_MAX);
		exitinfo.UserRecNum = useron.number;
		exitinfo.WantChat = (sys_status & SS_SYSPAGE);
		exitinfo.ScreenClear = (useron.misc & CLRSCRN);
		exitinfo.MorePrompts = (useron.misc & UPAUSE);
		exitinfo.GraphicsMode = !(term->charset() == CHARSET_ASCII);
		exitinfo.ExternEdit = (useron.xedit);
		exitinfo.ScreenLength = (int16_t)term->rows;
		exitinfo.MNP_Connect = true;
		exitinfo.ANSI_Capable = term->supports(ANSI);
		exitinfo.RIP_Active = term->supports(RIP);

		fwrite(&exitinfo, sizeof(exitinfo), 1, fp);
		fclose(fp);
	}

	else if (type == XTRN_WILDCAT) { /* WildCat CALLINFO.BBS File */
		SAFECOPY(tmp, "CALLINFO.BBS");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT);
			return false;
		}

		if (online == ON_LOCAL)
			i = 5;
		else
			switch (dte_rate) {
				case 300:
					i = 1;
					break;
				case 1200:
					i = 2;
					break;
				case 2400:
					i = 0;
					break;
				case 9600:
					i = 3;
					break;
				case 19200:
					i = 4;
					break;
				case 38400:
					i = 6;
					break;
				default:
					i = 7;
					break;
			}
		safe_snprintf(str, sizeof(str), "%s\n%u\n%s\n%u\n%u\n%s\n%s\n%u\n"
		              , name                    /* User name */
		              , i                       /* DTE rate */
		              , useron.location         /* User location */
		              , useron.level            /* Security level */
		              , MIN((tleft / 60), INT16_MAX) /* Time left in min */
		              , term->supports(ANSI) ? "COLOR":"MONO" /* ANSI ??? */
		              , useron.pass             /* Password */
		              , useron.number);         /* User number */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		localtime_r(&now, &tm);
		safe_snprintf(str, sizeof(str), "%u\n%02d:%02d\n%02d:%02d %02d/%02d/%02d\n%s\n"
		              , MIN(tleft, INT16_MAX) /* Time left in seconds */
		              , tm.tm_hour, tm.tm_min /* Current time HH:MM */
		              , tm.tm_hour, tm.tm_min /* Current time and date HH:MM */
		              , TM_MONTH(tm.tm_mon), tm.tm_mday /* MM/DD/YY */
		              , TM_YEAR(tm.tm_year)
		              , nulstr);                /* Conferences with access */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		localtime32(&useron.laston, &tm);
		safe_snprintf(str, sizeof(str), "%u\n%u\n%" PRIu64 "\n%" PRIu64 "\n%s\n%02u/%02u/%02u %02u:%02u\n"
		              , useron.dtoday           /* Daily download total */
		              , max_files               /* Max download files */
		              , useron.btoday / 1024    /* Daily download k total */
		              , user_available_credits(&useron) / 1024 /* Max download k total */
		              , useron.phone            /* User phone number */
		              , TM_MONTH(tm.tm_mon)     /* Last on date and time ("MM/DD/YY  HH:MM") */
		              , tm.tm_mday, TM_YEAR(tm.tm_year)
		              , tm.tm_hour
		              , tm.tm_min);
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		localtime_r(&ns_time, &tm);
		safe_snprintf(str, sizeof(str), "%s\n%s\n%02d/%02d/%02d\n%u\n%u\n%u"
		              "\n%u\n%u\n"
		              , useron.misc & EXPERT    /* Expert or Novice mode */
		        ? "EXPERT":"NOVICE"
		              , "All"                   /* Transfer Protocol */
		              , TM_MONTH(tm.tm_mon), tm.tm_mday /* File new-scan date */
		              , TM_YEAR(tm.tm_year)     /* in MM/DD/YY */
		              , useron.logons           /* Total logons */
		              , term->rows                    /* Screen length */
		              , 0                       /* Highest message read */
		              , useron.uls              /* Total files uploaded */
		              , useron.dls);            /* Total files downloaded */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		safe_snprintf(str, sizeof(str), "%u\n%s\nCOM%u\n%s\n%u\n%s\n%s\n"
		              , 8                       /* Data bits */
		              , online == ON_LOCAL?"LOCAL":"REMOTE" /* Online local or remote */
		              , cfg.com_port            /* COMx port */
		              , getbirthmmddyy(&cfg, '/', useron.birth, tmp, sizeof(tmp)) /* User birthday (MM/DD/YY) */
		              , dte_rate                /* DTE rate */
		              , "FALSE"                 /* Already connected? */
		              , "Normal Connection");   /* Normal or ARQ connect */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		localtime_r(&now, &tm);
		safe_snprintf(str, sizeof(str), "%02d/%02d/%02d %02d:%02d\n%u\n%u\n"
		              , TM_MONTH(tm.tm_mon), tm.tm_mday /* Current date MM/DD/YY */
		              , TM_YEAR(tm.tm_year)
		              , tm.tm_hour, tm.tm_min   /* Current time HH:MM */
		              , cfg.node_num            /* Node number */
		              , 0);                     /* Door number */
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		fclose(fp);
	}

	else if (type == XTRN_PCBOARD) { /* PCBoard Files */
		SAFECOPY(tmp, "PCBOARD.SYS");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC);
			return false;
		}
		PCBoard::sys sys{};
		sys.Screen = !(misc & XTRN_NODISPLAY);
		sys.PageBell = sys_status & SS_SYSPAGE;
		sys.Alarm = startup->sound.answer[0] && !sound_muted(&cfg);
		sys.ErrorCorrected = true;
		sys.GraphicsMode = term->charset() == CHARSET_ASCII ? 'N' : 'Y';
		sys.UserNetStatus = (thisnode.misc & NODE_POFF) ? 'U' : 'A'; /* Node chat status ([A]vailable or [U]navailable) */
		SAFEPRINTF(tmp, "%u", dte_rate);
		sys.ModemSpeed = tmp;
		sys.CarrierSpeed = connection;
		sys.UserRecNo = useron.number;
		SAFECOPY(tmp, name);
		p = strchr(tmp, ' ');
		if (p)
			*p = 0;
		sys.FirstName = tmp;
		sys.Password = useron.pass;
		if (localtime_r(&logontime, &tm) != NULL)
			sys.LogonMinute = (tm.tm_hour * 60) + tm.tm_min;
		SAFEPRINTF2(tmp, "%02d:%02d", tm.tm_hour, tm.tm_min);
		sys.LogonTime = tmp;
		now = time(NULL);
		sys.TimeUsed = -(int16_t)(((now - starttime) / 60) + (time_t)useron.ttoday);/* Negative minutes used */
		sys.PwrdTimeAllowed = cfg.level_timepercall[useron.level];
		// 32767 means "unlimited" to PCBoard, a useful saturation value here
		sys.MaxKBytesAllowed = (int16_t)MIN(user_available_credits(&useron) / 1024, (uint64_t)INT16_MAX);
		sys.Name = name;
		sys.MinutesLeft = (int16_t)(tleft / 60);
		sys.NodeNum = (uint8_t)cfg.node_num;
		sys.EventTime = "00:00";
		sys.UseAnsi = term->supports(ANSI);
		sys.YesChar = yes_key();
		sys.NoChar = no_key();
		sys.Conference = (char)curgrp;
		sys.Conference2 = cursubnum;

		fwrite(&sys, sizeof(sys), 1, fp);
		fclose(fp);

		SAFECOPY(tmp, "USERS.SYS");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC);
			return false;
		}
		PCBoard::usersys user{};
		user.hdr.Version = PCBoard::Version;
		user.hdr.SizeOfRec = sizeof(user.fixed);
		SAFECOPY(user.fixed.Name, name);
		SAFECOPY(user.fixed.City, useron.location);
		SAFECOPY(user.fixed.Password, useron.pass);
		SAFECOPY(user.fixed.BusDataPhone, useron.phone);
		SAFECOPY(user.fixed.HomeVoicePhone, useron.phone);
		user.fixed.ExpertMode = INT_TO_BOOL(useron.misc & EXPERT);
		user.fixed.Protocol = useron.prot;
		user.fixed.SecurityLevel = useron.level;
		user.fixed.NumTimesOn = useron.logons;
		user.fixed.PageLen = (uint8_t)term->rows;
		user.fixed.NumUploads = useron.uls;
		user.fixed.NumDownloads = useron.dls;
		user.fixed.DailyDnldBytes = (uint32_t)logon_dlb;
		SAFECOPY(user.fixed.UserComment, useron.note);
		SAFECOPY(user.fixed.SysopComment, useron.comment);
		user.fixed.ElapsedTimeOn = (int16_t)(now - starttime) / 60;
		user.fixed.RegExpDate = unixtojulian(useron.expire);
		user.fixed.ExpSecurityLevel = cfg.expired_level;
		user.fixed.LastConference = cursubnum;
		user.fixed.ulTotDnldBytes = (uint32_t)MIN(useron.dlb, UINT32_MAX);
		user.fixed.ulTotUpldBytes = (uint32_t)MIN(useron.ulb, UINT32_MAX);
		user.fixed.DeleteFlag = INT_TO_BOOL(useron.misc & DELETED);
		user.fixed.RecNum = useron.number;
		user.fixed.MsgsLeft = useron.posts + useron.emails + useron.fbacks;
		if (useron.misc & CLRSCRN)
			user.fixed.PackedFlags |= PCBoard::USER_FLAG_MSGCLEAR;

		fwrite(&user, sizeof(user), 1, fp);
		fclose(fp);
	}

	else if (type == XTRN_SPITFIRE) {   /* SpitFire SFDOORS.DAT File */
		SAFECOPY(tmp, "SFDOORS.DAT");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT);
			return false;
		}

		now = time(NULL);
		if (localtime_r(&now, &tm) == NULL)
			l = 0;
		else
			l = (((tm.tm_hour * 60) + tm.tm_min) * 60) + tm.tm_sec;

		SAFECOPY(tmp, name);
		if ((p = strchr(tmp, ' ')) != NULL)
			*p = 0;

		safe_snprintf(str, sizeof(str), "%u\n%s\n%s\n%s\n%u\n%u\n%u\n%" PRId32 "\n"
		              , useron.number           /* User number */
		              , name                    /* User name */
		              , useron.pass             /* Password */
		              , tmp                     /* User's first name */
		              , dte_rate                /* DTE Rate */
		              , cfg.com_port            /* COM Port */
		              , MIN((tleft / 60), INT16_MAX) /* Time left in minutes */
		              , l                       /* Seconds since midnight (now) */
		              );
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		if (localtime_r(&logontime, &tm) == NULL)
			l = 0;
		else
			l = (((tm.tm_hour * 60) + tm.tm_min) * 60) + tm.tm_sec;

		safe_snprintf(str, sizeof(str), "%s\n%s\n%u\n%u\n%u\n%u\n%" PRId32 "\n%" PRIu64 "\n%s\n"
		              "%s\n%s\n%u\n%s\n%u\n%u\n%u\n%u\n%u\n%" PRIu64 "\n%" PRIu64 "\n"
		              "%" PRIu64 "\n%" PRIu64 "\n%s\n%s\n"
		              , dropdir
		              , term->supports(ANSI) ? "TRUE":"FALSE" /* ANSI ? True or False */
		              , useron.level            /* Security level */
		              , useron.uls              /* Total uploads */
		              , useron.dls              /* Total downloads */
		              , cfg.level_timepercall[useron.level]/* Minutes allowed this call */
		              , l                       /* Secs since midnight (logon) */
		              , (uint64_t)(starttime - logontime) /* Extra time in seconds */
		              , "FALSE"                 /* Sysop next? */
		              , "FALSE"                 /* From Front-end? */
		              , "FALSE"                 /* Software Flow Control? */
		              , dte_rate                /* DTE Rate */
		              , "FALSE"                 /* Error correcting connection? */
		              , 0                       /* Current conference */
		              , 0                       /* Current file dir */
		              , cfg.node_num            /* Node number */
		              , max_files               /* Downloads allowed per day */
		              , useron.dtoday           /* Downloads already this day */
		              , user_available_credits(&useron) /* Download bytes allowed/day */
		              , useron.btoday           /* Downloaded bytes already today */
		              , useron.ulb / 1024L      /* Kbytes uploaded */
		              , useron.dlb / 1024L      /* Kbytes downloaded */
		              , useron.phone            /* Phone Number */
		              , useron.location         /* City, State */
		              );
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		fclose(fp);
	}

	else if (type == XTRN_SR) { /* Solar Realms DOORFILE.SR */
		SAFECOPY(tmp, "DOORFILE.SR");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT);
			return false;
		}

		/* from SRE0994B's SRDOOR.DOC:
		 * The main change from 3.1 was the addition of line 8,
		 * the "Real Name" line.  This line will be used in the
		 * future for BRE's "dupe-checking" feature.
		 */
		safe_snprintf(str, sizeof(str), "%s\n%d \n%d\n%u\n%u\n%u\n%u\n%s\n"
		              , name                    // Complete name or handle of user
		              , term->supports(ANSI) // ANSI status:  1 = yes, 0 = no, -1 = don't know
		              , !(term->charset() == CHARSET_ASCII) // IBM Graphic characters:  1 = yes, 0 = no, -1 = unknown
		              , term->rows                    // Page length of screen, in lines.  Assume 25 if unknown
		              , dte_rate                // Baud Rate:  300, 1200, 2400, 9600, 19200, etc.
		              , online == ON_LOCAL ? 0:cfg.com_port // Com Port:  1, 2, 3, or 4.
		              , MIN((tleft / 60), INT16_MAX) // Time Limit:  (in minutes); -1 if unknown.
		              , useron.name             // Real name (the same as line 1 if not known)
		              );
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);
		fclose(fp);
	}

	else if (type == XTRN_TRIBBS) { /* TRIBBS.SYS */
		SAFECOPY(tmp, "TRIBBS.SYS");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT);
			return false;
		}

		safe_snprintf(str, sizeof(str), "%u\n%s\n%s\n%u\n%c\n%c\n%u\n%s\n%s\n%s\n"
		              , useron.number           /* User's record number */
		              , name                    /* User's name */
		              , useron.pass             /* User's password */
		              , useron.level            /* User's level */
		              , useron.misc & EXPERT ? 'Y':'N' /* Expert? */
		              , term->supports(ANSI) ? 'Y':'N' /* ANSI? */
		              , MIN((tleft / 60), INT16_MAX) /* Minutes left */
		              , useron.phone            /* User's phone number */
		              , useron.location         /* User's city and state */
		              , getbirthmmddyy(&cfg, '/', useron.birth, tmp, sizeof(tmp)) /* User's birth date (MM/DD/YY) */
		              );
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);

		safe_snprintf(str, sizeof(str), "%u\n%u\n%u\n%u\n%c\n%c\n%s\n%s\n%s\n"
		              , cfg.node_num            /* Node number */
		              , cfg.com_port            /* Serial port */
		              , online == ON_LOCAL ? 0:cur_rate /* Baud rate */
		              , dte_rate                /* Locked rate */
		              , 'Y'
		              , 'Y'                     /* Error correcting connection */
		              , cfg.sys_name            /* Board's name */
		              , cfg.sys_op              /* Sysop's name */
		              , useron.handle           /* User's alias */
		              );
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);
		fclose(fp);
	}

	else if (type == XTRN_DOOR32) { /* DOOR32.SYS */
		SAFECOPY(tmp, "DOOR32.SYS");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC | O_TEXT);
			return false;
		}

		safe_snprintf(str, sizeof(str), "%d\n%d\n%u\n%s%c\n%d\n%s\n%s\n%d\n%d\n%d\n%d\n"
			, misc & (XTRN_STDIO | XTRN_CONIO) ? 0 /* Local */ : 2 /* Telnet */
			, misc & (XTRN_STDIO | XTRN_CONIO) ? INVALID_SOCKET : client_socket_dup.load()
			, dte_rate
			, VERSION_NOTICE, REVISION
			, useron.number
			, useron.name
			, name
			, useron.level
			, tleft / 60
			, term->supports(ANSI)
			, cfg.node_num);
		lfexpand(str, misc);
		fwrite(str, strlen(str), 1, fp);
		fclose(fp);
	}

	else if (type == XTRN_BBSDEV) { /* BBSDEV.DRP 1.0 */
		int file;
		char line[19][1024]{};
		const char* lines[19];
		for (size_t n = 0; n < sizeof(lines) / sizeof(lines[0]); n++)
			lines[n] = line[n];

		SAFECOPY(line[0], "1.0");
		if (misc & XTRN_CONIO) {
			lprintf(LOG_ERR, "BBSDEV.DRP does not support Windows console interception");
			return false;
		}
		if (misc & XTRN_STDIO)
			SAFECOPY(line[1], "stdio");
		else if (misc & XTRN_NATIVE) {
			if (online == ON_LOCAL)
				SAFECOPY(line[1], "local");
			else {
				SOCKET sock = client_socket_dup.load();
				if (!passthru_thread_running || sock == INVALID_SOCKET) {
					lprintf(LOG_ERR, "BBSDEV.DRP socket communication requested without an inherited socket");
					return false;
				}
				SAFECOPY(line[1], "socket");
				snprintf(line[2], sizeof(line[2]), "%" PRIu64, (uint64_t)sock);
			}
		} else if (misc & XTRN_UART) {
			lprintf(LOG_ERR, "BBSDEV.DRP UART communication is unavailable: Synchronet has no valid UART configuration");
			return false;
		} else {
			uint com_port = (uchar)cfg.com_port;
			SAFECOPY(line[1], "fossil");
			snprintf(line[2], sizeof(line[2]), "%u", com_port ? com_port - 1 : 0);
		}

		if (!bbsdev_utf8_field(useron.alias, line[3], sizeof(line[3]), false)) {
			lprintf(LOG_ERR, "Invalid BBSDEV.DRP user alias");
			return false;
		}
		snprintf(line[4], sizeof(line[4]), "%u:%" PRId32, useron.number, useron.firston);
		snprintf(line[5], sizeof(line[5]), "%u", MAX(1, MIN(term->cols, UINT16_MAX)));
		snprintf(line[6], sizeof(line[6]), "%u", MAX(1, MIN(term->rows, UINT16_MAX)));
		SAFECOPY(line[7], term->supports(ANSI) ? "Y" : "N");
		SAFECOPY(line[8], term->supports(RIP) ? "Y" : "N");
		term->cterm_version_str(line[9], sizeof(line[9]));
		if (!user_is_sysop(&useron)) {
			time_t deadline = time(NULL) + tleft;
			struct tm utc;
			if (gmtime_r(&deadline, &utc) == NULL
			    || strftime(line[10], sizeof(line[10]), "%Y-%m-%dT%H:%M:%SZ", &utc) == 0) {
				lprintf(LOG_ERR, "Unable to format BBSDEV.DRP UTC deadline");
				return false;
			}
		}
		if (!(misc & XTRN_BIN))
			SAFECOPY(line[11], "IBM437");
		else if (term->charset() == CHARSET_CP437)
			SAFECOPY(line[11], "IBM437");
		else
			SAFECOPY(line[11], term->charset_str());
		SAFECOPY(line[12], bbsdev_language_tag_valid(useron.lang) ? useron.lang : "und");
		snprintf(tmp, sizeof(tmp), "Synchronet %s%c", VERSION, REVISION);
		if (!bbsdev_utf8_field(tmp, line[13], sizeof(line[13]), false)
		    || !bbsdev_utf8_field(cfg.sys_name, line[14], sizeof(line[14]), false)
		    || !bbsdev_utf8_field(cfg.sys_op, line[15], sizeof(line[15]), false)) {
			lprintf(LOG_ERR, "Invalid BBSDEV.DRP BBS identification field");
			return false;
		}
		if (user_is_sysop(&useron))
			SAFECOPY(line[16], "sysop");
		else
			snprintf(line[16], sizeof(line[16]), "%u", useron.level);
		snprintf(line[17], sizeof(line[17]), "%u", cfg.node_num);
		SAFECOPY(line[18], misc & XTRN_NODISPLAY ? "N" : "Y");

		SAFECOPY(tmp, "BBSDEV.DRP");
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
#if defined(_WIN32)
		/* A retained debugging copy from the previous run is read-only. */
		(void)CHMOD(str, _S_IREAD | _S_IWRITE);
#else
		(void)CHMOD(str, S_IRUSR | S_IWUSR);
#endif
		(void)removecase(str);
		if ((fp = fnopen(&file, str, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY);
			return false;
		}
		bool write_ok = bbsdev_write(fp, lines, sizeof(lines) / sizeof(lines[0]));
		if (fclose(fp) != 0)
			write_ok = false;
		if (!write_ok) {
			errormsg(WHERE, ERR_WRITE, str, 0);
			fremove(WHERE, str);
			return false;
		}
#if defined(_WIN32)
		int chmod_result = CHMOD(str, _S_IREAD);
#else
		int chmod_result = CHMOD(str, S_IRUSR);
#endif
		if (chmod_result != 0) {
			errormsg(WHERE, ERR_WRITE, str, errno);
			fremove(WHERE, str);
			return false;
		}
	}

	else if (type == XTRN_DOORDROP) { /* DOORDROP.INI 1.0 */
		bool        utf8 = (misc & XTRN_UTF8) != 0;
		const char* comm_type;
		SOCKET      sock = INVALID_SOCKET;

		if (misc & XTRN_CONIO) {
			lprintf(LOG_ERR, "DOORDROP.INI does not support Windows console interception");
			return false;
		}
		if (misc & XTRN_STDIO)
			comm_type = "stdio";
		else if (misc & XTRN_NATIVE) {
			if (online == ON_LOCAL)
				comm_type = "local";
			else {
				sock = client_socket_dup.load();
				if (!passthru_thread_running || sock == INVALID_SOCKET) {
					lprintf(LOG_ERR, "DOORDROP.INI socket communication requested without an inherited socket");
					return false;
				}
				comm_type = "socket";
			}
		} else if (misc & XTRN_UART)
			comm_type = "uart";
		else
			comm_type = "fossil";
		bool local = strcmp(comm_type, "local") == 0;

		char file_time[32];
		now = time(NULL);
		if (localtime_r(&now, &tm) == NULL) {
			lprintf(LOG_ERR, "Unable to format DOORDROP.INI file time");
			return false;
		}
		{
			int    offset = smb_tzutc(sys_timezone(&cfg));
			size_t len = strftime(file_time, sizeof file_time, "%Y-%m-%dT%H:%M:%S", &tm);
			snprintf(file_time + len, sizeof file_time - len, "%c%02d:%02d"
			         , offset < 0 ? '-' : '+', abs(offset) / 60, abs(offset) % 60);
		}

		SAFECOPY(tmp, "DOORDROP.INI");
		if (misc & XTRN_LWRCASE)
			strlwr(tmp);
		SAFEPRINTF2(str, "%s%s", dropdir, tmp);
		(void)removecase(str);
		if ((fp = fnopen(NULL, str, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY)) == NULL) {
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY);
			return false;
		}
#if !defined(_WIN32)
		(void)CHMOD(str, S_IRUSR | S_IWUSR);
#endif
		char val[DOORDROP_MAX_LINE + 1];

		char writer[128];
		snprintf(writer, sizeof writer, "Synchronet v%s%c (%s/%s)", VERSION, REVISION, GIT_BRANCH, GIT_HASH);
		fprintf(fp, "%s\r\n", written_by(val, sizeof val, writer));
		fprintf(fp, "[file]\r\n");
		if (utf8)
			doordrop_put(fp, "FILE_UTF8", "1");
		doordrop_put(fp, "FILE_TIME", file_time);

		fprintf(fp, "[system]\r\n");
		snprintf(val, sizeof val, "Synchronet %s%c", VERSION, REVISION);
		doordrop_put_text(fp, "SYS_SOFTWARE", val, utf8, /* required: */ true);
		doordrop_put(fp, "SYS_VENDOR", "SBBS");
		snprintf(val, sizeof val, "%s%c", VERSION, REVISION);
		doordrop_put(fp, "SYS_VERSION", val);
		doordrop_put_text(fp, "SYS_NAME", cfg.sys_name, utf8, /* required: */ true);
		doordrop_put_text(fp, "SYS_OP", cfg.sys_op, utf8, /* required: */ true);
		doordrop_put_uint(fp, "SYS_NODE_NUM", cfg.node_num);
		doordrop_put_uint(fp, "SYS_NODE_COUNT", cfg.sys_nodes);
		doordrop_put_ascii(fp, "SYS_QWKID", cfg.sys_id);
		doordrop_put_ascii(fp, "SYS_HOSTNAME", startup->host_name);
		val[0] = '\0';
		for (int n = 0; n < cfg.total_faddrs; n++) {
			char addr[64];
			if (n > 0)
				SAFECAT(val, ",");
			SAFECAT(val, smb_faddrtoa(&cfg.faddr[n], addr));
		}
		doordrop_put_ascii(fp, "SYS_FTN_ADDR", val);
		doordrop_put_text(fp, "SYS_LOCATION", cfg.sys_location, utf8);
		if (sysop_available(&cfg))
			doordrop_put(fp, "SYS_OP_AVAILABLE", "1");
		doordrop_put(fp, "SYS_DATE_FORMAT"
		             , cfg.sys_date_fmt == DDMMYY ? "dmy" : cfg.sys_date_fmt == YYMMDD ? "ymd" : "mdy");

		fprintf(fp, "[comm]\r\n");
		doordrop_put(fp, "COMM_TYPE", comm_type);
		doordrop_put(fp, "COMM_CHARSET", (misc & XTRN_BIN) ? doordrop_charset(term) : "CP437");
		if (sock != INVALID_SOCKET)
			doordrop_put_uint(fp, "COMM_HANDLE", (uint64_t)sock);
		if (strcmp(comm_type, "fossil") == 0 || strcmp(comm_type, "uart") == 0) {
			doordrop_put_uint(fp, "COMM_PORT", cfg.com_port);
			if (strcmp(comm_type, "uart") == 0) {
				doordrop_put_uint(fp, "UART_BASE", UART_COM1_IO_BASE);
				doordrop_put_uint(fp, "UART_IRQ", UART_COM1_IRQ);
			}
			if (dte_rate)
				doordrop_put_uint(fp, "COMM_RATE", dte_rate);
		}

		if (useron.number) {
			bool dialup = stricmp(telnet_terminal, "sexpots") == 0;
			fprintf(fp, "[user]\r\n");
			doordrop_put_text(fp, "USER_ALIAS", useron.alias, utf8, /* required: */ true);
			doordrop_put_uint(fp, "USER_NUMBER", useron.number);
			snprintf(val, sizeof val, "%u-%" PRId32, useron.number, useron.firston);
			doordrop_put(fp, "USER_KEY", val);
			doordrop_put(fp, "USER_ROLE", user_is_guest(&useron) ? "guest" : user_is_sysop(&useron) ? "sysop" : "user");
			SAFECOPY(val, useron.lang);
			REPLACE_CHARS(val, '_', '-', p);
			if (bbsdev_language_tag_valid(val))
				doordrop_put(fp, "USER_LANG", val);
			doordrop_put_text(fp, "USER_REALNAME", useron.name, utf8);
			doordrop_put_text(fp, "USER_LOCATION", useron.location, utf8);
			if (useron.birth[0] != '\0')
				doordrop_put_date(fp, "USER_BIRTHDATE", getbirthyear(&cfg, useron.birth)
				                  , getbirthmonth(&cfg, useron.birth), getbirthday(&cfg, useron.birth));
			if (useron.gender > ' ') {
				char gender[2] = { (char)useron.gender, '\0' };
				doordrop_put_text(fp, "USER_GENDER", gender, utf8);
			}
			if (!local) {
				if (dialup) {
					if (stricmp(cid, "Unknown") != 0)
						doordrop_put_ascii(fp, "USER_CALLER_ID", cid);
				} else {
					doordrop_put_ascii(fp, "USER_IP", client_ipaddr);
					if (strcmp(client_name, STR_NO_HOSTNAME) != 0)
						doordrop_put_ascii(fp, "USER_HOSTNAME", client_name);
				}
				if (dialup)
					doordrop_put(fp, "USER_PROTOCOL", "serial");
				else if (stricmp(client.protocol, "Telnet") == 0 || stricmp(client.protocol, "RLogin") == 0
				         || stricmp(client.protocol, "SSH") == 0 || stricmp(client.protocol, "Raw") == 0) {
					SAFECOPY(val, client.protocol);
					strlwr(val);
					doordrop_put(fp, "USER_PROTOCOL", val);
				}
			}
			doordrop_put_text(fp, "USER_HANDLE", useron.handle, utf8);
			doordrop_put_ascii(fp, "USER_EMAIL", usermailaddr(&cfg, val
			                                                  , (cfg.inetmail_misc & NMAIL_ALIAS) || (useron.rest & UREST_REAL_NAME)
			        ? useron.alias : useron.name));
			doordrop_put_ascii(fp, "USER_NETMAIL", useron.netmail);
		}

		fprintf(fp, "[terminal]\r\n");
		doordrop_put_uint(fp, "TERM_COLS", term->cols > 0 ? term->cols : TERM_COLS_DEFAULT);
		doordrop_put_uint(fp, "TERM_ROWS", term->rows > 0 ? term->rows : TERM_ROWS_DEFAULT);
		const char* term_type = term->charset() == CHARSET_PETSCII ? "petscii" : term->supports(ANSI) ? "ansi" : "dumb";
		doordrop_put(fp, "TERM_TYPE", term_type);
		if (strcmp(term_type, "ansi") == 0 && term->supports(RIP))
			doordrop_put(fp, "TERM_RIP", "unknown");
		doordrop_put(fp, "TERM_CHARSET", doordrop_charset(term));
		if (term->supports(ANSI) && !term->supports(COLOR))
			doordrop_put(fp, "TERM_MONO", "1");
		if (term->supports(SWAP_DELETE))
			doordrop_put(fp, "TERM_BACKSPACE", "127");
		if (!local) {
			// The type the client sent, not the one answer() synthesized when it sent none
			if (stricmp(client.protocol, "Telnet") == 0)
				SAFECOPY(val, telnet_terminal);
			else if (stricmp(client.protocol, "RLogin") == 0) {
				SAFECOPY(val, rlogin_term);
				truncstr(val, "/");
			} else
				SAFECOPY(val, terminal);
			doordrop_put_ascii(fp, "TERM_TERMINFO", val);
		}
		if (term->cterm_version != 0) {
			doordrop_put(fp, "TERM_CTERM", term->cterm_version_str(val, sizeof val));
			doordrop_put(fp, "TERM_DOORWAY", "1");
		}
		if (term->supports(ICE_COLOR))
			doordrop_put(fp, "TERM_BRIGHT_BG", "1");
		if (term->palette)
			doordrop_put(fp, "TERM_PALETTE", "1");
		if (term->palette_ext)
			doordrop_put(fp, "TERM_PALETTE_EXT", "1");
		if (term->colors > 16)
			doordrop_put_uint(fp, "TERM_COLORS", term->colors);
		if (term->supports(MOUSE))
			doordrop_put(fp, "TERM_MOUSE", "1");
		if (term->sixel)
			doordrop_put(fp, "TERM_SIXEL", "1");
		if (term->ppm)
			doordrop_put(fp, "TERM_PPM", "1");
		if (term->jxl)
			doordrop_put(fp, "TERM_JXL", "1");
		if (term->audio_files)
			doordrop_put(fp, "TERM_SNDFILE", "1");

		fprintf(fp, "[session]\r\n");
		if (!user_is_sysop(&useron)) {
			uint64_t left = tleft;
			bool     limited = true;
			if (xtrn != nullptr && (xtrn->misc & XTRN_FREETIME)) {
				// The user's clock stops while in the door
				limited = xtrn->maxtime != 0;
				left = xtrn->maxtime * 60;
				if (event_time) {
					uint64_t until_event = event_time > now ? (uint64_t)(event_time - now) : 0;
					if (!limited || until_event < left)
						left = until_event;
					limited = true;
				}
			}
			if (limited)
				doordrop_put_uint(fp, "TIME_LEFT", left);
		}
		SAFECOPY(val, temp_dir);
		if (*lastchar(val) == '/' || *lastchar(val) == '\\')
			*lastchar(val) = '\0';
		for (p = val; *p != '\0' && !iscntrl((uchar)*p); p++)
			;
		if (*p == '\0')
			doordrop_put(fp, "TEMP_DIR", val);
		if (misc & XTRN_NODISPLAY)
			doordrop_put(fp, "LOCAL_DISPLAY", "0");
		uint idle_limit = (xtrn != nullptr && xtrn->max_inactivity > 0) ? xtrn->max_inactivity : max_socket_inactivity.load();
		if (idle_limit > 0)
			doordrop_put_uint(fp, "IDLE_LIMIT", idle_limit);

		if (xtrn != nullptr) {
			fprintf(fp, "[door]\r\n");
			doordrop_put_ascii(fp, "DOOR_CODE", xtrn->code);
			doordrop_put_text(fp, "DOOR_NAME", xtrn->name, utf8);
		}

		fprintf(fp, "[preferences]\r\n");
		if (useron.misc & NO_SOUND)
			doordrop_put(fp, "PREF_SOUND", "0");
		if (!(useron.misc & MOUSE))
			doordrop_put(fp, "PREF_MOUSE", "0");
		if (!(useron.misc & UPAUSE))
			doordrop_put(fp, "PREF_PAUSE", "0");
		if (useron.misc & EXPERT)
			doordrop_put(fp, "PREF_EXPERT", "1");
		if (thisnode.misc & NODE_POFF)
			doordrop_put(fp, "PREF_PAGEABLE", "0");
		if (useron.chat & CHAT_NOACT)
			doordrop_put(fp, "PREF_ALERTS", "0");
		if (thisnode.status == NODE_QUIET)
			doordrop_put(fp, "PREF_QUIET", "1");

		fprintf(fp, "[x-sbbs]\r\n");
		if (useron.number) {
			doordrop_put_uint(fp, "X_SBBS_LEVEL", useron.level);
			doordrop_put_flags(fp, "X_SBBS_FLAGS1", useron.flags1);
			doordrop_put_flags(fp, "X_SBBS_FLAGS2", useron.flags2);
			doordrop_put_flags(fp, "X_SBBS_FLAGS3", useron.flags3);
			doordrop_put_flags(fp, "X_SBBS_FLAGS4", useron.flags4);
			doordrop_put_flags(fp, "X_SBBS_EXEMPT", useron.exempt);
			doordrop_put_flags(fp, "X_SBBS_REST", useron.rest);
			time_t expire = useron.expire;
			if (expire && localtime_r(&expire, &tm) != NULL)
				doordrop_put_date(fp, "X_SBBS_EXPIRE", 1900 + tm.tm_year, 1 + tm.tm_mon, tm.tm_mday);
			doordrop_put_uint(fp, "X_SBBS_MINUTES", useron.min);
			doordrop_put_uint(fp, "X_SBBS_CREDITS", useron.cdt);
			doordrop_put_uint(fp, "X_SBBS_FREE_CREDITS", useron.freecdt);
		}
		if (xtrn != nullptr && xtrn->sec < cfg.total_xtrnsecs)
			doordrop_put_ascii(fp, "X_SBBS_SECTION", cfg.xtrnsec[xtrn->sec]->code);

		bool write_ok = !ferror(fp);
		if (fclose(fp) != 0)
			write_ok = false;
		if (!write_ok) {
			errormsg(WHERE, ERR_WRITE, str, 0);
			fremove(WHERE, str);
			return false;
		}
	}

	else if (type)
		errormsg(WHERE, ERR_CHK, "Drop file type", type);

	return type == XTRN_NONE || type <= XTRN_DOORDROP;

}

/****************************************************************************/
/* Reads in MODUSER.DAT, EXITINFO.BBS, or DOOR.SYS and modify the current	*/
/* user's values.                                                           */
/****************************************************************************/
void sbbs_t::moduserdat(uint xtrnnum)
{
	char     str[256], path[256], c, startup[MAX_PATH + 1];
	char     tmp[512];
	/* TODO: I don't really like a 16-bit i */
	uint16_t i;
	int      mod;
	int      file;
	FILE *   stream;

	SAFEPRINTF(startup, "%s/", cfg.xtrn[xtrnnum]->path);
	if (cfg.xtrn[xtrnnum]->type == XTRN_RBBS || cfg.xtrn[xtrnnum]->type == XTRN_RBBS1) {
		SAFEPRINTF(path, "%sEXITINFO.BBS", xtrn_dropdir(cfg.xtrn[xtrnnum], startup, sizeof(startup)));
		fexistcase(path);
		if ((file = nopen(path, O_RDONLY)) != -1) {
			lseek(file, 361, SEEK_SET);
			if (read(file, &useron.flags1, 4) != 4) /* Flags */
				errormsg(WHERE, ERR_READ, path, 4);
			putuserflags(useron.number, USER_FLAGS1, useron.flags1);
			lseek(file, 373, SEEK_SET);
			if (read(file, &i, 2) != 2)        /* SecLvl */
				errormsg(WHERE, ERR_READ, path, 2);
			if (i < SYSOP_LEVEL) {
				useron.level = (uint8_t)i;
				putuserdec32(useron.number, USER_LEVEL, useron.level);
			}
			close(file);
			remove(path);
		}
		return;
	}
	else if (cfg.xtrn[xtrnnum]->type == XTRN_GAP || cfg.xtrn[xtrnnum]->type == XTRN_DOOR_SYS) {
		SAFEPRINTF(path, "%sDOOR.SYS", xtrn_dropdir(cfg.xtrn[xtrnnum], startup, sizeof(startup)));
		fexistcase(path);
		if ((stream = fopen(path, "rb")) != NULL) {
			for (i = 0; i < 15; i++)           /* skip first 14 lines */
				if (!fgets(str, 128, stream))
					break;
			if (i == 15 && IS_DIGIT(str[0])) {
				mod = atoi(str);
				if (mod < SYSOP_LEVEL) {
					useron.level = (char)mod;
					putuserdec32(useron.number, USER_LEVEL, useron.level);
				}
			}

			for (; i < 23; i++)
				if (!fgets(str, 128, stream))
					break;
			if (i == 23) {                     /* set main flags */
				useron.flags1 = aftou32(str);
				putuserflags(useron.number, USER_FLAGS1, useron.flags1);
			}

			for (; i < 25; i++)
				if (!fgets(str, 128, stream))
					break;
			if (i == 25 && IS_DIGIT(str[0]) && IS_DIGIT(str[1])
			    && (str[2] == '/' || str[2] == '-') /* xx/xx/xx or xx-xx-xx */
			    && IS_DIGIT(str[3]) && IS_DIGIT(str[4])
			    && (str[5] == '/' || str[5] == '-')
			    && IS_DIGIT(str[6]) && IS_DIGIT(str[7])) { /* valid expire date */
				useron.expire = dstrtounix(MMDDYY, str);
				putuserdatetime(useron.number, USER_EXPIRE, useron.expire);
			}

			for (; i < 29; i++)                  /* line 29, total downloaded files */
				if (!fgets(str, 128, stream))
					break;
			if (i == 29) {
				truncsp(str);
				useron.dls = atoi(str);
				putuserdec32(useron.number, USER_DLS, useron.dls);
			}

			if (fgets(str, 128, stream)) {     /* line 30, Kbytes downloaded today */
				i++;
				truncsp(str);
				/* We write this line as a running total, so only the increase
				   over the value we gave the door counts as its downloads. */
				int64_t kbytes = strtoll(str, NULL, 10);
				if (kbytes > 0 && kbytes <= INT64_MAX / 1024) {
					int64_t bytes = (kbytes * 1024) - (int64_t)useron.btoday;
					if (bytes > 0) {
						useron.dlb = adjustuserval(&cfg, &useron, USER_DLB, bytes);
						subtract_cdt(&cfg, &useron, bytes);
					}
				}
			}

			if (cfg.xtrn[xtrnnum]->type == XTRN_DOOR_SYS) {
				for (; i < 42; i++)
					if (!fgets(str, 128, stream))
						break;
				if (i == 42 && IS_DIGIT(str[0])) { /* Time Credits in Minutes */
					useron.min = atol(str);
					putuserdec32(useron.number, USER_MIN, useron.min);
				}
			}

			fclose(stream);
		}
		return;
	}

	else if (cfg.xtrn[xtrnnum]->type == XTRN_PCBOARD) {
		SAFEPRINTF(path, "%sUSERS.SYS", xtrn_dropdir(cfg.xtrn[xtrnnum], startup, sizeof(startup)));
		fexistcase(path);
		if ((file = nopen(path, O_RDONLY)) != -1) {
			lseek(file, 39, SEEK_SET);
			if (read(file, &c, 1) != 1)
				c = 0;
			if (c == 1) {   /* file has been updated */
				lseek(file, 105, SEEK_CUR);   /* read security level */
				if (read(file, &i, 2) != 2) {
					close(file);
					errormsg(WHERE, ERR_READ, path, 2);
					return;
				}
				i = LE_INT(i);
				if (i < SYSOP_LEVEL) {
					useron.level = (uint8_t)i;
					putuserdec32(useron.number, USER_LEVEL, useron.level);
				}
				lseek(file, 75, SEEK_CUR);    /* read in expiration date */
				if (read(file, &i, 2) != 2) {  /* convert from julian to unix */
					close(file);
					errormsg(WHERE, ERR_READ, path, 2);
					return;
				}
				i = LE_INT(i);
				useron.expire = (time32_t)juliantounix(i);
				putuserdatetime(useron.number, USER_EXPIRE, useron.expire);
			}
			close(file);
		}
		return;
	}

	SAFEPRINTF(path, "%sMODUSER.DAT", xtrn_dropdir(cfg.xtrn[xtrnnum], startup, sizeof(startup)));
	fexistcase(path);
	if ((stream = fopen(path, "rb")) != NULL) {           /* File exists */
		if (fgets(str, 81, stream) && (mod = atol(str)) != 0) {
			ultoac(mod > 0L ? mod : -mod, tmp);        /* put commas in the # */
			SAFECOPY(str, "Credit Adjustment: ");
			if (mod < 0L)
				SAFECAT(str, "-");                   /* negative, put '-' */
			SAFECAT(str, tmp);
			if (mod > 0L) {
				SAFECOPY(tmp, "$+");
			} else {
				SAFECOPY(tmp, "$-");
			}
			logline(tmp, str);
			if (mod > 0L)          /* always add to real cdt */
				useron.cdt = adjustuserval(&cfg, &useron, USER_CDT, mod);
			else
				subtract_cdt(&cfg, &useron, -mod); /* subtract from free cdt first */
		}
		if (fgets(str, 81, stream)) {      /* main level */
			mod = atoi(str);
			if (IS_DIGIT(str[0]) && mod < SYSOP_LEVEL) {
				useron.level = (uchar)mod;
				putuserdec32(useron.number, USER_LEVEL, useron.level);
			}
		}
		if (fgets(str, 81, stream) == NULL) /* was transfer level, now ignored */
			*str = '\0';
		if (fgets(str, 81, stream)) {      /* flags #1 */
			if (strchr(str, '-'))         /* remove flags */
				useron.flags1 &= ~aftou32(str);
			else                        /* add flags */
				useron.flags1 |= aftou32(str);
			putuserflags(useron.number, USER_FLAGS1, useron.flags1);
		}

		if (fgets(str, 81, stream)) {      /* flags #2 */
			if (strchr(str, '-'))         /* remove flags */
				useron.flags2 &= ~aftou32(str);
			else                        /* add flags */
				useron.flags2 |= aftou32(str);
			putuserflags(useron.number, USER_FLAGS2, useron.flags2);
		}

		if (fgets(str, 81, stream)) {      /* exemptions */
			if (strchr(str, '-'))
				useron.exempt &= ~aftou32(str);
			else
				useron.exempt |= aftou32(str);
			putuserflags(useron.number, USER_EXEMPT, useron.exempt);
		}
		if (fgets(str, 81, stream)) {      /* restrictions */
			if (strchr(str, '-'))
				useron.rest &= ~aftou32(str);
			else
				useron.rest |= aftou32(str);
			putuserflags(useron.number, USER_REST, useron.rest);
		}
		if (fgets(str, 81, stream)) {      /* Expiration date */
			if (isxdigit(str[0]))
				putuserdatetime(useron.number, USER_EXPIRE, ahtoul(str));
		}
		if (fgets(str, 81, stream)) {      /* additional minutes */
			mod = atol(str);
			if (mod) {
				llprintf("*+", "Minute Adjustment: %s", ultoac(mod, tmp));
				useron.min = (uint32_t)adjustuserval(&cfg, &useron, USER_MIN, mod);
			}
		}
		if (fgets(str, 81, stream)) {      /* flags #3 */
			if (strchr(str, '-'))         /* remove flags */
				useron.flags3 &= ~aftou32(str);
			else                        /* add flags */
				useron.flags3 |= aftou32(str);
			putuserflags(useron.number, USER_FLAGS3, useron.flags3);
		}

		if (fgets(str, 81, stream)) {      /* flags #4 */
			if (strchr(str, '-'))         /* remove flags */
				useron.flags4 &= ~aftou32(str);
			else                        /* add flags */
				useron.flags4 |= aftou32(str);
			putuserflags(useron.number, USER_FLAGS4, useron.flags4);
		}

		if (fgets(str, 81, stream)) {      /* flags #1 to REMOVE only */
			useron.flags1 &= ~aftou32(str);
			putuserflags(useron.number, USER_FLAGS1, useron.flags1);
		}
		if (fgets(str, 81, stream)) {      /* flags #2 to REMOVE only */
			useron.flags2 &= ~aftou32(str);
			putuserflags(useron.number, USER_FLAGS2, useron.flags2);
		}
		if (fgets(str, 81, stream)) {      /* flags #3 to REMOVE only */
			useron.flags3 &= ~aftou32(str);
			putuserflags(useron.number, USER_FLAGS3, useron.flags3);
		}
		if (fgets(str, 81, stream)) {      /* flags #4 to REMOVE only */
			useron.flags4 &= ~aftou32(str);
			putuserflags(useron.number, USER_FLAGS4, useron.flags4);
		}
		if (fgets(str, 81, stream)) {      /* exemptions to remove */
			useron.exempt &= ~aftou32(str);
			putuserflags(useron.number, USER_EXEMPT, useron.exempt);
		}
		if (fgets(str, 81, stream)) {      /* restrictions to remove */
			useron.rest &= ~aftou32(str);
			putuserflags(useron.number, USER_REST, useron.rest);
		}

		fclose(stream);
		remove(path);
	}
}

const char* sbbs_t::xtrn_dropdir(const xtrn_t* xtrn, char* buf, size_t maxlen)
{
	const char* p = cfg.node_dir;
	uint32_t    misc = doordrop_misc(&cfg, xtrn);
	if (misc & XTRN_STARTUPDIR)
		p = xtrn->path;
	else if (misc & XTRN_TEMP_DIR)
		p = cfg.temp_dir;
	char path[MAX_PATH + 1];
	SAFECOPY(path, p);
	backslash(path);
	strncpy(buf, path, maxlen);
	buf[maxlen - 1] = 0;
	return buf;
}

/****************************************************************************/
/* The path a DOS program sees for the drop file written at host_path,		*/
/* in the drop file directory that dir_misc selects (XTRN_STARTUPDIR,		*/
/* XTRN_TEMP_DIR, else the node directory)									*/
/****************************************************************************/
bool sbbs_t::dos_drop_path(const char* host_path, uint32_t dir_misc, const char* dos_startup_dir, char* buf, size_t size)
{
#if defined(__linux__)
	if (dir_misc & XTRN_STARTUPDIR)
		snprintf(buf, size, "%s%s", dos_startup_dir, getfname(host_path));
	else if (dir_misc & XTRN_TEMP_DIR)
		snprintf(buf, size, "%s%s", DOSEMU_TEMP_DIR, getfname(host_path));
	else
		snprintf(buf, size, "%s\\%s", DOSEMU_NODE_DRIVE, getfname(host_path));
#elif defined(__FreeBSD__)
	if (dir_misc & XTRN_STARTUPDIR)
		snprintf(buf, size, "%s%s", DOSCMD_XTRN_DIR, getfname(host_path));
	else if (dir_misc & XTRN_TEMP_DIR)
		snprintf(buf, size, "%s%s", DOSCMD_TEMP_DIR, getfname(host_path));
	else
		snprintf(buf, size, "%s%s", DOSCMD_NODE_DIR, getfname(host_path));
#elif defined(_WIN32)
	if (GetShortPathName(host_path, buf, size) == 0) {
		errormsg(WHERE, ERR_CHK, host_path, 0);
		return false;
	}
#else
	strlcpy(buf, host_path, size);
#endif
	return true;
}

/****************************************************************************/
/* This function handles configured external program execution. 			*/
/****************************************************************************/
bool sbbs_t::exec_xtrn(uint xtrnnum, bool user_event)
{
	char   str[256], path[MAX_PATH + 1], dropdir[MAX_PATH + 1], name[32], c;
	int    i;
	int    tleft, mode;
	node_t node;
	time_t start, end;

	if (!chk_ar(cfg.xtrn[xtrnnum]->run_ar, &useron, &client)
	    || !chk_ar(cfg.xtrnsec[cfg.xtrn[xtrnnum]->sec]->ar, &useron, &client)) {
		bputs(text[CantRunThatProgram]);
		return false;
	}
	if (cfg.xtrn[xtrnnum]->type == XTRN_BBSDEV && (cfg.xtrn[xtrnnum]->misc & XTRN_UART)) {
		lprintf(LOG_ERR, "BBSDEV.DRP UART communication is unavailable: Synchronet has no valid UART configuration");
		bputs(text[CantRunThatProgram]);
		return false;
	}
	if ((cfg.xtrn[xtrnnum]->type == XTRN_BBSDEV || cfg.xtrn[xtrnnum]->type == XTRN_DOORDROP)
	    && ((cfg.xtrn[xtrnnum]->misc & XTRN_CONIO)
	    || cfg.xtrn[xtrnnum]->cmd[0] == '*' || cfg.xtrn[xtrnnum]->cmd[0] == '?')) {
		lprintf(LOG_ERR, "%s requires a child process and a supported communication method: %s"
		        , cfg.xtrn[xtrnnum]->type == XTRN_BBSDEV ? "BBSDEV.DRP" : "DOORDROP.INI", cfg.xtrn[xtrnnum]->name);
		bputs(text[CantRunThatProgram]);
		return false;
	}

	if (cfg.xtrn[xtrnnum]->cost && !(useron.exempt & UEXEMPT_XTRN_COST)) {
		if (cfg.xtrn[xtrnnum]->cost > user_available_credits(&useron)) {
			bputs(text[NotEnoughCredits]);
			pause();
			return false;
		}
		subtract_cdt(&cfg, &useron, cfg.xtrn[xtrnnum]->cost);
	}

	bool invoked;
	if (exec_mod(&cfg.prextrn_mod, &invoked, "%s", cfg.xtrn[xtrnnum]->code) != 0 && invoked)
		return false;

	if (!(cfg.xtrn[xtrnnum]->misc & XTRN_MULTIUSER)) {
		for (i = 1; i <= cfg.sys_nodes; i++) {
			getnodedat(i, &node);
			c = i;
			if ((node.status == NODE_INUSE || node.status == NODE_QUIET)
			    && node.action == NODE_XTRN && node.aux == (xtrnnum + 1)) {
				if (node.status == NODE_QUIET) {
					SAFECOPY(str, cfg.sys_guru);
					c = cfg.sys_nodes + 1;
				}
				else if (node.misc & NODE_ANON) {
					SAFECOPY(str, text[UNKNOWN_USER]);
				} else
					username(&cfg, node.useron, str);
				bprintf(text[UserRunningXtrn], str
				        , cfg.xtrn[xtrnnum]->name, c);
				pause();
				break;
			}
		}
		if (i <= cfg.sys_nodes)
			return false;
	}

	for (i = 0; i < cfg.total_events; ++i) {
		if (strcmp(cfg.event[i]->xtrn, cfg.xtrn[xtrnnum]->code) != 0)
			continue;
		if (fexist(event_running_filename(str, sizeof str, i))) {
			bprintf(text[NodeStatusEventLimbo], cfg.event[i]->node);
			pause();
			return false;
		}
	}

	if (cfg.xtrn[xtrnnum]->misc & XTRN_CLS)
		cls();

	if (cfg.xtrn[xtrnnum]->misc & XTRN_TEMP_DIR)
		delfiles(cfg.temp_dir, ALLFILES);
	xtrn_dropdir(cfg.xtrn[xtrnnum], dropdir, sizeof(dropdir));
	SAFECOPY(path, dropdir);

	switch (cfg.xtrn[xtrnnum]->type) {
			case XTRN_WWIV:
				SAFECOPY(name, "CHAIN.TXT");
				break;
			case XTRN_DOOR_SYS:
				SAFECOPY(name, "DOOR.SYS");
				break;
			case XTRN_RBBS:
				SAFEPRINTF(name, "DORINFO%X.DEF", cfg.node_num);
				break;
			case XTRN_RBBS1:
				SAFECOPY(name, "DORINFO1.DEF");
				break;
			case XTRN_WILDCAT:
				SAFECOPY(name, "CALLINFO.BBS");
				break;
			case XTRN_PCBOARD:
				SAFECOPY(name, "PCBOARD.SYS");
				break;
			case XTRN_SR:
				SAFECOPY(name, "DOORFILE.SR");
				break;
			case XTRN_TRIBBS:
				SAFECOPY(name, "TRIBBS.SYS");
				break;
			case XTRN_DOOR32:
				SAFECOPY(name, "DOOR32.SYS");
				break;
			case XTRN_BBSDEV:
				SAFECOPY(name, "BBSDEV.DRP");
				break;
			case XTRN_DOORDROP:
				SAFECOPY(name, "DOORDROP.INI");
				break;
			default:
				SAFECOPY(name, "XTRN.DAT");
				break;
	}
	if ((cfg.xtrn[xtrnnum]->misc & XTRN_LWRCASE) && cfg.xtrn[xtrnnum]->type != XTRN_BBSDEV)
		strlwr(name);
	SAFECAT(path, name);
	bool drop_env = cfg.xtrn[xtrnnum]->type == XTRN_BBSDEV || cfg.xtrn[xtrnnum]->type == XTRN_DOORDROP;
	if (drop_env && !isabspath(path)) {
		lprintf(LOG_ERR, "Drop file path is not absolute: %s", path);
		return false;
	}
	if (cfg.xtrn[xtrnnum]->misc & XTRN_REALNAME) {
		SAFECOPY(name, useron.name);
	} else {
		SAFECOPY(name, useron.alias);
	}
	gettimeleft(cfg.xtrn[xtrnnum]->misc & XTRN_CHKTIME ? true:false);
	tleft = timeleft + (cfg.xtrn[xtrnnum]->textra * 60);
	if (cfg.xtrn[xtrnnum]->maxtime && tleft > (cfg.xtrn[xtrnnum]->maxtime * 60))
		tleft = (cfg.xtrn[xtrnnum]->maxtime * 60);
	if (!xtrndat(name, dropdir, cfg.xtrn[xtrnnum]->type, tleft, cfg.xtrn[xtrnnum]->misc, cfg.xtrn[xtrnnum]))
		return false;
	if (!online)
		return false;
	llprintf("X-", "Executing external %s: %s"
	         , user_event ? "user event" : "program"
	         , cfg.xtrn[xtrnnum]->name);
	if (cfg.xtrn[xtrnnum]->cmd[0] != '?' &&  cfg.xtrn[xtrnnum]->cmd[0] != '*' && logfile_fp != NULL) {
		fclose(logfile_fp);
		logfile_fp = NULL;
	}

	SAFEPRINTF(str, "%shangup.now", cfg.node_dir);
	(void)removecase(str);

	mode = 0;
	if (cfg.xtrn[xtrnnum]->misc & XTRN_SH)
		mode |= EX_SH;
	if (cfg.xtrn[xtrnnum]->misc & XTRN_STDIO)
		mode |= EX_STDIO;
	else if (cfg.xtrn[xtrnnum]->misc & XTRN_CONIO)
		mode |= EX_CONIO;
	else if (cfg.xtrn[xtrnnum]->misc & XTRN_UART)
		mode |= EX_UART;
	else if (cfg.xtrn[xtrnnum]->misc & XTRN_FOSSIL)
		mode |= EX_FOSSIL;
	mode |= (cfg.xtrn[xtrnnum]->misc & (XTRN_BIN | XTRN_CHKTIME | XTRN_NATIVE | XTRN_NOECHO | XTRN_NODISPLAY | XTRN_WWIVCOLOR));
	if (cfg.xtrn[xtrnnum]->type == XTRN_DOORDROP)
		mode |= EX_NOECHO;
	if (cfg.xtrn[xtrnnum]->misc & XTRN_MODUSERDAT) {        /* Delete MODUSER.DAT */
		SAFEPRINTF(str, "%sMODUSER.DAT", dropdir);    /* if for some weird  */
		(void)removecase(str);                      /* reason it's there  */
	}

	char     drop_file[MAX_PATH + 1];
	char     startup_dir[MAX_PATH + 1];
	uint32_t drop_misc = doordrop_misc(&cfg, cfg.xtrn[xtrnnum]);
	bool     dos = cfg.xtrn[xtrnnum]->cmd[0] != '?' && cfg.xtrn[xtrnnum]->cmd[0] != '*'
	               && !(cfg.xtrn[xtrnnum]->misc & XTRN_NATIVE);
#if defined(__linux__)
	if (dos) {
		SAFEPRINTF2(startup_dir, "%s\\%s", DOSEMU_XTRN_DRIVE, getdirname(cfg.xtrn[xtrnnum]->path));
		backslash(startup_dir);
	}
	else
#endif
	{
		cmdstr(cfg.xtrn[xtrnnum]->path, "", "", startup_dir);
	}
	SAFECOPY(drop_file, path);
#if defined(__linux__)
	bool map_dos_path = dos; // %F is the DOSEMU path for every drop file type
#else
	bool map_dos_path = dos && drop_env;
#endif
	if (map_dos_path && !dos_drop_path(path, drop_misc, startup_dir, drop_file, sizeof drop_file))
		return false;
	if (action != NODE_PCHT) {
		if (getnodedat(cfg.node_num, &thisnode, true)) {
			thisnode.action = NODE_XTRN;
			thisnode.aux = xtrnnum + 1;
			putnodedat(cfg.node_num, &thisnode);
		}
	}
	putuserstr(useron.number, USER_CURXTRN, cfg.xtrn[xtrnnum]->code);

	start = time(NULL);
	auto saved_max_socket_inactivity = max_socket_inactivity.load();
	if (cfg.xtrn[xtrnnum]->max_inactivity > 0)
		max_socket_inactivity = cfg.xtrn[xtrnnum]->max_inactivity;

	char topic[128];
	snprintf(topic, sizeof(topic), "exec/%s", cfg.xtrn[xtrnnum]->code);
	snprintf(str, sizeof(str), "%u\t%s", useron.number, useron.alias);
	mqtt_pub_timestamped_msg(mqtt, TOPIC_BBS_ACTION, topic, start, str);

	external(cmdstr(cfg.xtrn[xtrnnum]->cmd, drop_file, startup_dir, NULL, mode)
	         , mode
	         , cfg.xtrn[xtrnnum]->path
	         , cfg.xtrn[xtrnnum]->type == XTRN_BBSDEV ? "BBSDEV_DRP" : "DOORDROP_INI"
	         , drop_env ? drop_file : NULL);
	end = time(NULL);
	audio_music_name[0] = '\0'; /* The program may have changed or stopped the music */

	if (cfg.xtrn[xtrnnum]->misc & XTRN_FREETIME)
		starttime += end - start;
	if (cfg.xtrn[xtrnnum]->clean[0]) {
		external(cmdstr(cfg.xtrn[xtrnnum]->clean, drop_file, startup_dir, NULL, mode)
		         , mode & ~(EX_STDIN | EX_CONIO), cfg.xtrn[xtrnnum]->path);
	}
	if (cfg.xtrn[xtrnnum]->type == XTRN_DOORDROP)
		(void)remove(path);
	if (cfg.xtrn[xtrnnum]->max_inactivity > 0)
		max_socket_inactivity = saved_max_socket_inactivity;
	/* Re-open the logfile */
	if (logfile_fp == NULL) {
		SAFEPRINTF(str, "%snode.log", cfg.node_dir);
		if ((logfile_fp = fopen(str, "a+b")) == NULL)
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_APPEND);
	}

	SAFEPRINTF(str, "%shangup.now", cfg.node_dir);
	if (fexistcase(str)) {
		lprintf(LOG_NOTICE, "Node %d External program requested hangup (%s signaled)"
		        , cfg.node_num, str);
		(void)removecase(str);
		hangup();
	}
	else if (!online) {
		SAFEPRINTF(str, "%shungup.log", cfg.logs_dir);
		FILE* fp = fopenlog(&cfg, str, /* shareable: */false);
		if (fp == NULL)
			errormsg(WHERE, ERR_OPEN, str, O_WRONLY | O_CREAT | O_APPEND);
		else {
			now = time(NULL);
			fprintf(fp, hungupstr, useron.alias, cfg.xtrn[xtrnnum]->name, timestr(now));
			fcloselog(fp);
		}
	}
	if (cfg.xtrn[xtrnnum]->misc & XTRN_MODUSERDAT)  /* Modify user data */
		moduserdat(xtrnnum);

	if (getnodedat(cfg.node_num, &thisnode, true)) {
		thisnode.aux = 0;
		putnodedat(cfg.node_num, &thisnode);
	}

	if (cfg.xtrn[xtrnnum]->misc & XTRN_PAUSE)
		pause();

	exec_mod(&cfg.postxtrn_mod, /* invoked */nullptr, "%s", cfg.xtrn[xtrnnum]->code);

	return true;
}

/****************************************************************************/
/* Executes each enabled command of a fixed user event list (e.g. "logon")	*/
/* whose access requirements the user meets.								*/
/* 'mode' is EX_OFFLINE for an event that runs after the user disconnected.	*/
/* Returns false if the user is no longer online (for an online event).		*/
/****************************************************************************/
bool sbbs_t::fixed_events(const char* name, const fevent_t* event, int mode)
{
	size_t ars_count = strListCount(event->ars);

	for (size_t i = 0; event->cmd != nullptr && event->cmd[i] != nullptr; ++i) {
		uint32_t misc = event->misc[i];
		if (misc & EVENT_DISABLED)
			continue;
		if (i < ars_count && !chk_ars(event->ars[i], &useron, &client)) {
			lprintf(LOG_DEBUG, "No user access to %s event: %s", name, event->cmd[i]);
			continue;
		}
		lprintf(LOG_DEBUG, "Executing %s event: %s", name, event->cmd[i]);
		bool offline = (mode & EX_OFFLINE) != 0;
		if (!offline && (misc & FEVENT_CLS))
			cls();
		external(cmdstr(event->cmd[i], nulstr, nulstr, NULL, misc), mode | misc);
		if (offline)
			continue;
		if (!online)
			return false;
		if (misc & FEVENT_PAUSE)
			pause();
	}
	return true;
}

/****************************************************************************/
/* This function will execute an external program if it is configured to    */
/* run during the event specified.                                          */
/****************************************************************************/
bool sbbs_t::user_event(user_event_t event)
{
	int  i;
	bool success = false;

	for (i = 0; i < cfg.total_xtrns; i++) {
		if (cfg.xtrn[i]->event != event)
			continue;
		if (!chk_ar(cfg.xtrn[i]->ar, &useron, &client)
		    || !chk_ar(cfg.xtrn[i]->run_ar, &useron, &client)
		    || !chk_ar(cfg.xtrnsec[cfg.xtrn[i]->sec]->ar, &useron, &client))
			continue;
		success = exec_xtrn(i, /* user_event: */ true);
	}

	return success;
}
