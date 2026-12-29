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

#include <ctype.h>
#include <genwrap.h>
#include <stdlib.h>     /* realloc */
#include "wordwrap.h"
#include "utf8.h"
#include "sbbsdefs.h"

/*
 * Returns the length (in bytes) of the complete ANSI CSI sequence
 * (e.g. "ESC[0;36m") at the beginning of buf, or 0 if there isn't one.
 * Such sequences occupy no columns in the output.
 */
size_t ansi_csi_len(const char* buf)
{
	size_t len = 2;

	if (buf[0] != ESC || buf[1] != '[')
		return 0;
	while (buf[len] >= 0x20 && buf[len] <= 0x3f) // parameter and intermediate bytes
		len++;
	if (buf[len] < 0x40 || buf[len] > 0x7e) // final byte
		return 0;
	return len + 1;
}

/*
 * Returns true if the text contains no ANSI CSI sequences other than
 * SGR (color/attribute) sequences: text that only changes colors can be
 * word-wrapped, but text that moves the cursor (e.g. ANSI art) can't.
 */
bool ansi_is_wrappable(const char* text)
{
	const char* p = text;
	size_t      len;

	while ((p = strchr(p, ESC)) != NULL) {
		if (p[1] == '[') {
			len = ansi_csi_len(p);
			if (len == 0 || p[len - 1] != 'm')
				return false;
			p += len;
		}
		else
			p++;
	}
	return true;
}

struct prefix {
	size_t cols;
	char *bytes;
};

enum prefix_pos {
	PREFIX_START,
	PREFIX_FIRST,
	PREFIX_SECOND,
	PREFIX_THIRD,
	PREFIX_END,
	PREFIX_PAD,
	PREFIX_FINISHED
};

/*
 * Parses a prefix from the passed text, returns a struct containing
 * an allocated bytes pointer and the number of columns the prefix
 * takes up in the output.
 */
static struct prefix parse_prefix(const char *text)
{
	enum prefix_pos expect = PREFIX_START;
	const char *    pos = text;
	const char *    end = text;
	struct prefix   ret = {0, NULL};
	int             cols = 0;

	// Quote may begin the line or have a space before it.
	if (text[0] != ' ')
		expect = PREFIX_FIRST;
	for (; *pos && expect != PREFIX_FINISHED; pos++) {
		// Skip CTRL-A Codes
		while (*pos == '\x01') {
			pos++;
			if (*pos != 0) {
				pos++;
				continue;
			}
		}
		/*
		 * If end of line or message, or obviously outside of prefixes, exit loop.
		 * However, if we're in the "pad" section, don't abort since we have a
		 * legal prefix.
		 */
		if (expect != PREFIX_PAD) {
			if (*pos == 0 || *pos == '\n' || *pos == '\r' || *pos == '\t')
				break;
		}
		cols++;
		switch (expect) {
			// If there's no space before the quote mark, it's not a prefix.
			case PREFIX_START:
				if (*pos == ' ')
					expect = PREFIX_FIRST;
				else
					expect = PREFIX_FINISHED;
				break;
			// Next char should be alphanum or >
			case PREFIX_FIRST:
			case PREFIX_SECOND:
			case PREFIX_THIRD:
				if (*pos == ' ')
					expect = PREFIX_FINISHED;
				else
				if (*pos == '>')
					expect = PREFIX_PAD;
				else
					expect++;
				break;
			// Next char must be >
			case PREFIX_END:
				if (*pos == '>')
					expect = PREFIX_PAD;
				else
					expect = PREFIX_FINISHED;
				break;
			// Must be a space after the '>'
			case PREFIX_PAD:
				if (*pos == ' ' || *pos == '\r' || *pos == '\n' || *pos == '\t') {
					ret.cols = cols;
					if (*pos == ' ')
						end = pos + 1;
					else
						end = pos;
					if (*(pos + 1) == ' ')
						expect = PREFIX_START;
					else
						expect = PREFIX_FIRST;
				}
				else
					expect = PREFIX_FINISHED;
				break;
			default:
				expect = PREFIX_FINISHED;
				break;
		}
	}
	if (end > text) {
		ret.bytes = (char *)malloc((end - text) + 2);
		if (ret.bytes) {
			memcpy(ret.bytes, text, (end - text));
			if (ret.bytes[end - text - 1] != ' ') {
				ret.bytes[end - text] = ' ';
				ret.bytes[end - text + 1] = 0;
			}
			else
				ret.bytes[end - text] = 0;
		}
		else
			ret.cols = 0;
	}
	else {
		ret.bytes = (char *)malloc(1);
		if (ret.bytes)
			ret.bytes[0] = 0;
		else
			ret.cols = 0;
	}
	return ret;
}

