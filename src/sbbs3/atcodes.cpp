/* Synchronet "@code" functions */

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
#include "atcode_format.h"
#include "termaudio.h"

#include "cmdshell.h"
#include "cp437defs.h"
#include "filedat.h"
#include "os_info.h"
#include "petdefs.h"
#include "unicode.h"
#include "utf8.h"
#include "ver.h"
#include "build_info.h"

#if defined(_WINSOCKAPI_)
extern WSADATA WSAData;
	#define SOCKLIB_DESC WSAData.szDescription
#else
	#define SOCKLIB_DESC NULL
#endif

/****************************************************************************/
/* Returns 0 if invalid @ code. Returns length of @ code if valid.          */
/****************************************************************************/
int sbbs_t::show_atcode(const char *instr, uint cols, JSObject* obj, int mode)
{
	char          str[128], str2[512], *tp, *sp, *p;
	int           len;
	atcode_format fmt;
	int           pmode = mode & P_NOSCROLL;  // for the files that a code displays
	const char *  cp;

	if (*instr != '@')
		return 0;
	SAFECOPY(str, instr + 1);
	tp = strchr(str, '@');
	if (tp == nullptr)                 /* no terminating @ */
		return 0;
	len = (tp - str) + 2;
	*tp = '\0';
	sp = str;
	if (IS_DIGIT(*sp)) // @-codes cannot start with a number
		return 0;
	if (strcspn(sp, " \t\r\n") != strlen(sp))  // white-space before terminating @
		return 0;

	if (cols == 0)
		cols = term->cols;

	if (*sp == '~' && *(sp + 1)) {   // Mouse hot-spot (hungry)
		sp++;
		tp = strchr(sp + 1, '~');
		if (tp == NULL)
			tp = sp;
		else {
			*tp = 0;
			tp++;
		}
		c_unescape_str(tp);
		term->add_hotspot(tp, /* hungry: */ true, term->column, term->column + strlen(sp) - 1, term->row);
		bputs(sp);
		return len;
	}

	if (*sp == '`' && *(sp + 1)) {   // Mouse hot-spot (strict)
		sp++;
		tp = strchr(sp + 1, '`');
		if (tp == NULL)
			tp = sp;
		else {
			*tp = 0;
			tp++;
		}
		c_unescape_str(tp);
		term->add_hotspot(tp, /* hungry: */ false, term->column, term->column + strlen(sp) - 1, term->row);
		bputs(sp);
		return len;
	}

	if (*sp == '[') {   // Lightbar: @[text]cmd@ (underscores in text are displayed as spaces)
		tp = strchr(sp + 1, ']');
		if (tp != NULL && tp > sp + 1 && *(tp + 1) != '\0') {
			sp++;
			*tp = 0;
			tp++;
			c_unescape_str(tp);
			for (p = sp; *p != '\0'; p++) {
				if (*p == '_')
					*p = ' ';
			}
			struct lightbar bar = {};
			bar.cmd = tp;
			bar.x = term->column;
			bar.y = term->row;
			bar.attr = curatr;
			bar.text = sp;
			bputs(sp);
			if (term->row == bar.y && term->column > bar.x) {
				bar.width = term->column - bar.x;
				term->bars.push_back(bar);
				term->add_hotspot(tp, /* hungry: */ false, bar.x, term->column - 1, bar.y);
			}
			return len;
		}
	}

	// @!x@ for Ctrl-A x equivalent(s) */
	if (*sp == '!') {
		for (p = sp + 1; *p != '\0' && *p != '@'; p++)
			ctrl_a(*p);
		return len;
	}

	char code[sizeof str];
	SAFECOPY(code, sp);
	p = fmt.parse(sp);

	cp = atcode(sp, str2, sizeof(str2), &pmode, fmt.align == fmt.center, cols, obj);
	if (cp == NULL)
		return 0;

	char separated[128];
	if (fmt.thousep)
		cp = separate_thousands(cp, separated, sizeof(separated), ',');

	char upper[128];
	if (fmt.uppercase) {
		SAFECOPY(upper, cp);
		strupr(upper);
		cp = upper;
	}

	char lower[128];
	if (fmt.lowercase) {
		SAFECOPY(lower, cp);
		strlwr(lower);
		cp = lower;
	}

	int marquee_align = fmt.align;  // where a marquee's text, when it fits, stays
	if (fmt.marquee && fmt.align == fmt.none)   // the field is as wide as the code, unless a width is given
		fmt.align = fmt.left;
	if (p == NULL || fmt.truncated == false || (fmt.width_specified == false && fmt.align == fmt.none))
		fmt.disp_len = strlen(cp);
	if (fmt.truncated == false)  // "->" or "|>": wrap, at word boundaries
		pmode |= P_WORDWRAP;

	if ((fmt.uppercase || fmt.lowercase) && fmt.align == fmt.none)
		fmt.align = fmt.left;

	if (fmt.truncated && strchr(cp, '\n') == NULL) {
		if (term->column + fmt.disp_len > cols - 1) {
			if (term->column >= cols - 1)
				fmt.disp_len = 0;
			else
				fmt.disp_len = (cols - 1) - term->column;
		}
	}
	if (fmt.marquee) {
		enum marquee_style style = fmt.ticker ? MARQUEE_TICKER : MARQUEE_LOOP;
		if (fmt.bounce) {
			// Bouncing, text more than twice the field's width would show mostly its middle: it scrolls instead
			size_t text_len = (pmode & P_UTF8)
			                  ? utf8_str_count_width(cp, /* min: */ 1, /* max: */ 2, unicode_zerowidth) : strlen(cp);
			if (text_len <= 2 * (size_t)fmt.disp_len)
				style = MARQUEE_BOUNCE;
		}
		marquee(cp, fmt.disp_len, /* period: */ 0, /* hold: */ -1, style, (pmode & P_UTF8) != 0, marquee_align);
		return len;
	}
	if ((pmode & P_UTF8) && fmt.disp_len > 0) {  // Never split a multi-byte sequence
		if (term->charset() == CHARSET_UTF8)
			fmt.disp_len += strlen(cp) - utf8_str_total_width(cp, unicode_zerowidth);
		else
			fmt.disp_len += strlen(cp) - utf8_str_count_width(cp, /* min: */ 1, /* max: */ 2, unicode_zerowidth);
	}
	// Text displayed in the auto-mouse hot-spot attribute is a hot-spot
	bool     hot = hot_attr != 0 && curatr == hot_attr && *cp != '\0'
	               && strlen(cp) < sizeof(mouse_hotspot::cmd) && strcspn(cp, " \t\r\n") == strlen(cp);
	unsigned hot_col = term->column;
	unsigned hot_row = term->row;
	unsigned saved_wrap_indent = wrap_indent;
	if (fmt.hanging)
		wrap_indent = term->column;
	unsigned start_col = term->column;
	unsigned start_row = term->row;
	uint     start_attr = curatr;
	bool glint = (fmt.glint || fmt.sparkle) && glint_start();
	if (glint)
		sparkle_capturing = fmt.sparkle && !fmt.glint;

	if (fmt.align == fmt.left)
		bprintf(pmode, "%-*.*s", fmt.disp_len, fmt.disp_len, cp);
	else if (fmt.align == fmt.right)
		bprintf(pmode, "%*.*s", fmt.disp_len, fmt.disp_len, cp);
	else if (fmt.align == fmt.center) {
		int vlen = strlen(cp);
		if (vlen < fmt.disp_len) {
			int left = (fmt.disp_len - vlen) / 2;
			bprintf(pmode, "%*s%-*s", left, "", fmt.disp_len - left, cp);
		} else
			bprintf(pmode, "%.*s", fmt.disp_len, cp);
	} else if (fmt.doubled) {
		if (pmode & P_UTF8)  // Already a multi-byte (potentially fullwidth) glyph
			bputs(cp, pmode);
		else
			wide(cp);
	} else if (fmt.zero_padded) {
		int vlen = strlen(cp);
		if (vlen < fmt.disp_len)
			bprintf(pmode, "%-.*s%s", (int)(fmt.disp_len - strlen(cp)), "0000000000", cp);
		else
			bprintf(pmode, "%.*s", fmt.disp_len, cp);
	} else
		bprintf(pmode, "%.*s", fmt.disp_len, cp);
	wrap_indent = saved_wrap_indent;
	if (glint) {
		if (sparkle_capturing)
			sparkle_end(sparkle_color());
		else
			glint_end(glint_color());
	}

	if (fmt.animate && fmt.truncated && !fmt.doubled && !fmt.glint && !fmt.sparkle
	    && !(pmode & P_UTF8) && curatr == start_attr)
		animate_atcode(code, start_col, start_row, start_attr, fmt.interval);

	if (hot && term->row == hot_row && term->column > hot_col)
		term->add_hotspot(cp, hungry_hotspots, hot_col, term->column - 1, hot_row);

	return len;
}

static const char* getpath(scfg_t* cfg, const char* path)
{
	for (int i = 0; i < cfg->total_dirs; i++) {
		if (stricmp(cfg->dir[i]->code, path) == 0)
			return cfg->dir[i]->path;
	}
	return path;
}

// Support duration output formats, examples: 0           90m                100h
#define DURATION_FULL_HHMMSS           'F' // 00:00:00    01:30:00           100:00:00
#define DURATION_TRUNCATED_HHMMSS      '!' // 0:00:00     1:30:00            100:00:00
#define DURATION_MINIMAL_HHMMSS        'A' // 0           1:30:00            100:00:00
#define DURATION_FULL_HHMM             'T' // 00:00       01:30              100:00
#define DURATION_MINIMAL_HHMM          'B' // 0           1:30               100:00
#define DURATION_FULL_VERBAL           'V' // 0m          1h 30m             4d 4h 0m
#define DURATION_MINIMAL_VERBAL        'C' // 0m          1.5h               4.2d
#define DURATION_FULL_WORDS            'W' // 0 minutes   1 hour 30 minutes  4 days 4 hours 0 minutes
#define DURATION_MINIMAL_WORDS         'D' // 0 minutes   1.5 hours          4.2 days
#define DURATION_EXACT_WORDS           'E' // 0 seconds   1 hour 30 minutes  4 days 4 hours 0 minutes
#define DURATION_HOURS_WORDS           'H' // 0 minutes   1.5 hours          100 hours
#define DURATION_SECONDS               'S' // 0           5400               360000
#define DURATION_MINUTES               'M' // 0           90                 6000

// Minimal Words with hours as the largest unit (never days), e.g. "24 hours"
static char* hours_words(uint minutes, char* str, size_t maxlen)
{
	if (minutes <= 60)
		return minutes_to_str(minutes, str, maxlen, /* estimate: */ false, /* words: */ true);
	char num[32];
	snprintf(num, sizeof num, "%.1f", minutes / 60.0);
	size_t len = strlen(num);
	if (len > 2 && strcmp(num + len - 2, ".0") == 0)
		num[len - 2] = '\0';
	safe_snprintf(str, maxlen, "%s hour%s", num, strcmp(num, "1") == 0 ? "" : "s");
	return str;
}

static char* duration(uint seconds, char* str, size_t maxlen, char fmt, char deflt)
{
	switch(fmt) {
		case DURATION_FULL_HHMMSS:
			return sectostr(seconds, str);
		case DURATION_TRUNCATED_HHMMSS:
		{
			char* p = sectostr(seconds, str);
			return (*p == '0') ? p + 1 : p; // Drop a leading zero only (hours < 10)
		}
		case DURATION_MINIMAL_HHMMSS:
			return seconds_to_str(seconds, str);
		case DURATION_FULL_HHMM:
			return minutes_as_hhmm(seconds / 60, str, maxlen, /* verbose: */ true);
		case DURATION_MINIMAL_HHMM:
			return minutes_as_hhmm(seconds / 60, str, maxlen, /* verbose: */ false);
		case DURATION_FULL_VERBAL:
			return minutes_to_str(seconds / 60, str, maxlen, /* estimate: */ false, /* words: */ false);
		case DURATION_MINIMAL_VERBAL:
			return minutes_to_str(seconds / 60, str, maxlen, /* estimate: */ true, /* words: */ false);
		case DURATION_FULL_WORDS:
			return minutes_to_str(seconds / 60, str, maxlen, /* estimate: */ false, /* words: */ true);
		case DURATION_MINIMAL_WORDS:
			return minutes_to_str(seconds / 60, str, maxlen, /* estimate: */ true, /* words: */ true);
		case DURATION_EXACT_WORDS:
			return seconds_to_words(seconds, str, maxlen);
		case DURATION_HOURS_WORDS:
			return hours_words(seconds / 60, str, maxlen);
		case DURATION_SECONDS:
			snprintf(str, maxlen, "%u", seconds);
			return str;
		case DURATION_MINUTES:
			snprintf(str, maxlen, "%u", seconds / 60);
			return str;
		default:
			return duration(seconds, str, maxlen, deflt, 0);
	}
}

static char* minutes(uint min, char* str, size_t maxlen, char fmt, char deflt)
{
	return duration(min * 60, str, maxlen, fmt, deflt);
}

// Date/time output formats (@CODE:x@), examples:
#define DATETIME_FULL                  'F' // Mon Dec 14 2026 11:55 pm
#define DATETIME_AUTO                  'A' // F, or S if F would reach the right edge
#define DATETIME_SHORT                 'S' // Dec14'26 11:55pm (the configured date format)
#define DATETIME_DATE                  'D' // Dec14'26
#define DATETIME_TIME                  'T' // 11:55 pm
#define DATETIME_RELATIVE              'R' // 2.5 days ago
#define DATETIME_ISO                   'I' // 2026-12-14 23:55
#define DATETIME_UNIX                  'U' // 1797321300
#define DATETIME_FORMATS               "FASDTRIU"

// The parameter of a date/time code (@CODE:param@): a format letter
// (DATETIME_FORMATS) or a strftime() format; NULL if 'str' isn't one
static const char* datetime_code(const char* str, const char* code)
{
	size_t len = strlen(code);
	if (strncmp(str, code, len) != 0 || str[len] != ':' || str[len + 1] == '\0')
		return NULL;
	return str + len + 1;
}

#define BYTE_COUNT_BYTES		'B' // e.g. "1572864"
#define BYTE_COUNT_KB			'K' // e.g. "1536"
#define BYTE_COUNT_MB			'M' // e.g. "1.5"
#define BYTE_COUNT_GB			'G' // e.g. "0.01"
#define BYTE_COUNT_VERBAL		'V' // e.g. "1.5M"
#define BYTE_COUNT_WORDS		'W' // e.g. "1.5M (1572864)"

static char* byte_count(int64_t bytes, char* str, size_t maxlen, char fmt, char deflt)
{
	switch(fmt) {
		case BYTE_COUNT_KB:
			safe_snprintf(str, maxlen, "%" PRId64, bytes / 1024);
			return str;
		case BYTE_COUNT_MB:
			safe_snprintf(str, maxlen, "%1.1f", bytes / (1024.0 * 1024.0));
			return str;
		case BYTE_COUNT_GB:
			safe_snprintf(str, maxlen, "%1.2f", bytes / (1024.0 * 1024.0 * 1024.0));
			return str;
		case BYTE_COUNT_VERBAL:
			return byte_estimate_to_str(bytes, str, maxlen, /* unit: */ 1, /* precision: */ 1);
		case BYTE_COUNT_WORDS:
			if (bytes < 0) {
				safe_snprintf(str, maxlen, "%" PRId64, bytes);
				return str;
			}
			return byte_estimate_and_count_to_str(bytes, str, maxlen, /* separator: */ '\0');
		case BYTE_COUNT_BYTES:
			snprintf(str, maxlen, "%" PRId64, bytes);
			return str;
		default:
			return byte_count(bytes, str, maxlen, deflt, 0);
	}
}

static bool code_match(const char* str, const char* code, char* param)
{
	size_t len = strlen(code);
	bool result = (strncmp(str, code, len) == 0 && (str[len] == '\0' || str[len] == ':'));
	if (result && param != nullptr) {
		if (str[len] == ':')
			*param = *(str + len + 1);
		else
			*param = '\0';
	}
	return result;
}

// Expand a Unicode code-point into 'str' (as UTF-8) or return the CP437/ASCII
// fallback, mirroring the terminal-charset decision made by sbbs_t::outcp().
static const char* unicode_str(bool utf8, enum unicode_codepoint codepoint, const char* fallback
                               , char* str, size_t maxlen, int* pmode)
{
	if (maxlen < 1)
		return nulstr;
	if (!utf8) {
		if (fallback == nullptr)
			return nulstr;
		strlcpy(str, fallback, maxlen);
		return str;
	}
	int len = utf8_putc(str, maxlen - 1, codepoint);
	if (len < 1)
		return nulstr;
	str[len] = '\0';
	if (pmode != nullptr)
		*pmode |= P_UTF8;
	return str;
}

