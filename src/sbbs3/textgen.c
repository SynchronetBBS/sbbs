#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "genwrap.h"    // truncsp
#include "dirwrap.h"    // MAX_PATH
#include "gen_defs.h"
#include "str_util.h"
#include "getctrl.h"
#include "crc32.h"
#include "text_alias.h"

/****************************************************************************/
/* Reads special TEXT.DAT printf style text lines, splicing multiple lines, */
/* replacing escaped characters, and allocating the memory					*/
/****************************************************************************/
/* Copied from load_cfg.c with comment pointer added */
char *readtext(FILE *stream, char **comment_ret)
{
	char buf[2048], str[2048], tmp[256], *p, *p2;
	char comment[2048], *cp;
	int  i, j, k;

	if (!fgets(buf, 256, stream))
		return NULL;
	if (buf[0] == '#')
		return NULL;
	p = strrchr(buf, '"');
	if (!p) {
		return NULL;
	}
	comment[0] = 0;
	if (*(p + 1) == '\\') {  /* merge multiple lines */
		for (cp = p + 2; *cp && IS_WHITESPACE(*cp); cp++);
		truncsp(cp);
		SAFECAT(comment, cp);
		while (strlen(buf) < 2000) {
			if (!fgets(str, 255, stream))
				return NULL;
			p2 = strchr(str, '"');
			if (!p2)
				continue;
			strcpy(p, p2 + 1);
			p = strrchr(p, '"');
			if (p && *(p + 1) == '\\') {
				for (cp = p + 2; *cp && IS_WHITESPACE(*cp); cp++);
				truncsp(cp);
				SAFECAT(comment, cp);
				continue;
			}
			break;
		}
	}
	else {
		for (cp = p + 2; *cp && IS_WHITESPACE(*cp); cp++);
		SAFECAT(comment, cp);
		truncsp(comment);
	}
	*(p) = 0;
	k = strlen(buf);
	for (i = 1, j = 0; i < k; j++) {
		if (buf[i] == '\\')    { /* escape */
			i++;
			if (IS_DIGIT(buf[i])) {
				str[j] = atoi(buf + i);     /* decimal, NOT octal */
				if (IS_DIGIT(buf[++i]))  /* skip up to 3 digits */
					if (IS_DIGIT(buf[++i]))
						i++;
				continue;
			}
			switch (buf[i++]) {
				case '\\':
					str[j] = '\\';
					break;
				case '?':
					str[j] = '?';
					break;
				case 'x':
					tmp[0] = buf[i++];        /* skip next character */
					tmp[1] = 0;
					if (isxdigit(buf[i])) {  /* if another hex digit, skip too */
						tmp[1] = buf[i++];
						tmp[2] = 0;
					}
					str[j] = (char)ahtoul(tmp);
					break;
				case '\'':
					str[j] = '\'';
					break;
				case '"':
					str[j] = '"';
					break;
				case 'r':
					str[j] = CR;
					break;
				case 'n':
					str[j] = LF;
					break;
				case 't':
					str[j] = TAB;
					break;
				case 'b':
					str[j] = BS;
					break;
				case 'a':
					str[j] = BEL;
					break;
				case 'f':
					str[j] = FF;
					break;
				case 'v':
					str[j] = 11;  /* VT */
					break;
				default:
					str[j] = buf[i];
					break;
			}
			continue;
		}
		str[j] = buf[i++];
	}
	str[j] = 0;
	if ((p = (char *)calloc(1, j + 2)) == NULL) { /* +1 for terminator, +1 for YNQX line */
		fprintf(stderr, "Error allocating %u bytes of memory from text.dat", j);
		return NULL;
	}
	strcpy(p, str);
	if (comment_ret)
		*comment_ret = strdup(comment);
	return p;
}

char *format_as_cstr(const char *orig)
{
	int         len = 0;
	char *      ret = NULL;
	const char *in;
	char        hex[32];
	int         outpos = 0;

	len = strlen(orig);
	len += ((len / 32) * 2);
	len *= 6;
	len += 32;  /* Only needs to be three, the extra is for luck  ;-) */

	ret = (char *)malloc(len);
	if (ret == NULL)
		return ret;
	strcpy(ret, "\"");
	for (in = orig; *in; in++) {
		sprintf(hex, "\\x%02x", (unsigned char)*in);
		strcat(ret, hex);
		if ((++outpos) % 32 == 0)
			strcat(ret, "\"\n\t\t\"");
	}
	strcat(ret, "\"");
	return ret;
}