int cmp_prefix(struct prefix *p1, struct prefix *p2)
{
	if (p1->cols != p2->cols)
		return p1->cols - p2->cols;
	return strcmp(p1->bytes ? p1->bytes : "", p2->bytes ? p2->bytes : "");
}

/*
 * Appends to a malloc()ed buffer, realloc()ing if needed.
 */
static void outbuf_append(char **outbuf, char **outp, char *append, int len, int *outlen)
{
	char *p;

	/* Terminate outbuf */
	**outp = 0;
	/* Check if there's room */
	if (*outp - *outbuf + len < *outlen) {
		memcpy(*outp, append, len);
		*outp += len;
		return;
	}
	/* Not enough room, double the size. */
	*outlen *= 2;
	if (*outp - *outbuf + len >= *outlen)
		*outlen = *outp - *outbuf + len + 1;
	p = realloc(*outbuf, *outlen);
	if (p == NULL) {
		/* Can't do it. */
		*outlen /= 2;
		return;
	}
	/* Set outp for new buffer */
	*outp = p + (*outp - *outbuf);
	*outbuf = p;
	memcpy(*outp, append, len);
	*outp += len;
	return;
}

/*
 * Holds the length of a "section"... either a word or whitespace.
 * Length is in bytes and "len" (the number of columns)
 */
struct section_len {
	size_t bytes;
	size_t len;
};

/*
 * Gets the length of a run of whitespace starting at the beginning
 * of buf, which occurs in column col.
 *
 * The column is needed for tab size calculations.
 */
static struct section_len get_ws_len(char *buf, int col)
{
	struct section_len ret = {0, 0};

	for (ret.bytes = 0; ; ret.bytes++) {
		if (!buf[ret.bytes])
			break;
		if (!IS_WHITESPACE(buf[ret.bytes]))
			break;
		if (buf[ret.bytes] == '\t') {
			ret.len++;
			while ((ret.len + col) % 8)
				ret.len++;
			ret.len--;
		}
		ret.len++;
	}

	return ret;
}

/*
 * Gets the length of a word, optionally limiting the max number
 * of columns to consume to maxlen.
 *
 * When maxlen < 0, returns the word length in cols and bytes.
 * When maxlen >= 0, returns the number of cols and bytes up to
 * maxlen cols (used to find the number of bytes to fill a specific
 * number of columns).
 */
struct atcode_measure {
	wordwrap_atcode_width_t width;
	void*                   cbdata;
};

static struct section_len get_word_len(char *buf, int maxlen, int mode, const struct atcode_measure* atcodes)
{
	struct section_len ret = {0, 0};

	int                len;
	size_t             csi_len;
	for (ret.bytes = 0; ; ret.bytes += len) {
		len = 1;
		if (!buf[ret.bytes])
			break;
		else if (IS_WHITESPACE(buf[ret.bytes]))
			break;
		else if (buf[ret.bytes] == DEL)
			continue;
		else if (buf[ret.bytes] == '\x01') {
			ret.bytes++;
			if (buf[ret.bytes] == '\\')
				break;
			if (buf[ret.bytes] == '<' && ret.len > 0)   /* cursor left */
				ret.len--;
			continue;
		}
		else if ((csi_len = ansi_csi_len(buf + ret.bytes)) > 0) {
			len = csi_len;
			continue;
		}
		else if ((mode & P_RENEGADE) && buf[ret.bytes] == '|' && IS_DIGIT(buf[ret.bytes + 1]) && IS_DIGIT(buf[ret.bytes + 2])) {
			ret.bytes += 2;
			continue;
		}
		else if (buf[ret.bytes] == '\b') {
			// This doesn't handle BS the same way... bit it's kinda BS anyway.
			ret.len--;
			continue;
		}
		else if (buf[ret.bytes] == '@' && atcodes != NULL) {
			size_t codelen = 0;
			int    width = atcodes->width(atcodes->cbdata, buf + ret.bytes, &codelen);
			if (width >= 0 && codelen > 0) { // An @-code: what it prints isn't split
				if (maxlen > 0 && ret.len > 0 && ret.len + width > (size_t)maxlen)
					break;
				len = codelen;
				ret.len += width;
				continue;
			}
		}
		if (maxlen > 0 && ret.len >= (size_t)maxlen)
			break;
		if ((mode & P_UTF8) && (buf[ret.bytes] & 0x80)) {
			len = utf8_getc(buf + ret.bytes, strlen(buf + ret.bytes), NULL);
			if (len < 1)
				len = 1;
		}
		ret.len++;
	}

