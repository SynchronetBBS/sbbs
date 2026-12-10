/* JSON writer: a small, write-only, streaming emitter of strict JSON. */

/****************************************************************************
 * @format.tab-size 4		(Plain Text/Source Code File Header)			*
 * @format.use-tabs true	(see http://www.synchro.net/ptsc_hdr.html)		*
 *																			*
 * Copyright Rob Swindell - http://www.synchro.net/copyright.html			*
 *																			*
 * This library is free software; you can redistribute it and/or			*
 * modify it under the terms of the GNU Lesser General Public License		*
 * as published by the Free Software Foundation; either version 2			*
 * of the License, or (at your option) any later version.					*
 * See the GNU Lesser General Public License for more details: lgpl.txt or	*
 * http://www.fsf.org/copyleft/lesser.html									*
 *																			*
 * For Synchronet coding style and modification guidelines, see				*
 * http://www.synchro.net/source.html										*
 *																			*
 * Note: If this box doesn't appear square, then you need to fix your tabs.	*
 ****************************************************************************/

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "jsonw.h"
#include "utf8.h"

struct jsonw_frame {
	char   type;        /* 'o' (object) or 'a' (array) */
	size_t count;       /* members/elements written so far */
	bool   key_pending; /* objects only: a key was written and awaits its value */
};

struct jsonw {
	FILE*               fp;       /* NULL for a memory writer */
	char*               buf;      /* memory writer output (always NUL-terminated) */
	size_t              len;
	size_t              cap;
	int                 indent;
	struct jsonw_frame* stack;
	size_t              depth;
	size_t              stack_cap;
	bool                top_done; /* the single top-level value is complete */
	const char*         error;    /* first error, or NULL */
};

static jsonw_t* jsonw_alloc(int indent)
{
	jsonw_t* w = (jsonw_t*)calloc(1, sizeof(*w));

	if (w == NULL)
		return NULL;
	w->indent = indent < 0 ? 0 : indent;
	return w;
}

jsonw_t* jsonw_open_file(FILE* fp, int indent)
{
	jsonw_t* w;

	if (fp == NULL)
		return NULL;
	if ((w = jsonw_alloc(indent)) != NULL)
		w->fp = fp;
	return w;
}

jsonw_t* jsonw_open_memory(int indent)
{
	jsonw_t* w = jsonw_alloc(indent);

	if (w == NULL)
		return NULL;
	w->cap = 256;
	if ((w->buf = (char*)malloc(w->cap)) == NULL) {
		free(w);
		return NULL;
	}
	w->buf[0] = '\0';
	return w;
}

void jsonw_free(jsonw_t* w)
{
	if (w == NULL)
		return;
	free(w->buf);
	free(w->stack);
	free(w);
}

static bool jsonw_fail(jsonw_t* w, const char* msg)
{
	if (w->error == NULL)
		w->error = msg;
	return false;
}

const char* jsonw_error(const jsonw_t* w)
{
	return w->error;
}

const char* jsonw_memory(const jsonw_t* w, size_t* len)
{
	if (w->fp != NULL)
		return NULL;
	if (len != NULL)
		*len = w->len;
	return w->buf;
}

static bool jsonw_put(jsonw_t* w, const char* s, size_t n)
{
	if (w->error != NULL)
		return false;
	if (w->fp != NULL) {
		if (n > 0 && fwrite(s, 1, n, w->fp) != n)
			return jsonw_fail(w, "write error");
		return true;
	}
	if (w->len + n + 1 > w->cap) {
		size_t cap = w->cap;
		char*  p;

		while (w->len + n + 1 > cap)
			cap *= 2;
		if ((p = (char*)realloc(w->buf, cap)) == NULL)
			return jsonw_fail(w, "out of memory");
		w->buf = p;
		w->cap = cap;
	}
	memcpy(w->buf + w->len, s, n);
	w->len += n;
	w->buf[w->len] = '\0';
	return true;
}

