/* Standalone unit tests for jsonw.c */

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

/* Build and run (from the repository root):
 *   cc -std=c11 -Wall -Wextra -I src/encode -I src/xpdev \
 *      -o jsonw_test src/encode/jsonw_test.c src/encode/utf8.c src/xpdev/unicode.c && ./jsonw_test
 * Do NOT also pass jsonw.c: it is included below as a translation unit. */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "jsonw.c"

static int checks;
static int failures;

static void check(bool cond, const char* what)
{
	checks++;
	if (!cond) {
		failures++;
		printf("FAIL: %s\n", what);
	}
}

static void check_output(jsonw_t* w, const char* want, const char* what)
{
	size_t      len = 0;
	const char* got = jsonw_memory(w, &len);

	checks++;
	if (got == NULL || len != strlen(want) || memcmp(got, want, len) != 0) {
		failures++;
		printf("FAIL: %s\n  want: %s\n  got:  %.*s\n", what, want, got == NULL ? 6 : (int)len, got == NULL ? "(null)" : got);
	}
}

static void test_empty_object(void)
{
	jsonw_t* w = jsonw_open_memory(0);

	check(w != NULL, "empty_object: open");
	check(jsonw_begin_object(w), "empty_object: begin");
	check(jsonw_end_object(w), "empty_object: end");
	check(jsonw_finish(w), "empty_object: finish");
	check_output(w, "{}", "empty_object: output");
	jsonw_free(w);
}

static void test_nested_compact(void)
{
	jsonw_t* w = jsonw_open_memory(0);

	jsonw_begin_object(w);
	jsonw_key(w, "a");
	jsonw_int(w, 1);
	jsonw_key(w, "b");
	jsonw_begin_array(w);
	jsonw_bool(w, true);
	jsonw_null(w);
	jsonw_string(w, "x");
	jsonw_end_array(w);
	jsonw_end_object(w);
	check(jsonw_finish(w), "nested_compact: finish");
	check_output(w, "{\"a\":1,\"b\":[true,null,\"x\"]}", "nested_compact: output");
	jsonw_free(w);
}

static void test_pretty(void)
{
	jsonw_t* w = jsonw_open_memory(2);

	jsonw_begin_object(w);
	jsonw_key(w, "a");
	jsonw_begin_array(w);
	jsonw_int(w, 1);
	jsonw_int(w, 2);
	jsonw_end_array(w);
	jsonw_end_object(w);
	check(jsonw_finish(w), "pretty: finish");
	check_output(w, "{\n  \"a\": [\n    1,\n    2\n  ]\n}\n", "pretty: output");
	jsonw_free(w);

	w = jsonw_open_memory(2);
	jsonw_begin_object(w);
	jsonw_key(w, "o");
	jsonw_begin_object(w);
	jsonw_end_object(w);
	jsonw_key(w, "a");
	jsonw_begin_array(w);
	jsonw_end_array(w);
	jsonw_end_object(w);
	check(jsonw_finish(w), "pretty_empty: finish");
	check_output(w, "{\n  \"o\": {},\n  \"a\": []\n}\n", "pretty_empty: empty containers stay on one line");
	jsonw_free(w);
}

static void test_escapes(void)
{
	jsonw_t* w = jsonw_open_memory(0);

	check(jsonw_string(w, "a\"b\\c\n\t\x01"), "escapes: string");
	check(jsonw_finish(w), "escapes: finish");
	check_output(w, "\"a\\\"b\\\\c\\n\\t\\u0001\"", "escapes: output");
	jsonw_free(w);
}

static void test_utf8_passthrough(void)
{
	jsonw_t* w = jsonw_open_memory(0);

	check(jsonw_string(w, "caf\xC3\xA9"), "utf8_passthrough: string");
	check_output(w, "\"caf\xC3\xA9\"", "utf8_passthrough: output");
	jsonw_free(w);
}