	return ret;
}

/*
 * This structure holds a "paragraph" defined as everything from either
 * the beginning of the message, or the previous hard CR to the next
 * hard CR or end of message
 */
struct paragraph {
	struct prefix prefix;
	char *text;
	size_t alloc_size;
	size_t len;
};

/*
 * Free()s the allocations in an array of paragraphs.  If count is
 * provided, that many paragraphs are freed.  If count == -1, frees
 * up to the first paragraph with a NULL text member.
 */
static void free_paragraphs(struct paragraph *paragraph, int count)
{
	int i;

	if (paragraph == NULL)
		return;

	for (i = 0; count == -1 || i < count ; i++) {
		FREE_AND_NULL(paragraph[i].prefix.bytes);
		if (count == -1 && paragraph[i].text == NULL)
			break;
		FREE_AND_NULL(paragraph[i].text);
	}
}

/*
 * Appends bytes to a paragraph, realloc()ing space if needed.
 */
static bool paragraph_append(struct paragraph *paragraph, const char *bytes, size_t count)
{
	char *new_text;

	while (paragraph->len + count + 1 > paragraph->alloc_size) {
		new_text = realloc(paragraph->text, paragraph->alloc_size * 2);
		if (new_text == NULL)
			return false;
		paragraph->text = new_text;
		paragraph->alloc_size *= 2;
	}
	memcpy(paragraph->text + paragraph->len, bytes, count);
	paragraph->text[paragraph->len + count] = 0;
	paragraph->len += count;
	return true;
}

/*
 * Returns the number of bytes in the character at p: a whole UTF-8 sequence
 * when mode has P_UTF8, otherwise one byte (e.g. CP437).
 */
static size_t rule_char_len(const char *p, int mode)
{
	size_t len = 1;

	if ((mode & P_UTF8) && ((unsigned char)*p & 0xc0) == 0xc0) {
		while (len < 4 && ((unsigned char)p[len] & 0xc0) == 0x80)
			len++;
	}
	return len;
}

/*
 * Returns true if the line (from p up to end, a new-line or NUL) is a rule:
 * three or more of the same punctuation or line-drawing character (e.g.
 * "-----", "=====", "- - - -"), and nothing else visible. A rule is never
 * part of a paragraph, so the lines before and after one stay where they are.
 */
static bool is_rule_line(const char *p, const char *end, int mode)
{
	const char *rule_char = NULL;
	size_t      rule_char_bytes = 0;
	size_t      count = 0;
	size_t      len;

	while (p < end && *p != '\0' && *p != '\n') {
		if (*p == ' ' || *p == '\t' || *p == '\r') {
			p++;
			continue;
		}
		if (*p == '\x01' && p + 1 < end && p[1] != '\0') {    // Ctrl-A code
			p += 2;
			continue;
		}
		if ((mode & P_RENEGADE) && *p == '|' && IS_DIGIT(p[1]) && IS_DIGIT(p[2])) {
			p += 3;
			continue;
		}
		if (*p == ESC && (len = ansi_csi_len(p)) > 0) {
			p += len;
			continue;
		}
		len = rule_char_len(p, mode);
		if (rule_char == NULL) {
			if (!((unsigned char)*p >= 0x80 || IS_PUNCTUATION(*p)))
				return false;
			rule_char = p;
			rule_char_bytes = len;
		} else if (len != rule_char_bytes || memcmp(p, rule_char, len) != 0)
			return false;
		count++;
		p += len;
	}
	return count >= 3;
}

/*
 * Shortens a rule line (see is_rule_line()) in place to at most maxcols
 * columns. Ctrl-A and ANSI attribute codes after the cut are kept.
 */