static bool jsonw_puts(jsonw_t* w, const char* s)
{
	return jsonw_put(w, s, strlen(s));
}

/* A newline followed by indentation for the given nesting depth (pretty output only) */
static bool jsonw_newline(jsonw_t* w, size_t depth)
{
	size_t n = depth * (size_t)w->indent;

	if (w->indent == 0)
		return true;
	if (!jsonw_put(w, "\n", 1))
		return false;
	while (n > 0) {
		static const char spaces[] = "                ";
		size_t            chunk = n < sizeof(spaces) - 1 ? n : sizeof(spaces) - 1;

		if (!jsonw_put(w, spaces, chunk))
			return false;
		n -= chunk;
	}
	return true;
}

/* utf8_str_is_valid() accepts lead bytes F4-F7 without limiting the code point
 * to U+10FFFF; JSON text must be real UTF-8, so reject those here. */
static bool jsonw_in_unicode_range(const char* s)
{
	for (; *s != '\0'; s++) {
		const unsigned char c = (unsigned char)*s;

		if (c >= 0xF5 || (c == 0xF4 && ((unsigned char)s[1] & 0xF0) >= 0x90))
			return false;
	}
	return true;
}

static bool jsonw_quoted(jsonw_t* w, const char* s)
{
	const char* run;
	char        esc[8];

	if (w->error != NULL)
		return false;
	if (!utf8_str_is_valid(s) || !jsonw_in_unicode_range(s))
		return jsonw_fail(w, "string is not valid UTF-8");
	if (!jsonw_put(w, "\"", 1))
		return false;
	for (run = s; *s != '\0'; s++) {
		const unsigned char c = (unsigned char)*s;
		const char*         rep = NULL;
		size_t              skip = 0;

		switch (c) {
			case '"':
				rep = "\\\"";
				break;
			case '\\':
				rep = "\\\\";
				break;
			case '\b':
				rep = "\\b";
				break;
			case '\f':
				rep = "\\f";
				break;
			case '\n':
				rep = "\\n";
				break;
			case '\r':
				rep = "\\r";
				break;
			case '\t':
				rep = "\\t";
				break;
			default:
				if (c < 0x20) {
					snprintf(esc, sizeof(esc), "\\u%04x", c);
					rep = esc;
				}
				else if (c == 0xE2 && (unsigned char)s[1] == 0x80
				         && ((unsigned char)s[2] == 0xA8 || (unsigned char)s[2] == 0xA9)) {
					rep = (unsigned char)s[2] == 0xA8 ? "\\u2028" : "\\u2029";
					skip = 2;
				}
				break;
		}
		if (rep == NULL)
			continue;
		if (!jsonw_put(w, run, (size_t)(s - run)) || !jsonw_puts(w, rep))
			return false;
		s += skip;
		run = s + 1;
	}
	return jsonw_put(w, run, (size_t)(s - run)) && jsonw_put(w, "\"", 1);
}

/* Common work before any value: checks the position is legal and writes the
 * separator/indentation that precedes it. */
static bool jsonw_begin_value(jsonw_t* w)
{
	struct jsonw_frame* f;

	if (w->error != NULL)
		return false;
	if (w->depth == 0) {
		if (w->top_done)
			return jsonw_fail(w, "more than one top-level value");
		return true;
	}
	f = &w->stack[w->depth - 1];
	if (f->type == 'o') {
		if (!f->key_pending)
			return jsonw_fail(w, "value in an object without a key");
		f->key_pending = false;
		return true;
	}
	if (f->count > 0 && !jsonw_put(w, ",", 1))
		return false;
	f->count++;
	return jsonw_newline(w, w->depth);
}

static bool jsonw_end_value(jsonw_t* w)
{
	if (w->depth == 0) {
		w->top_done = true;
		if (w->indent > 0)
			return jsonw_put(w, "\n", 1);
	}
	return true;
}

