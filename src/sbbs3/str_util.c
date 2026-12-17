/* Synchronet string utility routines */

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

#include <stddef.h>
#include "genwrap.h"
#include "dirwrap.h"
#include "str_util.h"
#include "utf8.h"
#include "unicode.h"
#include "cp437defs.h"

/****************************************************************************/
/* For all the functions that take a 'dest' argument, pass NULL to have the	*/
/* function malloc the buffer for you and return it.						*/
/****************************************************************************/

/****************************************************************************/
/* Removes ctrl-a codes from the string 'str'								*/
/****************************************************************************/
char* remove_ctrl_a(const char *str, char *dest)
{
	int i, j;

	if (dest == NULL && (dest = strdup(str)) == NULL)
		return NULL;
	for (i = j = 0; str[i]; i++) {
		if (str[i] == CTRL_A) {
			i++;
			if (str[i] == 0 || str[i] == 'Z')    /* EOF */
				break;
			/* convert non-destructive backspace to a destructive backspace */
			if (str[i] == '<' && j)
				j--;
			else if (str[i] == '/') { // Conditional new-line
				dest[j++] = '\r';
				dest[j++] = '\n';
			}
		}
		else
			dest[j++] = str[i];
	}
	dest[j] = 0;
	return dest;
}

/****************************************************************************/
/* Upper/lower case (K_UPRLWR): 'ch' in upper case when it starts a word	*/
/* (follows 'prev' of '\0', space, '-', '.' or '_'), lower case otherwise	*/
/* Characters above ASCII are left as is									*/
/****************************************************************************/
char uprlwr_char(char prev, char ch)
{
	if (ch & 0x80)
		return ch;
	if (prev == '\0' || prev == ' ' || prev == '-' || prev == '.' || prev == '_')
		return toupper(ch);
	return tolower(ch);
}

/****************************************************************************/
/* Converts 'str' in place to upper/lower case, as uprlwr_char() does		*/
/****************************************************************************/
char* uprlwr_str(char* str)
{
	char prev = '\0';

	for (char* p = str; *p != '\0'; ++p) {
		*p = uprlwr_char(prev, *p);
		prev = *p;
	}
	return str;
}

char* strip_ctrl(const char *str, char* dest)
{
	int i, j;

	if (dest == NULL && (dest = strdup(str)) == NULL)
		return NULL;
	for (i = j = 0; str[i]; i++) {
		if (str[i] == CTRL_A) {
			i++;
			if (str[i] == 0 || str[i] == 'Z')    /* EOF */
				break;
			/* convert non-destructive backspace to a destructive backspace */
			if (str[i] == '<' && j)
				j--;
		}
		else if ((uchar)str[i] >= ' ' && str[i] != DEL)
			dest[j++] = str[i];
	}
	dest[j] = 0;
	return dest;
}

char* strip_ansi(char* str)
{
	char* s = str;
	char* d = str;
	while (*s != '\0') {
		if (*s == ESC && *(s + 1) == '[') {
			s += 2;
			while (*s != '\0' && (*s < '@' || *s > '~'))
				s++;
			if (*s != '\0') // Skip "final byte""
				s++;
		} else {
			*(d++) = *(s++);
		}
	}
	*d = '\0';
	return str;
}