static const char* unicode_str(bool utf8, enum unicode_codepoint codepoint, char fallback
                               , char* str, size_t maxlen, int* pmode)
{
	char tmp[2] = { fallback, '\0' };

	return unicode_str(utf8, codepoint, tmp, str, maxlen, pmode);
}

// Expand 'src' into 'str' as fullwidth (double-width) text, mirroring sbbs_t::wide()
static const char* wide_str(bool utf8, const char* src, char* str, size_t maxlen, int* pmode)
{
	size_t len = 0;

	if (maxlen < 1)
		return nulstr;
	while (*src != '\0') {
		if (utf8 && *src >= '!' && *src <= '~') {
			int wlen = utf8_putc(str + len, maxlen - len - 1
			                     , (enum unicode_codepoint)(UNICODE_FULLWIDTH_EXCLAMATION_MARK + (*src - '!')));
			if (wlen < 1)
				break;
			len += wlen;
			if (pmode != nullptr)
				*pmode |= P_UTF8;
		} else {
			if (len + 2 >= maxlen)
				break;
			str[len++] = *src;
			str[len++] = ' ';
		}
		src++;
	}
	str[len] = '\0';
	return str;
}

const char* sbbs_t::formatted_atcode(const char* sp, char* str, size_t maxlen, int* pmode, bool measure)
{
	char          tmp[256];
	char          buf[512];
	atcode_format fmt;
	int           mode = 0;

	SAFECOPY(tmp, sp);
	char*         p = fmt.parse(tmp);

	const char*   cp = atcode(tmp, buf, sizeof buf, &mode, /* centered: */ false, /* cols: */ 0, /* obj: */ NULL, measure);
	if (cp == nullptr)
		return nullptr;
	if (pmode != nullptr)
		*pmode |= mode;

	char          separated[128];
	if (fmt.thousep)
		cp = separate_thousands(cp, separated, sizeof(separated), ',');

	char          upper[128];
	if (fmt.uppercase) {
		SAFECOPY(upper, cp);
		strupr(upper);
		cp = upper;
	}

	char          lower[128];
	if (fmt.lowercase) {
		SAFECOPY(lower, cp);
		strlwr(lower);
		cp = lower;
	}

	if (p == NULL || fmt.truncated == false || (fmt.width_specified == false && fmt.align == fmt.none))
		fmt.disp_len = strlen(cp);

	if (mode & P_UTF8) {
		if (term->charset() == CHARSET_UTF8)
			fmt.disp_len += strlen(cp) - utf8_str_total_width(cp, unicode_zerowidth);
		else
			fmt.disp_len += strlen(cp) - utf8_str_count_width(cp, /* min: */ 1, /* max: */ 2, unicode_zerowidth);
	}
	if (fmt.align == fmt.left)
		snprintf(str, maxlen, "%-*.*s", fmt.disp_len, fmt.disp_len, cp);
	else if (fmt.align == fmt.right)
		snprintf(str, maxlen, "%*.*s", fmt.disp_len, fmt.disp_len, cp);
	else if (fmt.align == fmt.center) {
		int vlen = strlen(cp);
		if (vlen < fmt.disp_len) {
			int left = (fmt.disp_len - vlen) / 2;
			snprintf(str, maxlen, "%*s%-*s", left, "", fmt.disp_len - left, cp);
		} else
			snprintf(str, maxlen, "%.*s", fmt.disp_len, cp);
//	} else if(fmt.doubled) { // Unsupported in this context
//		wide(cp);
	} else if (fmt.zero_padded) {
		int vlen = strlen(cp);
		if (vlen < fmt.disp_len)
			snprintf(str, maxlen, "%-.*s%s", (int)(fmt.disp_len - strlen(cp)), "0000000000", cp);
		else
			snprintf(str, maxlen, "%.*s", fmt.disp_len, cp);
	} else
		snprintf(str, maxlen, "%.*s", fmt.disp_len, cp);

	return str;
}

// @-codes that act (output, input, terminal or session state changes) rather
// than only expand to text: atcode() skips these when measuring
static bool atcode_acts(const char* sp)
{
	static const char* const codes[] = {
		"SHOW", "HOT", "CLEAR_HOT", "RAINBOW", "PETGRFX", "MUSICOFF", "SOUNDOFF",
		"CLS", "CLEAR", "CLEAR_NOPAUSE", "GETDIM", "GETKEY", "CONTINUE",
		"PAUSE", "MORE", "ENTER", "WAIT", "RESETPAUSE", "NOPAUSE", "POFF", "PON", "AUTOMORE",
		"EARLYPAUSE",
		"WHO", "HANGUP", "LOGOFF", "PUSHXY", "POPXY", "HOME",
		"CLRLINE", "CLR2EOL", "CLREOL", "CLR2EOS", "FADEIN", "FADEOUT", "PULSE",
		"GLINT", "SPARKLE",
	};
	static const char* const prefixes[] = {
		"SHOW:", "HOT:", "MOUSE:", "MNE:", "RAINBOW:", "SOUND:", "MUSIC:", "CACHE_AUDIO:",
		"MUSICVOL:", "MUSICOFF:", "PLAY:", "WAIT:", "FILL:", "POS:", "DELAY:", "BPS:",
		"SETSTR:", "EXEC:", "MOD:", "EXEC_XTRN:", "MENU:", "CONDMENU:", "TYPE:",
		"INCLUDE:", "UP:", "DOWN:", "LEFT:", "RIGHT:", "GOTOXY:", "FADEIN:", "FADEOUT:", "PULSE:",
		"GLINT:", "SPARKLE:",
	};

	for (const char* code : codes) {
		if (strcmp(sp, code) == 0)
			return true;
	}
	for (const char* prefix : prefixes) {
		if (strncmp(sp, prefix, strlen(prefix)) == 0)
			return true;
	}
	return strncmp(sp, "NODE", 4) == 0 && IS_DIGIT(sp[4]);
}

// Date/time 't' in the format of 'param' (a DATETIME_* letter or a strftime()
// format), with 'zone' after a time
const char* sbbs_t::datetime_str(time_t t, const char* param, char* str, size_t maxlen, uint cols, const char* zone)
{
	struct tm   tm;
	char        tmp[64];
	const char* sep = (zone != nullptr && *zone != '\0') ? " " : "";
	char        fmt = (param[0] != '\0' && param[1] == '\0' && strchr(DATETIME_FORMATS, param[0]) != NULL) ? param[0] : '\0';

	if (zone == nullptr)
		zone = "";
	if (fmt == DATETIME_UNIX) {
		safe_snprintf(str, maxlen, "%" PRId64, (int64_t)t);
		return str;
	}
	if (t <= 0 || localtime_r(&t, &tm) == NULL)
		return text[Never];
	switch (fmt) {
		case '\0':
		{
			char pattern[128];
			SAFECOPY(pattern, param);
			c_unescape_str(pattern);
			strftime(str, maxlen, pattern, &tm);
			return str;
		}
		case DATETIME_DATE:
			return datestr(t, str);
		case DATETIME_TIME:
			safe_snprintf(str, maxlen, "%s%s%s", time_as_hhmmss(&cfg, t, tmp, sizeof tmp), sep, zone);
			return str;
		case DATETIME_RELATIVE:
			return age_of_posted_item(str, maxlen, t - (xpTimeZone_local() * 60));
		case DATETIME_ISO:
			strftime(str, maxlen, "%Y-%m-%d %H:%M", &tm);
			return str;
		case DATETIME_FULL:
		case DATETIME_AUTO:
			safe_snprintf(str, maxlen, "%s%s%s", timestr(t), sep, zone);
			if (fmt == DATETIME_FULL || term->column + term->bstrlen(str) < cols)
				return str;
			break;
	}
	// Short: the date and hh:mm with "pm" (without the space), shortened to
	// "p" when auto-fitting and that won't fit either
	char ampm[32] = "";
	if (!(cfg.sys_misc & SM_MILITARY))
		SAFECOPY(ampm, text[tm.tm_hour >= 12 ? PM : AM]);
	truncsp(ampm);
	const char* p = ampm;
	SKIP_WHITESPACE(p);
	for (int len = strlen(p); ; len = 1) {
		safe_snprintf(str, maxlen, "%s %02u:%02u%.*s%s%s", datestr(t, tmp)
		              , (cfg.sys_misc & SM_MILITARY) ? tm.tm_hour : tm.tm_hour % 12 == 0 ? 12 : tm.tm_hour % 12
		              , tm.tm_min, len, p, sep, zone);
		if (fmt != DATETIME_AUTO || len <= 1 || term->column + term->bstrlen(str) < cols)
			break;
	}
	return str;
}

