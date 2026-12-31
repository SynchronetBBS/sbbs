/* Pure helpers for terminal audio @-codes. See termaudio.h. */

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
 ****************************************************************************/

#include "termaudio.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

float termaudio_db_from_pct(int pct)
{
	if (pct <= 0)
		return TERMAUDIO_DB_MUTE;
	if (pct >= 100)
		return TERMAUDIO_DB_UNITY;
	return 20.0f * log10f((float)pct / 100.0f);
}

bool termaudio_parse_volume(const char* arg, float* db)
{
	size_t len;
	bool   is_db = false;
	char   buf[32];
	char*  end;
	double val;

	if (arg == NULL || db == NULL || *arg == '\0')
		return false;
	len = strlen(arg);
	if (len >= sizeof(buf))
		return false;
	memcpy(buf, arg, len + 1);

	/* A "dB" suffix (either case) means the value is already decibels. A bare
	   number is a friendly percentage, converted here so that no percentage
	   ever reaches the wire: SyncTERM's mixer is dB-native, and its bare
	   percent path is clamped at unity and integer-only. */
	if (len > 2 && tolower((unsigned char)buf[len - 2]) == 'd'
	    && tolower((unsigned char)buf[len - 1]) == 'b') {
		is_db = true;
		buf[len - 2] = '\0';
	}
	if (buf[0] == '\0')
		return false;

	errno = 0;
	val = strtod(buf, &end);
	if (end == buf || *end != '\0')
		return false;
	if (errno == ERANGE || !isfinite(val))
		return false;

	if (is_db) {
		if (val < (double)TERMAUDIO_DB_MUTE)
			val = (double)TERMAUDIO_DB_MUTE;
		if (val > (double)TERMAUDIO_DB_MAX)
			val = (double)TERMAUDIO_DB_MAX;
		*db = (float)val;
		return true;
	}
	if (val > (double)INT_MAX)
		val = (double)INT_MAX;
	if (val < (double)INT_MIN)
		val = (double)INT_MIN;
	*db = termaudio_db_from_pct((int)val);
	return true;
}

bool termaudio_valid_notes(const char* notes)
{
	size_t len = strlen(notes);

	return len > 0 && len <= TERMAUDIO_MAX_NOTES
	       && strspn(notes, "aAbBcCdDeEfFgGlLmMnNoOpPsStT0123456789.-+#<> ") == len;
}

bool termaudio_split_volume(char* arg, float* db)
{
	char* p;

	if (arg == NULL)
		return false;
	p = strrchr(arg, ':');
	if (p == NULL || (p == arg + 1 && isalpha((unsigned char)*arg)
	                  && (p[1] == '\\' || p[1] == '/')))
		return false;
	*p = '\0';
	(void)termaudio_parse_volume(p + 1, db);
	return true;
}

void termaudio_cache_name(const uint8_t md5[16], const char* ext
                          , char* out, size_t outsz)
{
	static const char hex[] = "0123456789abcdef";
	char              tmp[TERMAUDIO_MAX_CACHE_NAME];
	size_t            n;
	int               i;

	if (out == NULL || outsz == 0)
		return;
	memcpy(tmp, "sbbs_", 5);
	n = 5;
	for (i = 0; i < 16 && n + 2 < sizeof(tmp); i++) {
		tmp[n++] = hex[(md5[i] >> 4) & 0x0f];
		tmp[n++] = hex[md5[i] & 0x0f];
	}
	/* The name travels inside an APC, where ';' separates fields and ESC ends
	   the string, so only alphanumerics are taken from the extension. */
	if (ext != NULL && n + 1 < sizeof(tmp)) {
		size_t dot = n;
		size_t kept = 0;
		size_t e;

		tmp[n++] = '.';
		for (e = 0; ext[e] != '\0' && kept < 8 && n + 1 < sizeof(tmp); e++) {
			if (isalnum((unsigned char)ext[e])) {
				tmp[n++] = ext[e];
				kept++;
			}
		}
		if (kept == 0)
			n = dot;                /* nothing usable: no dot either */
	}
	tmp[n] = '\0';
	if (n + 1 > outsz)
		n = outsz - 1;
	memcpy(out, tmp, n);
	out[n] = '\0';
}