// Sort of a stripped down version of ANS2ASC
char* convert_ansi(const char* src, char* dest, size_t len, int width, bool ice_color)
{
	const char* s = src;
	char*       d = dest;
	char*       p;
	ulong       n[10];
	size_t      nc;
	int         column = 0;
	while (*s != '\0' && d < dest + len) {
		if (*s == ESC && *(s + 1) == '[') {
			s += 2;
			nc = 0;
			do {
				n[nc] = strtoul(s, &p, 10);
				if (p == s || p == NULL)
					break;
				nc++;
				s = p;
				if (*s != ';')
					break;
				s++;
			} while (nc < sizeof(n) / sizeof(n[0]));
			while (*s != '\0' && (*s < '@' || *s > '~'))
				s++;
			if (*s == 'C') { // Cursor right
				if (n[0] < 1)
					n[0] = 1;
				while (n[0] >= 1 && d < dest + len) {
					*(d++) = ' ';
					n[0]--;
					column++;
				}
			} else if (*s == 'm') { // Color / Attributes
				for (size_t i = 0; i < nc && d < dest + len; i++) {
					*(d++) = CTRL_A;
					switch (n[i]) {
						case 0:
						case 2:
							*(d++) = 'N';
							break;
						case 1:
							*(d++) = 'H';
							break;
						case 3:
						case 4:
						case 5:                 /* blink */
						case 6:
						case 7:
							*(d++) = ice_color ? 'E': 'I';
							break;
						case 30:
							*(d++) = 'K';
							break;
						case 31:
							*(d++) = 'R';
							break;
						case 32:
							*(d++) = 'G';
							break;
						case 33:
							*(d++) = 'Y';
							break;
						case 34:
							*(d++) = 'B';
							break;
						case 35:
							*(d++) = 'M';
							break;
						case 36:
							*(d++) = 'C';
							break;
						case 37:
							*(d++) = 'W';
							break;
						case 40:
						case 41:
						case 42:
						case 43:
						case 44:
						case 45:
						case 46:
						case 47:
							*(d++) = '0' + ((int)n[i] - 40);
							break;
					}
				}
			}
			if (*s != '\0') // Skip "final byte"
				s++;
		} else {
			if (*s == '\r' || *s == '\n') {
				*(d++) = *(s++);
				column = 0;
			} else {
				if (width && column >= width) {
					d += sprintf(d, "\1+\1N\1/\1-");    // Save, normal, cond-newline, restore
					column = 0;
				}
				*(d++) = *(s++);
				column++;
			}
		}
	}
	*d = '\0';
	return dest;
}

char* strip_exascii(const char *str, char* dest)
{
	int i, j;

	if (dest == NULL && (dest = strdup(str)) == NULL)
		return NULL;
	for (i = j = 0; str[i]; i++)
		if (!(str[i] & 0x80))
			dest[j++] = str[i];
	dest[j] = 0;
	return dest;
}

char* strip_cp437_graphics(const char *str, char* dest)
{
	int i, j;

	if (dest == NULL && (dest = strdup(str)) == NULL)
		return NULL;
	for (i = j = 0; str[i]; i++)
		if ((uchar)str[i] <= (uchar)CP437_INVERTED_EXCLAMATION_MARK
		    || (uchar)str[i] >= (uchar)CP437_GREEK_SMALL_LETTER_ALPHA)
			dest[j++] = str[i];
	dest[j] = 0;
	return dest;
}

char* strip_space(const char *str, char* dest)
{
	int i, j;

	if (dest == NULL && (dest = strdup(str)) == NULL)
		return NULL;
	for (i = j = 0; str[i]; i++)
		if (!IS_WHITESPACE(str[i]))
			dest[j++] = str[i];
	dest[j] = 0;
	return dest;
}

char* strip_char(const char* str, char* dest, char ch)
{
	const char* src;

	if (dest == NULL && (dest = strdup(str)) == NULL)
		return NULL;
	char*       retval = dest;
	for (src = str; *src != '\0'; src++) {
		if (*src != ch)
			*(dest++) = *src;
	}
	*dest = '\0';
	return retval;
}

/****************************************************************************/
/* Returns in 'string' a character representation of the number in l with   */
/* thousands separators (e.g. commas).										*/
/****************************************************************************/
char* u32toac(uint32_t l, char *string, char sep)
{
	char str[256];
	int  i, j, k;

	ultoa(l, str, 10);
	i = strlen(str) - 1;
	j = i / 3 + 1 + i;
	string[j--] = 0;
	for (k = 1; i > -1; k++) {
		string[j--] = str[i--];
		if (j > 0 && !(k % 3))
			string[j--] = sep;
	}
	return string;
}

char* u64toac(uint64_t l, char *string, char sep)
{
	char str[256];
	int  i, j, k;

	_ui64toa(l, str, 10);
	i = strlen(str) - 1;
	j = i / 3 + 1 + i;
	string[j--] = 0;
	for (k = 1; i > -1; k++) {
		string[j--] = str[i--];
		if (j > 0 && !(k % 3))
			string[j--] = sep;
	}
	return string;
}

/****************************************************************************/
/* Truncate string at first occurrence of char in specified character set	*/
/* Returns a pointer to the terminating NUL if the string was truncated,	*/
/* NULL otherwise.															*/
/****************************************************************************/
char* truncstr(char* str, const char* set)
{
	char* p;

	p = strpbrk(str, set);
	if (p != NULL && *p != 0)
		*p = 0;

	return p;
}