// With 'measure', returns the text the code would print without acting on it
const char* sbbs_t::atcode(const char* sp, char* str, size_t maxlen, int* pmode, bool centered, uint cols, JSObject* obj, bool measure)
{
	char       tmp[128];
	char*      tp = NULL;
	int        i;
	uint       ugrp;
	uint       usub;
	long       l;
	char       param;
	const char* dtparam;    // a date/time code's parameter
	node_t     node;
	struct  tm tm{};

	if (cols == 0)
		cols = term->cols;

	str[0] = 0;

	if (measure && atcode_acts(sp))
		return nulstr;

	if (strcmp(sp, "SHOW") == 0) {
		console &= ~CON_ECHO_OFF;
		return nulstr;
	}
	if (strncmp(sp, "SHOW:", 5) == 0) {
		uchar* ar = arstr(NULL, sp + 5, &cfg, NULL);
		if (ar != NULL) {
			if (!chk_ar(ar, &useron, &client))
				console |= CON_ECHO_OFF;
			else
				console &= ~CON_ECHO_OFF;
			free(ar);
		}
		return nulstr;
	}

	bool yesno = strncmp(sp, "YESNO:", 6) == 0;
	if (yesno || strncmp(sp, "ONOFF:", 6) == 0) {
		bool result = false;
		uchar* ar = arstr(NULL, sp + 6, &cfg, NULL);
		if (ar != NULL) {
			result = chk_ar(ar, &useron, &client);
			free(ar);
		}
		return yesno ? text[result ? Yes : No] : text[result ? On : Off];
	}

	if (strcmp(sp, "HOT") == 0) { // Auto-mouse hot-spot attribute
		hot_attr = curatr;
		return nulstr;
	}
	if (strncmp(sp, "HOT:", 4) == 0) {   // Auto-mouse hot-spot attribute
		sp += 4;
		if (stricmp(sp, "hungry") == 0) {
			hungry_hotspots = true;
			hot_attr = curatr;
		}
		else if (stricmp(sp, "strict") == 0) {
			hungry_hotspots = false;
			hot_attr = curatr;
		}
		else if (stricmp(sp, "off") == 0)
			hot_attr = 0;
		else
			hot_attr = strtoattr(&cfg, sp, /* endptr: */ NULL);
		return nulstr;
	}
	if (strcmp(sp, "CLEAR_HOT") == 0) {
		term->clear_hotspots();
		return nulstr;
	}

	if (strncmp(sp, "MNE:", 4) == 0) {   // Mnemonic attribute control
		sp += 4;
		mneattr_low = strtoattr(&cfg, sp, &tp);
		mneattr_high = mneattr_low ^ HIGH;
		if (tp != NULL && *tp != '\0')
			mneattr_high = strtoattr(&cfg, tp + 1, &tp);
		if (tp != NULL && *tp != '\0')
			mneattr_cmd = strtoattr(&cfg, tp + 1, NULL);
		return nulstr;
	}

	if (strcmp(sp, "RAINBOW") == 0) {
		rainbow_index = 0;
		rainbow_wrap = true;
		return nulstr;
	}

	if (strncmp(sp, "RAINBOW:", 8) == 0) {
		rainbow_wrap = true;
		if (strcmp(sp + 8, "ON") == 0)
			rainbow_index = 0;
		else if (strcmp(sp + 8, "OFF") == 0)
			rainbow_index = -1;
		else if (strcmp(sp + 8, "RAND") == 0)
			rainbow_index = sbbs_random(rainbow_len());
		else if (strcmp(sp + 8, "DEFAULT") == 0)
			memcpy(rainbow, cfg.rainbow, sizeof rainbow);
		else if (strchr(sp + 8, ':') != NULL) {
			memset(rainbow, 0, sizeof rainbow);
			parse_attr_str_list(&cfg, rainbow, LEN_RAINBOW, sp + 8);
		}
		else if (IS_DIGIT(*(sp + 8))) {
			int idx = atoi(sp + 8);
			if (idx < 0)
				rainbow_index = -1;
			else if (idx >= rainbow_len())
				rainbow_index = 0;
			else
				rainbow_index = idx;
		}
		return nulstr;
	}

	if (strcmp(sp, "AT") == 0)
		return "@";

	bool utf8 = (term->charset() == CHARSET_UTF8);

	if (strncmp(sp, "U+", 2) == 0) { // UNICODE
		enum unicode_codepoint codepoint = (enum unicode_codepoint)strtoul(sp + 2, &tp, 16);
		if (tp == NULL || *tp == 0)
			return unicode_str(utf8, codepoint, unicode_to_cp437(codepoint), str, maxlen, pmode);
		if (*tp == ':')
			return unicode_str(utf8, codepoint, tp + 1, str, maxlen, pmode);
		char fallback = (char)strtoul(tp + 1, NULL, 16);
		if (*tp == ',')
			return unicode_str(utf8, codepoint, fallback, str, maxlen, pmode);
		if (*tp == '!') {
			char ch = unicode_to_cp437(codepoint);
			if (ch != 0)
				fallback = ch;
			return unicode_str(utf8, codepoint, fallback, str, maxlen, pmode);
		}
		return NULL;  // Invalid @-code
	}

	if (strcmp(sp, "CHECKMARK") == 0)
		return unicode_str(utf8, UNICODE_CHECK_MARK, CP437_CHECK_MARK, str, maxlen, pmode);
	if (strcmp(sp, "ELLIPSIS") == 0)
		return unicode_str(utf8, UNICODE_HORIZONTAL_ELLIPSIS, "...", str, maxlen, pmode);
	if (strcmp(sp, "COPY") == 0)
		return unicode_str(utf8, UNICODE_COPYRIGHT_SIGN, "(C)", str, maxlen, pmode);
	if (strcmp(sp, "SOUNDCOPY") == 0)
		return unicode_str(utf8, UNICODE_SOUND_RECORDING_COPYRIGHT, "(P)", str, maxlen, pmode);
	if (strcmp(sp, "REGISTERED") == 0)
		return unicode_str(utf8, UNICODE_REGISTERED_SIGN, "(R)", str, maxlen, pmode);
	if (strcmp(sp, "TRADEMARK") == 0)
		return unicode_str(utf8, UNICODE_TRADE_MARK_SIGN, "(TM)", str, maxlen, pmode);
	if (strcmp(sp, "DEGREE_C") == 0)
		return unicode_str(utf8, UNICODE_DEGREE_CELSIUS, "\xF8""C", str, maxlen, pmode);
	if (strcmp(sp, "DEGREE_F") == 0)
		return unicode_str(utf8, UNICODE_DEGREE_FAHRENHEIT, "\xF8""F", str, maxlen, pmode);

	if (strncmp(sp, "WIDE:", 5) == 0)
		return wide_str(utf8, sp + 5, str, maxlen, pmode);

	if (!strcmp(sp, "VER"))
		return VERSION;

	if (!strcmp(sp, "REV")) {
		safe_snprintf(str, maxlen, "%c", REVISION);
		return str;
	}

	if (!strcmp(sp, "FULL_VER")) {
		safe_snprintf(str, maxlen, "%s%c%s", VERSION, REVISION, beta_version);
		truncsp(str);
#if defined(_DEBUG)
		strcat(str, " Debug");
#endif
		return str;
	}

	if (!strcmp(sp, "VER_NOTICE"))
		return VERSION_NOTICE;

	if (!strcmp(sp, "OS_VER"))
		return os_version(str, maxlen);

	if (strcmp(sp, "OS_CPU") == 0)
		return os_cpuarch(str, maxlen);

#ifdef JAVASCRIPT
	if (!strcmp(sp, "JS_VER"))
		return (char *)JS_GetImplementationVersion();
#endif

	if (!strcmp(sp, "PLATFORM"))
		return PLATFORM_DESC;

	if (!strcmp(sp, "COPYRIGHT"))
		return COPYRIGHT_NOTICE;

	if (!strcmp(sp, "COMPILER")) {
		char compiler[32];
		DESCRIBE_COMPILER(compiler);
		strncpy(str, compiler, maxlen);
		return str;
	}

	if (strcmp(sp, "GIT_HASH") == 0)
		return git_hash;

	if (strcmp(sp, "GIT_BRANCH") == 0)
		return git_branch;

	if (strcmp(sp, "GIT_DATE") == 0)
		return git_date;

	if (strcmp(sp, "BUILD_DATE") == 0)
		return sbbs_compile_date;

	if (strcmp(sp, "BUILD_TIME") == 0)
		return sbbs_compile_time;

	if (code_match(sp, "UPTIME", &param)) {
		return duration((uint)(time(NULL) - uptime), str, maxlen, param, DURATION_MINIMAL_VERBAL);
	}

	if (!strcmp(sp, "SERVED")) {
		extern volatile uint served;
		safe_snprintf(str, maxlen, "%u", served);
		return str;
	}

	if (!strcmp(sp, "SOCKET_LIB"))
		return socklib_version(str, maxlen, SOCKLIB_DESC);

	if (!strcmp(sp, "MSG_LIB")) {
		safe_snprintf(str, maxlen, "SMBLIB %s", smb_lib_ver());
		return str;
	}

	if (strcmp(sp, "CRYPT_LIB") == 0)
		return crypto_lib_version(str, maxlen);

	if (strcmp(sp, "SSH_LIB") == 0)
		return ssh_lib_version(str, maxlen);

	if (strcmp(sp, "ARCHIVE_LIB") == 0)
		return archive_lib_version(str, maxlen);

	if (strcmp(sp, "MQTT_LIB") == 0)
		return mqtt_lib_version(str, maxlen);

	if (!strcmp(sp, "BBS") || !strcmp(sp, "BOARDNAME"))
		return cfg.sys_name;

	if (!strcmp(sp, "BAUD") || !strcmp(sp, "BPS")) {
		safe_snprintf(str, maxlen, "%u", term->cur_output_rate ? term->cur_output_rate : cur_rate);
		return str;
	}

	if (code_match(sp, "CPS", &param))
		return byte_count(cur_cps, str, maxlen, param, BYTE_COUNT_BYTES);

	// Most recent single-file transfer: empty when its duration is unknown (batch, SFTP)
	if (code_match(sp, "XFER_TIME", &param)) {
		if (xfer_elapsed < 0)
			return nulstr;
		return duration(static_cast<uint>(xfer_elapsed), str, maxlen, param, DURATION_TRUNCATED_HHMMSS);
	}
	if (strcmp(sp, "XFER_PROT") == 0)
		return xfer_prot;
	if (code_match(sp, "XFER_CPS", &param)) {
		if (xfer_elapsed < 0)
			return nulstr;
		return byte_count(xfer_elapsed <= 1 ? xfer_bytes : xfer_bytes / xfer_elapsed, str, maxlen, param, BYTE_COUNT_BYTES);
	}

	if (!strcmp(sp, "COLS")) {
		safe_snprintf(str, maxlen, "%u", term->cols);
		return str;
	}
	if (!strcmp(sp, "ROWS")) {
		safe_snprintf(str, maxlen, "%u", term->rows);
		return str;
	}
	if (strcmp(sp, "TERM") == 0)
		return term_type();

	if (strcmp(sp, "CHARSET") == 0)
		return term->charset_str();

	if (!strcmp(sp, "CONN") || !strcmp(sp, "CARRIER") || !strcmp(sp, "CONNECT")) // CARRIER (PCBoard), CONNECT (Wildcat!)
		return connection;

	if (!strcmp(sp, "SYSOP"))
		return cfg.sys_op;

	if (strcmp(sp, "SYSAVAIL") == 0)
		return text[sysop_available(&cfg) ? LiSysopAvailable : LiSysopNotAvailable];

	if (strcmp(sp, "SYSAVAILYN") == 0)
		return text[sysop_available(&cfg) ? Yes : No];

	if (!strcmp(sp, "LOCATION"))
		return cfg.sys_location;

	if (strcmp(sp, "NODE") == 0 || strcmp(sp, "NN") == 0) {
		safe_snprintf(str, maxlen, "%u", cfg.node_num);
		return str;
	}
	if (strcmp(sp, "TNODES") == 0 || strcmp(sp, "TNODE") == 0 || strcmp(sp, "TN") == 0) {
		safe_snprintf(str, maxlen, "%u", cfg.sys_nodes);
		return str;
	}
	if (strcmp(sp, "ANODES") == 0 || strcmp(sp, "ANODE") == 0 || strcmp(sp, "AN") == 0) {
		safe_snprintf(str, maxlen, "%u", count_nodes(/* self: */ true));
		return str;
	}
	if (strcmp(sp, "ONODES") == 0 || strcmp(sp, "ONODE") == 0 || strcmp(sp, "ON") == 0) {
		safe_snprintf(str, maxlen, "%u", count_nodes(/* self: */ false));
		return str;
	}

	if (strcmp(sp, "PWDAYS") == 0) {
		if (cfg.sys_pwdays) {
			safe_snprintf(str, maxlen, "%u", cfg.sys_pwdays);
			return str;
		}
		return text[Unlimited];
	}

	if (strcmp(sp, "AUTODEL") == 0) {
		if (cfg.sys_autodel) {
			safe_snprintf(str, maxlen, "%u", cfg.sys_autodel);
			return str;
		}
		return text[Unlimited];
	}

	if (strcmp(sp, "PAGER") == 0)
		return (thisnode.misc & NODE_POFF) ? text[Off] : text[On];

	if (strcmp(sp, "ALERTS") == 0)
		return (thisnode.misc & NODE_AOFF) ? text[Off] : text[On];

	if (strcmp(sp, "SPLITP") == 0)
		return (useron.chat & CHAT_SPLITP) ? text[On] : text[Off];

	if (!strcmp(sp, "INETADDR"))
		return cfg.sys_inetaddr;

	if (!strcmp(sp, "HOSTNAME"))
		return server_host_name();

	if (!strcmp(sp, "FIDOADDR")) {
		if (cfg.total_faddrs)
			return smb_faddrtoa(&cfg.faddr[0], str);
		return nulstr;
	}

	if (!strcmp(sp, "EMAILADDR"))
		return usermailaddr(&cfg, str
		                    , (cfg.inetmail_misc & NMAIL_ALIAS) || (useron.rest & UREST_REAL_NAME) ? useron.alias : useron.name);

	if (strcmp(sp, "NETMAIL") == 0)
		return useron.netmail;

	if (strcmp(sp, "TERMTYPE") == 0)
		return term_type(&useron, term->flags(), str, maxlen);

	if (strcmp(sp, "TERMROWS") == 0)
		return term_rows(&useron, str, maxlen);

	if (strcmp(sp, "TERMCOLS") == 0)
		return term_cols(&useron, str, maxlen);

	if (strcmp(sp, "AUTOTERM") == 0)
		return (useron.misc & AUTOTERM) ? text[On] : text[Off];

	if (strcmp(sp, "ANSI") == 0)
		return term->supports(ANSI) ? text[On] : text[Off];

	if (strcmp(sp, "ASCII") == 0)
		return term->charset() == CHARSET_ASCII ? text[On] : text[Off];

	if (strcmp(sp, "COLOR") == 0)
		return term->supports(COLOR) ? text[On] : text[Off];

	if (strcmp(sp, "ICE") == 0)
		return term->supports(ICE_COLOR) ? text[On] : text[Off];

	if (strcmp(sp, "RIP") == 0)
		return term->supports(RIP) ? text[On] : text[Off];

	if (strcmp(sp, "PETSCII") == 0)
		return term->charset() == CHARSET_PETSCII ? text[On] : text[Off];

	if (strcmp(sp, "PETGRFX") == 0) {
		if (term->charset() == CHARSET_PETSCII)
			term_out(PETSCII_UPPERGRFX);
		return nulstr;
	}

	if (strcmp(sp, "SWAPDEL") == 0)
		return term->supports(SWAP_DELETE) ? text[On] : text[Off];

	if (strcmp(sp, "UTF8") == 0)
		return term->charset() == CHARSET_UTF8 ? text[On] : text[Off];

	if (stricmp(sp, "MOUSE:OFF") == 0 || stricmp(sp, "MOUSE:ON") == 0) {
		// Until login or, after login, until the screen is cleared
		if (!(console & CON_ECHO_OFF)) {
			bool on = stricmp(sp, "MOUSE:ON") == 0;
			if (sys_status & (SS_USERON | SS_NEWUSER))
				screen_mouse_off = !on;
			else
				login_mouse = on;
			term->update_mouse_support();
		}
		return nulstr;
	}

	if (strcmp(sp, "MOUSE") == 0)
		return term->supports(MOUSE) ? text[On] : text[Off];

	if (strcmp(sp, "UPAUSE") == 0)
		return (useron.misc & UPAUSE) ? text[On] : text[Off];

	if (strcmp(sp, "SPIN") == 0)
		return (useron.misc & SPIN) ? text[On] : text[Off];

	if (strcmp(sp, "PAUSESPIN") == 0)
		return (useron.misc & NOPAUSESPIN) ? text[Off] : text[On];

	if (strcmp(sp, "SOUND") == 0)
		return (useron.misc & NO_SOUND) ? text[Off] : text[On];

	// A bare filename is in text/sound, anything else a path, as for @TYPE:
	if (strncmp(sp, "SOUND:", 6) == 0 || strncmp(sp, "MUSIC:", 6) == 0) {
		bool  music = (*sp == 'M');
		char  arg[MAX_PATH + 1];
		float db = TERMAUDIO_DB_UNITY;

		cmdstr(sp + 6, nulstr, nulstr, arg, sizeof arg, EX_UNSPECIFIED);
		(void)termaudio_split_volume(arg, &db);
		(void)play_sound(arg, music, db);
		return nulstr;
	}

	// PLAY:<notes> plays a tune (e.g. "MBT140O2L8CDE") as "ANSI music", or a bell
	// on terminals that can't. NO_SOUND is checked here since outchar() only drops
	// bells once the user is fully logged on (after the HappyBirthday text)
	if (strncmp(sp, "PLAY:", 5) == 0) {
		if (!termaudio_valid_notes(sp + 5))
			return NULL;
		if (!play_notes(sp + 5) && !(useron.misc & NO_SOUND))
			outchar('\a');
		return nulstr;
	}

	// Palette fades: FADEIN blacks out the colors now and fades them in when the
	// display is complete; FADEOUT fades them to black now
	if (strcmp(sp, "FADEIN") == 0 || strncmp(sp, "FADEIN:", 7) == 0
	    || strcmp(sp, "FADEOUT") == 0 || strncmp(sp, "FADEOUT:", 8) == 0) {
		bool        in = (sp[4] == 'I');
		const char* arg = sp + (in ? 6 : 7);
		unsigned    ms = (*arg == ':') ? (unsigned)strtoul(arg + 1, NULL, 10) : 500;

		if (!animation())
			return nulstr;
		if (in) {
			if (palette_fade(0, 0))
				term->fade_in_ms = ms ? ms : 1;
		} else {
			if (term->fade_in_ms)
				palette_settle();   // fade in what's displayed so far, then out
			if (palette_fade(0, ms)) {
				term->fade_cleared = true;
				reset_pause();  // nothing visible to read: a clear screen needn't pause
			}
		}
		return nulstr;
	}

	// PULSE:<attr>[:ms] pulses that foreground color (attr.ini letters, e.g. "HM")
	// while waiting for a key; PULSE:OFF stops it
	// PULSE alone (or PULSE::ms) pulses the text that follows in the current color,
	// alone on the screen (see pulse_unused_color()); PULSE:UNUSED[:ms] switches to
	// a pulse color not on the screen and pulses it (if any); PULSE:NEXT[:ms] does
	// too, trying the colors from the one after its last pick
	if (strcmp(sp, "PULSE") == 0) {
		pulse_unused_color(1500, /* next: */ false, /* current: */ true);
		return nulstr;
	}

	if (strncmp(sp, "PULSE:", 6) == 0) {
		if (stricmp(sp + 6, "OFF") == 0)
			palette_pulse(-1);
		else if (sp[6] == ':')
			pulse_unused_color(atoi(sp + 7) > 0 ? (unsigned)atoi(sp + 7) : 1500, /* next: */ false, /* current: */ true);
		else if (strnicmp(sp + 6, "NEXT", 4) == 0 && (sp[10] == '\0' || sp[10] == ':'))
			pulse_unused_color(sp[10] == ':' && atoi(sp + 11) > 0 ? (unsigned)atoi(sp + 11) : 1500, /* next: */ true);
		else if (strnicmp(sp + 6, "UNUSED", 6) == 0 && (sp[12] == '\0' || sp[12] == ':'))
			pulse_unused_color(sp[12] == ':' && atoi(sp + 13) > 0 ? (unsigned)atoi(sp + 13) : 1500);
		else {
			char*    endptr;
			uint     atr = strtoattr(&cfg, sp + 6, &endptr);
			unsigned ms = (*endptr == ':') ? (unsigned)strtoul(endptr + 1, NULL, 10) : 1500;
			palette_pulse(atr & 0x0f, ms ? ms : 1500);
		}
		return nulstr;
	}

	// GLINT[:ms[:hold-ms]] ... GLINT: a highlight sweeps across the text between them
	// SPARKLE[:ms[:hold-ms]] ... SPARKLE: now and then, a highlight sweeps back across it, or a star twinkles
	bool sparkle = strcmp(sp, "SPARKLE") == 0 || strncmp(sp, "SPARKLE:", 8) == 0;
	if (strcmp(sp, "GLINT") == 0 && glint_capturing && !sparkle_capturing) {
		glint_end(glint_color(), glint_period, glint_hold);
		return nulstr;
	}
	if (strcmp(sp, "SPARKLE") == 0 && glint_capturing && sparkle_capturing) {
		sparkle_end(sparkle_color(), glint_period, glint_hold);
		return nulstr;
	}
	if (sparkle || strcmp(sp, "GLINT") == 0 || strncmp(sp, "GLINT:", 6) == 0) {
		if (glint_start()) {
			sparkle_capturing = sparkle;
			glint_period = 0;
			glint_hold = -1;
			size_t code_len = sparkle ? 7 : 5;
			if (sp[code_len] == ':') {
				char* p;
				glint_period = strtoul(sp + code_len + 1, &p, 10);
				if (*p == ':')
					glint_hold = strtoul(p + 1, NULL, 10);
			}
		}
		return nulstr;
	}

	if (strncmp(sp, "CACHE_AUDIO:", 12) == 0) {
		char arg[MAX_PATH + 1];

		(void)cache_sound(cmdstr(sp + 12, nulstr, nulstr, arg, sizeof arg, EX_UNSPECIFIED));
		return nulstr;
	}

	if (strncmp(sp, "MUSICVOL:", 9) == 0) {
		float db;

		if (audio_enabled()
		    && termaudio_parse_volume(sp + 9, &db))
			audio_music_volume(db);
		return nulstr;
	}

	/* Stopping sound is deliberately not gated on NO_SOUND: the flag can be
	   set while a loop is already playing. */
	if (strcmp(sp, "MUSICOFF") == 0 || strncmp(sp, "MUSICOFF:", 9) == 0) {
		{
			int fade = (sp[8] == ':') ? atoi(sp + 9) : 0;
			if (term->audio_files)
				audio_flush_music(fade > 0 ? (unsigned)fade : 0);
		}
		return nulstr;
	}

	if (strcmp(sp, "SOUNDOFF") == 0) {
		if (term->audio_files)
			audio_flush_all();
		return nulstr;
	}

	if (strcmp(sp, "EXPERT") == 0)
		return (useron.misc & EXPERT) ? text[On] : text[Off];

	if (strcmp(sp, "HOTKEYS") == 0)
		return (useron.misc & COLDKEYS) ? text[Off] : text[On];

	if (strcmp(sp, "MSGCLS") == 0)
		return (useron.misc & CLRSCRN) ? text[On] : text[Off];

	if (strcmp(sp, "FWD") == 0)
		return (useron.misc & NETMAIL) ? text[On] : text[Off];

	if (strcmp(sp, "REMSUBS") == 0)
		return (useron.misc & CURSUB) ? text[On] : text[Off];

	if (strcmp(sp, "FILEDESC") == 0)
		return (useron.misc & EXTDESC) ? text[On] : text[Off];

	if (strcmp(sp, "FILEFLAG") == 0)
		return (useron.misc & BATCHFLAG) ? text[On] : text[Off];

	if (strcmp(sp, "AUTOHANG") == 0)
		return (useron.misc & AUTOHANG) ? text[On] : text[Off];

	if (strcmp(sp, "AUTOLOGON") == 0)
		return (useron.misc & AUTOLOGON) ? text[On] : text[Off];

	if (strcmp(sp, "QUIET") == 0)
		return (useron.misc & QUIET) ? text[On] : text[Off];

	if (strcmp(sp, "ASKNSCAN") == 0)
		return (useron.misc & ASK_NSCAN) ? text[On] : text[Off];

	if (strcmp(sp, "ASKSSCAN") == 0)
		return (useron.misc & ASK_SSCAN) ? text[On] : text[Off];

	if (strcmp(sp, "ANFSCAN") == 0)
		return (useron.misc & ANFSCAN) ? text[On] : text[Off];

	if (strcmp(sp, "EDITOR") == 0)
		return (useron.xedit < 1 || useron.xedit >= cfg.total_xedits) ? text[None] : cfg.xedit[useron.xedit - 1]->name;

	if (strcmp(sp, "SHELL") == 0)
		return cfg.shell[useron.shell]->name;

	if (strcmp(sp, "TMP") == 0)
		return useron.tmpext;

	if (strcmp(sp, "PROT") == 0 || strcmp(sp, "PROLTR") == 0) { // PROLTR (PCBoard)
		safe_snprintf(str, maxlen, "%c", useron.prot);
		return str;
	}
	if (strcmp(sp, "PROTNAME") == 0 || strcmp(sp, "PROTOCOL") == 0 || strcmp(sp, "PRODESC") == 0) // PRODESC (PCBoard)
		return protname(useron.prot);

	if (strcmp(sp, "SEX") == 0 || strcmp(sp, "GENDER") == 0) {
		if (useron.gender <= ' ' || useron.gender == '?') // Unknown
			return nulstr;
		safe_snprintf(str, maxlen, "%c", useron.gender);
		return str;
	}

	if (!strcmp(sp, "QWKID") || !strcmp(sp, "ID")) // ID (Wildcat!)
		return cfg.sys_id;

	if ((dtparam = datetime_code(sp, "TIME")) != NULL || (dtparam = datetime_code(sp, "SYSTIME")) != NULL
	    || (dtparam = datetime_code(sp, "DATE")) != NULL || (dtparam = datetime_code(sp, "SYSDATE")) != NULL)
		return datetime_str(time(NULL), dtparam, str, maxlen, cols);

	if ((dtparam = datetime_code(sp, "TIME_UTC")) != NULL || (dtparam = datetime_code(sp, "DATE_UTC")) != NULL) {
		now = time(NULL);
		if (strcmp(dtparam, "U") != 0)
			now -= xpTimeZone_local() * 60;
		return datetime_str(now, dtparam, str, maxlen, cols);
	}

	if (!strcmp(sp, "TIME") || !strcmp(sp, "SYSTIME") || !strcmp(sp, "TIME_UTC")) {
		now = time(NULL);
		if (strcmp(sp, "TIME_UTC") == 0)
			gmtime_r(&now, &tm);
		else
			localtime_r(&now, &tm);
		return tm_as_hhmmss(&cfg, &tm, str, maxlen);
	}

	if (!strcmp(sp, "TIMEZONE"))
		return smb_zonestr(sys_timezone(&cfg), str);

	if (!strcmp(sp, "DATE") || !strcmp(sp, "SYSDATE") || !strcmp(sp, "DATE_UTC")) {
		now = time(NULL);
		if (strcmp(sp, "DATE_UTC") == 0)
			now -= xpTimeZone_local() * 60;
		return datestr(now);
	}

	if (strncmp(sp, "UTC:", 4) == 0) {
		SAFECOPY(tmp, sp + 4);
		c_unescape_str(tmp);
		now = time(NULL);
		gmtime_r(&now, &tm);
		strftime(str, maxlen, tmp, &tm);
		return str;
	}

	if (code_match(sp, "DATETIME", NULL) || code_match(sp, "DATETIME_UTC", NULL)
	    || code_match(sp, "DATETIMEZONE", NULL)) {
		char        zonebuf[32];
		const char* zone = "";
		const char* fmt = strchr(sp, ':');
		fmt = (fmt == NULL || fmt[1] == '\0') ? "F" : fmt + 1;
		now = time(NULL);
		if (strncmp(sp, "DATETIME_UTC", 12) == 0) {
			if (strcmp(fmt, "U") != 0)
				now -= xpTimeZone_local() * 60;
		} else if (strncmp(sp, "DATETIMEZONE", 12) == 0)
			zone = smb_zonestr(sys_timezone(&cfg), zonebuf);
		return datetime_str(now, fmt, str, maxlen, cols, zone);
	}

	if (strcmp(sp, "DATEFMT") == 0) {
		return date_format(&cfg, str, maxlen, /* verbal */false);
	}

	if (strcmp(sp, "BDATEFMT") == 0 || strcmp(sp, "BIRTHFMT") == 0) {
		return birthdate_format(&cfg, str, maxlen);
	}

	if (strcmp(sp, "CLOCK") == 0) {
		snprintf(str, maxlen, "%" PRIu64, xp_timer64());
		return str;
	}

	if (strcmp(sp, "TIMER") == 0) {
		snprintf(str, maxlen, "%f", (double)xp_timer());
		return str;
	}

	if (strcmp(sp, "GENDERS") == 0)
		return cfg.new_genders;

	int subnum = current_subnum();

	if (strcmp(sp, "MSGS") == 0) {
		snprintf(str, maxlen, "%u",  subnum_is_valid(subnum) ? getposts(&cfg, subnum) : 0);
		return str;
	}

	if (strcmp(sp, "NEWMSGS") == 0) {
		snprintf(str, maxlen, "%u",  subnum_is_valid(subnum) ? getnewposts(&cfg, subnum, subscan[subnum].ptr) : 0);
		return str;
	}

	if (strcmp(sp, "MAXMSGS") == 0) {
		uint msgs = subnum_is_valid(subnum) ? cfg.sub[subnum]->maxmsgs : 0;
		if (usrgrps && msgs == 0)
			return text[Unlimited];
		snprintf(str, maxlen, "%u",  msgs);
		return str;
	}

	if (!strcmp(sp, "TMSG")) {
		safe_snprintf(str, maxlen, "%" PRIu64, total_msgs(&cfg));
		return str;
	}

	if (!strcmp(sp, "TUSER")) {
		safe_snprintf(str, maxlen, "%u", total_users(&cfg));
		return str;
	}

	if (!strcmp(sp, "TFILE")) {
		safe_snprintf(str, maxlen, "%" PRIu64, total_files(&cfg));
		return str;
	}

	if (strncmp(sp, "FILES:", 6) == 0) { // Number of files in specified directory
		const char* path = getpath(&cfg, sp + 6);
		safe_snprintf(str, maxlen, "%u", getfilecount(path));
		return str;
	}

	if (strcmp(sp, "FILES") == 0) {  // Number of files in current directory
		safe_snprintf(str, maxlen, "%u", usrlibs ? getfiles(&cfg, usrdir[curlib][curdir[curlib]]) : 0);
		return str;
	}

	if (strcmp(sp, "MAXFILES") == 0) {  // Maximum number of files in current directory
		uint maxfiles = usrlibs ? cfg.dir[usrdir[curlib][curdir[curlib]]]->maxfiles : 0;
		if (maxfiles == 0)
			return text[Unlimited];
		snprintf(str, maxlen, "%u", maxfiles);
		return str;
	}

	if (strcmp(sp, "FILETYPES") == 0) { // Allowed file types in current directory
		if (usrlibs) {
			const dir_t* dir = cfg.dir[usrdir[curlib][curdir[curlib]]];
			if (dir->exts[0] == '\0')
				return text[All];
			else {
				safe_snprintf(str, maxlen, "%s", dir->exts);
				return str;
			}
		}
		return text[None];
	}

	if (strcmp(sp, "NEWFILES") == 0) {  // Number of new files in current directory
		safe_snprintf(str, maxlen, "%u", usrlibs ? getnewfiles(&cfg, usrdir[curlib][curdir[curlib]], ns_time) : 0);
		return str;
	}

	if (strncmp(sp, "FILESIZE:", 9) == 0) {
		const char* path = getpath(&cfg, sp + 9);
		return byte_estimate_to_str(getfilesizetotal(path), str, maxlen, /* unit: */ 1, /* precision: */ 1);
	}

	if (strcmp(sp, "FILESIZE") == 0)
		return byte_estimate_to_str(usrlibs ? getfilesizetotal(cfg.dir[usrdir[curlib][curdir[curlib]]]->path) : 0
		                     , str, maxlen, /* unit: */ 1, /* precision: */ 1);

	if (strncmp(sp, "FILEBYTES:", 10) == 0) {    // Number of bytes in specified file directory
		const char* path = getpath(&cfg, sp + 10);
		safe_snprintf(str, maxlen, "%" PRIu64, getfilesizetotal(path));
		return str;
	}

	if (strcmp(sp, "FILEBYTES") == 0) {  // Number of bytes in current file directory
		safe_snprintf(str, maxlen, "%" PRIu64
		              , usrlibs ? getfilesizetotal(cfg.dir[usrdir[curlib][curdir[curlib]]]->path) : 0);
		return str;
	}

	if (strncmp(sp, "FILEKB:", 7) == 0) {    // Number of kibibytes in specified file directory
		const char* path = getpath(&cfg, sp + 7);
		safe_snprintf(str, maxlen, "%1.1f", getfilesizetotal(path) / 1024.0);
		return str;
	}

	if (strcmp(sp, "FILEKB") == 0) { // Number of kibibytes in current file directory
		safe_snprintf(str, maxlen, "%1.1f"
		              , usrlibs ? getfilesizetotal(cfg.dir[usrdir[curlib][curdir[curlib]]]->path) / 1024.0 : 0);
		return str;
	}

	if (strncmp(sp, "FILEMB:", 7) == 0) {    // Number of mebibytes in current file directory
		const char* path = getpath(&cfg, sp + 7);
		safe_snprintf(str, maxlen, "%1.1f", getfilesizetotal(path) / (1024.0 * 1024.0));
		return str;
	}

	if (strcmp(sp, "FILEMB") == 0) { // Number of mebibytes in current file directory
		safe_snprintf(str, maxlen, "%1.1f"
		              , usrlibs ? getfilesizetotal(cfg.dir[usrdir[curlib][curdir[curlib]]]->path) / (1024.0 * 1024.0) : 0);
		return str;
	}

	if (strncmp(sp, "FILEGB:", 7) == 0) {    // Number of gibibytes in current file directory
		const char* path = getpath(&cfg, sp + 7);
		safe_snprintf(str, maxlen, "%1.1f", getfilesizetotal(path) / (1024.0 * 1024.0 * 1024.0));
		return str;
	}

	if (strcmp(sp, "FILEGB") == 0) { // Number of gibibytes in current file directory
		safe_snprintf(str, maxlen, "%1.1f"
		              , usrlibs ? getfilesizetotal(cfg.dir[usrdir[curlib][curdir[curlib]]]->path) / (1024.0 * 1024.0 * 1024.0) : 0);
		return str;
	}

	// ----------------------------------------------------------------------
	// Batch Download Queue
	if (strcmp(sp, "FFILES") == 0 ) { // PCBoard "Displays the number of files flagged for download"
		safe_snprintf(str, maxlen, "%u", static_cast<uint>(batdn_total())); // Example output: 58
		return str;
	}
	if (code_match(sp, "FBYTES", &param)) // PCBoard "The number of total bytes flagged for download" Example output: 4892174
		return byte_count(batdn_bytes(), str, maxlen, param, BYTE_COUNT_BYTES);
	if (code_match(sp, "FCOST", &param))
		return byte_count(batdn_cost(), str, maxlen, param, BYTE_COUNT_BYTES);
	if (code_match(sp, "FTIME", &param))
		return duration(batdn_time(), str, maxlen, param, DURATION_MINUTES);
	// ----------------------------------------------------------------------

	if (!strcmp(sp, "TCALLS") || !strcmp(sp, "NUMCALLS")) {
		getstats_cached(&cfg, 0, &stats);
		safe_snprintf(str, maxlen, "%u", stats.logons);
		return str;
	}

	if (!strcmp(sp, "PREVON") || !strcmp(sp, "LASTCALLERNODE")
	    || !strcmp(sp, "LASTCALLERSYSTEM"))
		return lastuseron;

	if (strcmp(sp, "LASTCALL") == 0)  // Wildcat "Last call to this node Date/Time"
		return timestr(laston_time);
	if ((dtparam = datetime_code(sp, "LASTCALL")) != NULL)
		return datetime_str(laston_time, dtparam, str, maxlen, cols);

	if (!strcmp(sp, "CLS") || !strcmp(sp, "CLEAR")) {
		cls();
		return nulstr;
	}

	if (strcmp(sp, "CLEAR_NOPAUSE") == 0) {
		cls(/* autopause: */ false);
		return nulstr;
	}

	if (strcmp(sp, "GETDIM") == 0) {
		getdimensions();
		return nulstr;
	}

	if (strcmp(sp, "GETKEY") == 0) {
		getkey();
		return nulstr;
	}

	if (strcmp(sp, "CONTINUE") == 0) {
		if (console & CON_ECHO_OFF) // in hidden text: don't wait for a key that nothing asks for
			return nulstr;
		char ch = getkey(K_UPPER);
		if (ch == no_key() || ch == quit_key())
			sys_status |= SS_ABORT;
		return nulstr;
	}

	if (strncmp(sp, "WAIT:", 5) == 0) {
		inkey(K_NONE, atoi(sp + 5) * 100);
		return nulstr;
	}

	if (strcmp(sp, "PAUSE") == 0) {
		pause();
		return nulstr;
	}

	if (strcmp(sp, "MORE") == 0) { // PCBoard: the same prompt as when the screen is full
		pause(/* set_abort: */ !output_noabort, /* more: */ true);
		return nulstr;
	}

	if (strcmp(sp, "ENTER") == 0 || strcmp(sp, "WAIT") == 0) { // ENTER (Wildcat!), WAIT (PCBoard)
		pause(/* set_abort: */ false);
		return nulstr;
	}

	if (!strcmp(sp, "RESETPAUSE")) {
		reset_pause();
		return nulstr;
	}

	if (!strcmp(sp, "NOPAUSE") || !strcmp(sp, "POFF")) {
		sys_status ^= SS_PAUSEOFF;
		return nulstr;
	}

	if (!strcmp(sp, "PON") || !strcmp(sp, "AUTOMORE")) {
		sys_status ^= SS_PAUSEON;
		return nulstr;
	}

	if (strcmp(sp, "EARLYPAUSE") == 0) {
		sys_status ^= SS_EARLYPAUSE;
		return nulstr;
	}

	if (strcmp(sp, "PSTAT") == 0)
		return pause_enabled() ? text[On] : text[Off];

	if (strcmp(sp, "RAWIO") == 0)
		return (console & CON_RAW_IN) ? text[On] : text[Off];

	if (strncmp(sp, "FILL:", 5) == 0) {
		SAFECOPY(tmp, sp + 5);
		int margin = centered ? term->column : 1;
		if (margin < 1)
			margin = 1;
		c_unescape_str(tmp);
		while (*tmp && online && term->column < cols - margin)
			bputs(tmp, P_TRUNCATE);
		return nulstr;
	}

	if (strncmp(sp, "POS:", 4) == 0) {   // PCBoard	(nn is 1 based)
		i = atoi(sp + 4);
		if (i >= 1)  // Convert to 0-based
			i--;
		for (l = (long)i - (long)term->column; l > 0; l--)
			outchar(' ');
		return nulstr;
	}

	if (strncmp(sp, "DELAY:", 6) == 0) { // PCBoard
		if (term->fade_in_ms)
			palette_settle();   // the delay is for seeing what's displayed so far
		mswait(atoi(sp + 6) * 100);
		return nulstr;
	}

	if (strcmp(sp, "YESCHAR") == 0) {    // PCBoard
		safe_snprintf(str, maxlen, "%c", yes_key());
		return str;
	}

	if (strcmp(sp, "NOCHAR") == 0) {     // PCBoard
		safe_snprintf(str, maxlen, "%c", no_key());
		return str;
	}

	if (strcmp(sp, "QUITCHAR") == 0) {
		char key = quit_key();
		if (key == 0)
			return nulstr;
		safe_snprintf(str, maxlen, "%c", key);
		return str;
	}

	if (strcmp(sp, "UPLOADCHAR") == 0) {
		safe_snprintf(str, maxlen, "%c", upload_key());
		return str;
	}

	if (strcmp(sp, "DOWNLOADCHAR") == 0) {
		safe_snprintf(str, maxlen, "%c", download_key());
		return str;
	}

	if (strcmp(sp, "CONFIGURECHAR") == 0) {
		safe_snprintf(str, maxlen, "%c", configure_key());
		return str;
	}

	if (strcmp(sp, "SELECTCHAR") == 0) {
		safe_snprintf(str, maxlen, "%c", select_key());
		return str;
	}

	if (strcmp(sp, "POINTERSCHAR") == 0) {
		safe_snprintf(str, maxlen, "%c", pointers_key());
		return str;
	}

	if (strncmp(sp, "BPS:", 4) == 0) {
		term->set_output_rate((enum output_rate)atoi(sp + 4));
		return nulstr;
	}

	if (strncmp(sp, "TEXT:", 5) == 0) {
		i = atoi(sp + 5);
		if (i >= 1 && i <= TOTAL_TEXT)
			return text[i - 1];
		else
			return get_text(sp + 5);
	}

	if (!strcmp(sp, "BELL") || !strcmp(sp, "BEEP"))
		return "\a";

	if (!strcmp(sp, "EVENT")) {
		if (event_time == 0)
			return "<none>";
		return timestr(event_time);
	}
	if ((dtparam = datetime_code(sp, "EVENT")) != NULL) {
		if (event_time == 0)
			return "<none>";
		return datetime_str(event_time, dtparam, str, maxlen, cols);
	}

	if (strcmp(sp, "NODE_USER") == 0)
		return thisnode.misc & NODE_ANON ? text[UNKNOWN_USER] : useron.alias;

	if (!strncmp(sp, "NODE", 4) && IS_DIGIT(sp[4])) {
		i = atoi(sp + 4);
		if (i && i <= cfg.sys_nodes) {
			getnodedat(i, &node);
			printnodedat(i, &node);
		}
		return nulstr;
	}

	if (!strcmp(sp, "WHO")) {
		whos_online(true);
		return nulstr;
	}

	/* User Codes */

	if (!strcmp(sp, "USER") || !strcmp(sp, "ALIAS") || !strcmp(sp, "NAME"))
		return useron.alias;

	if (!strcmp(sp, "FIRST")) {
		safe_snprintf(str, maxlen, "%s", useron.alias);
		tp = strchr(str, ' ');
		if (tp)
			*tp = 0;
		return str;
	}

	if (strcmp(sp, "USERNUM") == 0 || strcmp(sp, "UN") == 0 || strcmp(sp, "USERID") == 0) { // USERID (Wildcat!)
		safe_snprintf(str, maxlen, "%u", useron.number);
		return str;
	}

	if (!strcmp(sp, "PHONE") || !strcmp(sp, "HOMEPHONE")
	    || !strcmp(sp, "DATAPHONE") || !strcmp(sp, "DATA"))
		return useron.phone;

	if (!strcmp(sp, "ADDR1"))
		return useron.address;

	if (strcmp(sp, "FROM") == 0 || strcmp(sp, "ADDR2") == 0)
		return useron.location;

	if (!strcmp(sp, "CITY")) {
		safe_snprintf(str, maxlen, "%s", useron.location);
		char* p = strchr(str, ',');
		if (p) {
			*p = 0;
			return str;
		}
		return nulstr;
	}

	if (!strcmp(sp, "STATE")) {
		char* p = strchr(useron.location, ',');
		if (p) {
			p++;
			if (*p == ' ')
				p++;
			return p;
		}
		return nulstr;
	}

	if (!strcmp(sp, "CPU"))
		return useron.host;

	if (!strcmp(sp, "HOST"))
		return client_name;

	if (!strcmp(sp, "BDATE"))
		return getbirthdstr(&cfg, useron.birth, str, maxlen);

	if (strcmp(sp, "BIRTH") == 0)
		return format_birthdate(&cfg, useron.birth, str, maxlen);

	if (strncmp(sp, "BDATE:", 6) == 0 || strncmp(sp, "BIRTH:", 6) == 0) {
		if (getbirthday(&cfg, useron.birth) == 0) // Not a full date
			return format_birthdate(&cfg, useron.birth, str, maxlen);
		SAFECOPY(tmp, sp + 6);
		c_unescape_str(tmp);
		tm.tm_year = getbirthyear(&cfg, useron.birth) - 1900;
		tm.tm_mon = getbirthmonth(&cfg, useron.birth) - 1;
		tm.tm_mday = getbirthday(&cfg, useron.birth);
		mktime(&tm);
		strftime(str, maxlen, tmp, &tm);
		return str;
	}

	if (!strcmp(sp, "AGE")) {
		int age = getage(&cfg, useron.birth);
		if (age < 1) // Unknown
			return nulstr;
		safe_snprintf(str, maxlen, "%u", age);
		return str;
	}

	if (!strcmp(sp, "CALLS") || !strcmp(sp, "NUMTIMESON")) {
		safe_snprintf(str, maxlen, "%u", useron.logons);
		return str;
	}

	if (strcmp(sp, "PWAGE") == 0) {
		time_t age = time(NULL) - useron.pwmod;
		safe_snprintf(str, maxlen, "%d", (uint)(age / (24 * 60 * 60)));
		return str;
	}

	if (strcmp(sp, "PWDATE") == 0 || strcmp(sp, "MEMO") == 0)
		return datestr(useron.pwmod);
	if ((dtparam = datetime_code(sp, "PWDATE")) != NULL)
		return datetime_str(useron.pwmod, dtparam, str, maxlen, cols);

	if (!strcmp(sp, "SEC") || !strcmp(sp, "SECURITY")) {
		safe_snprintf(str, maxlen, "%u", useron.level);
		return str;
	}

	if (!strcmp(sp, "SINCE"))
		return datestr(useron.firston);
	if ((dtparam = datetime_code(sp, "SINCE")) != NULL)
		return datetime_str(useron.firston, dtparam, str, maxlen, cols);

	// ----------------------------------------------------------------------
	// Time "used" this call (doesn't count time earned uploading, etc.)
	if (strcmp(sp, "TIMEUSED") == 0) { // PCBoard "Total number of minutes used during current call"
		safe_snprintf(str, maxlen, "%u", timeused() / 60);
		return str;
	}
	if (code_match(sp, "TUSED", &param))
		return duration(timeused(), str, maxlen, param, DURATION_TRUNCATED_HHMMSS);
	// ----------------------------------------------------------------------

	// ----------------------------------------------------------------------
	// Time "online" this call
	if (code_match(sp, "TIMEON", &param)) // Wildcat! "Time on system this call"
		return duration(timeon(), str, maxlen, param, DURATION_MINUTES);
	// ----------------------------------------------------------------------

	// ----------------------------------------------------------------------
	// Time "remaining" this call
	if (!strcmp(sp, "MINLEFT") // PCBoard "Minutes left on system (includes download time estimates)."
		|| !strcmp(sp, "LEFT") // Wildcat! "Time remaining this call"
		|| !strcmp(sp, "TIMELEFT")) { // PCBoard "Minutes left on system (excludes download time estimates)."
		safe_snprintf(str, maxlen, "%u", gettimeleft(/* handle_out_of_time: */ !measure) / 60);
		return str;
	}
	if (code_match(sp, "TLEFT", &param))
		return duration(gettimeleft(/* handle_out_of_time: */ !measure), str, maxlen, param, DURATION_TRUNCATED_HHMMSS);
	// ----------------------------------------------------------------------

	// ----------------------------------------------------------------------
	// Time "allowed" per day/call
	if (code_match(sp, "MPERC", &param)
		|| code_match(sp, "TIMELIMIT", &param)) // PCBoard "The daily/session time limit of the caller." Example output: "30"
		return minutes(cfg.level_timepercall[useron.level], str, maxlen, param, DURATION_MINUTES);

	if (code_match(sp, "MPERD", &param))
		return minutes(cfg.level_timeperday[useron.level], str, maxlen, param, DURATION_MINUTES);

	if (code_match(sp, "TPERD", &param))
		return minutes(cfg.level_timeperday[useron.level], str, maxlen, param, DURATION_FULL_HHMM);

	if (code_match(sp, "TPERC", &param))
		return minutes(cfg.level_timepercall[useron.level], str, maxlen, param, DURATION_FULL_HHMM);
	// ----------------------------------------------------------------------

	if (code_match(sp, "INACTIVITY", &param))  // the user input inactivity hang-up
		return duration(cfg.max_getkey_inactivity, str, maxlen, param, DURATION_EXACT_WORDS);

	if (strcmp(sp, "MAXCALLS") == 0) {
		safe_snprintf(str, maxlen, "%u", cfg.level_callsperday[useron.level]);
		return str;
	}

	if (strcmp(sp, "MAXPOSTS") == 0) {
		safe_snprintf(str, maxlen, "%u", cfg.level_postsperday[useron.level]);
		return str;
	}

	if (strcmp(sp, "MAXMAILS") == 0) {
		safe_snprintf(str, maxlen, "%u", cfg.level_emailperday[useron.level]);
		return str;
	}

	if (strcmp(sp, "MAXLINES") == 0) {
		safe_snprintf(str, maxlen, "%u", cfg.level_linespermsg[useron.level]);
		return str;
	}

	if (!strcmp(sp, "LASTON"))
		return timestr(useron.laston);
	if ((dtparam = datetime_code(sp, "LASTON")) != NULL)
		return datetime_str(useron.laston, dtparam, str, maxlen, cols);

	if (!strcmp(sp, "LASTDATEON")) // PCBoard "Last date the caller called the system."
		return datestr(useron.laston);

	if (!strcmp(sp, "LASTTIMEON")) // PCBoard "Last time the caller called the system."
		return time_as_hhmmss(&cfg, useron.laston, str, maxlen);

	if (!strcmp(sp, "FIRSTON"))
		return timestr(useron.firston);
	if ((dtparam = datetime_code(sp, "FIRSTON")) != NULL)
		return datetime_str(useron.firston, dtparam, str, maxlen, cols);

	if (!strcmp(sp, "FIRSTDATEON"))
		return datestr(useron.firston);

	if (!strcmp(sp, "FIRSTTIMEON"))
		return time_as_hhmmss(&cfg, useron.firston, str, maxlen);

	if (strcmp(sp, "EMAILS") == 0) {
		safe_snprintf(str, maxlen, "%u", useron.emails);
		return str;
	}

	if (strcmp(sp, "FBACKS") == 0) {
		safe_snprintf(str, maxlen, "%u", useron.fbacks);
		return str;
	}

	if (strcmp(sp, "ETODAY") == 0) {
		safe_snprintf(str, maxlen, "%u", useron.etoday);
		return str;
	}

	if (strcmp(sp, "PTODAY") == 0) {
		safe_snprintf(str, maxlen, "%u", useron.ptoday);
		return str;
	}

	if (strcmp(sp, "DTODAY") == 0) {
		safe_snprintf(str, maxlen, "%u", useron.dtoday);
		return str;
	}

	// Note: @DAYBYTES@ = "Daily download K" in Wildcat 4 Sysop Guide, but "Number of bytes downloaded today" in PCBoard v15.2 Sysop Manual
	if (strcmp(sp, "DAYBYTES") == 0) {
		safe_snprintf(str, maxlen, "%" PRIu64, useron.btoday);
		return str;
	}

	if (code_match(sp, "BTODAY", &param))
		return byte_count(useron.btoday, str, maxlen, param, BYTE_COUNT_VERBAL);

	if (strcmp(sp, "KTODAY") == 0) {
		safe_snprintf(str, maxlen, "%" PRIu64, useron.btoday / 1024);
		return str;
	}

	if (strcmp(sp, "LTODAY") == 0) {
		safe_snprintf(str, maxlen, "%u", useron.ltoday);
		return str;
	}

	// ----------------------------------------------------------------------
	// Time "used" today (including current call)
	if (code_match(sp, "MTODAY", &param) || code_match(sp, "TOTALTIME", &param)) // PCBoard TOTALTIME: "Total number of minutes used during current day."
		return minutes(useron_minutes_today(), str, maxlen, param, DURATION_MINUTES);

	if (code_match(sp, "TTODAY", &param))
		return minutes(useron_minutes_today(), str, maxlen, param, DURATION_FULL_HHMM);
	// ----------------------------------------------------------------------

	// ----------------------------------------------------------------------
	// Total time "used" (all time)
	if (code_match(sp, "MTOTAL", &param))
		return minutes(useron_minutes_total(), str, maxlen, param, DURATION_MINUTES);

	if (code_match(sp, "TTOTAL", &param))
		return minutes(useron_minutes_total(), str, maxlen, param, DURATION_FULL_HHMM);
	// ----------------------------------------------------------------------

	// ----------------------------------------------------------------------
	// Time "last" session
	if (code_match(sp, "TLAST", &param))
		return minutes(useron.tlast, str, maxlen, param, DURATION_MINUTES);
	// ----------------------------------------------------------------------

	// ----------------------------------------------------------------------
	// Extra time "available"
	if (code_match(sp, "MEXTRA", &param))
		return minutes(useron.textra, str, maxlen, param, DURATION_MINUTES);

	if (code_match(sp, "TEXTRA", &param))
		return minutes(useron.textra, str, maxlen, param, DURATION_FULL_HHMM);
	// ----------------------------------------------------------------------

	// ----------------------------------------------------------------------
	// Time "banked"
	if (code_match(sp, "MBANKED", &param))
		return minutes(useron.min, str, maxlen, param, DURATION_MINUTES);

	if (code_match(sp, "TBANKED", &param))
		return minutes(useron.min, str, maxlen, param, DURATION_FULL_HHMM);
	// ----------------------------------------------------------------------

	if (!strcmp(sp, "MSGLEFT") || !strcmp(sp, "MSGSLEFT")) {
		safe_snprintf(str, maxlen, "%u", useron.posts);
		return str;
	}

	if (!strcmp(sp, "MSGREAD")) {
		safe_snprintf(str, maxlen, "%u", posts_read);
		return str;
	}

	if (code_match(sp, "FREESPACE", &param))
		return byte_count(getfreediskspace(cfg.temp_dir, 0), str, maxlen, param, BYTE_COUNT_BYTES);

	if (!strcmp(sp, "FREESPACEK")) {
		safe_snprintf(str, maxlen, "%" PRIu64, getfreediskspace(cfg.temp_dir, 1024));
		return str;
	}

	if (strcmp(sp, "FREESPACEM") == 0) {
		safe_snprintf(str, maxlen, "%" PRIu64, getfreediskspace(cfg.temp_dir, 1024 * 1024));
		return str;
	}

	if (strcmp(sp, "FREESPACEG") == 0) {
		safe_snprintf(str, maxlen, "%" PRIu64, getfreediskspace(cfg.temp_dir, 1024 * 1024 * 1024));
		return str;
	}

	if (strcmp(sp, "FREESPACET") == 0) {
		safe_snprintf(str, maxlen, "%" PRIu64, getfreediskspace(cfg.temp_dir, 1024 * 1024 * 1024) / 1024);
		return str;
	}

	if (strcmp(sp, "MINSPACE") == 0)
		return byte_count_to_str(cfg.min_dspace, str, maxlen);

	if (code_match(sp, "UPB", &param))
		return byte_count(useron.ulb, str, maxlen, param, BYTE_COUNT_VERBAL);

	if (!strcmp(sp, "UPBYTES")) { // PCBoard: "total number of bytes the user has uploaded" (Example output: 36,928,674)
		safe_snprintf(str, maxlen, "%" PRIu64, useron.ulb);
		return str;
	}

	if (!strcmp(sp, "UPK")) { // Wildcat! "Total upload kilobytes"
		safe_snprintf(str, maxlen, "%" PRIu64, useron.ulb / 1024L);
		return str;
	}

	if (!strcmp(sp, "UPS") // Wildcat! "Total number of uploads"
		|| !strcmp(sp, "UPFILES")) { // PCBoard "total number of files the user has uploaded"
		safe_snprintf(str, maxlen, "%u", useron.uls);
		return str;
	}

	if (code_match(sp, "DLB", &param))
		return byte_count(useron.dlb, str, maxlen, param, BYTE_COUNT_VERBAL);

	if (!strcmp(sp, "DLBYTES")) {
		safe_snprintf(str, maxlen, "%" PRIu64, useron.dlb);
		return str;
	}

	if (!strcmp(sp, "DOWNK")) {
		safe_snprintf(str, maxlen, "%" PRIu64, useron.dlb / 1024L);
		return str;
	}

	if (!strcmp(sp, "DOWNS") || !strcmp(sp, "DLFILES")) {
		safe_snprintf(str, maxlen, "%u", useron.dls);
		return str;
	}

	if (strcmp(sp, "PCR") == 0) {
		float f = 0;
		if (useron.posts)
			f = (float)useron.logons / useron.posts;
		safe_snprintf(str, maxlen, "%u", f ? (uint)(100 / f) : 0);
		return str;
	}

#if 0
	if (strcmp(sp, "BYTERATIO") == 0) { // PCBoard BYTERATIO Example Output: "5:1"
		float f = 0;
		if (useron.ulb)
			f = (float)useron.dlb / useron.ulb;
		safe_snprintf(str, maxlen, "%u", f ? (uint)(100 / f) : 0);
		return str;
	}
#endif
	if (strcmp(sp, "UDR") == 0) {
		float f = 0;
		if (useron.ulb)
			f = (float)useron.dlb / useron.ulb;
		safe_snprintf(str, maxlen, "%u", f ? (uint)(100 / f) : 0);
		return str;
	}

	if (strcmp(sp, "UDFR") == 0) {
		float f = 0;
		if (useron.uls)
			f = (float)useron.dls / useron.uls;
		safe_snprintf(str, maxlen, "%u", f ? (uint)(100 / f) : 0);
		return str;
	}

	if (!strcmp(sp, "LASTNEW"))
		return datestr(ns_time);
	if ((dtparam = datetime_code(sp, "LASTNEW")) != NULL || (dtparam = datetime_code(sp, "NEWFILETIME")) != NULL)
		return datetime_str(ns_time, dtparam, str, maxlen, cols);

	if (!strcmp(sp, "NEWFILETIME"))
		return timestr(ns_time);

	if (strcmp(sp, "MAXDL") == 0) {
		uint max_files = user_downloads_per_day(&cfg, &useron);
		if (max_files == UINT_MAX)
			return text[Unlimited];
		safe_snprintf(str, maxlen, "%u", max_files);
		return str;
	}

	if (!strcmp(sp, "MAXDK") || !strcmp(sp, "DLKLIMIT") || !strcmp(sp, "KBLIMIT")) {
		safe_snprintf(str, maxlen, "%" PRIu64, cfg.level_freecdtperday[useron.level] / 1024L);
		return str;
	}

	if (!strcmp(sp, "USEDCDT")) {    /* amt of free cdts used today */
		safe_snprintf(str, maxlen, "%" PRIu64, cfg.level_freecdtperday[useron.level] - useron.freecdt);
		return str;
	}

	if (!strcmp(sp, "BYTELIMIT")) {
		safe_snprintf(str, maxlen, "%" PRIu64, cfg.level_freecdtperday[useron.level]);
		return str;
	}

	if (code_match(sp, "CDTPERD", &param))
		return byte_count(cfg.level_freecdtperday[useron.level], str, maxlen, param, BYTE_COUNT_VERBAL);

	if (code_match(sp, "CDTUSED", &param))
		return byte_count(cfg.level_freecdtperday[useron.level] - useron.freecdt, str, maxlen, param, BYTE_COUNT_VERBAL);

	if (!strcmp(sp, "KBLEFT")) {
		safe_snprintf(str, maxlen, "%" PRIu64, user_available_credits(&useron) / 1024UL);
		return str;
	}

	if (!strcmp(sp, "BYTESLEFT")) {
		safe_snprintf(str, maxlen, "%" PRIu64, user_available_credits(&useron));
		return str;
	}

	if (code_match(sp, "CDTLEFT", &param))
		// coverity[INTEGER_OVERFLOW:SUPPRESS] available credits cannot exceed INT64_MAX in practice (~9 EiB)
		return byte_count(static_cast<int64_t>(user_available_credits(&useron)), str, maxlen, param, BYTE_COUNT_VERBAL);

	if (code_match(sp, "CREDITS", &param) || code_match(sp, "ACCBAL", &param)) // ACCBAL (Wildcat!)
		return byte_count(useron.cdt, str, maxlen, param, BYTE_COUNT_BYTES);

	if (code_match(sp, "FREECDT", &param))
		return byte_count(useron.freecdt, str, maxlen, param, BYTE_COUNT_BYTES);

	if (!strcmp(sp, "CONF") || !strcmp(sp, "CONFNAME")) { // CONFNAME (PCBoard)
		safe_snprintf(str, maxlen, "%s %s"
		              , usrgrps ? cfg.grp[usrgrp[curgrp]]->sname :nulstr
		              , usrgrps ? cfg.sub[usrsub[curgrp][cursub[curgrp]]]->sname : nulstr);
		return str;
	}

	if (!strcmp(sp, "CONFNUM")) {
		safe_snprintf(str, maxlen, "%u %u", curgrp + 1, cursub[curgrp] + 1);
		return str;
	}

	if (!strcmp(sp, "NUMDIR")) {
		safe_snprintf(str, maxlen, "%u %u", usrlibs ? curlib + 1 : 0, usrlibs ? curdir[curlib] + 1 : 0);
		return str;
	}

	if (!strcmp(sp, "EXDATE") || !strcmp(sp, "EXPDATE"))
		return datestr(useron.expire);
	if ((dtparam = datetime_code(sp, "EXPDATE")) != NULL) {
		if (!useron.expire)
			return nulstr;
		return datetime_str(useron.expire, dtparam, str, maxlen, cols);
	}

	if (!strcmp(sp, "EXPDAYS")) {
		l = (uint)(useron.expire - time(&now));
		if (l < 0)
			l = 0;
		safe_snprintf(str, maxlen, "%lu", l / (1440L * 60L));
		return str;
	}

	if (strcmp(sp, "NOTE") == 0 || strcmp(sp, "MEMO1") == 0)
		return useron.note;

	if (strcmp(sp, "REALNAME") == 0 || !strcmp(sp, "MEMO2") || !strcmp(sp, "COMPANY"))
		return useron.name;

	if (!strcmp(sp, "ZIP"))
		return useron.zipcode;

	if (!strcmp(sp, "HANGUP")) {
		if (!(console & CON_ECHO_OFF)) // not in hidden text, e.g. @IF:...@@HANGUP@@ENDIF@
			hangup();
		return nulstr;
	}

	if (strcmp(sp, "LOGOFF") == 0) {
		if (!(console & CON_ECHO_OFF)) // not in hidden text
			logoff();
		return nulstr;
	}

	if (!strncmp(sp, "SETSTR:", 7)) {
		strcpy(main_csi.str, sp + 7);
		return nulstr;
	}

	if (strcmp(sp, "STR") == 0) {
		return main_csi.str;
	}

	if (strncmp(sp, "STRVAR:", 7) == 0) {
		uint32_t crc = crc32(sp + 7, 0);
		if (main_csi.str_var && main_csi.str_var_name) {
			for (i = 0; i < main_csi.str_vars; i++)
				if (main_csi.str_var_name[i] == crc)
					return main_csi.str_var[i];
		}
		return nulstr;
	}

	if (strncmp(sp, "JS:", 3) == 0) {
		jsval val;
		if (JS_GetProperty(js_cx, obj == NULL ? js_glob : obj, sp + 3, &val))
			JSVALUE_TO_STRBUF(js_cx, val, str, maxlen, NULL);
		return str;
	}

	if (strcmp(sp, "OPTEXT") == 0)
		return optext;

	// User Property value
	if (strncmp(sp, "PROP:", 5) == 0) {
		sp += 5;
		char* section = ROOT_SECTION;
		char tmp[128];
		if (*sp == '[') { // [section]key
			SAFECOPY(tmp, sp + 1);
			char* end = strchr(tmp, ']');
			if (end != nullptr) {
				*end = '\0';
				section = tmp;
				sp += (end - tmp) + 2;
			}
		}
		else { // section:key
			SAFECOPY(tmp, sp);
			char* end = strchr(tmp, ':');
			if (end != nullptr) {
				*end = '\0';
				section = tmp;
				sp += (end - tmp) + 1;
			}
		}
		char key[128];
		SKIP_CHAR(sp, ':');
		SAFECOPY(key, sp);
		user_get_property(&cfg, useron.number, section, key, str, maxlen);
		return str;
	}

	if (!strncmp(sp, "EXEC:", 5)) {
		SAFECOPY(tmp, sp + 5);
		c_unescape_str(tmp);
		exec_bin(tmp, &main_csi);
		return nulstr;
	}

	// Loadable module by main.ini [module] key, with optional :-separated arguments
	if (!strncmp(sp, "MOD:", 4)) {
		SAFECOPY(tmp, sp + 4);
		char* args = strchr(tmp, ':');
		if (args != nullptr) {
			*args = '\0';
			++args;
			for (char* p = args; *p != '\0'; ++p) {
				if (*p == ':')
					*p = ' ';
			}
		}
		struct loadable_module* mod = get_loadable_module(&cfg, tmp);
		if (mod == nullptr)
			lprintf(LOG_WARNING, "Unknown loadable module in @-code: %s", tmp);
		else if (args != nullptr && *args != '\0')
			exec_mod(mod, nullptr, "%s", args);
		else
			exec_mod(mod);
		return nulstr;
	}

	if (!strncmp(sp, "EXEC_XTRN:", 10)) {
		for (i = 0; i < cfg.total_xtrns; i++)
			if (!stricmp(cfg.xtrn[i]->code, sp + 10))
				break;
		if (i < cfg.total_xtrns)
			exec_xtrn(i);
		return nulstr;
	}

	const int noscroll = (pmode == nullptr) ? 0 : (*pmode & P_NOSCROLL);
	if (!strncmp(sp, "MENU:", 5)) {
		text_included = true;
		menu(sp + 5, noscroll);
		text_included = false;  // if nothing was displayed
		return nulstr;
	}

	if (!strncmp(sp, "CONDMENU:", 9)) {
		text_included = true;
		menu(sp + 9, P_NOERROR | noscroll);
		text_included = false;  // if nothing was displayed
		return nulstr;
	}

	if (!strncmp(sp, "TYPE:", 5)) {
		text_included = true;
		printfile(cmdstr(sp + 5, nulstr, nulstr, str, maxlen, EX_UNSPECIFIED), P_MODS | noscroll);
		text_included = false;  // if nothing was displayed
		return nulstr;
	}

	if (!strncmp(sp, "INCLUDE:", 8)) {
		text_included = true;
		printfile(cmdstr(sp + 8, nulstr, nulstr, str, maxlen, EX_UNSPECIFIED), P_OPENCLOSE | P_NOCRLF | P_SAVEATR | P_MODS | noscroll);
		text_included = false;  // if nothing was displayed
		return nulstr;
	}

	if (!strcmp(sp, "QUESTION"))
		return question;

	if (!strcmp(sp, "HANDLE"))
		return useron.handle;

	if (strcmp(sp, "LASTIP") == 0)
		return useron.ipaddr;

	if (!strcmp(sp, "CID") || !strcmp(sp, "IP") || !strcmp(sp, "CALLID")) // CALLID (Wildcat!)
		return cid;

	if (!strcmp(sp, "LOCAL-IP"))
		return local_addr;

	if (!strcmp(sp, "CRLF"))
		return "\r\n";

	if (!strcmp(sp, "PUSHXY")) {
		term->save_cursor_pos();
		return nulstr;
	}

	if (!strcmp(sp, "POPXY")) {
		term->restore_cursor_pos();
		return nulstr;
	}

	if (!strcmp(sp, "HOME")) {
		term->cursor_home();
		return nulstr;
	}

	if (!strcmp(sp, "CLRLINE")) {
		term->clearline();
		return nulstr;
	}

	if (!strcmp(sp, "CLR2EOL") || !strcmp(sp, "CLREOL")) {
		term->cleartoeol();
		return nulstr;
	}

	if (!strcmp(sp, "CLR2EOS")) {
		term->cleartoeos();
		return nulstr;
	}

	if (!strncmp(sp, "UP:", 3)) {
		int count = atoi(sp + 3);
		if (count > 0)
			term->cursor_up(count);
		return str;
	}

	if (!strncmp(sp, "DOWN:", 5)) {
		int count = atoi(sp + 5);
		if (count > 0)
			term->cursor_down(count);
		return str;
	}

	if (!strncmp(sp, "LEFT:", 5)) {
		int count = atoi(sp + 5);
		if (count > 0)
			term->cursor_left(count);
		return str;
	}

	if (!strncmp(sp, "RIGHT:", 6)) {
		int count = atoi(sp + 6);
		if (count > 0)
			term->cursor_right(count);
		return str;
	}

	if (!strncmp(sp, "GOTOXY:", 7)) {
		const char* cp = strchr(sp, ',');
		if (cp != NULL) {
			cp++;
			term->gotoxy(atoi(sp + 7), atoi(cp));
		}
		return nulstr;
	}

	if (strcmp(sp, "GRP") == 0)
		return subnum_is_valid(subnum) ? cfg.grp[cfg.sub[subnum]->grp]->sname : "Local";

	if (strcmp(sp, "GRPL") == 0)
		return subnum_is_valid(subnum) ? cfg.grp[cfg.sub[subnum]->grp]->lname : "Local";

	if (!strcmp(sp, "GN")) {
		if (SMB_IS_OPEN(&smb))
			ugrp = getusrgrp(smb.subnum);
		else
			ugrp = usrgrps ? curgrp + 1 : 0;
		safe_snprintf(str, maxlen, "%u", ugrp);
		return str;
	}

	if (!strcmp(sp, "GL")) {
		if (SMB_IS_OPEN(&smb))
			ugrp = getusrgrp(smb.subnum);
		else
			ugrp = usrgrps ? curgrp + 1 : 0;
		safe_snprintf(str, maxlen, "%-4u", ugrp);
		return str;
	}

	if (!strcmp(sp, "GR")) {
		if (SMB_IS_OPEN(&smb))
			ugrp = getusrgrp(smb.subnum);
		else
			ugrp = usrgrps ? curgrp + 1 : 0;
		safe_snprintf(str, maxlen, "%4u", ugrp);
		return str;
	}

	if (strcmp(sp, "SUB") == 0)
		return subnum_is_valid(subnum) ? cfg.sub[subnum]->sname : "Mail";

	if (strcmp(sp, "SUBL") == 0)
		return subnum_is_valid(subnum) ? cfg.sub[subnum]->lname : "Mail";

	if (strcmp(sp, "QWKNAME") == 0)
		return subnum_is_valid(subnum) ? cfg.sub[subnum]->qwkname : "Mail";

	if (strcmp(sp, "QWKTAG") == 0)
		return subnum_is_valid(subnum) ? cfg.sub[subnum]->tagline : "Mail";

	if (strcmp(sp, "FIDOORIGIN") == 0)
		return subnum_is_valid(subnum) ? cfg.sub[subnum]->origline : nulstr;

	if (strcmp(sp, "FIDOAREA") == 0)
		return subnum_is_valid(subnum) ? sub_area_tag(&cfg, cfg.sub[subnum], str, maxlen) : nulstr;

	if (strcmp(sp, "NEWSGROUP") == 0)
		return subnum_is_valid(subnum) ? sub_newsgroup_name(&cfg, cfg.sub[subnum], str, maxlen) : nulstr;

	if (!strcmp(sp, "SN")) {
		if (SMB_IS_OPEN(&smb))
			usub = getusrsub(smb.subnum);
		else
			usub = usrgrps ? cursub[curgrp] + 1 : 0;
		safe_snprintf(str, maxlen, "%u", usub);
		return str;
	}

	if (!strcmp(sp, "SL")) {
		if (SMB_IS_OPEN(&smb))
			usub = getusrsub(smb.subnum);
		else
			usub = usrgrps ? cursub[curgrp] + 1 : 0;
		safe_snprintf(str, maxlen, "%-4u", usub);
		return str;
	}

	if (!strcmp(sp, "SR")) {
		if (SMB_IS_OPEN(&smb))
			usub = getusrsub(smb.subnum);
		else
			usub = usrgrps ? cursub[curgrp] + 1 : 0;
		safe_snprintf(str, maxlen, "%4u", usub);
		return str;
	}

	if (!strcmp(sp, "LIB"))
		return usrlibs ? cfg.lib[usrlib[curlib]]->sname : nulstr;

	if (!strcmp(sp, "LIBL"))
		return usrlibs ? cfg.lib[usrlib[curlib]]->lname : nulstr;

	if (!strcmp(sp, "LN")) {
		safe_snprintf(str, maxlen, "%u", usrlibs ? curlib + 1 : 0);
		return str;
	}

	if (!strcmp(sp, "LL")) {
		safe_snprintf(str, maxlen, "%-4u", usrlibs ? curlib + 1 : 0);
		return str;
	}

	if (!strcmp(sp, "LR")) {
		safe_snprintf(str, maxlen, "%4u", usrlibs  ? curlib + 1 : 0);
		return str;
	}

	if (!strcmp(sp, "DIR"))
		return usrlibs ? cfg.dir[usrdir[curlib][curdir[curlib]]]->sname :nulstr;

	if (strcmp(sp, "DIRV") == 0)
		return usrlibs ? cfg.dir[usrdir[curlib][curdir[curlib]]]->vdir :nulstr;

	if (strcmp(sp, "DIRVPATH") == 0) {
		if (usrlibs < 1)
			return nulstr;
		snprintf(str, maxlen, "/%s/", dir_vpath(&cfg, cfg.dir[usrdir[curlib][curdir[curlib]]], tmp, sizeof tmp));
		return str;
	}

	if (!strcmp(sp, "DIRL"))
		return usrlibs ? cfg.dir[usrdir[curlib][curdir[curlib]]]->lname : nulstr;

	if (!strcmp(sp, "DN")) {
		safe_snprintf(str, maxlen, "%u", usrlibs ? curdir[curlib] + 1 : 0);
		return str;
	}

	if (!strcmp(sp, "DL")) {
		safe_snprintf(str, maxlen, "%-4u", usrlibs ? curdir[curlib] + 1 : 0);
		return str;
	}

	if (!strcmp(sp, "DR")) {
		safe_snprintf(str, maxlen, "%4u", usrlibs ? curdir[curlib] + 1 : 0);
		return str;
	}

	if (strcmp(sp, "UCP") == 0) {
		safe_snprintf(str, maxlen, "%u", usrlibs ? cfg.dir[usrdir[curlib][curdir[curlib]]]->dn_pct : 0);
		return str;
	}

	if (strcmp(sp, "DCP") == 0) {
		safe_snprintf(str, maxlen, "%u", usrlibs ? cfg.dir[usrdir[curlib][curdir[curlib]]]->up_pct : 0);
		return str;
	}

	if (!strcmp(sp, "NOACCESS")) {
		if (noaccess_str == text[NoAccessTime])
			safe_snprintf(str, maxlen, noaccess_str, noaccess_val / 60, noaccess_val % 60);
		else if (noaccess_str == text[NoAccessDay])
			safe_snprintf(str, maxlen, noaccess_str, wday[noaccess_val]);
		else
			safe_snprintf(str, maxlen, noaccess_str, noaccess_val);
		return str;
	}

	if (!strcmp(sp, "LAST")) {
		tp = strrchr(useron.alias, ' ');
		if (tp)
			tp++;
		else
			tp = useron.alias;
		return tp;
	}

	if (!strcmp(sp, "REAL") || !strcmp(sp, "FIRSTREAL")) {
		safe_snprintf(str, maxlen, "%s", useron.name);
		tp = strchr(str, ' ');
		if (tp)
			*tp = 0;
		return str;
	}

	if (!strcmp(sp, "LASTREAL")) {
		tp = strrchr(useron.name, ' ');
		if (tp)
			tp++;
		else
			tp = useron.name;
		return tp;
	}

	if (!strcmp(sp, "MAILR")) {
		safe_snprintf(str, maxlen, "%u", mail_read.get());
		return str;
	}

	if (!strcmp(sp, "MAILU")) {
		safe_snprintf(str, maxlen, "%u", mail_unread.get());
		return str;
	}

	if (!strcmp(sp, "MAILW")) {
		safe_snprintf(str, maxlen, "%u", mail_waiting.get());
		return str;
	}

	if (!strcmp(sp, "MAILP")) {
		safe_snprintf(str, maxlen, "%u", mail_pending.get());
		return str;
	}

	if (!strcmp(sp, "SPAMW")) {
		safe_snprintf(str, maxlen, "%u", spam_waiting.get());
		return str;
	}

	if (!strncmp(sp, "MAILR:", 6) || !strncmp(sp, "MAILR#", 6)) {
		safe_snprintf(str, maxlen, "%u", getmail(&cfg, atoi(sp + 6), /* Sent: */ FALSE, /* attr: */ MSG_READ));
		return str;
	}

	if (!strncmp(sp, "MAILU:", 6) || !strncmp(sp, "MAILU#", 6)) {
		safe_snprintf(str, maxlen, "%u", getmail(&cfg, atoi(sp + 6), /* Sent: */ FALSE, /* attr: */ ~MSG_READ));
		return str;
	}

	if (!strncmp(sp, "MAILW:", 6) || !strncmp(sp, "MAILW#", 6)) {
		safe_snprintf(str, maxlen, "%u", getmail(&cfg, atoi(sp + 6), /* Sent: */ FALSE, /* attr: */ 0));
		return str;
	}

	if (!strncmp(sp, "MAILP:", 6) || !strncmp(sp, "MAILP#", 6)) {
		safe_snprintf(str, maxlen, "%u", getmail(&cfg, atoi(sp + 6), /* Sent: */ TRUE, /* attr: */ 0));
		return str;
	}

	if (!strncmp(sp, "SPAMW:", 6) || !strncmp(sp, "SPAMW#", 6)) {
		safe_snprintf(str, maxlen, "%u", getmail(&cfg, atoi(sp + 6), /* Sent: */ FALSE, /* attr: */ MSG_SPAM));
		return str;
	}

	if (!strcmp(sp, "MSGREPLY")) {
		safe_snprintf(str, maxlen, "%c", cfg.sys_misc & SM_RA_EMU ? 'R' : 'A');
		return str;
	}

	if (!strcmp(sp, "MSGREREAD")) {
		safe_snprintf(str, maxlen, "%c", cfg.sys_misc & SM_RA_EMU ? 'A' : 'R');
		return str;
	}

	if (!strncmp(sp, "STATS.", 6)) {
		getstats_cached(&cfg, 0, &stats);
		sp += 6;
		if (!strcmp(sp, "LOGONS"))
			safe_snprintf(str, maxlen, "%u", stats.logons);
		else if (!strcmp(sp, "LTODAY"))
			safe_snprintf(str, maxlen, "%u", stats.ltoday);
		else if (code_match(sp, "TIMEON", &param))
			return minutes(stats.timeon, str, maxlen, param, DURATION_MINUTES);
		else if (code_match(sp, "TTODAY", &param))
			return minutes(stats.ttoday, str, maxlen, param, DURATION_MINUTES);
		else if (!strcmp(sp, "ULS"))
			safe_snprintf(str, maxlen, "%u", stats.uls);
		else if (code_match(sp, "ULB", &param))
			return byte_count(stats.ulb, str, maxlen, param, BYTE_COUNT_BYTES);
		else if (!strcmp(sp, "DLS"))
			safe_snprintf(str, maxlen, "%u", stats.dls);
		else if (code_match(sp, "DLB", &param))
			return byte_count(stats.dlb, str, maxlen, param, BYTE_COUNT_BYTES);
		else if (!strcmp(sp, "PTODAY"))
			safe_snprintf(str, maxlen, "%u", stats.ptoday);
		else if (!strcmp(sp, "ETODAY"))
			safe_snprintf(str, maxlen, "%u", stats.etoday);
		else if (!strcmp(sp, "FTODAY"))
			safe_snprintf(str, maxlen, "%u", stats.ftoday);
		else if (!strcmp(sp, "NUSERS"))
			safe_snprintf(str, maxlen, "%u", stats.nusers);
		return str;
	}

	/* Message header codes */
	if (!strcmp(sp, "MSG_TO") && current_msg != nullptr) {
		if (pmode != NULL)
			*pmode |= (current_msg->hdr.auxattr & MSG_HFIELDS_UTF8);
		if (current_msg->to_ext != NULL)
			safe_snprintf(str, maxlen, "%s #%s", current_msg_to == nullptr ? current_msg->to : current_msg_to, current_msg->to_ext);
		else if (current_msg->to_net.addr != NULL) {
			char tmp[128];
			safe_snprintf(str, maxlen, "%s (%s)", current_msg_to == nullptr ? current_msg->to : current_msg_to
			              , smb_netaddrstr(&current_msg->to_net, tmp));
		} else
			return current_msg_to == nullptr ? current_msg->to : current_msg_to;
		return str;
	}
	if (!strcmp(sp, "MSG_TO_NAME") && current_msg != nullptr) {
		if (pmode != NULL)
			*pmode |= (current_msg->hdr.auxattr & MSG_HFIELDS_UTF8);
		return current_msg_to == nullptr ? current_msg->to : current_msg_to;
	}
	if (!strcmp(sp, "MSG_TO_FIRST") && current_msg != nullptr) {
		if (pmode != NULL)
			*pmode |= (current_msg->hdr.auxattr & MSG_HFIELDS_UTF8);
		safe_snprintf(str, maxlen, "%s", current_msg_to == nullptr ? current_msg->to : current_msg_to);
		if ((tp = strchr(str, ' ')) != NULL)
			*tp = '\0';
		return str;
	}
	if (!strcmp(sp, "MSG_TO_EXT") && current_msg != NULL) {
		if (current_msg->to_ext == NULL)
			return nulstr;
		return current_msg->to_ext;
	}
	if (!strcmp(sp, "MSG_TO_NET") && current_msg != NULL) {
		if (current_msg->to_net.addr == NULL)
			return nulstr;
		return smb_netaddrstr(&current_msg->to_net, str);
	}
	if (!strcmp(sp, "MSG_TO_NETTYPE") && current_msg != NULL) {
		if (current_msg->to_net.type == NET_NONE)
			return nulstr;
		return smb_nettype((enum smb_net_type)current_msg->to_net.type);
	}
	if (!strcmp(sp, "MSG_CC") && current_msg != NULL)
		return current_msg->cc_list == NULL ? nulstr : current_msg->cc_list;
	if (!strcmp(sp, "MSG_FROM") && current_msg != nullptr) {
		if (current_msg->hdr.attr & MSG_ANONYMOUS && !useron_is_sysop())
			return text[Anonymous];
		if (pmode != NULL)
			*pmode |= (current_msg->hdr.auxattr & MSG_HFIELDS_UTF8);
		if (current_msg->from_ext != NULL)
			safe_snprintf(str, maxlen, "%s #%s", current_msg_from == nullptr ? current_msg->from : current_msg_from, current_msg->from_ext);
		else if (current_msg->from_net.addr != NULL) {
			safe_snprintf(str, maxlen, "%s (%s)", current_msg_from == nullptr ? current_msg->from : current_msg_from
			              , smb_netaddrstr(&current_msg->from_net, tmp));
		} else
			return current_msg_from == nullptr ? current_msg->from : current_msg_from;
		return str;
	}
	if (!strcmp(sp, "MSG_FROM_NAME") && current_msg != nullptr) {
		if (current_msg->hdr.attr & MSG_ANONYMOUS && !useron_is_sysop())
			return text[Anonymous];
		if (pmode != NULL)
			*pmode |= (current_msg->hdr.auxattr & MSG_HFIELDS_UTF8);
		return current_msg_from == nullptr ? current_msg->from : current_msg_from;
	}
	if (!strcmp(sp, "MSG_FROM_FIRST") && current_msg != nullptr) {
		if (current_msg->hdr.attr & MSG_ANONYMOUS && !useron_is_sysop())
			safe_snprintf(str, maxlen, "%s", text[Anonymous]);
		else
			safe_snprintf(str, maxlen, "%s", current_msg_from == nullptr ? current_msg->from : current_msg_from);
		if ((tp = strchr(str, ' ')) != NULL)
			*tp = '\0';
		return str;
	}
	if (!strcmp(sp, "MSG_FROM_EXT") && current_msg != NULL) {
		if (!(current_msg->hdr.attr & MSG_ANONYMOUS) || useron_is_sysop())
			if (current_msg->from_ext != NULL)
				return current_msg->from_ext;
		return nulstr;
	}
	if (!strcmp(sp, "MSG_FROM_NET") && current_msg != NULL) {
		if (current_msg->from_net.addr != NULL
		    && (!(current_msg->hdr.attr & MSG_ANONYMOUS) || useron_is_sysop()))
			return smb_netaddrstr(&current_msg->from_net, str);
		return nulstr;
	}
	if (!strcmp(sp, "MSG_FROM_NETTYPE") && current_msg != NULL) {
		if (current_msg->from_net.type == NET_NONE)
			return nulstr;
		return smb_nettype((enum smb_net_type)current_msg->from_net.type);
	}
	if (!strcmp(sp, "MSG_SUBJECT") && current_msg != nullptr) {
		if (pmode != NULL)
			*pmode |= (current_msg->hdr.auxattr & MSG_HFIELDS_UTF8);
		return current_msg_subj == nullptr ? current_msg->subj : current_msg_subj;
	}
	if (!strcmp(sp, "MSG_SUMMARY") && current_msg != NULL)
		return current_msg->summary == NULL ? nulstr : current_msg->summary;
	if (!strcmp(sp, "MSG_TAGS") && current_msg != NULL)
		return current_msg->tags == NULL ? nulstr : current_msg->tags;
	if (!strcmp(sp, "MSG_DATE") && current_msg != NULL)
		return timestr(smb_time(current_msg->hdr.when_written));
	if (!strcmp(sp, "MSG_DATE_UTC") && current_msg != NULL)
		return timestr(smb_time(current_msg->hdr.when_written) - (smb_tzutc(current_msg->hdr.when_written.zone) * 60));
	if (!strcmp(sp, "MSG_IMP_DATE") && current_msg != NULL)
		return timestr(current_msg->hdr.when_imported.time);
	if (current_msg != NULL) {
		if ((dtparam = datetime_code(sp, "MSG_DATE")) != NULL)
			return datetime_str(smb_time(current_msg->hdr.when_written), dtparam, str, maxlen, cols);
		if ((dtparam = datetime_code(sp, "MSG_DATE_UTC")) != NULL) {
			time_t t = smb_time(current_msg->hdr.when_written);
			if (strcmp(dtparam, "U") != 0)
				t -= smb_tzutc(current_msg->hdr.when_written.zone) * 60;
			return datetime_str(t, dtparam, str, maxlen, cols);
		}
		if ((dtparam = datetime_code(sp, "MSG_IMP_DATE")) != NULL)
			return datetime_str(current_msg->hdr.when_imported.time, dtparam, str, maxlen, cols);
	}
	if (!strcmp(sp, "MSG_AGE") && current_msg != NULL)
		return age_of_posted_item(str, maxlen
		                          , smb_time(current_msg->hdr.when_written) - (smb_tzutc(current_msg->hdr.when_written.zone) * 60));
	if (!strcmp(sp, "MSG_TIMEZONE") && current_msg != NULL)
		return smb_zonestr(current_msg->hdr.when_written.zone, NULL);
	if (!strcmp(sp, "MSG_IMP_TIMEZONE") && current_msg != NULL)
		return smb_zonestr(current_msg->hdr.when_imported.zone, NULL);
	if (!strcmp(sp, "MSG_ATTR") && current_msg != NULL) {
		uint16_t attr = current_msg->hdr.attr;
		uint16_t poll = attr & MSG_POLL_VOTE_MASK;
		uint32_t auxattr = current_msg->hdr.auxattr;
		/* Synchronized with show_msgattr(): */
		safe_snprintf(str, maxlen, "%s%s%s%s%s%s%s%s%s%s%s%s%s%s"
		              , attr & MSG_PRIVATE                       ? "Private  "   :nulstr
		              , attr & MSG_SPAM                          ? "SPAM  "      :nulstr
		              , attr & MSG_READ                          ? "Read  "      :nulstr
		              , attr & MSG_DELETE                        ? "Deleted  "   :nulstr
		              , attr & MSG_KILLREAD                      ? "Kill  "      :nulstr
		              , attr & MSG_ANONYMOUS                     ? "Anonymous  " :nulstr
		              , attr & MSG_LOCKED                        ? "Locked  "    :nulstr
		              , attr & MSG_PERMANENT                     ? "Permanent  " :nulstr
		              , attr & MSG_MODERATED                     ? "Moderated  " :nulstr
		              , attr & MSG_VALIDATED                     ? "Validated  " :nulstr
		              , attr & MSG_REPLIED                       ? "Replied  "   :nulstr
		              , attr & MSG_NOREPLY                       ? "NoReply  "   :nulstr
		              , poll == MSG_POLL                       ? "Poll  "      :nulstr
		              , poll == MSG_POLL && auxattr & POLL_CLOSED    ? "(Closed)  "  :nulstr
		              );
		return str;
	}
	if (!strcmp(sp, "MSG_AUXATTR") && current_msg != NULL) {
		safe_snprintf(str, maxlen, "%s%s%s%s%s%s%s%s"
		              , current_msg->hdr.auxattr & MSG_FILEREQUEST   ? "FileRequest  "   :nulstr
		              , current_msg->hdr.auxattr & MSG_FILEATTACH    ? "FileAttach  "    :nulstr
		              , current_msg->hdr.auxattr & MSG_MIMEATTACH    ? "MimeAttach  "    :nulstr
		              , current_msg->hdr.auxattr & MSG_KILLFILE      ? "KillFile  "      :nulstr
		              , current_msg->hdr.auxattr & MSG_RECEIPTREQ    ? "ReceiptReq  "    :nulstr
		              , current_msg->hdr.auxattr & MSG_CONFIRMREQ    ? "ConfirmReq  "    :nulstr
		              , current_msg->hdr.auxattr & MSG_NODISP        ? "DontDisplay  "   :nulstr
		              , current_msg->hdr.auxattr & MSG_FIXED_FORMAT  ? "FixedFormat "    :nulstr
		              );
		return str;
	}
	if (!strcmp(sp, "MSG_NETATTR") && current_msg != NULL) {
		safe_snprintf(str, maxlen, "%s%s%s%s%s%s%s%s"
		              , current_msg->hdr.netattr & NETMSG_LOCAL          ? "Local  "         :nulstr
		              , current_msg->hdr.netattr & NETMSG_INTRANSIT      ? "InTransit  "     :nulstr
		              , current_msg->hdr.netattr & NETMSG_SENT           ? "Sent  "          :nulstr
		              , current_msg->hdr.netattr & NETMSG_KILLSENT       ? "KillSent  "      :nulstr
		              , current_msg->hdr.netattr & NETMSG_HOLD           ? "Hold  "          :nulstr
		              , current_msg->hdr.netattr & NETMSG_CRASH          ? "Crash  "         :nulstr
		              , current_msg->hdr.netattr & NETMSG_IMMEDIATE      ? "Immediate  "     :nulstr
		              , current_msg->hdr.netattr & NETMSG_DIRECT         ? "Direct  "        :nulstr
		              );
		return str;
	}
	if (!strcmp(sp, "MSG_ID") && current_msg != NULL)
		return current_msg->id == NULL ? nulstr : current_msg->id;
	if (!strcmp(sp, "MSG_REPLY_ID") && current_msg != NULL)
		return current_msg->reply_id == NULL ? nulstr : current_msg->reply_id;
	if ((!strcmp(sp, "MSG_NUM") || !strcmp(sp, "CURMSGNUM")) && current_msg != NULL) { // CURMSGNUM (PCBoard)
		safe_snprintf(str, maxlen, "%lu", (ulong)current_msg->hdr.number);
		return str;
	}
	if (!strcmp(sp, "MSG_SCORE") && current_msg != NULL) {
		safe_snprintf(str, maxlen, "%ld", (long)current_msg->upvotes - (long)current_msg->downvotes);
		return str;
	}
	if (!strcmp(sp, "MSG_UPVOTES") && current_msg != NULL) {
		safe_snprintf(str, maxlen, "%lu", (ulong)current_msg->upvotes);
		return str;
	}
	if (!strcmp(sp, "MSG_DOWNVOTES") && current_msg != NULL) {
		safe_snprintf(str, maxlen, "%lu", (ulong)current_msg->downvotes);
		return str;
	}
	if (!strcmp(sp, "MSG_TOTAL_VOTES") && current_msg != NULL) {
		safe_snprintf(str, maxlen, "%lu", (ulong)current_msg->total_votes);
		return str;
	}
	if (!strcmp(sp, "MSG_VOTED"))
		return (current_msg != NULL && current_msg->user_voted) ? text[PollAnswerChecked] : nulstr;
	if (!strcmp(sp, "MSG_UPVOTED"))
		return (current_msg != NULL && current_msg->user_voted == 1) ? text[PollAnswerChecked] : nulstr;
	if (!strcmp(sp, "MSG_DOWNVOTED"))
		return (current_msg != NULL && current_msg->user_voted == 2) ? text[PollAnswerChecked] : nulstr;
	if (strcmp(sp, "MSG_THREAD_ID") == 0 && current_msg != NULL) {
		safe_snprintf(str, maxlen, "%lu", (ulong)current_msg->hdr.thread_id);
		return str;
	}
	if (strcmp(sp, "MSG_THREAD_BACK") == 0 && current_msg != NULL) {
		safe_snprintf(str, maxlen, "%lu", (ulong)current_msg->hdr.thread_back);
		return str;
	}
	if (strcmp(sp, "MSG_THREAD_NEXT") == 0 && current_msg != NULL) {
		safe_snprintf(str, maxlen, "%lu", (ulong)current_msg->hdr.thread_next);
		return str;
	}
	if (strcmp(sp, "MSG_THREAD_FIRST") == 0 && current_msg != NULL) {
		safe_snprintf(str, maxlen, "%lu", (ulong)current_msg->hdr.thread_first);
		return str;
	}
	if (!strcmp(sp, "SMB_AREA")) {
		if (subnum_is_valid(smb.subnum))
			safe_snprintf(str, maxlen, "%s %s"
			              , cfg.grp[cfg.sub[smb.subnum]->grp]->sname
			              , cfg.sub[smb.subnum]->sname);
		else
			strncpy(str, "Email", maxlen);
		return str;
	}
	if (!strcmp(sp, "SMB_AREA_DESC")) {
		if (subnum_is_valid(smb.subnum))
			safe_snprintf(str, maxlen, "%s %s"
			              , cfg.grp[cfg.sub[smb.subnum]->grp]->lname
			              , cfg.sub[smb.subnum]->lname);
		else
			strncpy(str, "Personal Email", maxlen);
		return str;
	}
	if (!strcmp(sp, "SMB_GROUP")) {
		if (subnum_is_valid(smb.subnum))
			return cfg.grp[cfg.sub[smb.subnum]->grp]->sname;
		return nulstr;
	}
	if (!strcmp(sp, "SMB_GROUP_DESC")) {
		if (subnum_is_valid(smb.subnum))
			return cfg.grp[cfg.sub[smb.subnum]->grp]->lname;
		return nulstr;
	}
	if (!strcmp(sp, "SMB_GROUP_NUM")) {
		if (subnum_is_valid(smb.subnum))
			safe_snprintf(str, maxlen, "%u", getusrgrp(smb.subnum));
		return str;
	}
	if (!strcmp(sp, "SMB_SUB")) {
		if (smb.subnum == INVALID_SUB)
			return "Mail";
		else if (subnum_is_valid(smb.subnum))
			return cfg.sub[smb.subnum]->sname;
		return nulstr;
	}
	if (!strcmp(sp, "SMB_SUB_DESC")) {
		if (smb.subnum == INVALID_SUB)
			return "Mail";
		else if (subnum_is_valid(smb.subnum))
			return cfg.sub[smb.subnum]->lname;
		return nulstr;
	}
	if (!strcmp(sp, "SMB_SUB_CODE")) {
		if (smb.subnum == INVALID_SUB)
			return "MAIL";
		else if (subnum_is_valid(smb.subnum))
			return cfg.sub[smb.subnum]->code;
		return nulstr;
	}
	if (!strcmp(sp, "SMB_SUB_NUM")) {
		if (subnum_is_valid(smb.subnum))
			safe_snprintf(str, maxlen, "%u", getusrsub(smb.subnum));
		return str;
	}
	if (!strcmp(sp, "SMB_MSGS")) {
		safe_snprintf(str, maxlen, "%lu", (ulong)smb.msgs);
		return str;
	}
	if (!strcmp(sp, "SMB_CURMSG")) {
		safe_snprintf(str, maxlen, "%lu", (ulong)(smb.curmsg + 1));
		return str;
	}
	if (!strcmp(sp, "SMB_LAST_MSG")) {
		safe_snprintf(str, maxlen, "%lu", (ulong)smb.status.last_msg);
		return str;
	}
	if (!strcmp(sp, "SMB_MAX_MSGS")) {
		safe_snprintf(str, maxlen, "%lu", (ulong)smb.status.max_msgs);
		return str;
	}
	if (!strcmp(sp, "SMB_MAX_CRCS")) {
		safe_snprintf(str, maxlen, "%lu", (ulong)smb.status.max_crcs);
		return str;
	}
	if (!strcmp(sp, "SMB_MAX_AGE")) {
		safe_snprintf(str, maxlen, "%hu", smb.status.max_age);
		return str;
	}
	if (!strcmp(sp, "SMB_TOTAL_MSGS")) {
		safe_snprintf(str, maxlen, "%lu", (ulong)smb.status.total_msgs);
		return str;
	}

	/* Currently viewed file */
	if (current_file != NULL) {
		if (dirnum_is_valid(current_file->dir)) {
			if (strcmp(sp, "FILE_AREA") == 0) {
				safe_snprintf(str, maxlen, "%s %s"
				              , cfg.lib[cfg.dir[current_file->dir]->lib]->sname
				              , cfg.dir[current_file->dir]->sname);
				return str;
			}
			if (strcmp(sp, "FILE_AREA_DESC") == 0) {
				safe_snprintf(str, maxlen, "%s %s"
				              , cfg.lib[cfg.dir[current_file->dir]->lib]->lname
				              , cfg.dir[current_file->dir]->lname);
				return str;
			}
			if (strcmp(sp, "FILE_LIB") == 0)
				return cfg.lib[cfg.dir[current_file->dir]->lib]->sname;
			if (strcmp(sp, "FILE_LIB_DESC") == 0)
				return cfg.lib[cfg.dir[current_file->dir]->lib]->lname;
			if (strcmp(sp, "FILE_LIB_NUM") == 0) {
				safe_snprintf(str, maxlen, "%u", getusrlib(current_file->dir));
				return str;
			}
			if (strcmp(sp, "FILE_DIR") == 0)
				return cfg.dir[current_file->dir]->sname;
			if (strcmp(sp, "FILE_DIR_DESC") == 0)
				return cfg.dir[current_file->dir]->lname;
			if (strcmp(sp, "FILE_DIR_CODE") == 0)
				return cfg.dir[current_file->dir]->code;
			if (strcmp(sp, "FILE_DIR_NUM") == 0) {
				safe_snprintf(str, maxlen, "%u", getusrdir(current_file->dir));
				return str;
			}
			if (strcmp(sp, "FILE_FTP_PATH") == 0) {
				getfilevpath(&cfg, current_file, str, maxlen);
				return str;
			}
			if (strcmp(sp, "FILE_WEB_PATH") == 0) {
				const char* p = "";
				if (cfg.dir[current_file->dir]->vshortcut[0] == '\0') {
					p = startup->web_file_vpath_prefix;
					if (*p == '/')
						++p;
				}
				safe_snprintf(str, maxlen, "%s%s", p, getfilevpath(&cfg, current_file, tmp, sizeof tmp));
				return str;
			}
			if (strcmp(sp, "FILE_COST") == 0) {
				strlcpy(str, (cfg.dir[current_file->dir]->misc & DIR_FREE)
				        || (getfilesize(&cfg, current_file) > 0 && current_file->cost <= 0)
				        ? text[FREE] : u64toac(current_file->cost, tmp), maxlen);
				return str;
			}
		}
		if (strcmp(sp, "FILE_NAME") == 0)
			return current_file->name;
		if (strcmp(sp, "FILE_DESC") == 0)
			return current_file->desc == nullptr ? nulstr : current_file->desc;
		if (strcmp(sp, "FILE_TAGS") == 0)
			return current_file->tags == nullptr ? nulstr : current_file->tags;
		if (strcmp(sp, "FILE_AUTHOR") == 0)
			return current_file->author == nullptr ? nulstr : current_file->author;
		if (strcmp(sp, "FILE_GROUP") == 0)
			return current_file->author_org == nullptr ? nulstr : current_file->author_org;
		if (strcmp(sp, "FILE_UPLOADER") == 0)
			return (current_file->hdr.attr & MSG_ANONYMOUS) ? text[UNKNOWN_USER]
			    : (current_file->from == nullptr ? nulstr : current_file->from);
		if (code_match(sp, "FILE_BYTES", &param))
			return byte_count(getfilesize(&cfg, current_file), str, maxlen, param, BYTE_COUNT_BYTES);
		if (strcmp(sp, "FILE_SIZE") == 0)
			return byte_estimate_to_str(getfilesize(&cfg, current_file), str, maxlen, /* units: */ 1024, /* precision: */ 1);
		if (code_match(sp, "FILE_CREDITS", &param))
			return byte_count(current_file->cost, str, maxlen, param, BYTE_COUNT_BYTES);
		if (strcmp(sp, "FILE_CRC32") == 0) {
			if ((current_file->file_idx.hash.flags & SMB_HASH_CRC32)
			    && getfilesize(&cfg, current_file) > 0
			    && (uint64_t)getfilesize(&cfg, current_file) == smb_getfilesize(&current_file->idx)) {
				snprintf(str, maxlen, "%08x", current_file->file_idx.hash.data.crc32);
				return str;
			}
			return nulstr;
		}
		if (strcmp(sp, "FILE_MD5") == 0) {
			if ((current_file->file_idx.hash.flags & SMB_HASH_MD5)
			    && getfilesize(&cfg, current_file) > 0
			    && (uint64_t)getfilesize(&cfg, current_file) == smb_getfilesize(&current_file->idx)) {
				strlcpy(str, MD5_hex(tmp, current_file->file_idx.hash.data.md5), maxlen);
				return str;
			}
			return nulstr;
		}
		if (strcmp(sp, "FILE_SHA1") == 0) {
			if ((current_file->file_idx.hash.flags & SMB_HASH_SHA1)
			    && getfilesize(&cfg, current_file) > 0
			    && (uint64_t)getfilesize(&cfg, current_file) == smb_getfilesize(&current_file->idx)) {
				strlcpy(str, SHA1_hex(tmp, current_file->file_idx.hash.data.sha1), maxlen);
				return str;
			}
			return nulstr;
		}

		if (strcmp(sp, "FILE_TIME") == 0)
			return timestr(getfiletime(&cfg, current_file));
		if (strcmp(sp, "FILE_TIME_ULED") == 0)
			return timestr(current_file->hdr.when_imported.time);
		if (strcmp(sp, "FILE_TIME_DLED") == 0)
			return timestr(current_file->hdr.last_downloaded);
		if (strcmp(sp, "FILE_DATE") == 0)
			return datestr(getfiletime(&cfg, current_file));
		if (strcmp(sp, "FILE_DATE_ULED") == 0)
			return datestr(current_file->hdr.when_imported.time);
		if (strcmp(sp, "FILE_DATE_DLED") == 0)
			return datestr(current_file->hdr.last_downloaded);
		if ((dtparam = datetime_code(sp, "FILE_TIME")) != NULL || (dtparam = datetime_code(sp, "FILE_DATE")) != NULL)
			return datetime_str(getfiletime(&cfg, current_file), dtparam, str, maxlen, cols);
		if ((dtparam = datetime_code(sp, "FILE_TIME_ULED")) != NULL || (dtparam = datetime_code(sp, "FILE_DATE_ULED")) != NULL)
			return datetime_str(current_file->hdr.when_imported.time, dtparam, str, maxlen, cols);
		if ((dtparam = datetime_code(sp, "FILE_TIME_DLED")) != NULL || (dtparam = datetime_code(sp, "FILE_DATE_DLED")) != NULL)
			return datetime_str(current_file->hdr.last_downloaded, dtparam, str, maxlen, cols);

		if (strcmp(sp, "FILE_TIMES_DLED") == 0) {
			safe_snprintf(str, maxlen, "%lu", (ulong)current_file->hdr.times_downloaded);
			return str;
		}
		if (code_match(sp, "FILE_TIME_TO_DL", &param))
			return duration(gettimetodl(&cfg, current_file, cur_cps), str, maxlen, param, DURATION_FULL_HHMMSS);
	} else {
		if (strcmp(sp, "FILE_NAME") == 0 || strcmp(sp, "FILE_WEB_PATH") == 0) {
			safe_snprintf(str, maxlen, "%s.QWK", cfg.sys_id);
			return str;
		}
	}
	return get_text(sp);
}