static void truncate_rule(char *text, size_t maxcols, int mode)
{
	char * r = text;
	char * w = text;
	size_t cols = 0;
	size_t len;

	while (*r != '\0') {
		if (*r == '\x01' && r[1] != '\0')
			len = 2;
		else if ((mode & P_RENEGADE) && *r == '|' && IS_DIGIT(r[1]) && IS_DIGIT(r[2]))
			len = 3;
		else if (*r == ESC && (len = ansi_csi_len(r)) > 0)
			;
		else {  // A visible character: keep it only if it fits
			len = rule_char_len(r, mode);
			if (cols++ >= maxcols) {
				r += len;
				continue;
			}
		}
		memmove(w, r, len);
		w += len;
		r += len;
	}
	*w = '\0';
}

/*
 * This unwraps a message into infinite line length paragraphs.
 * Optionally, each with separate prefix.
 *
 * The returned malloc()ed array will have the text member of the last
 * paragraph set to NULL.
 */
static struct paragraph *word_unwrap(char *inbuf, int oldlen, bool handle_quotes, bool *has_crs, int mode)
{
	unsigned          inpos = 0;
	struct prefix     new_prefix;
	int               incol;
	int               paragraph = 0;
	struct paragraph *ret = NULL;
	struct paragraph *newret = NULL;
	bool              paragraph_done;
	int               next_word_len;
	size_t            new_prefix_len;
	size_t            alloc_len = (size_t)oldlen + 1;
	size_t            len;
	size_t            line_start;   // Offset of the current line in the paragraph text
	const char       *inbuf_end = inbuf + strlen(inbuf);

	if (alloc_len > 4096)
		alloc_len = 4096;
	if (has_crs)
		*has_crs = false;
	while (inbuf[inpos]) {
		incol = 0;
		/* Start of a new paragraph (ie: after a hard CR) */
		newret = realloc(ret, (paragraph + 1) * sizeof(struct paragraph));
		if (newret == NULL)
			goto fail_return;
		ret = newret;
		ret[paragraph].text = (char *)malloc(alloc_len);
		ret[paragraph].len = 0;
		ret[paragraph].prefix.bytes = NULL;
		if (ret[paragraph].text == NULL)
			goto fail_return;
		ret[paragraph].alloc_size = alloc_len;
		ret[paragraph].text[0] = 0;
		if (handle_quotes) {
			ret[paragraph].prefix = parse_prefix(inbuf + inpos);
			if (ret[paragraph].prefix.bytes)
				inpos += strlen(ret[paragraph].prefix.bytes);
			incol = ret[paragraph].prefix.cols;
		}
		else
			memset(&ret[paragraph].prefix, 0, sizeof(ret[paragraph].prefix));
		line_start = 0;
		paragraph_done = false;
		while (!paragraph_done) {
			switch (inbuf[inpos]) {
				case '\r':      // Strip CRs and add them in later.
					if (has_crs)
						*has_crs = true;
				// Fall-through to strip
				case '\b':      // Strip backspaces.
				case DEL:   // Strip delete chars.
					break;
				case '\x01':    // CTRL-A code.
					if (!paragraph_append(&ret[paragraph], inbuf + inpos, 2))
						goto fail_return;
					inpos++;
					break;
				case '\n':      // End of line... figure out if it's soft or hard...
					// First, check if we're at the end...
					if (inbuf[inpos + 1] == 0)
						break;
					// If the original line was overly long, it's hard.
					if (incol > oldlen) {
						paragraph_done = true;
						break;
					}
					// Now, if the prefix changes, it's hard.
					if (handle_quotes) {
						new_prefix = parse_prefix(&inbuf[inpos + 1]);
						if (new_prefix.bytes)
							new_prefix_len = strlen(new_prefix.bytes);
						else
							new_prefix_len = 0;
					}
					else {
						memset(&new_prefix, 0, sizeof(new_prefix));
						new_prefix_len = 0;
					}
					if (cmp_prefix(&new_prefix, &ret[paragraph].prefix) != 0) {
						paragraph_done = true;
						FREE_AND_NULL(new_prefix.bytes);
						break;
					}
					// If the next line start with whitespace, it's hard
					switch (inbuf[inpos + 1 + new_prefix_len]) {
						case 0:
						case ' ':
						case '\t':
						case '\r':
						case '\n':
							FREE_AND_NULL(new_prefix.bytes);
							paragraph_done = true;
							break;
					}
					if (paragraph_done) {
						FREE_AND_NULL(new_prefix.bytes);
						paragraph_done = true;
						break;
					}
					// If this paragraph was only whitespace, it's hard.
					if (strspn(ret[paragraph].text, " \t\r") == strlen(ret[paragraph].text)) {
						FREE_AND_NULL(new_prefix.bytes);
						paragraph_done = true;
						break;
					}

					// If this line or the next is a rule (e.g. "-----"), it's hard
					if (is_rule_line(ret[paragraph].text + line_start, ret[paragraph].text + ret[paragraph].len, mode)
					    || is_rule_line(inbuf + inpos + 1 + new_prefix_len, inbuf_end, mode)) {
						FREE_AND_NULL(new_prefix.bytes);
						paragraph_done = true;
						break;
					}

					// If the first word on the next line would have fit here, it's hard
					next_word_len = get_word_len(inbuf + inpos + 1 + new_prefix_len, -1, mode, NULL).len;
					if ((incol + next_word_len + 1 - 1) < oldlen) {
						FREE_AND_NULL(new_prefix.bytes);
						paragraph_done = true;
						break;
					}
					// Skip the new prefix...
					inpos += new_prefix_len;
					incol = new_prefix.cols;
					FREE_AND_NULL(new_prefix.bytes);
					if (!paragraph_append(&ret[paragraph], " ", 1))
						goto fail_return;
					line_start = ret[paragraph].len;
					break;
				case '\t':      // Tab... bah.
					if (!paragraph_append(&ret[paragraph], inbuf + inpos, 1))
						goto fail_return;
					incol++;
					while (incol % 8)
						incol++;
					break;
				case '|':       // Pipe color codes (e.g. from Renegade, WWIV, Mystic)
					if ((mode & P_RENEGADE) && IS_DIGIT(inbuf[inpos + 1]) && IS_DIGIT(inbuf[inpos + 2])) {
						if (!paragraph_append(&ret[paragraph], inbuf + inpos, 3))
							goto fail_return;
						inpos += 2;
						break;
					}
				// Fall-through
				case ESC:       // ANSI CSI sequences (e.g. color codes) occupy no columns
					if ((len = ansi_csi_len(inbuf + inpos)) > 0) {
						if (!paragraph_append(&ret[paragraph], inbuf + inpos, len))
							goto fail_return;
						inpos += len - 1;
						break;
					}
				// Fall-through
				default:
					if (!paragraph_append(&ret[paragraph], inbuf + inpos, 1))
						goto fail_return;
					incol++;
					break;
			}
			inpos++;
			if (inbuf[inpos] == 0)
				paragraph_done = true;
		}
		paragraph++;
	}