/****************************************************************************/
/* Truncate string at first occurrence of char in specified character set	*/
/* Returns a pointer to the start of the string.							*/
/****************************************************************************/
char* truncated_str(char* str, const char* set)
{
	truncstr(str, set);
	return str;
}

/****************************************************************************/
/* Truncates the specified substring from the end of the string if it		*/
/* exists.																	*/
/****************************************************************************/
void remove_end_substr(char* str, const char* substr)
{
	size_t str_len = strlen(str);
	size_t sub_len = strlen(substr);
	if (sub_len == 0 || str_len < sub_len)
		return;
	if (strcmp(str + (str_len - sub_len), substr) == 0)
		*(str + (str_len - sub_len)) = '\0';
}

/****************************************************************************/
/* rot13 encoder/decoder - courtesy of Mike Acar							*/
/****************************************************************************/
char* rot13(char* str)
{
	char  ch, cap;
	char* p;

	p = str;
	while ((ch = *p) != 0) {
		cap = ch & 32;
		ch &= ~cap;
		ch = ((ch >= 'A') && (ch <= 'Z') ? ((ch - 'A' + 13) % 26 + 'A') : ch) | cap;
		*(p++) = ch;
	}

	return str;
}

/****************************************************************************/
/* Puts a backslash on path strings if not just a drive letter and colon	*/
/****************************************************************************/
char* backslashcolon(char *str)
{
	int i;

	i = strlen(str);
	if (i && !IS_PATH_DELIM(str[i - 1]) && str[i - 1] != ':') {
		str[i] = PATH_DELIM;
		str[i + 1] = 0;
	}

	return str;
}

/****************************************************************************/
/* Compares pointers to pointers to char. Used in conjunction with qsort()  */
/****************************************************************************/
int pstrcmp(const char **str1, const char **str2)
{
	return strcmp(*str1, *str2);
}

/****************************************************************************/
/* Returns the number of characters that are the same between str1 and str2 */
/****************************************************************************/
int strsame(const char *str1, const char *str2)
{
	int i, j = 0;

	for (i = 0; str1[i]; i++)
		if (str1[i] == str2[i])
			j++;
	return j;
}

/****************************************************************************/
/* Converts an ASCII Hex string into an ulong                               */
/* by Steve Deppe (Ille Homine Albe)										*/
/****************************************************************************/
ulong ahtoul(const char *str)
{
	ulong l, val = 0;

	while ((l = (*str++) | 0x20) != 0x20)
		val = (l & 0xf) + (l >> 6 & 1) * 9 + val * 16;
	return val;
}

/****************************************************************************/
/* Converts an ASCII Hex string into an uint32_t                            */
/* by Steve Deppe (Ille Homine Albe)										*/
/****************************************************************************/
uint32_t ahtou32(const char *str)
{
	uint32_t l, val = 0;

	while ((l = (*str++) | 0x20) != 0x20)
		val = (l & 0xf) + (l >> 6 & 1) * 9 + val * 16;
	return val;
}

/****************************************************************************/
/* Returns true if a is a valid ctrl-a "attribute" code, false if it isn't. */
/****************************************************************************/
bool valid_ctrl_a_attr(char a)
{
	switch (TO_UPPERCASE(a)) {
		case '+':   /* push attr	*/
		case '-':   /* pop attr		*/
		case '_':   /* clear        */
		case 'B':   /* blue     fg  */
		case 'C':   /* cyan     fg  */
		case 'G':   /* green    fg  */
		case 'H':   /* high     fg  */
		case 'E':   /* high		bg	*/
		case 'I':   /* blink        */
		case 'K':   /* black    fg  */
		case 'M':   /* magenta  fg  */
		case 'N':   /* normal       */
		case 'R':   /* red      fg  */
		case 'W':   /* white    fg  */
		case 'U':   /* user theme */
		case 'V':   /* mnemonics */
		/* "Rainbow" attribute is not valid for messages (no ANSI equivalent)
				case 'X':	// rainbow
		*/
		case 'Y':   /* yellow   fg  */
		case '0':   /* black    bg  */
		case '1':   /* red      bg  */
		case '2':   /* green    bg  */
		case '3':   /* brown    bg  */
		case '4':   /* blue     bg  */
		case '5':   /* magenta  bg  */
		case '6':   /* cyan     bg  */
		case '7':   /* white    bg  */
			return true;
	}
	return false;
}