/****************************************************************************/
/* The stock strings, past and present (exec/load/text_history.js).			*/
/* textdat2ini.js uses these to recognize a sysop's customized strings.		*/
/****************************************************************************/
#define HISTORY_FILE "text_history.js"

typedef struct {
	int num;
	char* id;
	char* crcs;     /* CRC-32 of each value the string has had: the current value is last */
	char* codes;    /* printf specifiers of the current value, NULL if not a current string */
} history_t;

static history_t* history;
static size_t     history_count;

static void* check_alloc(void* p)
{
	if (p == NULL) {
		fprintf(stderr, "Memory allocation failure\n");
		exit(EXIT_FAILURE);
	}
	return p;
}

/* Insert after the other strings of the same number */
static history_t* add_history(int num, const char* id)
{
	size_t     i;
	history_t* h;

	history = check_alloc(realloc(history, (history_count + 1) * sizeof *history));
	for (i = history_count; i > 0 && history[i - 1].num > num; --i)
		history[i] = history[i - 1];
	++history_count;
	h = &history[i];
	h->num = num;
	h->id = check_alloc(strdup(id));
	h->crcs = check_alloc(strdup(""));
	h->codes = NULL;
	return h;
}

/* One letter per argument that printf() would use. textdat2ini.js has a copy of this. */
static char* format_codes(const char* str)
{
	char*       codes = check_alloc(malloc(strlen(str) + 1));
	char*       out = codes;
	const char* p = str;

	while ((p = strchr(p, '%')) != NULL) {
		bool  wide = false;
		char* start = out;
		++p;
		if (*p == '%') {
			++p;
			continue;
		}
		while (*p != '\0' && strchr("-+ #0123456789.*", *p) != NULL) {
			if (*p == '*')
				*(out++) = 'd';
			++p;
		}
		while (*p != '\0' && strchr("hlLqjzt", *p) != NULL) {
			if (*p == 'q' || *p == 'j' || (*p == 'l' && *(p + 1) == 'l'))
				wide = true;
			++p;
		}
		if (*p != '\0' && strchr("diouxXc", *p) != NULL)
			*(out++) = wide ? 'D' : 'd';
		else if (*p != '\0' && strchr("eEfFgGaA", *p) != NULL)
			*(out++) = 'f';
		else if (*p != '\0' && strchr("spn", *p) != NULL)
			*(out++) = *p;
		else {
			out = start;  /* not a specifier */
			continue;
		}
		++p;
	}
	*out = '\0';
	return codes;
}

/* Record a current string */
static void update_history(int num, const char* id, const char* value)
{
	char       crc[16];
	char*      crcs;
	char*      found;
	history_t* h = NULL;

	for (size_t i = 0; i < history_count && h == NULL; ++i) {
		if (history[i].num == num && strcmp(history[i].id, id) == 0)
			h = &history[i];
	}
	if (h == NULL)
		h = add_history(num, id);
	snprintf(crc, sizeof crc, "%08x", (unsigned)crc32(value, strlen(value)));
	if ((found = strstr(h->crcs, crc)) != NULL) {   /* move to the end */
		char* next = found + strlen(crc);
		if (*next == ' ')
			++next;
		memmove(found, next, strlen(next) + 1);
		truncsp(h->crcs);
	}
	crcs = check_alloc(malloc(strlen(h->crcs) + 1 + strlen(crc) + 1));
	sprintf(crcs, "%s%s%s", h->crcs, *h->crcs ? " " : "", crc);
	free(h->crcs);
	h->crcs = crcs;
	free(h->codes);
	h->codes = format_codes(value);
}