static bool jsonw_scalar(jsonw_t* w, const char* text)
{
	return jsonw_begin_value(w) && jsonw_puts(w, text) && jsonw_end_value(w);
}

static bool jsonw_begin(jsonw_t* w, char type)
{
	if (!jsonw_begin_value(w))
		return false;
	if (w->depth == w->stack_cap) {
		size_t              cap = w->stack_cap == 0 ? 8 : w->stack_cap * 2;
		struct jsonw_frame* p = (struct jsonw_frame*)realloc(w->stack, cap * sizeof(*p));

		if (p == NULL)
			return jsonw_fail(w, "out of memory");
		w->stack = p;
		w->stack_cap = cap;
	}
	w->stack[w->depth].type = type;
	w->stack[w->depth].count = 0;
	w->stack[w->depth].key_pending = false;
	w->depth++;
	return jsonw_put(w, type == 'o' ? "{" : "[", 1);
}

static bool jsonw_end(jsonw_t* w, char type)
{
	struct jsonw_frame* f;
	size_t              count;

	if (w->error != NULL)
		return false;
	if (w->depth == 0 || w->stack[w->depth - 1].type != type)
		return jsonw_fail(w, "container end does not match its start");
	f = &w->stack[w->depth - 1];
	if (f->key_pending)
		return jsonw_fail(w, "object key without a value");
	count = f->count;
	w->depth--;
	if (count > 0 && !jsonw_newline(w, w->depth))
		return false;
	return jsonw_put(w, type == 'o' ? "}" : "]", 1) && jsonw_end_value(w);
}

bool jsonw_begin_object(jsonw_t* w)
{
	return jsonw_begin(w, 'o');
}

bool jsonw_end_object(jsonw_t* w)
{
	return jsonw_end(w, 'o');
}

bool jsonw_begin_array(jsonw_t* w)
{
	return jsonw_begin(w, 'a');
}

bool jsonw_end_array(jsonw_t* w)
{
	return jsonw_end(w, 'a');
}

bool jsonw_key(jsonw_t* w, const char* utf8)
{
	struct jsonw_frame* f;

	if (w->error != NULL)
		return false;
	if (w->depth == 0 || w->stack[w->depth - 1].type != 'o')
		return jsonw_fail(w, "key outside an object");
	f = &w->stack[w->depth - 1];
	if (f->key_pending)
		return jsonw_fail(w, "two keys in a row");
	if (utf8 == NULL)
		return jsonw_fail(w, "NULL key");
	if (f->count > 0 && !jsonw_put(w, ",", 1))
		return false;
	if (!jsonw_newline(w, w->depth) || !jsonw_quoted(w, utf8) || !jsonw_put(w, ":", 1))
		return false;
	if (w->indent > 0 && !jsonw_put(w, " ", 1))
		return false;
	f->count++;
	f->key_pending = true;
	return true;
}

bool jsonw_string(jsonw_t* w, const char* utf8_or_null)
{
	if (utf8_or_null == NULL)
		return jsonw_null(w);
	return jsonw_begin_value(w) && jsonw_quoted(w, utf8_or_null) && jsonw_end_value(w);
}

bool jsonw_int(jsonw_t* w, int64_t value)
{
	char text[32];

	snprintf(text, sizeof(text), "%" PRId64, value);
	return jsonw_scalar(w, text);
}

bool jsonw_bool(jsonw_t* w, bool value)
{
	return jsonw_scalar(w, value ? "true" : "false");
}

bool jsonw_null(jsonw_t* w)
{
	return jsonw_scalar(w, "null");
}

bool jsonw_finish(jsonw_t* w)
{
	if (w->error != NULL)
		return false;
	if (w->depth != 0)
		return jsonw_fail(w, "unterminated container");
	if (!w->top_done)
		return jsonw_fail(w, "no value was written");
	if (w->fp != NULL && fflush(w->fp) != 0)
		return jsonw_fail(w, "write error");
	return true;
}