/****************************************************************************/
/* Returns true if a is a valid QWKnet compatible Ctrl-A code, else false	*/
/****************************************************************************/
bool valid_ctrl_a_code(char a)
{
	switch (TO_UPPERCASE(a)) {
		case 'P':       /* Pause */
		case 'L':       /* CLS */
		case ',':       /* 100ms delay */
			return true;
	}
	return valid_ctrl_a_attr(a);
}

/****************************************************************************/
/****************************************************************************/
char ctrl_a_to_ascii_char(char a)
{
	switch (TO_UPPERCASE(a)) {
		case 'L':   /* cls          */
			return FF;
		case '<':   /* backspace	*/
			return '\b';
		case '[':   /* CR			*/
			return '\r';
		case ']':   /* LF			*/
			return '\n';
	}
	return 0;
}

/****************************************************************************/
/* Strips invalid Ctrl-Ax "attribute" sequences from str                    */
/* Returns number of ^A's in line                                           */
/****************************************************************************/
size_t strip_invalid_attr(char *str)
{
	char*  dest;
	size_t a, c, d;

	dest = str;
	for (a = c = d = 0; str[c]; c++) {
		if (str[c] == CTRL_A) {
			a++;
			if (str[c + 1] == 0)
				break;
			if (!valid_ctrl_a_attr(str[c + 1])) {
				/* convert non-destructive backspace to a destructive backspace */
				if (str[c + 1] == '<' && d)
					d--;
				c++;
				continue;
			}
		}
		dest[d++] = str[c];
	}
	dest[d] = 0;
	return a;
}

/****************************************************************************/
/* Detects valid Ctrl-Ax "attribute" sequences in str                    	*/
/****************************************************************************/
bool contains_ctrl_a_attr(const char *str)
{

	while (*str != '\0') {
		if (*str == CTRL_A) {
			++str;
			if (valid_ctrl_a_attr(*str))
				return true;
		}
		++str;
	}
	return false;
}

/****************************************************************************/
/****************************************************************************/
char exascii_to_ascii_char(uchar ch)
{
	/* Seven bit table for EXASCII to ASCII conversion */
	const char *sbtbl = "CUeaaaaceeeiiiAAEaAooouuyOUcLYRfaiounNao?--24!<>"
	                    "###||||++||++++++--|-+||++--|-+----++++++++##[]#"
	                    "abrpEout*ono%0ENE+><rj%=o*.+n2* ";

	if (ch & 0x80)
		return sbtbl[ch ^ 0x80];
	return ch;
}

bool str_is_ascii(const char* str)
{
	for (const char* p = str; *p != 0; p++) {
		if ((uchar) * p > 0x7f)
			return false;
	}
	return true;
}

bool str_has_ctrl(const char* str)
{
	for (const char* p = str; *p != 0; p++) {
		if ((uchar) * p < ' ')
			return true;
	}
	return false;
}

/****************************************************************************/
/* Convert string from IBM extended ASCII to just ASCII						*/
/****************************************************************************/
char* ascii_str(uchar* str)
{
	uchar* p = str;

	while (*p) {
		if ((*p) & 0x80)
			*p = exascii_to_ascii_char(*p);
		p++;
	}
	return (char*)str;
}