/* The reply is CSI = 7 ; 100 ; <0|1> n, arriving here ESC-stripped as
   "[=7;100;1n". Report 7 is the audio state; feature 100 is libsndfile. */
int termaudio_parse_audio_state(const char* token)
{
	unsigned report = 0;
	unsigned feature = 0;
	unsigned value = 0;
	size_t   len;

	if (token == NULL)
		return -1;
	len = strlen(token);
	if (len < 2 || token[len - 1] != 'n')
		return -1;
	if (sscanf(token, "[=%u;%u;%u", &report, &feature, &value) != 3)
		return -1;
	if (report != 7 || feature != 100)
		return -1;
	return value ? 1 : 0;
}

/* True when name is "sbbs_<32 hex>" or "sbbs_<32 hex>.<ext>" and digest, the
   MD5 the client reports for that file, is the same 32 hex digits. */
static bool termaudio_entry_valid(const char* name, size_t nlen
                                  , const char* digest, size_t dlen)
{
	const size_t prefix = 5;        /* "sbbs_" */
	size_t       i;

	while (dlen > 0 && isspace((unsigned char)digest[dlen - 1]))
		dlen--;
	if (dlen != 32 || nlen < prefix + 32 || strncmp(name, "sbbs_", prefix) != 0)
		return false;
	if (nlen > prefix + 32 && name[prefix + 32] != '.')
		return false;
	for (i = 0; i < 32; i++) {
		if (!isxdigit((unsigned char)name[prefix + i]) || !isxdigit((unsigned char)digest[i]))
			return false;
		if (tolower((unsigned char)name[prefix + i]) != tolower((unsigned char)digest[i]))
			return false;
	}
	return true;
}

size_t termaudio_parse_file_list(const char* body
                                 , char names[][TERMAUDIO_MAX_CACHE_NAME]
                                 , size_t maxnames)
{
	const char* p;
	size_t      count = 0;
	bool        first_line = true;

	if (body == NULL || names == NULL || maxnames == 0)
		return 0;

	for (p = body; *p != '\0' && count < maxnames; ) {
		const char* eol = strchr(p, '\n');
		const char* end = (eol != NULL) ? eol : (p + strlen(p));
		const char* tab = (const char*)memchr(p, '\t', (size_t)(end - p));

		if (first_line) {
			first_line = false;   /* the "SyncTERM:C;L" header */
		} else if (tab != NULL && tab > p) {
			size_t nlen = (size_t)(tab - p);
			if (nlen < TERMAUDIO_MAX_CACHE_NAME
			    && termaudio_entry_valid(p, nlen, tab + 1, (size_t)(end - (tab + 1)))) {
				memcpy(names[count], p, nlen);
				names[count][nlen] = '\0';
				count++;
			}
		}
		if (eol == NULL)
			break;
		p = eol + 1;
	}
	return count;
}

enum {
	TERMAUDIO_SCAN_WAIT,        /* before the reply */
	TERMAUDIO_SCAN_INTRO,       /* an ESC seen; is it the reply's? */
	TERMAUDIO_SCAN_BODY,
	TERMAUDIO_SCAN_BODY_ESC,    /* an ESC in the body; is it the terminator? */
	TERMAUDIO_SCAN_DONE
};

static void termaudio_scan_push(termaudio_apc_scan_t* sc, unsigned char ch)
{
	if (sc->npush < TERMAUDIO_PUSHBACK_MAX)
		sc->pushback[sc->npush++] = ch;
}

static void termaudio_scan_append(termaudio_apc_scan_t* sc, unsigned char ch)
{
	if (sc->len + 1 < sc->bufsz)
		sc->buf[sc->len++] = (char)ch;
	else
		sc->overflow = true;
}

void termaudio_apc_scan_init(termaudio_apc_scan_t* sc, char* buf, size_t bufsz)
{
	memset(sc, 0, sizeof(*sc));
	sc->state = TERMAUDIO_SCAN_WAIT;
	sc->buf = buf;
	sc->bufsz = bufsz;
	if (buf != NULL && bufsz > 0)
		buf[0] = '\0';
}