/* Parse a line written by write_history(): [num,"id","crcs","codes"], */
static void parse_history(char* line)
{
	char*      field[3] = { NULL };
	char*      p = line;
	int        num;
	history_t* h;

	while (IS_WHITESPACE(*p))
		++p;
	if (*p != '[' || (num = atoi(p + 1)) < 1)
		return;
	for (size_t i = 0; i < 3 && (p = strchr(p, '"')) != NULL; ++i) {
		field[i] = ++p;
		if ((p = strchr(p, '"')) == NULL)
			return;
		*(p++) = '\0';
	}
	if (field[1] == NULL)
		return;
	h = add_history(num, field[0]);
	free(h->crcs);
	h->crcs = check_alloc(strdup(field[1]));
	/* codes are only for the current strings, so update_history() sets them */
}

/* These can't be recreated, so don't start over if the file can't be read */
static bool read_history(const char* path)
{
	static char line[32 * 1024];
	FILE*       fp;

	if ((fp = fopen(path, "r")) == NULL) {
		perror(path);
		return false;
	}
	while (fgets(line, sizeof line, fp) != NULL)
		parse_history(line);
	fclose(fp);
	return true;
}

static bool write_history(const char* path)
{
	FILE* fp;

	if ((fp = fopen(path, "wb")) == NULL) {
		perror(path);
		return false;
	}
	fputs("/* Synchronet stock text strings, past and present (used by textdat2ini.js) */\n", fp);
	fputs("\n", fp);
	fputs("/* Updated by textgen from ctrl/text.dat. Don't delete this file: textgen adds to\n", fp);
	fputs(" * it, and can't recreate the past strings.\n", fp);
	fputs(" *\n", fp);
	fputs(" * [number, \"ID\", \"CRC-32 of each value (newest last)\", \"printf argument types\"]\n", fp);
	fputs(" * A string that's no longer used with that number and ID has no argument types.\n", fp);
	fputs(" */\n", fp);
	fputs("\n", fp);
	fputs("var text_history=[\n", fp);
	for (size_t i = 0; i < history_count; ++i) {
		history_t* h = &history[i];
		fprintf(fp, "[%d,\"%s\",\"%s\"", h->num, h->id, h->crcs);
		if (h->codes != NULL)
			fprintf(fp, ",\"%s\"", h->codes);
		fprintf(fp, "]%s\n", i + 1 < history_count ? "," : "");
	}
	fputs("];\n", fp);
	fputs("\nthis;\n", fp);
	return fclose(fp) == 0;
}