char* sbbs_t::expand_atcodes(const char* src, char* buf, size_t size, const smbmsg_t* msg, int* pmode, bool measure)
{
	char*           dst = buf;
	char*           end = dst + (size - 1);
	const smbmsg_t* saved_msg{current_msg};

	if (msg != NULL)
		current_msg = msg;
	while (*src != '\0' && dst < end) {
		if (*src == '@') {
			char        str[32];
			SAFECOPY(str, src + 1);
			char*       at = strchr(str, '@');
			const char* sp = strchr(str, ' ');
			if (at != NULL && (sp == NULL || sp > at)) {
				char        tmp[256];
				*at = '\0';
				src += strlen(str) + 2;
				const char* p = formatted_atcode(str, tmp, sizeof tmp, pmode, measure);
				if (p != NULL) {
					// A "~@Quit@" mnemonic: when the Quit key is not the word's
					// first letter, show the key itself (or no key at all)
					if (dst > buf && dst[-1] == '~' && strcmp(str, "Quit") == 0) {
						char key = quit_key();
						if (key != (char)toupper((uchar)*p)) {
							--dst;
							if (key != 0) {
								char mne[8];
								snprintf(mne, sizeof mne, term->can_highlight() ? "(~%c)" : "~%c", key);
								dst += strlcpy(dst, mne, end - dst);
							}
						}
					}
					if (dst < end)
						dst += strlcpy(dst, p, end - dst);
				}
				continue;
			}
		}
		*(dst++) = *(src++);
	}
	if (dst > end)
		dst = end;
	*dst = '\0';
	current_msg = saved_msg;

	return buf;
}
