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

/*
 * The output is strict RFC 8259 JSON: no comments, no trailing commas, no
 * NaN or Infinity, and no dialect or version option.  Input strings must be
 * valid UTF-8 (a string that is not is an error); U+2028 and U+2029 are always
 * escaped, because raw they are not valid inside a JavaScript string literal
 * before ES2019.
 *
 * Numbers: jsonw_int() writes the exact digits of any int64_t.  A JavaScript
 * consumer parses numbers as doubles, so values beyond +/-2^53 lose precision
 * there (valid JSON, but not I-JSON).
 *
 * Errors are sticky: after any call fails, every later call returns false and
 * jsonw_error() keeps describing the first failure.
 */

#ifndef jsonw_h_
#define jsonw_h_

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "gen_defs.h" // bool

#ifdef __cplusplus
extern "C" {
#endif

typedef struct jsonw jsonw_t;

/* indent: spaces per nesting level, 0 for compact output.  With indent > 0 each
 * array element and object member is on its own line, a key is followed by
 * ": ", empty containers are written as {} and [], and a newline follows the
 * top-level value.  The writer never closes the FILE.
 * Return NULL on failure (or NULL fp). */
jsonw_t* jsonw_open_file(FILE* fp, int indent);
jsonw_t* jsonw_open_memory(int indent);

bool jsonw_begin_object(jsonw_t*);
bool jsonw_end_object(jsonw_t*);
bool jsonw_begin_array(jsonw_t*);
bool jsonw_end_array(jsonw_t*);

/* Only valid directly inside an object, and followed by exactly one value */
bool jsonw_key(jsonw_t*, const char* utf8);

/* A NULL string is written as null */
bool jsonw_string(jsonw_t*, const char* utf8_or_null);
bool jsonw_int(jsonw_t*, int64_t);
bool jsonw_bool(jsonw_t*, bool);
bool jsonw_null(jsonw_t*);

/* NULL when no error has occurred */
const char* jsonw_error(const jsonw_t*);

/* Memory writers only: the NUL-terminated output so far (NULL for file writers) */
const char* jsonw_memory(const jsonw_t*, size_t* len);

/* True only if exactly one complete top-level value was written and no error
 * occurred (file writers are also flushed). */
bool jsonw_finish(jsonw_t*);

void jsonw_free(jsonw_t*);

#ifdef __cplusplus
}
#endif

#endif /* jsonw_h_ */