int main(int argc, char **argv)
{
	FILE *        text_dat;
	char          path[MAX_PATH + 1];
	char          history_path[MAX_PATH + 1];
	const char *  p;
	char *        cstr;
	char *        comment;
	char *        macro;
	unsigned long lno;
	int           i = 0;
	FILE *        text_h;
	FILE *        text_js;
	FILE *        text_id;
	FILE *        text_defaults_c;

	if (argc > 1)
		p = argv[1];
	else
		p = get_ctrl_dir(/* warn: */ TRUE);
	SAFEPRINTF(path, "%s/text.dat", p);
	if ((text_dat = fopen(path, "r")) == NULL) {
		perror(path);
		return __LINE__;
	}
	if ((text_h = fopen("text.h", "wb")) == NULL) {
		perror("text.h");
		return __LINE__;
	}
	fputs("/* text.h */\n", text_h);
	fputs("\n", text_h);
	fputs("/* Synchronet static text string constants */\n", text_h);
	fputs("\n", text_h);
	fputs("/****************************************************************************/\n", text_h);
	fputs("/* Macros for elements of the array of pointers (text[]) to static text		*/\n", text_h);
	fputs("/* Auto-generated from ctrl/text.dat 										*/\n", text_h);
	fputs("/****************************************************************************/\n", text_h);
	fputs("\n", text_h);
	fputs("#ifndef _TEXT_H\n", text_h);
	fputs("#define _TEXT_H\n", text_h);
	fputs("\n", text_h);
	fputs("extern\n", text_h);
	fputs("#ifdef __cplusplus\n", text_h);
	fputs("\"C\"\n", text_h);
	fputs("#endif\n", text_h);
	fputs("const char* const text_id[];\n\n", text_h);
	fputs("enum text {\n", text_h);

	if (argc > 2)
		p = argv[2];
	else
		p = getenv("SBBSEXEC");
	if (p == NULL)
		p = "/sbbs/exec";
	SAFEPRINTF(history_path, "%s/load/" HISTORY_FILE, p);
	if (!read_history(history_path))
		return __LINE__;
	SAFEPRINTF(path, "%s/load/text.js", p);
	if ((text_js = fopen(path, "wb")) == NULL) {
		perror(path);
		return __LINE__;
	}
	fputs("/* Synchronet static text string constants */\n", text_js);
	fputs("\n", text_js);
	fputs("/* Automatically generated by textgen $ */\n", text_js);
	fputs("\n", text_js);
	fputs("/****************************************************************************/\n", text_js);
	fputs("/* Values for elements of the array of pointers (bbs.text()) to static text	*/\n", text_js);
	fputs("/* Auto-generated from ctrl/text.dat											*/\n", text_js);
	fputs("/****************************************************************************/\n", text_js);
	fputs("\n", text_js);
	if ((text_defaults_c = fopen("text_defaults.c", "wb")) == NULL) {
		fprintf(stderr, "Can't open text_defaults.c!\n");
		return __LINE__;
	}
	fputs("/* Synchronet default text strings */\n", text_defaults_c);
	fputs("\n", text_defaults_c);
	fputs("/* Automatically generated by textgen $ */\n", text_defaults_c);
	fputs("\n", text_defaults_c);
	fputs("#include \"text_defaults.h\"\n", text_defaults_c);
	fputs("\n", text_defaults_c);
	fputs("const char * const text_defaults[TOTAL_TEXT]={\n", text_defaults_c);
	if ((text_id = fopen("text_id.c", "wb")) == NULL) {
		fprintf(stderr, "Can't open text_id.c!\n");
		return __LINE__;
	}
	fprintf(text_id, "// Synchronet text.dat string identifiers\n\n");
	fprintf(text_id, "const char* const text_id[]={\n");
	int alias_num[TEXT_ID_ALIASES] = {0};
	do {
		i++;
		p = readtext(text_dat, &comment);
		if (p != NULL) {
			cstr = format_as_cstr(p);
			if (cstr == NULL) {
				fprintf(stderr, "Error creating C string! for %d\n", i + 1);
			}
			lno = strtoul(comment, &macro, 10);
			while (IS_WHITESPACE(*macro))
				macro++;
			if ((int)lno != i) {
				fprintf(stderr, "Mismatch! %s has %ld... should be %d\n", comment, lno, i);
			}
			fprintf(text_h, "\t%c%s\n", i == 1?' ':',', macro);
			truncstr(macro, " \t");
			fprintf(text_js, "var %s=%d;\n", macro, i);
			if (*macro != '\0')
				update_history(i, macro, p);
			for (size_t a = 0; a < TEXT_ID_ALIASES; ++a) {
				if (strcmp(text_id_alias[a].name, macro) == 0)
					alias_num[a] = i;
			}
			fprintf(text_id, "\t%c\"%s\"\n", i == 1 ? ' ' : ',', macro);
			fprintf(text_defaults_c, "\t%c%s // %s\n", i == 1?' ':',', cstr, comment);
		}
	} while (p != NULL);
	fclose(text_dat);

	fputs("\n", text_h);
	fputs("\t,TOTAL_TEXT\n", text_h);
	fputs("};\n", text_h);
	fputs("\n", text_h);
	fputs("#endif\n", text_h);
	fclose(text_h);
	fputs("\n", text_js);
	fprintf(text_js, "var TOTAL_TEXT=%d;\n", i - 1);
	fputs("\n/* Former names of renamed strings */\n", text_js);
	for (size_t a = 0; a < TEXT_ID_ALIASES; ++a) {
		if (alias_num[a] == 0) {
			fprintf(stderr, "Alias %s refers to unknown text ID: %s\n"
			        , text_id_alias[a].old_name, text_id_alias[a].name);
			continue;
		}
		fprintf(text_js, "var %s=%d;\n", text_id_alias[a].old_name, alias_num[a]);
	}
	fprintf(text_js, "\nthis;\n");
	fclose(text_js);
	fputs("};\n", text_defaults_c);
	fclose(text_defaults_c);
	fputs("};\n", text_id);
	fclose(text_id);
	if (!write_history(history_path))
		return __LINE__;

	return 0;
}