	newret = realloc(ret, (paragraph + 1) * sizeof(struct paragraph));
	if (newret == NULL)
		goto fail_return;
	ret = newret;
	memset(&ret[paragraph], 0, sizeof(ret[0]));

	return ret;

fail_return:
	free_paragraphs(ret, paragraph + 1);
	free(ret);
	return NULL;
}

/*
 * Wraps a set of infinite line length paragraphs to the specified length
 * optionally prepending the prefixes, and indenting each paragraph's
 * continuation lines by 'indent' columns (after any prefix).
 *
 * Returns a malloc()ed string.
 */
static char *wrap_paragraphs(struct paragraph *paragraph, size_t outlen, bool handle_quotes, bool has_crs, int mode
                             , size_t indent, const struct atcode_measure* atcodes)
{
	int                outcol;
	char *             outbuf = NULL;
	char *             outp = NULL;
	int                outbuf_size = outlen;
	char *             prefix_copy = NULL;
	size_t             prefix_cols;
	size_t             prefix_bytes = 0;
	char *             inp;
	struct section_len ws_len;
	struct section_len word_len;
	size_t             line_indent;

	outbuf = (char *)malloc(outbuf_size);
	if (outbuf == NULL)
		return NULL;
	outp = outbuf;
	while (paragraph->text) {
		if (handle_quotes) {
			if (paragraph->prefix.cols > (outlen / 2)) {
				// Massive prefix... chop it down...
				prefix_copy = paragraph->prefix.bytes + strlen(paragraph->prefix.bytes) - (outlen / 2);
				while (*prefix_copy != ' ')
					prefix_copy--;
				word_len = get_word_len(prefix_copy, -1, mode, NULL);
				prefix_cols = word_len.len;
				prefix_bytes = word_len.bytes;
			}
			else {
				prefix_copy = paragraph->prefix.bytes;
				prefix_cols = paragraph->prefix.cols;
				prefix_bytes = strlen(prefix_copy);
			}
		}
		else
			prefix_cols = 0;
		inp = paragraph->text;
		// A rule too wide for the new width is shortened, not split
		if (is_rule_line(inp, inp + strlen(inp), mode)) {
			truncate_rule(inp, outlen - prefix_cols, mode);
			paragraph->len = strlen(inp);
		}
		if (*inp == 0) {
			if (has_crs)
				outbuf_append(&outbuf, &outp, "\r\n", 2, &outbuf_size);
			else
				outbuf_append(&outbuf, &outp, "\n", 1, &outbuf_size);
		}
		line_indent = 0;
		while (*inp) {
			outcol = 0;
			// First, add the prefix...
			if (handle_quotes) {
				outbuf_append(&outbuf, &outp, prefix_copy, prefix_bytes, &outbuf_size);
				outcol = prefix_cols;
			}
			// ...then the indent (on a continuation line)
			for (size_t i = 0; i < line_indent; i++)
				outbuf_append(&outbuf, &outp, " ", 1, &outbuf_size);
			outcol += line_indent;
			// Now add words until the line is full...
			int line_start_col = outcol;
			while (1) {
				if (*inp == 0)
					break;
				ws_len = get_ws_len(inp, outcol);
				word_len = get_word_len(inp + ws_len.bytes, -1, mode, atcodes);
				// Do we need to chop a long word?
				if (word_len.len > (outlen - prefix_cols - line_indent))
					word_len = get_word_len(inp + ws_len.bytes, outlen - ws_len.bytes - outcol, mode, atcodes);
				// (an @-code too wide for any line is left on a line of its own)
				if (outcol + ws_len.len + word_len.len > outlen && !(atcodes != NULL && outcol == line_start_col)) {
					inp += ws_len.bytes;
					break;
				}
				outbuf_append(&outbuf, &outp, inp, ws_len.bytes, &outbuf_size);
				inp += ws_len.bytes;
				outcol += ws_len.len;
				outbuf_append(&outbuf, &outp, inp, word_len.bytes, &outbuf_size);
				inp += word_len.bytes;
				outcol += word_len.len;
			}
			// Codes that print nothing, after the last line break (e.g. "\r\n\1n"), end the text without one
			if (outcol == line_start_col && *inp == 0 && paragraph[1].text == NULL)
				break;
			if (has_crs)
				outbuf_append(&outbuf, &outp, "\r\n", 2, &outbuf_size);
			else
				outbuf_append(&outbuf, &outp, "\n", 1, &outbuf_size);
			/* A continuation line needs room for at least one character */
			line_indent = (prefix_cols + indent < outlen) ? indent : 0;
		}
		paragraph++;
	}
	outbuf_append(&outbuf, &outp, "", 1, &outbuf_size);
	return outbuf;
}