/****************************************************************************/
// Replaces named variables in the source string with their values from the
// provided lists of named variables. The replaced string is returned in the
// provided buffer.
// strlist_list is a NULL-terminated list of named_string_t* lists, which are
// searched in order for variable matches. string_list and int_list termniated
// by a named item with a NULL name. If a variable is found in more than one list,
// the first match is used (search order is strlist_list, then string_list, then
// int_list).
// If an escape sequence is provided, it is used to skip variable replacement
// If case_sensitive is false, variable names are matched case-insensitively.
/****************************************************************************/
char* replace_named_values(const char* src
                           , char* buf
                           , size_t buflen /* includes '\0' terminator */
                           , const char* escape_seq
                           , named_string_t** strlist_list
                           , named_string_t* string_list
                           , named_long_t* int_list
                           , bool case_sensitive)
{
	char   val[32];
	size_t i;
	size_t esc_len = 0;
	size_t name_len;
	size_t value_len;
	char*  p = buf;
	int    (*cmp)(const char*, const char*, size_t);

	if (case_sensitive)
		cmp = strncmp;
	else
		cmp = strnicmp;

	if (escape_seq != NULL)
		esc_len = strlen(escape_seq);

	while (*src && (size_t)(p - buf) < buflen - 1) {
		if (esc_len) {
			if (cmp(src, escape_seq, esc_len) != 0) {
				*p++ = *src++;
				continue;
			}
			src += esc_len;  /* skip the escape seq */
		}
		if (strlist_list) {
			for (i = 0; strlist_list[i] != NULL && strlist_list[i]->name != NULL /* terminator */; i++) {
				name_len = strlen(strlist_list[i]->name);
				if (cmp(src, strlist_list[i]->name, name_len) == 0) {
					if (strlist_list[i]->value != NULL) {
						value_len = strlen(strlist_list[i]->value);
						if ((p - buf) + value_len > buflen - 1)  /* buffer overflow? */
							value_len = (buflen - 1) - (p - buf); /* truncate value */
						memcpy(p, strlist_list[i]->value, value_len);
						p += value_len;
					}
					src += name_len;
					break;
				}
			}
			if (strlist_list[i] != NULL) /* variable match */
				continue;
		}
		if (string_list) {
			for (i = 0; string_list[i].name != NULL /* terminator */; i++) {
				name_len = strlen(string_list[i].name);
				if (cmp(src, string_list[i].name, name_len) == 0) {
					if (string_list[i].value != NULL) {
						value_len = strlen(string_list[i].value);
						if ((p - buf) + value_len > buflen - 1)  /* buffer overflow? */
							value_len = (buflen - 1) - (p - buf); /* truncate value */
						memcpy(p, string_list[i].value, value_len);
						p += value_len;
					}
					src += name_len;
					break;
				}
			}
			if (string_list[i].name != NULL) /* variable match */
				continue;
		}
		if (int_list) {
			for (i = 0; int_list[i].name != NULL /* terminator */; i++) {
				name_len = strlen(int_list[i].name);
				if (cmp(src, int_list[i].name, name_len) == 0) {
					SAFEPRINTF(val, "%ld", int_list[i].value);
					value_len = strlen(val);
					if ((p - buf) + value_len > buflen - 1)  /* buffer overflow? */
						value_len = (buflen - 1) - (p - buf); /* truncate value */
					memcpy(p, val, value_len);
					p += value_len;
					src += name_len;
					break;
				}
			}
			if (int_list[i].name != NULL) /* variable match */
				continue;
		}

		*p++ = *src++;
	}
	*p = 0;  /* terminate string in destination buffer */

	return buf;
}

/****************************************************************************/
/****************************************************************************/
char* replace_chars(char *str, char c1, char c2)
{
	char* p;

	REPLACE_CHARS(str, c1, c2, p);
	return str;
}

/****************************************************************************/
/* Condense consecutive white-space chars in a string to single spaces		*/
/****************************************************************************/
char* condense_whitespace(char* str)
{
	char* s = str;
	char* d = str;
	while (*s != '\0') {
		if (IS_WHITESPACE(*s)) {
			*(d++) = ' ';
			SKIP_WHITESPACE(s);
		} else {
			*(d++) = *(s++);
		}
	}
	*d = '\0';
	return str;
}

uint32_t str_to_bits(uint32_t val, const char *str)
{
	/* op can be 0 for replace, + for add, or - for remove */
	int         op = 0;
	const char *s;
	char        ctrl;

	for (s = str; *s; s++) {
		if (*s == '+')
			op = 1;
		else if (*s == '-')
			op = 2;
		else {
			if (!op) {
				val = 0;
				op = 1;
			}
			ctrl = TO_UPPERCASE(*s);
			ctrl &= 0x1f;         /* Ensure it fits */
			switch (op) {
				case 1:     /* Add to the set */
					val |= 1 << ctrl;
					break;
				case 2:     /* Remove from the set */
					val &= ~(1 << ctrl);
					break;
			}
		}
	}
	return val;
}