bool termaudio_apc_scan_feed(termaudio_apc_scan_t* sc, unsigned char ch)
{
	switch (sc->state) {
		case TERMAUDIO_SCAN_WAIT:
			if (ch == '\x1b')
				sc->state = TERMAUDIO_SCAN_INTRO;
			else
				termaudio_scan_push(sc, ch);
			break;
		case TERMAUDIO_SCAN_INTRO:
			if (ch == '_') {
				sc->state = TERMAUDIO_SCAN_BODY;
				break;
			}
			termaudio_scan_push(sc, '\x1b');        /* that ESC was a key's */
			if (ch != '\x1b') {
				termaudio_scan_push(sc, ch);
				sc->state = TERMAUDIO_SCAN_WAIT;
			}
			break;
		case TERMAUDIO_SCAN_BODY:
			if (ch == '\x1b')
				sc->state = TERMAUDIO_SCAN_BODY_ESC;
			else
				termaudio_scan_append(sc, ch);
			break;
		case TERMAUDIO_SCAN_BODY_ESC:
			if (ch == '\\') {
				if (sc->buf != NULL && sc->bufsz > 0)
					sc->buf[sc->len] = '\0';
				sc->state = TERMAUDIO_SCAN_DONE;
				return true;
			}
			termaudio_scan_append(sc, '\x1b');
			if (ch != '\x1b') {
				termaudio_scan_append(sc, ch);
				sc->state = TERMAUDIO_SCAN_BODY;
			}
			break;
		default:                                    /* after the reply */
			termaudio_scan_push(sc, ch);
			break;
	}
	return false;
}

void termaudio_apc_scan_finish(termaudio_apc_scan_t* sc)
{
	if (sc->state == TERMAUDIO_SCAN_INTRO)
		termaudio_scan_push(sc, '\x1b');
	if (sc->buf != NULL && sc->bufsz > 0 && sc->state != TERMAUDIO_SCAN_DONE)
		sc->buf[sc->len < sc->bufsz ? sc->len : sc->bufsz - 1] = '\0';
}

void termaudio_report_scan_init(termaudio_report_scan_t* sc, const char* prefix, char final)
{
	memset(sc, 0, sizeof(*sc));
	sc->prefix = prefix;
	sc->final = final;
}

static void termaudio_report_push(termaudio_report_scan_t* sc, unsigned char ch)
{
	if (sc->npush < TERMAUDIO_PUSHBACK_MAX)
		sc->pushback[sc->npush++] = ch;
}

bool termaudio_report_scan_feed(termaudio_report_scan_t* sc, unsigned char ch)
{
	size_t plen = strlen(sc->prefix);
	size_t i;

	if (sc->done) {
		termaudio_report_push(sc, ch);
		return true;
	}
	if (sc->matched < sizeof(sc->held)) {
		if (sc->matched < plen) {
			if (ch == (unsigned char)sc->prefix[sc->matched]) {
				sc->held[sc->matched++] = ch;
				return false;
			}
		}
		else if (ch >= '0' && ch <= '9') {
			if (sc->value <= (UINT_MAX - 9) / 10) {
				sc->value = sc->value * 10 + (ch - '0');
				sc->held[sc->matched++] = ch;
				return false;
			}
		}
		else if (ch == (unsigned char)sc->final && sc->matched > plen) {
			sc->matched = 0;
			sc->done = true;
			return true;
		}
	}
	/* Not the report: what was held belongs to a key */
	for (i = 0; i < sc->matched; i++)
		termaudio_report_push(sc, sc->held[i]);
	sc->matched = 0;
	sc->value = 0;
	if (plen > 0 && ch == (unsigned char)sc->prefix[0])
		sc->held[sc->matched++] = ch;
	else
		termaudio_report_push(sc, ch);
	return false;
}

void termaudio_report_scan_finish(termaudio_report_scan_t* sc)
{
	size_t i;

	for (i = 0; i < sc->matched; i++)
		termaudio_report_push(sc, sc->held[i]);
	sc->matched = 0;
}