char* wordwrap(char* inbuf, int len, int oldlen, bool handle_quotes, int mode)
{
	return wordwrap_indent(inbuf, len, oldlen, handle_quotes, mode, /* indent: */ 0);
}

char* wordwrap_indent(char* inbuf, int len, int oldlen, bool handle_quotes, int mode, int indent)
{
	return wordwrap_atcodes(inbuf, len, oldlen, handle_quotes, mode, indent, /* atcode_width: */ NULL, /* cbdata: */ NULL);
}

char* wordwrap_atcodes(char* inbuf, int len, int oldlen, bool handle_quotes, int mode, int indent
                       , wordwrap_atcode_width_t atcode_width, void* cbdata)
{
	struct atcode_measure atcodes = { atcode_width, cbdata };
	char*             outbuf;
	struct paragraph *paragraphs;
	bool              has_crs;

	if (len < 1)    /* no room for even one character: every line would be empty */
		len = 79;
	if (oldlen < 1)
		oldlen = 79;
	paragraphs = word_unwrap(inbuf, oldlen, handle_quotes, &has_crs, mode);
	if (paragraphs == NULL)
		return NULL;
#if 0
	for (int i = 0; paragraphs[i].text; i++)
		fprintf(stderr, "PREFIX: '%s'\nTEXT: '%s'\n\n", paragraphs[i].prefix.bytes, paragraphs[i].text);
#endif

	if (indent < 0 || indent > len / 2)
		indent = 0;
	outbuf = wrap_paragraphs(paragraphs, len, handle_quotes, has_crs, mode, indent, atcode_width == NULL ? NULL : &atcodes);
	free_paragraphs(paragraphs, -1);
	free(paragraphs);
	return outbuf;
}