/* Convert a UTF-8 encoded string to a CP437-encoded string */
char* utf8_to_cp437_inplace(char* str)
{
	utf8_normalize_str(str);
	return utf8_replace_chars(str, unicode_to_cp437
	                          , /* unsupported char: */ CP437_INVERTED_QUESTION_MARK
	                          , /* unsupported zero-width ch: */ 0
	                          , /* decode error char: */ CP437_INVERTED_EXCLAMATION_MARK);
}

/****************************************************************************/
/* Rewrites the field width and precision of the %s conversions in 'fmt'		*/
/* from byte counts into terminal column counts: printf() measures a field	*/
/* in bytes, but a UTF-8 argument occupies fewer columns than it does bytes,	*/
/* so a byte-counted field comes up short and the columns to its right slide.*/
/* A '*' width or precision is left alone - the caller calculated that one	*/
/* itself and already knows the difference (see atcode()).					*/
/* 'width_fn' measures a string: it returns the printed columns of at most	*/
/* 'max_cols' columns' worth of it, reporting the bytes consumed in 'bytes'.	*/
/* Returns 'fmt' unmodified when nothing needs rewriting, or when the format	*/
/* uses a conversion this function doesn't recognize.						*/
/****************************************************************************/
const char* fmt_col_widths(char* buf, size_t buflen, const char* fmt, va_list ap
                           , str_width_t width_fn, void* cbdata)
{
	va_list argptr;
	size_t  outlen = 0;
	bool    rewrote = false;

	va_copy(argptr, ap);
	for (const char* p = fmt; *p != '\0'; ) {
		if (*p != '%') {
			if (outlen + 1 >= buflen)
				goto unsupported;
			buf[outlen++] = *p++;
			continue;
		}
		const char* spec = p++;
		if (*p == '%') {
			if (outlen + 2 >= buflen)
				goto unsupported;
			buf[outlen++] = '%';
			buf[outlen++] = *p++;
			continue;
		}
		const char* flags = p;
		while (*p != '\0' && strchr("-+ #0'", *p) != NULL)
			p++;
		size_t flags_len = p - flags;
		long   width = -1;
		bool   width_star = false;
		if (*p == '*') {
			width_star = true;
			p++;
		} else if (IS_DIGIT(*p))
			width = strtol(p, (char**)&p, 10);
		long prec = -1;
		bool prec_star = false;
		bool has_prec = false;
		if (*p == '.') {
			p++;
			has_prec = true;
			prec = 0;
			if (*p == '*') {
				prec_star = true;
				p++;
			} else if (IS_DIGIT(*p))
				prec = strtol(p, (char**)&p, 10);
		}
		const char* lenmod = p;
		while (*p == 'h' || *p == 'l' || *p == 'L' || *p == 'z' || *p == 'j' || *p == 't')
			p++;
		size_t lenmod_len = p - lenmod;
		char   conv = *p;
		if (conv == '\0')
			goto unsupported;
		p++;

		if (width_star)
			(void)va_arg(argptr, int);
		if (prec_star)
			(void)va_arg(argptr, int);

		const char* str = NULL;
		switch (conv) {
			case 'c':
				(void)va_arg(argptr, int);
				break;
			case 'd':
			case 'i':
			case 'o':
			case 'u':
			case 'x':
			case 'X':
				if (lenmod_len == 2 && lenmod[0] == 'l')
					(void)va_arg(argptr, long long);
				else if (lenmod_len == 1 && *lenmod == 'l')
					(void)va_arg(argptr, long);
				else if (lenmod_len == 1 && *lenmod == 'z')
					(void)va_arg(argptr, size_t);
				else if (lenmod_len == 1 && *lenmod == 'j')
					(void)va_arg(argptr, intmax_t);
				else if (lenmod_len == 1 && *lenmod == 't')
					(void)va_arg(argptr, ptrdiff_t);
				else
					(void)va_arg(argptr, int);
				break;
			case 'e':
			case 'E':
			case 'f':
			case 'F':
			case 'g':
			case 'G':
			case 'a':
			case 'A':
				if (lenmod_len == 1 && *lenmod == 'L')
					(void)va_arg(argptr, long double);
				else
					(void)va_arg(argptr, double);
				break;
			case 'p':
			case 'n':
				(void)va_arg(argptr, void*);
				break;
			case 's':
				str = va_arg(argptr, const char*);
				if (lenmod_len != 0)     /* %ls is a wide-char string, not UTF-8 */
					goto unsupported;
				break;
			default:
				goto unsupported;
		}

		/* Ctrl-A codes are ASCII but occupy no columns, so they need measuring too */
		if (conv != 's' || str == NULL || width_star || prec_star
		    || (width < 1 && !has_prec)
		    || (str_is_ascii(str) && strchr(str, CTRL_A) == NULL)) {
			size_t n = p - spec;
			if (outlen + n >= buflen)
				goto unsupported;
			memcpy(buf + outlen, spec, n);
			outlen += n;
			continue;
		}

		size_t bytes = 0;
		size_t cols = width_fn(cbdata, str, has_prec ? (size_t)prec : SIZE_MAX, &bytes);
		long new_width = width;
		if (width > 0) {
			new_width = width + (long)(bytes - cols);
			if (new_width < 0)
				new_width = 0;
		}
		char newspec[64];
		int  n = snprintf(newspec, sizeof newspec, "%%%.*s", (int)flags_len, flags);
		if (width > 0)
			n += snprintf(newspec + n, sizeof newspec - n, "%ld", new_width);
		if (has_prec)
			n += snprintf(newspec + n, sizeof newspec - n, ".%lu", (ulong)bytes);
		n += snprintf(newspec + n, sizeof newspec - n, "s");
		if (n < 1 || (size_t)n >= sizeof newspec || outlen + n >= buflen)
			goto unsupported;
		memcpy(buf + outlen, newspec, n);
		outlen += n;
		rewrote = true;
	}
	va_end(argptr);
	if (!rewrote)
		return fmt;
	buf[outlen] = '\0';
	return buf;

unsupported:
	va_end(argptr);
	return fmt;
}