static void test_separators_escaped(void)
{
	jsonw_t* w = jsonw_open_memory(0);

	/* U+2028, U+2029 (escaped); U+00E9, U+2027 (passed through) */
	check(jsonw_string(w, "\xE2\x80\xA8\xE2\x80\xA9\xC3\xA9\xE2\x80\xA7"), "separators_escaped: string");
	check_output(w, "\"\\u2028\\u2029\xC3\xA9\xE2\x80\xA7\"", "separators_escaped: output");
	jsonw_free(w);
}

static void test_invalid_utf8(void)
{
	jsonw_t*    w = jsonw_open_memory(0);
	const char* first;
	char        saved[256];

	check(!jsonw_string(w, "\xFF"), "invalid_utf8: string rejected");
	first = jsonw_error(w);
	check(first != NULL, "invalid_utf8: error set");
	if (first != NULL) {
		snprintf(saved, sizeof(saved), "%s", first);
		check(!jsonw_int(w, 1), "invalid_utf8: later call fails");
		check(jsonw_error(w) != NULL && strcmp(jsonw_error(w), saved) == 0, "invalid_utf8: first error kept");
	}
	check(!jsonw_finish(w), "invalid_utf8: finish fails");
	jsonw_free(w);

	w = jsonw_open_memory(0);
	jsonw_begin_object(w);
	check(!jsonw_key(w, "k\xFF"), "invalid_utf8: key rejected");
	jsonw_free(w);
}

static void test_beyond_unicode_range(void)
{
	/* utf8_str_is_valid() accepts these; they are not valid UTF-8 (> U+10FFFF) */
	static const char* bad[] = {"\xF4\x90\x80\x80", "\xF5\x80\x80\x80", "\xF7\xBF\xBF\xBF", NULL};
	int                i;

	for (i = 0; bad[i] != NULL; i++) {
		jsonw_t* w = jsonw_open_memory(0);

		check(!jsonw_string(w, bad[i]), "beyond_unicode_range: string rejected");
		check(jsonw_error(w) != NULL, "beyond_unicode_range: error set");
		jsonw_free(w);
	}
	{
		jsonw_t* w = jsonw_open_memory(0);

		/* U+10FFFF, the last valid code point, is accepted */
		check(jsonw_string(w, "\xF4\x8F\xBF\xBF"), "beyond_unicode_range: U+10FFFF accepted");
		jsonw_free(w);
	}
}

static void test_null_string(void)
{
	jsonw_t* w = jsonw_open_memory(0);

	check(jsonw_string(w, NULL), "null_string: string");
	check_output(w, "null", "null_string: output");
	jsonw_free(w);
}

static void test_int64_limits(void)
{
	jsonw_t* w = jsonw_open_memory(0);

	jsonw_begin_array(w);
	jsonw_int(w, INT64_MIN);
	jsonw_int(w, INT64_MAX);
	jsonw_int(w, -2147483648LL);
	jsonw_end_array(w);
	check(jsonw_finish(w), "int64_limits: finish");
	check_output(w, "[-9223372036854775808,9223372036854775807,-2147483648]", "int64_limits: output");
	jsonw_free(w);
}

static void test_misuse(void)
{
	jsonw_t* w = jsonw_open_memory(0);

	jsonw_begin_object(w);
	check(!jsonw_int(w, 1), "misuse: value with no key in object");
	check(jsonw_error(w) != NULL, "misuse: error set");
	jsonw_free(w);

	w = jsonw_open_memory(0);
	jsonw_begin_object(w);
	check(!jsonw_end_array(w), "misuse: end_array on an object");
	jsonw_free(w);

	w = jsonw_open_memory(0);
	jsonw_begin_object(w);
	check(!jsonw_finish(w), "misuse: finish with an open container");
	jsonw_free(w);

	w = jsonw_open_memory(0);
	jsonw_int(w, 1);
	check(!jsonw_int(w, 2), "misuse: second top-level value");
	jsonw_free(w);
}

int main(void)
{
	test_empty_object();
	test_nested_compact();
	test_pretty();
	test_escapes();
	test_utf8_passthrough();
	test_separators_escaped();
	test_invalid_utf8();
	test_beyond_unicode_range();
	test_null_string();
	test_int64_limits();
	test_misuse();
	printf("checks run: %d, failures: %d\n", checks, failures);
	return failures != 0;
}