// Separates the thousands of the last whole number in 'src' (a digit run
// that follows a '.' is a fraction, not a whole number)
char* separate_thousands(const char* src, char *dest, size_t maxlen, char sep)
{
	const char* p;
	const char* tail;
	const char* run = NULL;
	size_t      digits = 0;
	size_t      i;
	char*       d = dest;

	for (p = src; *p != '\0'; p = tail) {
		for (tail = p; IS_DIGIT(*tail); tail++)
			;
		if (tail == p) {
			tail++;
			continue;
		}
		if (p == src || p[-1] != '.') {
			run = p;
			digits = tail - p;
		}
	}
	if (run == NULL || strlen(src) + (digits - 1) / 3 >= maxlen)
		return (char*)src;
	memcpy(d, src, run - src);
	d += run - src;
	for (i = 0; i < digits; i++) {
		*d++ = run[i];
		if (i + 1 < digits && (digits - (i + 1)) % 3 == 0)
			*d++ = sep;
	}
	strcpy(d, run + digits);
	return dest;
}

// Update 'str' to conform with RFC 5536 requirements of a newsgroup name
char* make_newsgroup_name(char* str)
{
	/*
	 * From RFC5536:
	 * newsgroup-name  =  component *( "." component )
	 * component       =  1*component-char
	 * component-char  =  ALPHA / DIGIT / "+" / "-" / "_"
	 */
	if (str[0] == '.')
		str[0] = '_';
	size_t c;
	for (c = 0; str[c] != 0; c++) {
		/* Legal characters */
		if ((str[c] >= 'A' && str[c] <= 'Z')
		    || (str[c] >= 'a' && str[c] <= 'z')
		    || (str[c] >= '0' && str[c] <= '9')
		    || str[c] == '+'
		    || str[c] == '-'
		    || str[c] == '_'
		    || str[c] == '.')
			continue;
		str[c] = '_';
	}
	c--;
	if (str[c] == '.')
		str[c] = '_';
	return str;
}

size_t widest_line(const char* str)
{
	size_t widest = 0;
	size_t width = 0;

	for (size_t i = 0; str[i] != '\0'; ++i) {
		if (str[i] == '\n') {
			if (width > widest)
				widest = width;
			width = 0;
		} else if(str[i] == CTRL_A) {
			++i;
			if (str[i] == '\0' || str[i] == 'Z')
				break;
		} else if(str[i] != '\r')
			++width;
	}
	if (width > widest)
		return width;
	return widest;
}
