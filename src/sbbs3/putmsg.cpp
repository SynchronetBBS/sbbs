/* Synchronet message/menu display routine */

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
#include "wordwrap.h"
#include "utf8.h"
#include "zmodem.h"
#include "petdefs.h"
#include <utility>

/****************************************************************************/
/* Outputs a NULL terminated string with @-code parsing,                    */
/* checking for message aborts, pauses, ANSI escape and ^A sequences.		*/
/* Changes local text attributes if necessary.                              */
/* Returns the last char of the buffer access.. 0 if not aborted.           */
/* If P_SAVEATR bit is set in mode, the attributes set by the message       */
/* will be the current attributes after the message is displayed, otherwise */
/* the attributes prior to displaying the message are always restored.      */
/* Stops parsing/displaying upon CTRL-Z (only in P_CPM_EOF mode).           */
/****************************************************************************/
char sbbs_t::putmsg(const char *buf, int mode, int org_cols, JSObject* obj)
{
	return putmsg(buf, mode, org_cols, obj, nullptr);
}

/****************************************************************************/
/* Displays 'text' as putmsg() does, in a box of style 'style' (a @BOX@	*/
/* style name, NULL for SINGLE) with 'padding' columns inside each side.	*/
/* 'alignment' (LEFT, CENTER or RIGHT; NULL for CENTER) places the box,	*/
/* 'text_alignment' (LEFT, CENTER, RIGHT or JUSTIFY; NULL for LEFT) aligns	*/
/* the text in it. The border is in the current attribute, the inside in	*/
/* that set by the Ctrl-A attribute codes at the start of 'text', if any.	*/
/* A 'full' box is as wide as there's room for, however short the text.	*/
/* Returns false if 'style' or an alignment isn't one (and displays		*/
/* nothing) or there isn't room for the box (and displays the text without	*/
/* one).																	*/
/****************************************************************************/
bool sbbs_t::putmsg_boxed(const char* text, const char* style, uint padding, int mode
                          , const char* alignment, const char* text_alignment, const putmsg_box_labels* labels, bool full)
{
	putmsg_box_request req = {};
	req.style = (style == nullptr || *style == '\0') ? 0 : box_style_index(style);
	if (req.style == -1)
		return false;
	req.align = (alignment == nullptr || *alignment == '\0') ? putmsg_layout::CENTER : box_alignment(alignment);
	if (req.align < 0 || req.align == putmsg_layout::JUSTIFY)
		return false;
	req.text_align = (text_alignment == nullptr || *text_alignment == '\0') ? putmsg_layout::LEFT : box_alignment(text_alignment);
	if (req.text_align < 0)
		return false;
	req.padding = MIN(padding, TERM_COLS_MAX);
	req.full = full;
	if (labels != nullptr)
		req.labels = *labels;
	putmsg(text, mode, 0, nullptr, &req);
	return req.opened;
}

char sbbs_t::putmsg(const char *buf, int mode, int org_cols, JSObject* obj, putmsg_box_request* req)
{
	uint             tmpatr;
	uint             org_line_delay = line_delay;
	uint             orgcon = console;
	bool             org_cond_taken = cond_taken;
	uint             sys_status_sav = sys_status;
	enum output_rate output_rate = term->cur_output_rate;
	wrap_indent_scope indent_scope(wrap_indent);
	text_displayed_scope displayed_scope(text_displayed, text_included);

	attr_sp = 0;  /* clear any saved attributes */
	tmpatr = curatr;  /* was lclatr(-1) */
	if (req == nullptr && !(mode & P_SAVEATR))  // a box's border is in the current attribute
		attr(LIGHTGRAY);
	if (mode & (P_NOPAUSE | P_NOSCROLL))
		sys_status |= SS_PAUSEOFF;
	if (mode & P_EARLYPAUSE)
		sys_status |= SS_EARLYPAUSE;

	ansiParser.reset();
	cond_taken = false;
	putmsg_layout org_layout = layout;
	putmsg_box    org_box = box;

	layout = {};
	box = {};
	putmsg_depth++;
	if (req != nullptr) {
		if (req->align != putmsg_layout::CENTER) {
			layout.block_set = true;
			layout.block_right = (req->align == putmsg_layout::RIGHT);
		}
		req->opened = box_start(buf, req->style, req->padding, "", "", mode, &req->labels, req->full);
		if (!req->opened)
			box_unboxed(req->labels, req->style, mode);
		layout.align = (putmsg_layout::alignment)req->text_align;
	}
	char ret = putmsgfrag(buf, mode, org_cols, obj);
	box_close_shown(mode);  // a box without its @BOX:OFF@ ends with the text, even in a hidden block
	putmsg_depth--;
	layout = org_layout;
	box = std::move(org_box);
	cond_taken = org_cond_taken;
	if (putmsg_depth == 0 && term->fade_in_ms)
		palette_settle();   // @FADEIN@: the whole display is drawn
	if (putmsg_depth == 0) {
		glint_capturing = false;    // an @GLINT@ (or @SPARKLE@) without its end
		sparkle_capturing = false;
	}
	hot_attr = 0;
	if (ansiParser.current_state() != ansiState_none)
		lprintf(LOG_DEBUG, "Incomplete ANSI stripped from end");
	memcpy(rainbow, cfg.rainbow, sizeof rainbow);
	if (!(mode & P_SAVEATR)) {
		console = orgcon;
		attr(tmpatr);
	}
	if (term->cur_output_rate != output_rate)
		term->set_output_rate(output_rate);

	if (mode & P_PETSCII)
		term_out(PETSCII_UPPERLOWER);

	attr_sp = 0;  /* clear any saved attributes */

	/* Restore original settings of Forced Pause On/Off and early pause */
	sys_status &= ~(SS_PAUSEOFF | SS_PAUSEON | SS_EARLYPAUSE);
	sys_status |= (sys_status_sav & (SS_PAUSEOFF | SS_PAUSEON | SS_EARLYPAUSE));

	line_delay = org_line_delay;

	return ret;
}

// Sets 'ends' to the two characters (in CP437) of 'str', which may be UTF-8
bool sbbs_t::box_label_ends(const char* str, char ends[3])
{
	char tmp[16];

	if (strlen(str) >= sizeof tmp)
		return false;
	if (!str_is_ascii(str) && utf8_str_is_valid(str))
		utf8_to_cp437_str(str, tmp, sizeof tmp, /* minval: */ 0x80, /* outlen: */ nullptr);
	else
		SAFECOPY(tmp, str);
	if (strlen(tmp) != 2 || (uchar)tmp[0] < ' ' || (uchar)tmp[1] < ' ')
		return false;
	strlcpy(ends, tmp, 3);
	return true;
}

// The length of the box head or foot code at 'p', or 0 if there isn't one there:
// @BOX:HEAD[:LEFT|CENTER|RIGHT[:ends]]@ or @BOX:FOOT..., 'ends' being the two characters to
// draw around the text (C escapes allowed, empty for none). The rest of the line is the text.
static size_t parse_box_label_code(const char* p, sbbs_t::putmsg_box_label* label, bool* foot)
{
	bool is_foot = strncmp(p, "@BOX:FOOT", 9) == 0;
	if (!is_foot && strncmp(p, "@BOX:HEAD", 9) != 0)
		return 0;
	sbbs_t::putmsg_box_label t(is_foot ? sbbs_t::putmsg_layout::RIGHT : sbbs_t::putmsg_layout::LEFT);

	const char* q = p + 9;
	if (*q == ':') {
		size_t len = strcspn(++q, ":@\r\n");
		if (len > 0) {
			t.align = sbbs_t::box_alignment(std::string(q, len).c_str());
			if (t.align < 0 || t.align == sbbs_t::putmsg_layout::JUSTIFY)
				return 0;
		}
		q += len;
		if (*q == ':') {
			char tmp[32];
			len = strcspn(++q, ":@\r\n");
			if (len >= sizeof tmp)
				return 0;
			snprintf(tmp, sizeof tmp, "%.*s", (int)len, q);
			c_unescape_str(tmp);
			if (*tmp == '\0')
				t.no_ends = true;
			else if (!sbbs_t::box_label_ends(tmp, t.ends))
				return 0;
			q += len;
		}
	}
	if (*q != '@')
		return 0;
	if (label != nullptr)
		*label = std::move(t);
	if (foot != nullptr)
		*foot = is_foot;
	return q + 1 - p;
}

// The length of the layout code (#1506) at 'p', or 0 if there isn't one there:
// @WIDTH:n@, @MARGIN:l[,r]@, @ALIGN:LEFT|CENTER|RIGHT|JUSTIFY@ or @BLOCK:LEFT|CENTER|RIGHT@.
// Applies it to 'layout', when not NULL.
static size_t parse_layout_code(const char* p, sbbs_t::putmsg_layout* layout)
{
	char* end;

	// Without a box to draw it in, a head or foot is just a line of text
	if (size_t len = parse_box_label_code(p, nullptr, nullptr))
		return len;
	if (strncmp(p, "@WIDTH:", 7) == 0 && IS_DIGIT(p[7])) {
		ulong n = strtoul(p + 7, &end, 10);
		if (*end != '@')
			return 0;
		if (layout != NULL)
			layout->width = (uint)MIN(n, TERM_COLS_MAX);
		return end + 1 - p;
	}
	if (strncmp(p, "@MARGIN:", 8) == 0 && IS_DIGIT(p[8])) {
		ulong left = strtoul(p + 8, &end, 10);
		ulong right = left;     // the right margin defaults to the left one
		if (*end == ',') {
			if (!IS_DIGIT(end[1]))
				return 0;
			right = strtoul(end + 1, &end, 10);
		}
		if (*end != '@')
			return 0;
		if (layout != NULL) {
			layout->margin_left = (uint)MIN(left, TERM_COLS_MAX);
			layout->margin_right = (uint)MIN(right, TERM_COLS_MAX);
		}
		return end + 1 - p;
	}
	static const struct {
		const char* code;
		bool block;
		sbbs_t::putmsg_layout::alignment align;
	} words[] = {
		{ "@ALIGN:LEFT@",    false, sbbs_t::putmsg_layout::LEFT },
		{ "@ALIGN:CENTER@",  false, sbbs_t::putmsg_layout::CENTER },
		{ "@ALIGN:RIGHT@",   false, sbbs_t::putmsg_layout::RIGHT },
		{ "@ALIGN:JUSTIFY@", false, sbbs_t::putmsg_layout::JUSTIFY },
		{ "@BLOCK:LEFT@",    true,  sbbs_t::putmsg_layout::LEFT },
		{ "@BLOCK:CENTER@",  true,  sbbs_t::putmsg_layout::CENTER },
		{ "@BLOCK:RIGHT@",   true,  sbbs_t::putmsg_layout::RIGHT },
	};
	for (size_t i = 0; i < sizeof words / sizeof words[0]; ++i) {
		size_t len = strlen(words[i].code);
		if (strncmp(p, words[i].code, len) != 0)
			continue;
		if (layout != NULL) {
			if (words[i].block) {
				if (layout->frame_cols == 0) {  // ignored in a box
					layout->block_center = (words[i].align == sbbs_t::putmsg_layout::CENTER);
					layout->block_right = (words[i].align == sbbs_t::putmsg_layout::RIGHT);
					layout->block_width = 0;    // a new block: measured from here
					layout->block_set = true;
				}
			} else
				layout->align = words[i].align;
		}
		return len;
	}
	return 0;
}

// The border characters of each @BOX:style@ (#1507), in CP437. A corner can be
// more than one character; a style without sides (or a top or bottom line) draws
// spaces there.
enum {
	BOX_PATTERN_NONE,
	BOX_PATTERN_ALTERNATE,  // the characters in turn by (row + column): a checkerboard or diagonal stripes
	BOX_PATTERN_SCATTER,    // a character chosen at random for each cell
};

struct box_style {
	const char* name;
	const char* top_left;
	char        top;
	const char* top_right;
	char        left;
	char        right;
	const char* bottom_left;
	char        bottom;
	const char* bottom_right;
	int         pattern;                    // pattern styles draw every border cell from 'chars'
	const char* chars;                      // the pattern's characters (the default, for a custom style)
	bool        custom;                     // the code may give its own characters: @BOX:style:chars@
	char        top_mid;                    // the middle third of the top line ('\0': same as 'top')
	char        bottom_mid;                 // the middle third of the bottom line ('\0': same as 'bottom')
	int         left_rows;                  // 'left' on only this many rows from the top (< 0: from the bottom; 0: every row)
	int         right_rows;                 // 'right' likewise
	char        side_alt;                   // both sides on every other row, starting with the second ('\0': none)
	int         side_ends;                  // both sides on only this many rows at each end (0: every row)
	const char* rule_pattern;               // the top and bottom lines: these characters in turn in from each corner (nullptr: none)
	const char* side_steps;                 // both sides: these characters in turn out from the middle row(s), the last one beyond (nullptr: none)
};

static const box_style box_styles[] = {
	{ "SINGLE",  "\xDA",         '\xC4', "\xBF",         '\xB3', '\xB3', "\xC0",         '\xC4', "\xD9", BOX_PATTERN_NONE,      nullptr, false },
	{ "DOUBLE",  "\xC9",         '\xCD', "\xBB",         '\xBA', '\xBA', "\xC8",         '\xCD', "\xBC", BOX_PATTERN_NONE,      nullptr, false },
	{ "VDOUBLE", "\xD6",         '\xC4', "\xB7",         '\xBA', '\xBA', "\xD3",         '\xC4', "\xBD", BOX_PATTERN_NONE,      nullptr, false },
	{ "HDOUBLE", "\xD5",         '\xCD', "\xB8",         '\xB3', '\xB3', "\xD4",         '\xCD', "\xBE", BOX_PATTERN_NONE,      nullptr, false },
	{ "SHADOW",  "\xDA",         '\xC4', "\xB7",         '\xB3', '\xBA', "\xD4",         '\xCD', "\xBC", BOX_PATTERN_NONE,      nullptr, false },
	{ "CROSSES", "\xC4\xC5\xC4", ' ',    "\xC4\xC5\xC4", ' ',    ' ',    "\xC4\xC5\xC4", ' ',    "\xC4\xC5\xC4", BOX_PATTERN_NONE,      nullptr, false },
	{ "CORNERS", "\xDA\xC4",     ' ',    "\xC4\xBF",     ' ',    ' ',    "\xC0\xC4",     ' ',    "\xC4\xD9", BOX_PATTERN_NONE,      nullptr, false },
	{ "ORNATE",  "\xC9\xC4",     ' ',    "\xC4\xBB",     '\xB3', '\xB3', "\xC8\xC4",     ' ',    "\xC4\xBC", BOX_PATTERN_NONE,      nullptr, false },
	{ "CAPS",    "\xC9",         '\xC4', "\xBB",         ' ',    ' ',    "\xC8",         '\xC4', "\xBC", BOX_PATTERN_NONE,      nullptr, false },
	{ "BLOCK",   "\xDC",         '\xDC', "\xDC",         '\xDB', '\xDB', "\xDF",         '\xDF', "\xDF", BOX_PATTERN_NONE,      nullptr, false },
	{ "CHESS",   "\xD5",         '\xC4', "\xB8",         '\xB3', '\xB3', "\xD4",         '\xCD', "\xBE", BOX_PATTERN_NONE,      nullptr, false, '\xCD' },
	{ "BATTERY", "\xD8",         '\xC4', "\xD8",         '\xBA', '\xBA', "\xC8",         '\xCD', "\xBC", BOX_PATTERN_NONE,      nullptr, false, '\xCD', '\0', 0, 0, '\xB3' },
	// Two opposite corners, with arms along the edges and one row down the sides
	{ "KITTY",   "\xDA\xC4\xC4\xC4", ' ', "",           '\xB3', '\xB3', "",             ' ',    "\xC4\xC4\xC4\xD9", BOX_PATTERN_NONE, nullptr, false, '\0', '\0', 1, -1 },
	{ "KATTY",   "",             ' ',    "\xC4\xC4\xC4\xBF", '\xB3', '\xB3', "\xC0\xC4\xC4\xC4", ' ',    "",   BOX_PATTERN_NONE,      nullptr, false, '\0', '\0', -1, 1 },
	// Half blocks with blank corners: rounded
	{ "ROUND",   " ",            '\xDC', " ",            '\xDE', '\xDD', " ",            '\xDF', " ",    BOX_PATTERN_NONE,      nullptr, false },
	// Dense shade (bright on a dark background) on the top and left, sparse on the bottom and right: raised
	{ "BEVEL",   "\xB2",         '\xB2', "\xB1",         '\xB2', '\xB0', "\xB1",         '\xB0', "\xB0", BOX_PATTERN_NONE,      nullptr, false },
	// BEVEL's shades the other way around: sunken
	{ "SUNKEN",  "\xB0",         '\xB0', "\xB1",         '\xB0', '\xB2', "\xB1",         '\xB2', "\xB2", BOX_PATTERN_NONE,      nullptr, false },
	{ "FILM",    "\xDA",         '\xC2', "\xBF",         '\xB3', '\xB3', "\xC0",         '\xC1', "\xD9", BOX_PATTERN_NONE,      nullptr, false },
	{ "LADDER",  "\xDA",         '\xC4', "\xBF",         '\xC3', '\xB4', "\xC0",         '\xC4', "\xD9", BOX_PATTERN_NONE,      nullptr, false },
	{ "BRACKET", "\xDA",         ' ',    "\xBF",         '\xB3', '\xB3', "\xC0",         ' ',    "\xD9", BOX_PATTERN_NONE,      nullptr, false },
	// a picture frame: the sides only by the corners
	{ "FRAME",   "\xC9\xCD\xC4\xC4", ' ', "\xC4\xC4\xCD\xBB", '\xB3', '\xB3', "\xC8\xCD\xC4\xC4", ' ', "\xC4\xC4\xCD\xBC", BOX_PATTERN_NONE, nullptr, false, '\0', '\0', 0, 0, '\0', 1 },
	// a Tesla coil: a pattern in from the corners of the top and bottom, the sides thickest at the middle
	{ "TESLA",   "\xC9",         ' ',    "\xBB",         '\xB3', '\xB3', "\xC8",         ' ',    "\xBC", BOX_PATTERN_NONE, nullptr, false, '\0', '\0', 0, 0, '\0', 0, "\xC4=\xF0=", "\xB2\xBA\xB3" },
	{ "CHECKER", " ", ' ', " ", ' ', ' ', " ", ' ', " ", BOX_PATTERN_ALTERNATE, "\xDB\xB0", false },
	{ "SHADE",   " ", ' ', " ", ' ', ' ', " ", ' ', " ", BOX_PATTERN_ALTERNATE, "\xB2\xB0", false },
	{ "NOISE",   " ", ' ', " ", ' ', ' ', " ", ' ', " ", BOX_PATTERN_SCATTER,   "\xB0\xB1\xB2", false },
	// Upper and lower half blocks and a light shade in turn: brick and mortar in two colors (e.g. dark gray on red)
	{ "BRICK",   " ", ' ', " ", ' ', ' ', " ", ' ', " ", BOX_PATTERN_ALTERNATE, "\xDF\xDC\xB0", false },
	// BRICK's characters scattered
	{ "RUBBLE",  " ", ' ', " ", ' ', ' ', " ", ' ', " ", BOX_PATTERN_SCATTER,   "\xDF\xDC\xB0", false },
	{ "NONE",    " ",            ' ',    " ",            ' ',    ' ',    " ",            ' ',    " ", BOX_PATTERN_NONE,      nullptr, false },
	// After NONE: not chosen by @BOX:RANDOM@ (which picks from the styles before NONE)
	{ "ALTERNATE", " ", ' ', " ", ' ', ' ', " ", ' ', " ", BOX_PATTERN_ALTERNATE, "\xDB\xB0", true },
	{ "SCATTER",   " ", ' ', " ", ' ', ' ', " ", ' ', " ", BOX_PATTERN_SCATTER,   "\xB0\xB1\xB2", true },
};

// The number of styles @BOX:RANDOM@ chooses from: those before NONE
static int box_random_styles(void)
{
	int i = 0;
	while (strcmp(box_styles[i].name, "NONE") != 0)
		++i;
	return i;
}

#define BOX_STYLE_RANDOM -2 // @BOX:RANDOM@: any style before NONE, chosen when the box opens

// The alignment named by 'word' (as in @ALIGN:word@), or -2 if it isn't one
int sbbs_t::box_alignment(const char* word)
{
	static const char* const words[] = { "LEFT", "CENTER", "RIGHT", "JUSTIFY" };   // putmsg_layout::alignment order

	for (size_t i = 0; i < sizeof words / sizeof words[0]; ++i) {
		if (strcmp(word, words[i]) == 0)
			return (int)i;
	}
	return -2;
}

// The box style named by the first 'len' characters of 'name' (case-sensitive, as
// in @BOX:style@): its index, BOX_STYLE_RANDOM, or -1 if there's no such style
int sbbs_t::box_style_index(const char* name, size_t len)
{
	if (len == SIZE_MAX)
		len = strlen(name);
	if (len == 6 && strncmp(name, "RANDOM", 6) == 0)
		return BOX_STYLE_RANDOM;
	for (size_t i = 0; i < sizeof box_styles / sizeof box_styles[0]; ++i) {
		if (strlen(box_styles[i].name) == len && strncmp(name, box_styles[i].name, len) == 0)
			return (int)i;
	}
	return -1;
}

// The name of a style that @BOX:RANDOM@ chooses from, or nullptr if there's no such index
const char* sbbs_t::box_style_name(int index)
{
	return (index >= 0 && index < box_random_styles()) ? box_styles[index].name : nullptr;
}

// The length of the box code (#1507) at 'p', or 0 if there isn't one there:
// @BOX@, @BOX:style@, @BOX:style:padding@, @BOX::padding@ or @BOX:OFF@; a custom pattern
// style may give its characters (C escapes allowed, empty for the default) before the padding:
// @BOX:ALTERNATE:\xDB\xB0:2@. Sets 'chars' to them ("" if none given). Any but OFF may start
// with FULL (@BOX:FULL@, @BOX:FULL:style@, etc.): as wide as there's room for.
static size_t parse_box_code(const char* p, int* style, uint* padding, bool* off, char* chars = nullptr, size_t chars_size = 0
                             , char* inside = nullptr, size_t inside_size = 0, bool* full = nullptr)
{
	char  pattern[BOX_PATTERN_MAX + 1] = "";
	char  inside_codes[BOX_INSIDE_MAX + 1] = "";
	int   s = 0;
	ulong pad = 1;
	bool  is_off = false;
	bool  is_full = false;

	if (strncmp(p, "@BOX", 4) != 0)
		return 0;
	const char* q = p + 4;
	if (strncmp(q, ":FULL", 5) == 0 && (q[5] == ':' || q[5] == '@')) {
		is_full = true;
		q += 5;
	}
	if (*q == ':') {
		q++;
		if (!is_full && strncmp(q, "OFF@", 4) == 0) {
			is_off = true;
			q += 3;
		} else {
			if (*q != ':') {
				size_t len = strcspn(q, ":@");
				s = sbbs_t::box_style_index(q, len);
				if (s == -1)
					return 0;
				q += len;
				if (s >= 0 && box_styles[s].custom && *q == ':') {  // the pattern's characters
					size_t len = strcspn(q + 1, ":@\r\n");
					char   tmp[64];
					if (len >= sizeof tmp)
						return 0;
					snprintf(tmp, sizeof tmp, "%.*s", (int)len, q + 1);
					c_unescape_str(tmp);
					if (strlen(tmp) > BOX_PATTERN_MAX)
						return 0;
					for (const char* c = tmp; *c != '\0'; ++c) {
						if ((uchar)*c < ' ' || *c == '\x7f')  // each must print in one column
							return 0;
					}
					SAFECOPY(pattern, tmp);
					q += 1 + len;
				}
			}
			if (*q == ':') {
				if (q[1] == ':')    // no padding given, but an inside attribute follows
					q++;
				else {
					char* end;
					if (!IS_DIGIT(q[1]))
						return 0;
					pad = strtoul(q + 1, &end, 10);
					q = end;
				}
			}
			if (*q == ':') {    // the inside attribute, as Ctrl-A attribute codes: @BOX::1:N@
				size_t len = strcspn(q + 1, ":@\r\n");
				if (len < 1 || len > BOX_INSIDE_MAX)
					return 0;
				for (size_t i = 1; i <= len; ++i) {
					if (q[i] == '\0' || strchr("KRGYBMCWHIEFN01234567", TO_UPPERCASE(q[i])) == NULL)
						return 0;
				}
				snprintf(inside_codes, sizeof inside_codes, "%.*s", (int)len, q + 1);
				q += 1 + len;
			}
		}
	}
	if (*q != '@')
		return 0;
	if (style != NULL)
		*style = s;
	if (padding != NULL)
		*padding = (uint)MIN(pad, TERM_COLS_MAX);
	if (off != NULL)
		*off = is_off;
	if (full != NULL)
		*full = is_full;
	if (chars != NULL && chars_size > 0)
		strlcpy(chars, pattern, chars_size);
	if (inside != NULL && inside_size > 0)
		strlcpy(inside, inside_codes, inside_size);
	return q + 1 - p;
}

// Whether a side limited to 'rows' rows, or to 'ends' rows at each end (see
// box_style), is drawn on text row 'row' of 'lines'
static bool box_side_drawn(int rows, int ends, uint row, uint lines)
{
	if (ends > 0 && row > (uint)ends && row + (uint)ends <= lines)
		return false;
	if (rows > 0)
		return row <= (uint)rows;
	if (rows < 0)
		return row + (uint)-rows > lines;
	return true;
}

// The character of a side on 'row' (1 to 'lines') from 'steps', by the row's distance
// from the middle row (or the middle two rows): the last one for the rows beyond.
// The steps between the first and the last appear only with room for the last outside
// them: in a shorter box, the middle row(s) get the first and the other rows the last.
static char box_side_step(const char* steps, uint row, uint lines)
{
	size_t n = strlen(steps);
	size_t d = (size_t)abs((int)(2 * row) - (int)(lines + 1)) / 2;
	if (d > 0 && lines <= 2 * (n - 1))
		return steps[n - 1];
	return steps[d < n ? d : n - 1];
}

// A border line of the box from 'left' to 'right', 'width' columns, in 'atr',
// with 'mid' (if not '\0') in the middle third of the line between them, or
// 'pattern' (if not nullptr) in turn in from each end, meeting in the middle.
// A 'label' (if not empty) goes its margin in from its end of the line.
static void box_rule(sbbs_t* sbbs, const char* left, char fill, char mid, const char* pattern, const char* right, uint width, uint atr
                     , const sbbs_t::putmsg_box_label& label, int mode)
{
	size_t ends = strlen(left) + strlen(right);
	size_t run = width > ends ? width - ends : 0;
	sbbs->attr(atr);
	for (const char* p = left; *p != '\0'; ++p)
		sbbs->box_border_char(*p);
	size_t plen = pattern == nullptr ? 0 : strlen(pattern);
	size_t label_cols = label.width == 0 ? 0 : label.width + 2 + strlen(label.ends);
	size_t label_pos = label.margin;
	if (label_cols > 0 && label.align == sbbs_t::putmsg_layout::CENTER) {
		// of the whole line: the two corners may not be as wide as each other
		size_t pos = (width - label_cols) / 2;
		label_pos = pos > strlen(left) ? MIN(pos - strlen(left), run - label_cols) : 0;
	} else if (label_cols > 0 && label.align == sbbs_t::putmsg_layout::RIGHT)
		label_pos = run - label_cols - label.margin;
	for (size_t i = 0; i < run; ++i) {
		if (label_cols > 0 && i == label_pos) {
			if (label.ends[0] != '\0')
				sbbs->outchar(label.ends[0]);
			sbbs->outchar(' ');
			sbbs->putmsgfrag(label.text.c_str(), mode);
			sbbs->attr(atr);
			sbbs->outchar(' ');
			if (label.ends[0] != '\0')
				sbbs->outchar(label.ends[1]);
			i += label_cols - 1;
			continue;
		}
		if (plen > 0)
			sbbs->box_border_char(pattern[MIN(i, run - 1 - i) % plen]);
		else
			sbbs->box_border_char((mid != '\0' && i >= run / 3 && i < run - run / 3) ? mid : fill);
	}
	for (const char* p = right; *p != '\0'; ++p)
		sbbs->box_border_char(*p);
}

// The printed width of the lightbar @-code at 'at', of '*bytes' bytes, or -1 (and *bytes
// is unchanged) if it isn't one: @BAR:cmd@, @BAR@, @BARATTR[:attr[:key-attr]]@ and @BARDEFAULT:cmd@
// print nothing, @HINTHERE[|modifiers]@ its field (if a width is given) and @[text]cmd@
// its text. putmsgfrag() and show_atcode() print them.
static int lightbar_code_width(sbbs_t* sbbs, const char* at, size_t* bytes)
{
	const char* end = strchr(at + 1, '@');
	if (end == NULL || strcspn(at, "\r\n") < (size_t)(end - at))
		return -1;
	std::string code(at + 1, end - (at + 1));
	size_t      len = code.size() + 2;
	if (code == "BAR" || code == "BARATTR"
	    || (code.compare(0, 4, "BAR:") == 0 && code.size() > 4)
	    || code.compare(0, 8, "BARATTR:") == 0
	    || code.compare(0, 11, "BARDEFAULT:") == 0) {
		*bytes = len;
		return 0;
	}
	if (code.find_first_of(" \t") != std::string::npos)
		return -1;
	if (code == "HINTHERE") {
		*bytes = len;
		return 0;
	}
	if (code.compare(0, 9, "HINTHERE|") == 0) {
		char          tmp[256];
		atcode_format fmt;
		SAFECOPY(tmp, code.c_str());
		fmt.parse(tmp);
		*bytes = len;
		return (fmt.width_specified && fmt.disp_len > 0) ? fmt.disp_len : 0;
	}
	if (code[0] == '[') {
		size_t close = code.find(']');
		if (close != std::string::npos && close > 1 && close + 1 < code.size()) {
			*bytes = len;
			return (int)sbbs->term->bstrlen(code.substr(1, close - 1).c_str());
		}
	}
	return -1;
}

// The length of the @HINT:cmd@ code at 'p' with its text and line break, none
// of which are displayed there (see putmsgfrag()), or 0 if it isn't one
static size_t hint_line_len(const char* p)
{
	if (strncmp(p, "@HINT:", 6) != 0)
		return 0;
	const char* end = strchr(p + 6, '@');
	if (end == NULL || strcspn(p, "\r\n") < (size_t)(end - p))
		return 0;
	size_t len = strcspn(p, "\r\n");
	if (p[len] == '\r')
		len++;
	if (p[len] == '\n')
		len++;
	return len;
}

// The printed width of the @-code at 'at' (setting *bytes to its length), or
// -1 if it isn't one: for wordwrap_atcodes() and widest_line()
static int atcode_width(void* cbdata, const char* at, size_t* bytes)
{
	sbbs_t* sbbs = (sbbs_t*)cbdata;
	char    code[32];
	size_t  len = parse_layout_code(at, NULL);
	if (len == 0)
		len = parse_box_code(at, NULL, NULL, NULL);
	if (len > 0) {  // prints nothing
		*bytes = len;
		return 0;
	}
	int bar_width = lightbar_code_width(sbbs, at, bytes);
	if (bar_width >= 0)
		return bar_width;
	SAFECOPY(code, at + 1);
	char* end = strchr(code, '@');
	if (end == NULL || end == code)
		return -1;
	*end = '\0';
	for (const char* p = code; *p != '\0'; ++p) {
		if ((uchar)*p <= ' ')
			return -1;
	}
	char        tmp[256];
	int         pmode = 0;
	const char* p = sbbs->formatted_atcode(code, tmp, sizeof tmp, &pmode, /* measure: */ true);
	if (p == NULL)
		return -1;
	*bytes = strlen(code) + 2;
	return (int)sbbs->term->bstrlen(p, pmode);
}

// Fits a box's head or foot (its first line, with no control characters or Ctrl-A codes
// but the attribute ones) in a border line of 'line' characters between 'corners' columns
// of corners, cutting it to fit a box of 'max_box' columns: with a space on each side, its
// end characters (if any) and the line beyond them: its margin, and a column at the other
// end (none if it has no margin).
// Returns the columns the box needs for it, or 0 if there's no text.
uint sbbs_t::box_label_fit(putmsg_box_label* label, int mode, char line, uint corners, uint max_box)
{
	std::string text;
	std::string org = label->text;

	label->width = 0;
	if (org.empty())
		return 0;
	if (*label->ends == '\0' && !label->no_ends) {
		if (line == '\xC4' || line == '\xC2' || line == '\xC1')
			strlcpy(label->ends, "\xB4\xC3", sizeof label->ends);
		else if (line == '\xCD')
			strlcpy(label->ends, "\xB5\xC6", sizeof label->ends);
	}
	label->margin = MIN(label->margin, max_box / 4);
	uint others = corners + (uint)strlen(label->ends) + 2 + label->margin + MIN(label->margin, 1);
	uint max_width = max_box > others ? max_box - others : 0;
	const char* start = auto_utf8(org.c_str(), mode);
	const char* end = start + strcspn(start, "\r\n");
	for (const char* p = start; p < end;) {
		size_t len = 1;
		int    cols = 1;
		if (*p == CTRL_A) {
			if (p + 1 >= end)
				break;
			if (strchr("KRGYBMCWHIEFN01234567", TO_UPPERCASE(p[1])) != NULL)
				text.append(p, 2);
			p += 2;
			continue;
		}
		if ((uchar)*p < ' ') {
			p++;
			continue;
		}
		if (*p == '@' && !(mode & P_NOATCODES)) {
			cols = atcode_width(this, p, &len);
			if (cols < 0)
				len = cols = 1;
		} else if ((mode & P_UTF8) && (*p & 0x80)) {
			enum unicode_codepoint codepoint = UNICODE_UNDEFINED;
			int                    n = utf8_getc(p, end - p, &codepoint);
			if (n > 0) {
				len = n;
				cols = (int)unicode_width(codepoint, unicode_zerowidth);
			}
		}
		if (label->width + cols > max_width)
			break;
		text.append(p, len);
		label->width += cols;
		p += len;
	}
	label->text = std::move(text);
	return label->width > 0 ? label->width + others : 0;
}

// Without a box: its head in a bar before the text, its foot to be in one after it
void sbbs_t::box_unboxed(const putmsg_box_labels& labels, int style, int mode)
{
	mode &= ~(P_WORDWRAP | P_CENTER | P_INDENT);
	const box_style& bs = box_styles[style < 0 ? 0 : style];
	bool             none = strcmp(bs.name, "NONE") == 0;
	uint             cols = term->print_cols(mode);
	uint             area;
	layout_width(cols, &box.left, &area);
	box.width = MIN(area, cols - 1 > box.left ? cols - 1 - box.left : 0);
	box.style = 0;  // not a pattern style: each bar is of the one character
	box.attr = curatr;
	box_label_bar(labels.head, (bs.top == ' ' && !none) ? '\xC4' : bs.top, mode);
	box.foot = labels.foot;
	box.foot_mode = mode;
	box.bar = (bs.bottom == ' ' && !none) ? '\xC4' : bs.bottom;
}

// Without a box: its head or foot in a bar of 'line' characters, as wide as there's room
// for, to separate it from the text. One too long for that is just a line of text.
void sbbs_t::box_label_bar(putmsg_box_label label, char line, int mode)
{
	if (label.text.empty() || (!(mode & P_NOABORT) && msgabort()))
		return;
	uint             atr = curatr;
	putmsg_layout    org_layout = layout;
	std::string      text = label.text;
	putmsg_box_label whole = label;
	if (term->column != 0)
		term->newline();
	box_label_fit(&whole, mode, line, /* corners: */ 0, /* max_box: */ TERM_COLS_MAX * 2);
	box_label_fit(&label, mode, line, /* corners: */ 0, box.width);
	if (label.width > 0 && label.width == whole.width) {    // not cut to fit
		layout = {};
		term->cursor_right(box.left);
		box_rule(this, "", line, '\0', nullptr, "", box.width, box.attr, label, mode);
		layout = org_layout;
	} else
		putmsgfrag(text.c_str(), mode);
	attr(atr);
	term->newline();
}

// Ctrl-A codes that start a new line: CR, CLS, home, and the conditional new-line
// and blank-line (which follow printed text)
static bool ctrl_a_line_break(char code)
{
	return strchr("[L'/?", TO_UPPERCASE(code)) != NULL;
}

// The length of the line at 'p': up to its line break, Ctrl-A ones included
static size_t line_length(const char* p)
{
	const char* s = p;

	while (*s != '\0' && *s != '\r' && *s != '\n') {
		if (*s == CTRL_A && s[1] != '\0') {
			if (ctrl_a_line_break(s[1]))
				break;
			s += 2;
		} else
			s++;
	}
	return s - p;
}

// The width of the text column on a 'cols'-wide screen, for the current layout:
// the columns between the margins (the area, also returned in 'area'), at most
// @WIDTH:n@ of them, and never the last column of the screen (where the terminal
// would wrap). The left margin is returned in 'left'. Margins that would leave
// fewer than 20 columns of text shrink. In a box, the inner column takes the
// place of the screen, and its margins shrink only to leave a column of text
// (the box is sized to fit its text).
uint sbbs_t::layout_width(uint cols, uint* left, uint* area)
{
	const uint min_width = layout.frame_cols ? 1 : 20;
	const uint screen = layout.frame_cols ? layout.frame_cols : cols;
	uint       l = layout.margin_left;
	uint       r = layout.margin_right;

	while (l + r > 0 && screen < l + r + min_width) {
		if (l >= r)
			l--;
		else
			r--;
	}
	uint avail = (screen > l + r) ? screen - l - r : 1;
	uint width = avail;
	if (layout.frame_cols == 0 && l + width > cols - 1)
		width = (cols - 1 > l) ? cols - 1 - l : 1;
	if (layout.width > 0 && width > layout.width)
		width = layout.width;
	if (left != nullptr)
		*left = l;
	if (area != nullptr)
		*area = avail;
	return width;
}

// The number of gaps between words in 'line' (one line, without its line break),
// for ALIGN:JUSTIFY: an @-code counts as (part of) a word, and Ctrl-A codes, ANSI
// sequences and layout codes as nothing
static uint word_gaps(sbbs_t* sbbs, const char* line, int mode)
{
	uint gaps = 0;
	bool in_word = false;
	bool gap = false;

	for (const char* p = line; *p != '\0';) {
		size_t len = 1;
		size_t n;
		if (*p == CTRL_A) {
			if (p[1] == '\0')
				break;
			len = 2;
		} else if (*p == ESC && (n = ansi_csi_len(p)) > 0)
			len = n;
		else if (*p == '@' && !(mode & P_NOATCODES) && (n = parse_layout_code(p, NULL)) > 0)
			len = n;
		else if (*p == ' ') {
			if (in_word)
				gap = true;
			in_word = false;
		} else {
			if (*p == '@' && !(mode & P_NOATCODES) && atcode_width(sbbs, p, &n) >= 0 && n > 0)
				len = n;
			if (gap)
				gaps++;
			gap = false;
			in_word = true;
		}
		p += len;
	}
	return gaps;
}

// 'str' word-wrapped for @WORDWRAP@ (or P_WORDWRAP) to the width of the current
// layout, in a new buffer to free(), or NULL on failure
char* sbbs_t::wrap_text(char* str, int mode, unsigned org_cols)
{
	uint  cols = term->print_cols(mode);
	int   org_len;
	char* wrapped;

	if (org_cols >= TERM_COLS_MIN)
		org_len = org_cols - 1;
	else if (cols > TERM_COLS_DEFAULT)
		org_len = INT_MAX;  // Unknown original width: on a wide terminal, split long lines but don't join any
	else
		org_len = TERM_COLS_DEFAULT - 1;
	if ((wrapped = ::wordwrap_atcodes(str, layout_width(cols), org_len, /* handle_quotes: */ TRUE, mode, /* indent: */ 0
	                                  , (mode & P_NOATCODES) ? NULL : atcode_width, this)) == NULL)
		errormsg(WHERE, ERR_ALLOC, "wordwrap buffer", 0);
	else
		truncsp_lines(wrapped);
	return wrapped;
}

// Applies the layout codes in 'str' to 'layout', as displaying it would
void sbbs_t::apply_layout_codes(const char* str, putmsg_layout* layout)
{
	for (const char* p = strchr(str, '@'); p != NULL; p = strchr(p + 1, '@')) {
		size_t len = parse_layout_code(p, layout);
		if (len > 0)
			p += len - 1;
	}
}

// The printed width of the widest line of 'str', for P_CENTER: Ctrl-A codes
// and ANSI sequences print nothing, and an @-code counts as what it prints
size_t sbbs_t::widest_line(const char* str, int mode)
{
	size_t      widest = 0;
	size_t      width = 0;
	const char* end = str + strlen(str);

	for (const char* p = str; p < end;) {
		size_t len = 1;
		size_t csi_len;
		size_t hint_len;
		int    w;
		if (*p == '\n') {
			if (width > widest)
				widest = width;
			width = 0;
		} else if (*p == '\r')
			;
		else if (*p == CTRL_A) {
			if (p[1] == '\0' || p[1] == 'Z')
				break;
			if (p[1] == '<' && width > 0)  // non-destructive backspace
				width--;
			else if (ctrl_a_line_break(p[1])) {
				if (width > widest)
					widest = width;
				width = 0;
			}
			len = 2;
		} else if (*p == ESC && (csi_len = ansi_csi_len(p)) > 0)
			len = csi_len;
		else if (!(mode & P_NOATCODES) && (hint_len = hint_line_len(p)) > 0)
			len = hint_len;
		else if (*p == '@' && !(mode & P_NOATCODES)
		         && (w = atcode_width(this, p, &len)) >= 0 && len > 0)
			width += w;
		else if ((mode & P_UTF8) && (*p & 0x80)) {
			enum unicode_codepoint codepoint = UNICODE_UNDEFINED;
			int                    n = utf8_getc(p, end - p, &codepoint);
			if (n < 1) {  // not valid UTF-8: one column per byte
				len = 1;
				width++;
			} else {
				len = n;
				width += unicode_width(codepoint, unicode_zerowidth);
			}
		} else
			width++;
		p += len;
	}
	if (width > widest)
		return width;
	return widest;
}

// Whether the @-code at 'p' prints nothing and is read before a line is indented
// or its box border is drawn
static bool silent_line_start_code(const char* p)
{
	static const char* codes[] = { "@WORDWRAP@", "@WRAPOFF@", "@WRAP@", "@80COLS@", "@TRUNCATE@", "@TRUNCOFF@", "@NOSCROLL@"
		                           , "@IF:", "@IF=", "@IFSET:", "@IFSEC=", "@IFSEC:", "@ELSEIF:", "@ELSEIF=", "@ELSE@", "@ENDIF@" };
	if (parse_layout_code(p, NULL) > 0 || parse_box_code(p, NULL, NULL, NULL) > 0)
		return true;
	for (size_t i = 0; i < sizeof codes / sizeof codes[0]; ++i) {
		if (strncmp(p, codes[i], strlen(codes[i])) == 0)
			return true;
	}
	return false;
}

// The length of the conditional display code at 'p', or 0 if there isn't one
// there, updating whether the text after it is hidden (*hide) and whether a
// branch of the current @IF@ was taken (*taken):
// @IF:ars@ ... @ELSEIF:ars@ ... @ELSE@ ... @ENDIF@ (or '=' in place of ':').
// @IFSEC=ars@ is the Wildcat!-compatible alias of @IF:ars@. The argument is a
// Synchronet Access Requirement String (e.g. SYSOP, LEVEL40), not a Wildcat!
// security-profile name. As in Wildcat!, these do not nest; the output-suppression
// flag is restored when this msg/file finishes rendering.
// @IFSET:code@ in place of @IF:ars@ tests that @code@ isn't blank.
// @SYSONLY@ toggles hiding for a user who isn't a sysop.
size_t sbbs_t::conditional_code(const char* p, bool* hide, bool* taken)
{
	char tmp[256];

	if (strncmp(p, "@SYSONLY@", 9) == 0) {
		if (!useron_is_sysop())
			*hide = !*hide;
		return 9;
	}
	size_t prefix = 0;
	bool   elseif = false;
	bool   isset = false;
	if (strncmp(p, "@IF:", 4) == 0 || strncmp(p, "@IF=", 4) == 0)
		prefix = 4;
	else if (strncmp(p, "@IFSET:", 7) == 0) {
		prefix = 7;
		isset = true;
	}
	else if (strncmp(p, "@IFSEC=", 7) == 0 || strncmp(p, "@IFSEC:", 7) == 0)
		prefix = 7;
	else if (strncmp(p, "@ELSEIF:", 8) == 0 || strncmp(p, "@ELSEIF=", 8) == 0) {
		prefix = 8;
		elseif = true;
	}
	const char* end = prefix ? strchr(p + prefix, '@') : NULL;
	// Like other @-codes, no white-space allowed before the terminating '@'
	if (end != NULL && strcspn(p + prefix, " \t\r\n") >= (size_t)(end - (p + prefix))) {
		if (elseif && *taken)
			*hide = true;
		else {
			char   arsbuf[128];
			size_t arslen = end - (p + prefix);
			if (arslen >= sizeof(arsbuf))
				arslen = sizeof(arsbuf) - 1;
			memcpy(arsbuf, p + prefix, arslen);
			arsbuf[arslen] = 0;
			if (isset) {
				char code[sizeof arsbuf + 2];
				snprintf(code, sizeof code, "@%s@", arsbuf);
				const char* val = expand_atcodes(code, tmp, sizeof tmp);
				while (*val != '\0' && (IS_WHITESPACE(*val) || *val == CTRL_A)) {
					if (*val == CTRL_A && val[1] != '\0')
						++val;
					++val;
				}
				*hide = (*val == '\0');
				*taken = !*hide;
				return (end - p) + 1;
			}
			uchar* ar = arstr(NULL, arsbuf, &cfg, NULL);
			if (ar != NULL) {
				*hide = !chk_ar(ar, &useron, &client);
				free(ar);
			}
			*taken = !*hide;
		}
		return (end - p) + 1;
	}
	if (strncmp(p, "@ELSE@", 6) == 0) {   // Display only if no prior @IF@/@ELSEIF@ branch was taken
		*hide = *taken;
		*taken = true;
		return 6;
	}
	if (strncmp(p, "@ENDIF@", 7) == 0) {  // End conditional, resume display for all
		*hide = false;
		*taken = false;
		return 7;
	}
	return 0;
}

// Whether the text to put in a box has something a box can't be drawn around:
// cursor movement, a pause, or another file displayed
static bool box_unboxable(const char* p, size_t len, int mode)
{
	static const char* codes[] = { "@CLS@", "@CLEAR@", "@CLEAR_NOPAUSE@", "@HOME@", "@GOTOXY:", "@POS:"
		                           , "@UP:", "@DOWN:", "@LEFT:", "@RIGHT:", "@PUSHXY@", "@POPXY@", "@CLR2EOS@"
		                           , "@PAUSE@", "@MORE@", "@ENTER@", "@WAIT@"
		                           , "@INCLUDE:", "@MENU:", "@CONDMENU:", "@TYPE:", "@EXEC:", "@EXEC_XTRN:", "@MOD:" };
	const char*        end = p + len;

	for (const char* s = p; s < end; ++s) {
		if (*s == '\t')    // to a tab stop: a screen column
			return true;
		if (*s == CTRL_A && s + 1 < end) {
			if (strchr("L'[]P", TO_UPPERCASE(s[1])) != NULL)  // CLS, home, CR, LF, pause
				return true;
			if ((uchar)s[1] >= 0x80)    // cursor right
				return true;
			++s;
		} else if (*s == ESC) {
			size_t n = ansi_csi_len(s);
			if (n > 0 && strchr("ABCDEFGHJdfsu", s[n - 1]) != NULL)
				return true;
		} else if (*s == '@' && !(mode & P_NOATCODES)) {
			for (size_t i = 0; i < sizeof codes / sizeof codes[0]; ++i) {
				if (strncmp(s, codes[i], strlen(codes[i])) == 0)
					return true;
			}
		}
	}
	return false;
}

// The first box code in 'p', or NULL
static const char* find_box_code(const char* p)
{
	const char* code = strstr(p, "@BOX");
	while (code != NULL && parse_box_code(code, NULL, NULL, NULL) == 0)
		code = strstr(code + 1, "@BOX");
	return code;
}

// Takes a box's foot (a line starting with @BOX:FOOT...@) from the text in the box, unless
// conditional display codes hide it: sets 'rest' to 'text' without that line
bool sbbs_t::box_take_foot(const char* text, putmsg_box_label* foot, std::string* rest)
{
	const char* end = find_box_code(text);
	bool        hide = false;
	bool        taken = cond_taken;
	bool        line_start = true;
	for (const char* p = text; *p != '\0' && p != end;) {
		size_t           n;
		bool             is_foot;
		putmsg_box_label label(putmsg_layout::RIGHT);
		if (*p == '@' && (n = conditional_code(p, &hide, &taken)) > 0) {
			p += n;
			continue;
		}
		if (line_start && !hide && (n = parse_box_label_code(p, &label, &is_foot)) > 0 && is_foot) {
			const char* q = p + n;
			n = strcspn(q, "\r\n");
			label.text.assign(q, n);
			q += n;
			if (*q == '\r')
				q++;
			if (*q == '\n')
				q++;
			*foot = std::move(label);
			rest->assign(text, p - text);
			rest->append(q);
			return true;
		}
		line_start = (*p == '\n');
		p += (*p == CTRL_A && p[1] != '\0') ? 2 : 1;
	}
	return false;
}

// Starts a box (#1507) around 'text', up to the next box code or its end, when
// it has something to put in one and there's room: draws the top border, on a
// line of its own, and makes the box's inner column the layout's frame.
// A 'full' box isn't sized to its text: it takes all of the room.
bool sbbs_t::box_open(const char* text, int style, uint padding, int mode, putmsg_box_labels* labels, bool full)
{
	const uint  min_inner = 20;
	if (box.disabled)
		return false;
	const char* end = (mode & P_NOATCODES) ? NULL : find_box_code(text);
	// The text in the box, without what its conditional display codes hide
	std::string body;
	bool        hide = false;
	bool        taken = cond_taken;
	for (const char* p = text; *p != '\0' && p != end;) {
		size_t n;
		if (*p == '@' && !(mode & P_NOATCODES) && (n = conditional_code(p, &hide, &taken)) > 0) {
			p += n;
			continue;
		}
		n = (*p == CTRL_A && p[1] != '\0') ? 2 : 1;
		if (!hide)
			body.append(p, n);
		p += n;
	}
	if (box_unboxable(body.c_str(), body.size(), mode))
		return false;
	uint        cols = term->print_cols(mode);
	uint        left;
	uint        area;
	layout_width(cols, &left, &area);
	// The widest box the margins (and the screen's last column) leave room for;
	// the padding shrinks to give its text at least 'min_inner' columns
	uint max_box = MIN(area, cols - 1 > left ? cols - 1 - left : 0);
	while (padding > 0 && max_box < 2 * (1 + padding) + min_inner)
		padding--;
	if (max_box < 2 * (1 + padding) + min_inner)
		return false;
	uint max_inner = max_box - 2 * (1 + padding);

	// Measure the text as it will be displayed in the box: with its layout codes
	// (relative to the inner column) applied, and the parts to @WORDWRAP@ wrapped
	putmsg_layout outer = layout;
	layout = {};
	layout.width = outer.width;
	layout.frame_cols = max_inner;
	size_t widest = 0;  // the widest line of text
	uint   inner = 0;   // the inner column that fits every line, with its margins
	uint   lines = 0;
	bool   continued = false;   // the last segment's last line continues in the next segment
	size_t carried = 0;         // the width of that line so far
	bool   wrapping = (mode & P_WORDWRAP) != 0;
	for (const char* p = body.c_str();;) {
		const char* code = wrapping ? "@WRAPOFF@" : "@WORDWRAP@";
		const char* seg_end = (mode & P_NOATCODES) ? NULL : strstr(p, code);
		std::string seg(p, seg_end == NULL ? strlen(p) : seg_end - p);
		if (wrapping && !seg.empty()) {
			char* wrapped = wrap_text(&seg[0], mode & ~P_WORDWRAP, /* org_cols: */ 0);
			if (wrapped != NULL) {
				seg = wrapped;
				free(wrapped);
			}
		}
		for (size_t pos = 0; pos < seg.size();) {
			size_t      eol = seg.find('\n', pos);
			std::string line = seg.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos);
			bool        joined = (pos == 0 && continued);
			pos = (eol == std::string::npos) ? seg.size() : eol + 1;
			if (!joined && ((mode & P_NOATCODES) || hint_line_len(line.c_str()) == 0))
				lines++;
			if (!(mode & P_NOATCODES)) {
				apply_layout_codes(line.c_str(), &layout);
				for (size_t c; (c = line.find("@CENTER@")) != std::string::npos;)
					line.erase(c, 8);
			}
			size_t lw = widest_line(line.c_str(), mode);
			if (joined)
				lw += carried;
			if (pos == seg.size()) {
				continued = (eol == std::string::npos);
				carried = continued ? lw : 0;
			}
			uint   l;
			uint   a;
			layout_width(cols, &l, &a);
			uint   r = (max_inner > l + a) ? max_inner - l - a : 0;
			widest = MAX(widest, lw);
			inner = MAX(inner, l + (uint)lw + r);
		}
		if (seg_end == NULL)
			break;
		p = seg_end + strlen(code);
		wrapping = !wrapping;
	}
	layout = outer;
	if (widest == 0 || inner > max_inner || lines + 2 > term->rows - 1)
		return false;
	if (full)
		inner = MAX(inner, layout.width > 0 ? MIN(layout.width, max_inner) : max_inner);

	// A style's corners can be wider than its text: widen the box to fit them
	const box_style& corners = box_styles[style];
	size_t ends = MAX(strlen(corners.top_left) + strlen(corners.top_right)
	                  , strlen(corners.bottom_left) + strlen(corners.bottom_right));
	if (inner + 2 * (1 + padding) < ends)
		inner = (uint)ends - 2 * (1 + padding);
	uint width = inner + 2 * (1 + padding);

	// Likewise its head and foot
	int   label_mode = (mode & ~(P_WORDWRAP | P_CENTER | P_INDENT)) | P_NOABORT;
	char  head_line = (labels->head.align == putmsg_layout::CENTER && corners.top_mid != '\0') ? corners.top_mid : corners.top;
	char  foot_line = (labels->foot.align == putmsg_layout::CENTER && corners.bottom_mid != '\0') ? corners.bottom_mid : corners.bottom;
	uint  head_box = box_label_fit(&labels->head, label_mode, head_line
	                               , (uint)(strlen(corners.top_left) + strlen(corners.top_right)), max_box);
	uint  foot_box = box_label_fit(&labels->foot, label_mode, foot_line
	                               , (uint)(strlen(corners.bottom_left) + strlen(corners.bottom_right)), max_box);
	if (width < MAX(head_box, foot_box)) {
		width = MAX(head_box, foot_box);
		inner = width - 2 * (1 + padding);
	}
	uint start = left;
	if (!layout.block_set || layout.block_center)
		start = left + (area - width) / 2;
	else if (layout.block_right)
		start = left + area - width;
	if (start + width > cols - 1)
		start = cols - 1 - width;
	if (term->column != 0)
		term->newline(1, /* no_bg_attr: */ true);
	if (term->lncntr + lines + 2 > term->rows - 1 && pause_enabled()) {   // not split by a pause
		term->lncntr = term->rows - 1;
		check_pause();
	}
	box.style = style;
	if (box_styles[style].pattern != BOX_PATTERN_NONE && *box.chars == '\0')
		SAFECOPY(box.chars, box_styles[style].chars);
	box.padding = padding;
	box.left = start;
	box.width = width;
	box.lines = lines;
	box.attr = curatr;
	box.inside_attr = curatr;
	box.line_open = false;
	box.last_blank = false;
	box.row = 0;
	box.foot = labels->foot;
	box.foot_mode = label_mode;
	box.outer = layout;
	layout = {};
	const box_style& bs = box_styles[style];
	term->cursor_right(box.left);
	box_rule(this, bs.top_left, bs.top, bs.top_mid, bs.rule_pattern, bs.top_right, box.width, box.attr
	         , labels->head, label_mode);
	term->newline(1, /* no_bg_attr: */ true);
	layout = {};
	layout.width = box.outer.width;
	layout.frame_left = start + 1 + padding;
	layout.frame_cols = inner;
	box.active = true;
	box.row++;
	return true;
}

// Starts a box around 'text' in style 'style' (an index or BOX_STYLE_RANDOM), with a
// pattern style's 'chars' ("" for its own) and the inside attribute from the Ctrl-A
// attribute codes 'inside', else from those at the start of 'text', else the border's
bool sbbs_t::box_start(const char* text, int style, uint padding, const char* chars, const char* inside, int mode
                       , putmsg_box_labels* labels, bool full)
{
	if (style == BOX_STYLE_RANDOM)
		style = sbbs_random(box_random_styles());
	uint inside_attr = curatr;
	if (*inside != '\0') {
		for (const char* c = inside; *c != '\0'; ++c)
			ctrl_a_attr(*c, inside_attr);
	} else {
		for (const char* c = text; *c == CTRL_A && c[1] != '\0'
		     && strchr("KRGYBMCWHIEFN01234567", TO_UPPERCASE(c[1])) != NULL; c += 2)
			ctrl_a_attr(c[1], inside_attr);
	}
	SAFECOPY(box.chars, chars);
	if (!box_open(text, style, padding, mode, labels, full))
		return false;
	box.inside_attr = inside_attr;
	attr(inside_attr);
	return true;
}

// A border cell of the box: the style's character, or the pattern's character for this cell
void sbbs_t::box_border_char(char ch)
{
	int    pattern = box_styles[box.style].pattern;
	size_t n = strlen(box.chars);
	if (pattern == BOX_PATTERN_ALTERNATE && n > 0)
		ch = box.chars[(box.row + term->column) % n];   // the screen row stops counting once it scrolls
	else if (pattern == BOX_PATTERN_SCATTER && n > 0)
		ch = box.chars[sbbs_random((int)n)];
	outchar(ch);
}

// The left border and padding of a line in the box
void sbbs_t::box_line_start(void)
{
	if (!box.active || box.line_open)
		return;
	uint atr = curatr;
	if (term->column < box.left)
		term->cursor_right(box.left - term->column);
	const box_style& bs = box_styles[box.style];
	attr(box.attr);
	char side = (bs.side_alt != '\0' && box.row % 2 == 0) ? bs.side_alt : bs.left;
	if (bs.side_steps != nullptr)
		side = box_side_step(bs.side_steps, box.row, box.lines);
	box_border_char(box_side_drawn(bs.left_rows, bs.side_ends, box.row, box.lines) ? side : ' ');
	attr(box.inside_attr);
	for (uint i = 0; i < box.padding; ++i)
		outchar(' ');
	attr(atr);
	box.line_open = true;
}

// The rest of a line in the box: spaces to the right border, and the border
void sbbs_t::box_line_end(void)
{
	if (!box.active)
		return;
	bool blank = !box.line_open;
	box_line_start();
	uint atr = curatr;
	uint right = box.left + box.width - 1;
	attr(box.inside_attr);
	while (term->column < right)
		outchar(' ');
	const box_style& bs = box_styles[box.style];
	attr(box.attr);
	char side = (bs.side_alt != '\0' && box.row % 2 == 0) ? bs.side_alt : bs.right;
	if (bs.side_steps != nullptr)
		side = box_side_step(bs.side_steps, box.row, box.lines);
	box_border_char(box_side_drawn(bs.right_rows, bs.side_ends, box.row, box.lines) ? side : ' ');
	attr(atr);
	box.line_open = false;
	box.last_blank = blank;
	box.row++;
}

// Ends the box: its bottom border, on a line of its own
// Close the box, drawing its bottom border even where the text is hidden (@IF@ ... without @ENDIF@)
void sbbs_t::box_close_shown(int mode)
{
	if (!box.active) {
		if ((mode & P_NOSCROLL) && term->row + 1 >= term->rows)
			box.foot.text.clear();
		if (!box.foot.text.empty()) {   // there was no room for the box
			putmsg_box_label foot = std::move(box.foot);
			box.foot.text.clear();
			box_label_bar(std::move(foot), box.bar, box.foot_mode);
		}
		return;
	}
	int echo_off = console & CON_ECHO_OFF;
	console &= ~CON_ECHO_OFF;
	box_close(mode);
	console |= echo_off;
}

void sbbs_t::box_close(int mode)
{
	if (!box.active)
		return;
	uint atr = curatr;  // the attribute set before the code that closed the box, kept for what follows
	if (box.line_open)
		box_line_end();
	if ((mode & P_NOSCROLL) && term->row + 1 >= term->rows && term->column != 0) {
		noscroll_stopped = true;    // no room for the bottom border
		layout = box.outer;
		box = {};
		attr(atr);
		return;
	}
	if (term->column != 0)
		term->newline(1, /* no_bg_attr: */ true);
	const box_style& bs = box_styles[box.style];
	box.active = false;
	layout = {};
	term->cursor_right(box.left);
	box_rule(this, bs.bottom_left, bs.bottom, bs.bottom_mid, bs.rule_pattern, bs.bottom_right, box.width, box.attr
	         , box.foot, box.foot_mode);
	box.foot.text.clear();
	if ((mode & P_NOSCROLL) && term->row + 1 >= term->rows)
		noscroll_stopped = true;
	else
		term->newline(1, /* no_bg_attr: */ true);
	layout = box.outer;
	attr(atr);
}

// Whether displaying what's at 'p' would scroll the screen, or print in the bottom
// right corner, which scrolls some terminals (P_NOSCROLL)
bool sbbs_t::would_scroll(const char* p, int mode, unsigned org_cols)
{
	if (term->row + 1 < term->rows || (console & CON_ECHO_OFF) || ansiParser.current_state() != ansiState_none)
		return false;
	switch (*p) {
		case '\n':
			return true;
		case '\r':
			return p[1] == '\n' || (mode & P_PETSCII);
		case TAB:
			return term->column + term->tabstop >= term->cols;
		case CTRL_A:
			return p[1] == ']' || (strchr("/?", p[1]) != NULL && p[1] != '\0' && term->column > 0);
	}
	if (!(mode & P_NOATCODES) && strncmp(p, "@CRLF@", 6) == 0)
		return true;
	if ((uchar)*p < ' ')
		return false;
	if ((mode & P_WRAP) && org_cols > 0 && term->column >= org_cols)
		return true;
	return term->column + 1 >= term->cols;
}

// Print a message fragment, doesn't save/restore any console states (e.g. attributes, auto-pause)
char sbbs_t::putmsgfrag(const char* buf, int& mode, unsigned org_cols, JSObject* obj)
{
	char                 tmp[256];
	char                 tmp2[256];
	char                 path[MAX_PATH + 1];
	char*                str = (char*)buf;
	bool                 exatr = false; // attributes should be reset to default (lightgray) before newline
	char                 mark = '\0';
	int                  inverse_high = 0;
	int                  i;
	unsigned             col = term->column;
	uint                 l = 0;
	uint                 ansi_start = 0; // offset of the control sequence being parsed
	struct mouse_hotspot hot_spot = {};
	struct lightbar      bar = {};
	bool                 bar_open = false;
	uint                 bar_start = 0;
	uint                 clear_eol = UINT_MAX;  // the line break to drop after @CLEAR@ and the codes after it
	noabort_scope        noabort(this, (mode & P_NOABORT) != 0);
	// Layout (#1506): a line is indented when its first printing character is reached
	bool                 block_measured = false;    // this call's part of a @BLOCK:CENTER@ block
	bool                 center_indent = false;     // P_INDENT was set for P_CENTER, below
	bool                 justifying = false;        // the current line is being justified
	bool                 just_in_word = false;
	uint                 just_gap = 0;              // gaps between words printed so far
	uint                 just_gaps = 0;             // gaps between words on the line
	uint                 just_slack = 0;            // columns to add across the gaps

	hot_attr = 0;
	hungry_hotspots = true;
	str = auto_utf8(str, mode);
	size_t len = strlen(str);

	uint cols = term->print_cols(mode);

	if (!(mode & P_NOATCODES) && strncmp(str, "@WRAPOFF@", 9) == 0) {
		mode &= ~P_WORDWRAP;
		l += 9;
	}
	if (mode & P_WORDWRAP) {
		char* wrapoff = NULL;
		char* box_code = NULL;  // a box code before any @WRAPOFF@: the text after it wraps to a new width
		if (!(mode & P_NOATCODES)) {
			wrapoff = strstr((char*)str + l, "@WRAPOFF@");
			box_code = (char*)find_box_code(str + l);
			if (box_code != NULL && (wrapoff == NULL || box_code < wrapoff)) {
				wrapoff = NULL;
				*box_code = 0;
			} else {
				box_code = NULL;
				if (wrapoff != NULL)
					*wrapoff = 0;
			}
		}
		char* wrapped = wrap_text((char*)str + l, mode, org_cols);
		if (box_code != NULL)
			*box_code = '@';
		if (wrapped != NULL) {
			mode &= ~P_WORDWRAP;
			char stopped = putmsgfrag(wrapped, mode);
			free(wrapped);
			if (stopped && (mode & P_NOSCROLL))
				return stopped;
			if (box_code != NULL) {     // continue at the box code, still wrapping
				l = (uint)(box_code - str);
				mode |= P_WORDWRAP;
			} else {
				l = strlen(str);
				if (wrapoff != NULL)
					l += 9; // Skip "<NUL>WRAPOFF@"
			}
		}
	}
	if ((mode & P_CENTER) && !layout.active()) {
		size_t widest = widest_line(str + l, mode);
		if (widest > 0 && widest < cols && term->column == 0) {
			term->cursor_right((cols - widest) / 2);
			col = term->column;
			mode |= P_INDENT;
			center_indent = true;
		}
	}
	// After a clear-screen: whether to ignore an abort at the pause before it, because this text
	// can't be aborted, or nothing visible of it (or of the file) was displayed yet: that was the
	// pause for what was displayed earlier.
	auto ignore_clear_abort = [&](bool was_tos) {
		return term->row == 0 && !was_tos && (sys_status & SS_ABORT)
		       && ((mode & P_NOABORT) || !text_displayed);
	};

	while (l < len && (mode & P_NOABORT || !msgabort()) && online) {
		if (l == clear_eol) {
			while (str[l] == '\r' || str[l] == '\n')
				l++;
			clear_eol = UINT_MAX;
			continue;
		}
		if ((mode & P_NOSCROLL) && would_scroll(str + l, mode, org_cols)) {
			if (box.active) {   // no room for its bottom border
				box_line_end();
				box = {};
			}
			noscroll_stopped = true;
			break;
		}
		switch (str[l]) {
			case '\r':
			case '\n':
			case FF:
			case CTRL_A:
				break;
			case ZHEX:
				if (l && str[l - 1] == ZDLE) {
					l++;
					continue;
				}
			// fallthrough
			default: // printing char
			{
				// At the start of a line (after any kind of line break, but not the terminal's own
				// wrap, where it ignores cursor movement), or in a box, just after its left border
				bool line_start = (term->column == 0 && term->lastcrcol != term->cols);
				if (box.active) {
					line_start = false;
					if (!box.line_open && !(console & CON_ECHO_OFF)
					    && (str[l] != '@' || (mode & P_NOATCODES) || !silent_line_start_code(str + l))) {
						box_line_start();
						line_start = true;
					}
				}
				// Indent the line for the layout, but after reading a code there that changes the
				// layout or how the line is printed
				if (line_start && layout.active()
				    && (str[l] != '@' || (mode & P_NOATCODES)
				        || (parse_layout_code(str + l, NULL) == 0 && parse_box_code(str + l, NULL, NULL, NULL) == 0
				            && strncmp(str + l, "@WORDWRAP@", 10) != 0
				            && strncmp(str + l, "@WRAPOFF@", 9) != 0 && strncmp(str + l, "@80COLS@", 8) != 0
				            && strncmp(str + l, "@CENTER@", 8) != 0))) {
					justifying = false;
					if (center_indent) {    // the layout replaces P_CENTER's indent
						mode &= ~P_INDENT;
						center_indent = false;
					}
					uint        left;
					uint        area;
					uint        width = layout_width(cols, &left, &area);
					size_t      eol = line_length(str + l);
					std::string line(str + l, eol);
					uint        line_width = (uint)widest_line(line.c_str(), mode);
					uint        start = left;
					uint        column_width = width;
					if (layout.frame_cols == 0 && (layout.block_center || layout.block_right || (mode & P_CENTER))) {
						if (!block_measured) {
							// This call prints the block up to the next @BLOCK: code, or the
							// @WORDWRAP@ that hands the rest to another call (which measures
							// its own part, as do the calls for each line of printfile())
							const char* end = NULL;
							if (!(mode & P_NOATCODES)) {
								end = strstr(str + l, "@BLOCK:");
								const char* wrap = strstr(str + l, "@WORDWRAP@");
								if (wrap != NULL && (end == NULL || wrap < end))
									end = wrap;
							}
							std::string block(str + l, end == NULL ? strlen(str + l) : end - (str + l));
							layout.block_width = MAX(layout.block_width, widest_line(block.c_str(), mode));
							block_measured = true;
						}
						column_width = (uint)MIN(layout.block_width, width);
						if (layout.block_right)
							start = left + MIN(area, cols - 1 - left) - column_width;
						else
							start = left + (area - column_width) / 2;
					}
					start += layout.frame_left;
					uint pad = 0;
					if (line_width < column_width) {
						switch (layout.align) {
							case putmsg_layout::CENTER:
								pad = (column_width - line_width) / 2;
								break;
							case putmsg_layout::RIGHT:
								pad = column_width - line_width;
								break;
							case putmsg_layout::JUSTIFY:
							{
								// Not the last line of a paragraph (followed by a blank or
								// indented line, or nothing), a quoted line or a short line
								const char* next = str + l + eol;
								if (*next == '\r')
									next++;
								if (*next == '\n')
									next++;
								const char* q = line.c_str();
								SKIP_WHITESPACE(q);
								const char* initials = q;
								while (IS_ALPHA(*q) && q - initials < 3)
									q++;
								if (*next == '\0' || *next == '\r' || *next == '\n' || IS_WHITESPACE(*next)
								    || *q == '>' || line_width * 3 < column_width * 2)
									break;
								just_gaps = word_gaps(this, line.c_str(), mode);
								if (just_gaps > 0) {
									justifying = true;
									just_in_word = false;
									just_gap = 0;
									just_slack = column_width - line_width;
								}
								break;
							}
							default:
								break;
						}
					}
					if (start + pad > term->column)
						term->cursor_right(start + pad - term->column);
				}
				if ((mode & P_INDENT) && term->column < col)
					term->cursor_right(col - term->column);
				else if ((mode & P_TRUNCATE) && term->column >= (cols - 1)) {
					// An @-code past the margin still runs (e.g. @HOT@) and its value is
					// clipped, but hot-spot and lightbar text would be displayed whole
					if (str[l] != '@' || (mode & P_NOATCODES)) {
						l++;
						continue;
					}
					if (strchr("~`[", str[l + 1]) != NULL) {
						const char* end = strchr(str + l + 1, '@');
						l = (end == NULL) ? l + 1 : (uint)(end - str) + 1;
						continue;
					}
				} else if (mode & P_WRAP) {
					if (org_cols) {
						if (term->column > (org_cols - 1)) {
							term->newline(1, /* no_bg_attr */true);
						}
					} else {
						if (term->column >= (cols - 1)) {
							term->newline(1, /* no_bg_attr */true);
						}
					}
				}
				break;
			}
		}
		if (mode & P_MARKUP) {
			const char* marks = "*/_#";
			if (((mark == 0) && strchr(marks, str[l]) != NULL) || str[l] == mark) {
				char* next = NULL;
				char  following = '\0';
				if (mark == 0) {
					next = strchr(str + l + 1, str[l]);
					if (next != NULL)
						following = *(next + 1);
				}
				char *blank = strstr(str + l + 1, "\n\r");
				if (((l < 1 || ((IS_WHITESPACE(str[l - 1]) || IS_PUNCTUATION(str[l - 1])) && strchr(marks, str[l - 1]) == NULL))
				     && IS_ALPHANUMERIC(str[l + 1]) && mark == 0 && next != NULL
				     && (following == '\0' || IS_WHITESPACE(following) || (IS_PUNCTUATION(following) && strchr(marks, following) == NULL))
				     && (blank == NULL || next < blank))
				    || str[l] == mark) {
					if (mark == 0)
						mark = str[l];
					else {
						mark = 0;
						if (!(mode & P_HIDEMARKS))
							outchar(str[l]);
					}
					switch (str[l]) {
						case '*':
							attr(curatr ^ HIGH);
							break;
						case '/':
							attr(curatr ^ BLINK);
							break;
						case '_':
							attr(curatr ^ (HIGH | BLINK));
							break;
						case '#':
						{
							int high = inverse_high ? 0 : (curatr & HIGH);
							attr(((curatr & 0x07) << 4) | ((curatr & 0x70) >> 4) | inverse_high);
							inverse_high = high;
							break;
						}
					}
					if (mark != 0 && !(mode & P_HIDEMARKS))
						outchar(str[l]);
					l++;
					continue;
				}
			}
		}
		if (str[l] == CTRL_A && str[l + 1] != 0) {
			if (str[l + 1] == '"' && !(sys_status & SS_NEST_PF) && !(mode & P_NOATCODES)) {  /* Quote a file */
				l += 2;
				i = 0;
				while (i < (int)sizeof(tmp2) - 1 && IS_PRINTABLE(str[l]) && str[l] != '\\' && str[l] != '/')
					tmp2[i++] = str[l++];
				if (i > 0) {
					tmp2[i] = 0;
					sys_status |= SS_NEST_PF;     /* keep it only one message deep! */
					SAFEPRINTF2(path, "%s%s", cfg.text_dir, tmp2);
					printfile(path, P_MODS);
					sys_status &= ~SS_NEST_PF;
				}
			}
			else if (str[l + 1] == 'Z')    /* Ctrl-AZ==EOF (uppercase 'Z' only) */
				break;
			else if (str[l + 1] == '~') {
				l += 2;
				if (str[l] >= ' ')
					term->add_hotspot(str[l], /* hungry: */ true);
				else
					term->add_hotspot('\r', /* hungry: */ true);
			}
			else if (str[l + 1] == '`' && str[l + 2] >= ' ') {
				term->add_hotspot(str[l + 2], /* hungry: */ false);
				l += 2;
			}
			else if (box.active && TO_UPPERCASE(str[l + 1]) == 'N') {    // normal: the box's inside attribute
				attr(box.inside_attr);
				l += 2;
			}
			else if (box.active && (str[l + 1] == '/' || str[l + 1] == '?')) {  // conditional new/blank line
				if (!(console & CON_ECHO_OFF)) {
					if (box.line_open) {
						box_line_end();
						term->newline(1, /* no_bg_attr: */ true);
					}
					if (str[l + 1] == '?' && !box.last_blank) {
						box_line_end();
						term->newline(1, /* no_bg_attr: */ true);
					}
				}
				l += 2;
			}
			else {
				bool was_tos = (term->row == 0);
				ctrl_a(str[l + 1]);
				if (ignore_clear_abort(was_tos))
					clearabort();                /* Clear the abort flag (keep displaying the msg/file) */
				l += 2;
			}
		}
		else if ((mode & P_PCBOARD)
		         && str[l] == '@' && str[l + 1] == 'X'
		         && IS_UPPERHEXDIGIT(str[l + 2]) && IS_UPPERHEXDIGIT(str[l + 3])) {
			uint val = (HEX_CHAR_TO_INT(str[l + 2]) << 4) + HEX_CHAR_TO_INT(str[l + 3]);
			// @X00 saves the current color and @XFF restores that saved color
			switch (val) {
				case 0x00:
					saved_pcb_attr = curatr;
					break;
				case 0xff:
					attr(saved_pcb_attr);
					break;
				default:
					attr(val);
					break;
			}
			l += 4;
		}
		else if ((mode & P_WILDCAT)
		         && str[l] == '@' && str[l + 3] == '@'
		         && IS_UPPERHEXDIGIT(str[l + 1]) && IS_UPPERHEXDIGIT(str[l + 2])) {
			attr((HEX_CHAR_TO_INT(str[l + 1]) << 4) + HEX_CHAR_TO_INT(str[l + 2]));
			l += 4;
		}
		else if ((mode & P_RENEGADE)
		         && str[l] == '|' && IS_DIGIT(str[l + 1])
		         && IS_DIGIT(str[l + 2])) {
			i = (DEC_CHAR_TO_INT(str[l + 1]) * 10) + DEC_CHAR_TO_INT(str[l + 2]);
			if (i >= 16) {                 /* setting background */
				i -= 16;
				i <<= 4;
				i |= (curatr & 0x0f);       /* leave foreground alone */
			}
			else
				i |= (curatr & 0xf0);   /* leave background alone */
			attr(i);
			exatr = true;
			l += 3;   /* Skip |xx */
		}
		else if ((mode & P_CELERITY)
		         && str[l] == '|' && IS_ALPHA(str[l + 1])) {
			switch (str[l + 1]) {
				case 'k':
					attr((curatr & 0xf0) | BLACK);
					break;
				case 'b':
					attr((curatr & 0xf0) | BLUE);
					break;
				case 'g':
					attr((curatr & 0xf0) | GREEN);
					break;
				case 'c':
					attr((curatr & 0xf0) | CYAN);
					break;
				case 'r':
					attr((curatr & 0xf0) | RED);
					break;
				case 'm':
					attr((curatr & 0xf0) | MAGENTA);
					break;
				case 'y':
					attr((curatr & 0xf0) | YELLOW);
					break;
				case 'w':
					attr((curatr & 0xf0) | LIGHTGRAY);
					break;
				case 'd':
					attr((curatr & 0xf0) | BLACK | HIGH);
					break;
				case 'B':
					attr((curatr & 0xf0) | BLUE | HIGH);
					break;
				case 'G':
					attr((curatr & 0xf0) | GREEN | HIGH);
					break;
				case 'C':
					attr((curatr & 0xf0) | CYAN | HIGH);
					break;
				case 'R':
					attr((curatr & 0xf0) | RED | HIGH);
					break;
				case 'M':
					attr((curatr & 0xf0) | MAGENTA | HIGH);
					break;
				case 'Y':   /* Yellow */
					attr((curatr & 0xf0) | YELLOW | HIGH);
					break;
				case 'W':
					attr((curatr & 0xf0) | LIGHTGRAY | HIGH);
					break;
				case 'S':   /* swap foreground and background - TODO: This sets foreground to BLACK! */
					attr((curatr & 0x07) << 4);
					break;
			}
			exatr = true;
			l += 2;   /* Skip |x */
		}  /* Skip second digit if it exists */
		else if ((mode & P_WWIV)
		         && str[l] == CTRL_C && IS_DIGIT(str[l + 1])) {
			exatr = true;
			switch (str[l + 1]) {
				default:
					attr(LIGHTGRAY);
					break;
				case '1':
					attr(CYAN | HIGH);
					break;
				case '2':
					attr(BROWN | HIGH);
					break;
				case '3':
					attr(MAGENTA);
					break;
				case '4':
					attr(LIGHTGRAY | HIGH | BG_BLUE);
					break;
				case '5':
					attr(GREEN);
					break;
				case '6':
					attr(RED | HIGH | BLINK);
					break;
				case '7':
					attr(BLUE | HIGH);
					break;
				case '8':
					attr(BLUE);
					break;
				case '9':
					attr(CYAN);
					break;
			}
			l += 2;
		}
		else {
			/*
			 * ansi escape sequence:
			 * Strip broken sequences
			 * Strip "dangerous" sequences
			 * Reset line counter on sequences that may change the row
			 * (The last is done that way for backward compatibility)
			 *
			 * Done for non-ANSI terminals too: the client may interpret ANSI anyway
			 * (e.g. auto-detection failed), but to a PETSCII one, ESC is something else
			 */
			if (term->charset() != CHARSET_PETSCII) {
				if (ansiParser.current_state() == ansiState_esc && ansiParser.ansi_was_string && str[l] != '\\') {
					// The ESC didn't end the string (ST): a terminal starts another sequence with it, so
					// strip the unterminated string and parse (and maybe strip) that sequence by itself
					lprintf(LOG_DEBUG, "Stripping unterminated ANSI string");
					ansiParser.reset();
					l--;
					continue;
				}
				if (ansiParser.current_state() == ansiState_none)
					ansi_start = l;
				switch (ansiParser.parse(str[l])) {
					case ansiState_broken:
						// TODO: Maybe just strip the CSI or something?
						lprintf(LOG_DEBUG, "Stripping broken ANSI sequence \"%s\"", ansiParser.ansi_sequence.c_str());
						ansiParser.reset();
						if (str[l] == ESC)  // starts another sequence, to be parsed (and maybe stripped) too
							continue;
						// break here prints the first non-valid character
						break;
					case ansiState_none:
						break;
					case ansiState_final:
						if ((!ansiParser.ansi_was_private) && ansiParser.ansi_final_byte == 'p')
							lprintf(LOG_DEBUG, "Stripping SKR sequence");
						else if (ansiParser.ansi_was_private && ansiParser.ansi_params[0] == '?' && ansiParser.ansi_final_byte == 'S')
							lprintf(LOG_DEBUG, "Stripping XTSRGA sequence");
						else if (ansiParser.ansi_final_byte == 'n')
							lprintf(LOG_DEBUG, "Stripping DSR sequence");
						else if (ansiParser.ansi_final_byte == 'c')
							lprintf(LOG_DEBUG, "Stripping DA sequence");
						else if (ansiParser.ansi_ibs == "," && ansiParser.ansi_final_byte == 'q')
							lprintf(LOG_DEBUG, "Stripping DECTID sequence");
						else if (ansiParser.ansi_ibs == "&" && ansiParser.ansi_final_byte == 'u')
							lprintf(LOG_DEBUG, "Stripping DECRQUPSS sequence");
						else if (ansiParser.ansi_ibs == "+" && ansiParser.ansi_final_byte == 'x')
							lprintf(LOG_DEBUG, "Stripping DECRQPKFM sequence");
						else if (ansiParser.ansi_ibs == "$" && ansiParser.ansi_final_byte == 'p')
							lprintf(LOG_DEBUG, "Stripping DECRQM sequence");
						else if (ansiParser.ansi_ibs == "$" && ansiParser.ansi_final_byte == 'u')
							lprintf(LOG_DEBUG, "Stripping DECRQTSR sequence");
						else if (ansiParser.ansi_ibs == "$" && ansiParser.ansi_final_byte == 'w')
							lprintf(LOG_DEBUG, "Stripping DECRQPSR sequence");
						else if (ansiParser.ansi_ibs == "*" && ansiParser.ansi_final_byte == 'y')
							lprintf(LOG_DEBUG, "Stripping DECRQCRA sequence");
						else if (ansiParser.ansi_sequence.substr(0, 4) == "\x1bP$q")
							lprintf(LOG_DEBUG, "Stripping DECRQSS sequence");
						else if (ansiParser.ansi_sequence.substr(0, 14) == "\x1b_SyncTERM:C;L")
							lprintf(LOG_DEBUG, "Stripping CTSFI sequence");
						else if (ansiParser.ansi_sequence.substr(0, 16) == "\x1b_SyncTERM:Q;JXL")
							lprintf(LOG_DEBUG, "Stripping CTQJS sequence");
						else if ((mode & P_NOAPC) && ansiParser.ansi_sequence.substr(0, 2) == "\x1b_")
							lprintf(LOG_DEBUG, "Stripping APC sequence from untrusted text");
						else {
							if (term->supports(ANSI) && (!ansiParser.ansi_was_private) && ansiParser.ansi_ibs == "") {
								if (strchr("AFkBEeHfJdu", ansiParser.ansi_final_byte) != nullptr)    /* ANSI anim */
									reset_pause();
							}
							term_out(str + ansi_start, (l - ansi_start) + 1);
						}
						ansiParser.reset();
						l++;
						continue;
					default:
						l++;
						continue;
				}
			}
			if (str[l] == '!' && str[l + 1] == '|' && term->supports(RIP)) /* RIP */
				reset_pause();
			if (str[l] == '@' && !(mode & P_NOATCODES)) {
				if (strncmp(str + l, "@EOF@", 5) == 0)
					break;
				{   // @BOX...@ (#1507): ends a box, and unless it's @BOX:OFF@ starts another
					int    style;
					uint   padding;
					bool   off;
					bool   full;
					char   chars[BOX_PATTERN_MAX + 1];
					char   inside[BOX_INSIDE_MAX + 1];
					size_t box_len = parse_box_code(str + l, &style, &padding, &off, chars, sizeof chars, inside, sizeof inside, &full);
					if (box_len > 0) {
						const uint at = l;
						l += box_len;
						// @WORDWRAP@ between the code and its line break: wrap the box's text
						if (strncmp(str + l, "@WORDWRAP@", 10) == 0 && (str[l + 10] == '\r' || str[l + 10] == '\n')) {
							l += 10;
							mode |= P_WORDWRAP;
						}
						if (str[l] == '\r')     // the line break after the code
							l++;
						if (str[l] == '\n')
							l++;
						noscroll_stopped = false;
						box_close_shown(mode);  // measured as ending here, hidden or not
						if ((mode & P_NOSCROLL) && !(console & CON_ECHO_OFF)) {
							// another box needs a line below its top border
							if (!off && term->row + (term->column > 0 ? 1 : 0) + 1 >= term->rows)
								noscroll_stopped = true;
							if (noscroll_stopped)
								return str[at];
						}
						putmsg_box_labels labels;
						putmsg_box_label  label(putmsg_layout::LEFT);
						bool              foot;
						size_t            label_len;
						// the lines after the code: @BOX:HEAD@text and @BOX:FOOT@text (or after the box's text)
						while (!off && (label_len = parse_box_label_code(str + l, &label, &foot)) > 0) {
							l += (uint)label_len;
							size_t text_len = strcspn(str + l, "\r\n");
							label.text.assign(str + l, text_len);
							l += (uint)text_len;
							if (str[l] == '\r')
								l++;
							if (str[l] == '\n')
								l++;
							(foot ? labels.foot : labels.head) = label;
						}
						std::string rest;
						bool        took_foot = !off && box_take_foot(str + l, &labels.foot, &rest);
						const char* boxed = took_foot ? rest.c_str() : str + l;
						if (!(console & CON_ECHO_OFF) && !off
						    && !box_start(boxed, style, padding, chars, inside, mode, &labels, full))
							box_unboxed(labels, style, mode);
						if (took_foot || (mode & P_WORDWRAP))   // the text after the code wraps to the new width
							return putmsgfrag(boxed, mode, org_cols, obj);
						continue;
					}
				}
				if (strncmp(str + l, "@BARATTR@", 9) == 0) {
					term->bar_attr = curatr;
					l += 9;
					continue;
				}
				if (strncmp(str + l, "@BARATTR:", 9) == 0) {
					const char* end = strchr(str + l + 9, '@');
					if (end != NULL && end - (str + l + 9) < (ptrdiff_t)sizeof(tmp)) {
						snprintf(tmp, sizeof tmp, "%.*s", (int)(end - (str + l + 9)), str + l + 9);
						char* hot = strchr(tmp, ':');   // @BARATTR:<bar-attr>[:<command-key-attr>]@
						if (hot != NULL) {
							*hot = '\0';
							term->bar_hot_attr = strtoattr(&cfg, hot + 1, /* endptr: */ NULL);
						}
						if (*tmp != '\0')
							term->bar_attr = strtoattr(&cfg, tmp, /* endptr: */ NULL);
						l = (uint)(end - str) + 1;
						continue;
					}
				}
				if (strncmp(str + l, "@BARDEFAULT:", 12) == 0) {
					const char* end = strchr(str + l + 12, '@');
					if (end != NULL && end - (str + l + 12) < (ptrdiff_t)sizeof(tmp)) {
						snprintf(tmp, sizeof tmp, "%.*s", (int)(end - (str + l + 12)), str + l + 12);
						c_unescape_str(tmp);
						term->bar_default = tmp;
						l = (uint)(end - str) + 1;
						continue;
					}
				}
				// @HINTHERE[|<width-modifiers>]@: where lightbar hints are drawn. With a width it
				// displays that many spaces (so text after it, e.g. a box border, stays in place).
				// Where hints can't be drawn, alone on its line it displays nothing, break included.
				if (strncmp(str + l, "@HINTHERE", 9) == 0 && (str[l + 9] == '@' || str[l + 9] == '|')) {
					const char* code = str + l + 1;
					const char* end = strchr(code, '@');
					if (end != NULL && end - code < (ptrdiff_t)sizeof(tmp) && strcspn(code, " \t\r\n") >= (size_t)(end - code)) {
						snprintf(tmp, sizeof tmp, "%.*s", (int)(end - code), code);
						atcode_format fmt;
						fmt.parse(tmp);
						unsigned room = cols > term->column ? cols - term->column : 0;
						unsigned width;
						if (fmt.width_specified)
							width = fmt.disp_len < 0 ? 0 : ((unsigned)fmt.disp_len < room ? (unsigned)fmt.disp_len : room);
						else
							width = room > 0 ? room - 1 : 0;
						l = (uint)(end - str) + 1;
						if (term->can_move()) {
							if (!(console & CON_ECHO_OFF)) {
								term->hintfield = { term->column, term->row, width, fmt.align, curatr };
								term->hint_field_set = true;
							}
						} else if (term->column == 0) {
							const char* p = str + l;
							while (*p == ' ' || *p == '\t' || (*p == CTRL_A && p[1] != '\0'))
								p += (*p == CTRL_A) ? 2 : 1;
							if (*p == '\r' || *p == '\n' || *p == '\0') {
								l = (uint)(p - str);
								if (str[l] == '\r')
									l++;
								if (str[l] == '\n')
									l++;
								continue;
							}
						}
						if (fmt.width_specified) {
							for (unsigned n = 0; n < width; ++n)
								outchar(' ');
						}
						continue;
					}
				}
				// @HINT:<cmd>@<text>: the hint of the lightbar with that command; the text runs to
				// the end of the line, and the whole line (break included) displays nothing
				if (strncmp(str + l, "@HINT:", 6) == 0) {
					const char* cmd = str + l + 6;
					const char* end = strchr(cmd, '@');
					if (end != NULL && end - cmd < (ptrdiff_t)sizeof(tmp) && strcspn(cmd, "\r\n") > (size_t)(end - cmd)) {
						snprintf(tmp, sizeof tmp, "%.*s", (int)(end - cmd), cmd);
						c_unescape_str(tmp);
						const char* text = end + 1;
						size_t      len = strcspn(text, "\r\n");
						if (*tmp != '\0' && !(console & CON_ECHO_OFF) && term->can_move()) {
							std::string hint(text, len);
							hint.erase(hint.find_last_not_of(" \t") + 1);
							term->hints[tmp] = std::move(hint);
						}
						l = (uint)(text + len - str);
						if (str[l] == '\r')
							l++;
						if (str[l] == '\n')
							l++;
						continue;
					}
				}
				// @MARQ:width[:ms[:hold-ms]]@text@MARQ@, @BOUNCE:...@text@BOUNCE@ or @TICKER:...@text@TICKER@
				const char* marquee_code = NULL;
				enum marquee_style style = MARQUEE_LOOP;
				if (strncmp(str + l, "@MARQ:", 6) == 0)
					marquee_code = "@MARQ";
				else if (strncmp(str + l, "@BOUNCE:", 8) == 0) {
					marquee_code = "@BOUNCE";
					style = MARQUEE_BOUNCE;
				} else if (strncmp(str + l, "@TICKER:", 8) == 0) {
					marquee_code = "@TICKER";
					style = MARQUEE_TICKER;
				}
				if (marquee_code != NULL) {
					const char* arg = str + l + strlen(marquee_code) + 1;
					const char* end = strchr(arg, '@');
					if (end != NULL && IS_DIGIT(*arg)) {
						std::string close_code = std::string(marquee_code) + "@";
						char*       p;
						unsigned    width = strtoul(arg, &p, 10);
						unsigned    period = 0;
						int         hold = -1;
						if (*p == ':') {
							period = strtoul(p + 1, &p, 10);
							if (*p == ':')
								hold = strtoul(p + 1, NULL, 10);
						}
						const char* close = strstr(end + 1, close_code.c_str());
						l = (uint)(end - str) + 1;
						if (close != NULL) {
							std::string body(str + l, close - (str + l));
							char        expanded[4096];
							int         atmode = mode;
							expand_atcodes(body.c_str(), expanded, sizeof expanded, /* msg: */ NULL, &atmode);
							if (width == 0 && term->column < term->cols - 1)
								width = (term->cols - 1) - term->column;
							marquee(expanded, width, period, hold, style, (atmode & P_UTF8) != 0);
							l = (uint)(close - str) + close_code.size();
						}
						continue;
					}
				}
				if (strncmp(str + l, "@MARQ@", 6) == 0) {
					l += 6;
					continue;
				}
				if (strncmp(str + l, "@BOUNCE@", 8) == 0 || strncmp(str + l, "@TICKER@", 8) == 0) {
					l += 8;
					continue;
				}
				if (strncmp(str + l, "@BAR:", 5) == 0) {
					const char* end = strchr(str + l + 5, '@');
					if (end != NULL && end > str + l + 5 && end - (str + l + 5) < (ptrdiff_t)sizeof(tmp)) {
						snprintf(tmp, sizeof tmp, "%.*s", (int)(end - (str + l + 5)), str + l + 5);
						c_unescape_str(tmp);
						if (tmp[0] == '=') {    // @BAR:=<@-code>@: the command is the code's value (e.g. a translated key)
							char       val[64] = "";
							int        atmode = mode;
							const char* cp = atcode(tmp + 1, val, sizeof val, &atmode);
							snprintf(tmp, sizeof tmp, "%s", cp == NULL ? "" : cp);
						}
						bar.cmd = tmp;
						bar.x = term->column;
						bar.y = term->row;
						bar.attr = curatr;
						l = (uint)(end - str) + 1;
						bar_start = l;
						bar_open = true;
						continue;
					}
				}
				if (strncmp(str + l, "@BAR@", 5) == 0) {
					if (bar_open && bar.cmd.empty()) {
						// no command (e.g. an @-code with no value): not an item
					} else if (bar_open && (console & CON_ECHO_OFF)) {
						// hidden from this user (e.g. within @SYSONLY@): not an item
					} else if (bar_open && term->row == bar.y && term->column > bar.x) {
						bar.width = term->column - bar.x;
						bar.text.assign(str + bar_start, l - bar_start);
						term->bars.push_back(bar);
						term->add_hotspot(bar.cmd.c_str(), /* hungry: */ false, bar.x, term->column - 1, bar.y);
					} else
						lprintf(LOG_WARNING, "@BAR@ code without an @BAR:<cmd>@ code before it on the same row");
					bar_open = false;
					l += 5;
					continue;
				}
				if (strncmp(str + l, "@CLEAR@", 7) == 0 || strncmp(str + l, "@CLEAR_NOPAUSE@", 15) == 0) {
					bool autopause = str[l + 6] == '@';
					bool was_tos = (term->row == 0);
					cls(autopause);
					if ((mode & P_NOABORT) || ignore_clear_abort(was_tos))
						clearabort();
					l += autopause ? 7 : 15;
					// The line break after @CLEAR@, or after the codes that
					// display nothing (e.g. @BARATTR:...@, Ctrl-A) that follow it
					for (const char* p = str + l;;) {
						if (p[0] == '\r' || p[0] == '\n') {
							clear_eol = (uint)(p - str);
							break;
						}
						static const char* silent[] = { "@BARATTR@", "@BARATTR:", "@BARDEFAULT:", "@HINTHERE@", "@TRUNCATE@"
							, "@TRUNCOFF@", "@80COLS@", "@QON@", "@STOP@", "@HOT@", "@MOUSE:"
							, "@WIDTH:", "@MARGIN:", "@ALIGN:", "@BLOCK:", "@BOX@", "@BOX:" };
						bool               found = false;
						if (p[0] == CTRL_A && p[1] != 0) {
							p += 2;
							continue;
						}
						for (size_t k = 0; k < sizeof(silent) / sizeof(silent[0]); ++k) {
							size_t n = strlen(silent[k]);
							if (strncmp(p, silent[k], n) == 0) {
								const char* end = (silent[k][n - 1] == '@') ? p + n - 1 : strchr(p + n, '@');
								if (end != NULL) {
									p = end + 1;
									found = true;
								}
								break;
							}
						}
						if (!found)
							break;
					}
					continue;
				}
				if ((i = (int)parse_layout_code(str + l, &layout)) > 0) {
					if (strncmp(str + l, "@BLOCK:", 7) == 0)
						block_measured = false;     // a new block
					l += i;
					continue;
				}
				if (strncmp(str + l, "@80COLS@", 8) == 0) {
					l += 8;
					if (cols > 80)
						cols = 80;
					mode |= P_80COLS;
					continue;
				}
				if (strncmp(str + l, "@CENTER@", 8) == 0) {
					l += 8;
					i = 0;
					while (i < (int)sizeof(tmp) - 1 && str[l] != 0 && str[l] != '\r' && str[l] != '\n')
						tmp[i++] = str[l++];
					tmp[i] = 0;
					truncsp(tmp);
					int cmode = mode;
					const char* cstr = expand_atcodes(tmp, tmp2, sizeof tmp2, /* msg: */ NULL, &cmode);
					const bool last = (mode & P_NOSCROLL) && term->row + 1 >= term->rows && !(console & CON_ECHO_OFF);
					if (box.active && !(console & CON_ECHO_OFF)) {  // centered in the box
						box_line_start();
						size_t width = term->bstrlen(cstr, cmode & P_UTF8);
						if (width < layout.frame_cols)
							term->cursor_right(layout.frame_left + (layout.frame_cols - (uint)width) / 2 - term->column);
						bputs(cstr, cmode);
						box_line_end();
						if (!last)
							term->newline(1, /* no_bg_attr: */ true);
					} else if (!last)
						term->center(cstr, cmode);
					else {
						size_t width = term->bstrlen(cstr, cmode & P_UTF8);
						if (width < cols) {
							term->carriage_return();
							term->cursor_right((cols - (uint)width) / 2);
							bputs(cstr, cmode);
						}
					}
					if (last) {
						box = {};
						noscroll_stopped = true;
						return '@';
					}
					if (str[l] == '\r')
						l++;
					if (str[l] == '\n')
						l++;
					continue;
				}
				{
					bool   hide = (console & CON_ECHO_OFF) != 0;
					size_t cond_len = conditional_code(str + l, &hide, &cond_taken);
					if (cond_len > 0) {
						if (hide)
							console |= CON_ECHO_OFF;
						else
							console &= ~CON_ECHO_OFF;
						l += cond_len;
						continue;
					}
				}
				if (strncmp(str + l, "@WRAP@", 6) == 0) {
					l += 6;
					mode |= P_WRAP;
					continue;
				}
				if (strncmp(str + l, "@WORDWRAP@", 10) == 0) {
					l += 10;
					mode |= P_WORDWRAP;
					return putmsgfrag(str + l, mode, org_cols);
				}
				if (strncmp(str + l, "@WRAPOFF@", 9) == 0) {
					l += 9;
					mode &= ~P_WRAP;
					continue;
				}
				if (strncmp(str + l, "@TRUNCATE@", 10) == 0) {
					l += 10;
					mode |= P_TRUNCATE;
					continue;
				}
				if (strncmp(str + l, "@TRUNCOFF@", 10) == 0) {
					l += 10;
					mode &= ~P_TRUNCATE;
					continue;
				}
				if (strncmp(str + l, "@NOSCROLL@", 10) == 0) {
					l += 10;
					if (!(console & CON_ECHO_OFF)) {
						mode |= P_NOSCROLL;
						sys_status |= SS_PAUSEOFF;
					}
					continue;
				}
				if (strncmp(str + l, "@QON@", 5) == 0) {    // Allow the file display to be aborted (PCBoard)
					l += 5;
					mode &= ~P_NOABORT;
					output_noabort = false;
					continue;
				}
				if (strncmp(str + l, "@STOP@", 6) == 0) {  // Wildcat!
					l += 6;
					mode &= ~P_NOABORT;
					output_noabort = false;
					continue;
				}
				if (strncmp(str + l, "@QOFF@", 6) == 0) {   // Do not allow the display of the file to be aborted (PCBoard)
					l += 6;
					mode |= P_NOABORT;
					output_noabort = true;
					continue;
				}
				if (strncmp(str + l, "@NOSTOP@", 8) == 0) { // Wildcat!
					l += 8;
					mode |= P_NOABORT;
					output_noabort = true;
					continue;
				}
				if (strncmp(str + l, "@NOCODE@", 8) == 0) { // Wildcat!
					l += 8;
					mode ^= P_NOATCODES;
					continue;
				}
				if (strncmp(str + l, "@XON@", 5) == 0) { // PCBoard "Enables the interpretation of @X color codes."
					l += 5;
					mode |= P_PCBOARD;
					continue;
				}
				if (strncmp(str + l, "@XOFF@", 6) == 0) { // PCBoard "Disables the interpretation of @X color codes."
					l += 6;
					mode &= ~P_PCBOARD;
					continue;
				}
				if (strncmp(str + l, "@LINEDELAY@", 11) == 0) {
					l += 11;
					line_delay = 100;
					continue;
				}
				if (strncmp(str + l, "@LINEDELAY:", 11) == 0) {
					char* p = str + l + 11;
					SKIP_DIGIT(p);
					if (*p == '@') {
						l += 11;
						line_delay = atoi(str + l) * 10;
						while (str[l] != '@')
							l++;
						l++;
						continue;
					}
				}
				bool was_tos = (term->row == 0);
				noscroll_stopped = false;
				i = show_atcode((char *)str + l, cols, obj, mode);  /* returns 0 if not valid @ code */
				if ((mode & P_NOSCROLL) && noscroll_stopped)    // by a file it displayed
					return '@';
				l += i;                   /* i is length of code string */
				if ((mode & P_NOABORT) || ignore_clear_abort(was_tos))
					clearabort();                /* Clear the abort flag (keep displaying the msg/file) */
				if (i) {                 /* if valid string, go to top */
					just_in_word = true;
					continue;
				}
				if ((mode & P_TRUNCATE) && term->column >= (cols - 1)) {
					l++;
					continue;
				}
			}
			if (mode & P_CPM_EOF && str[l] == CTRL_Z)
				break;
			if (hot_attr) {
				if (curatr == hot_attr && str[l] > ' ') {
					hot_spot.y = term->row;
					if (!hot_spot.minx)
						hot_spot.minx = term->column;
					hot_spot.maxx = term->column;
					hot_spot.cmd[strlen(hot_spot.cmd)] = str[l];
				} else if (hot_spot.cmd[0]) {
					hot_spot.hungry = hungry_hotspots;
					term->add_hotspot(&hot_spot);
					memset(&hot_spot, 0, sizeof(hot_spot));
				}
			}
			size_t skip = sizeof(char);
			if (mode & P_PETSCII) {
				if (term->charset() == CHARSET_PETSCII) {
					term_out(str[l]);
				} else {
					bool was_tos = (term->row == 0);
					petscii_to_ansibbs(str[l]);
					if ((uchar)str[l] == PETSCII_CLEAR && ignore_clear_abort(was_tos))
						clearabort();
				}
			} else if ((str[l] & 0x80) && (mode & P_UTF8)) {
				if (term->charset() == CHARSET_UTF8)
					term_out(str[l]);
				else
					skip = print_utf8_as_cp437(str + l, len - l);
			} else if (str[l] == '\r' && str[l + 1] == '\n') {
				if (exatr) {
					attr(box.active ? box.inside_attr : (uint)LIGHTGRAY);
					exatr = false;
				}
				if (box.active && !(console & CON_ECHO_OFF))
					box_line_end();
				term->newline(1, /* no_bg_attr */ box.active || (mode & P_WRAP));
				skip++;
			} else if (str[l] == '\n') {
				if (exatr) {
					attr(box.active ? box.inside_attr : (uint)LIGHTGRAY);
					exatr = false;
				}
				if (box.active && !(console & CON_ECHO_OFF))
					box_line_end();
				term->newline(1, /* no_bg_attr */ box.active || (mode & P_WRAP));
			} else {
				if (!(mode & P_NOABORT) && aborted_at_pause(str[l]))
					continue;
				uint atr = curatr;
				bool was_tos = (term->row == 0);
				outchar(str[l]);
				if (str[l] == FF && ignore_clear_abort(was_tos))
					clearabort();
				if (justifying) {   // widen the gap after a word to fill the line
					if (str[l] != ' ')
						just_in_word = true;
					else if (just_in_word) {
						just_in_word = false;
						if (just_gap < just_gaps) {
							// spread evenly: gap n gets its share of the slack, rounded
							uint extra = (just_gap + 1) * just_slack / just_gaps - just_gap * just_slack / just_gaps;
							just_gap++;
							for (uint n = 0; n < extra; ++n)
								outchar(' ');
						}
					}
				}
				if (curatr != atr)   // We assume the attributes are retained between lines
					attr(atr);
			}
			l += skip;
		}
	}

	return str[l];
}

// Write short message (telegram) to user, supports @-codes
bool sbbs_t::putsmsg(int user_num, const char* str)
{
	return ::putsmsg(&cfg, user_num, (char*)str) == 0;
}

// Write short message to node in-use, supports @-codes
bool sbbs_t::putnmsg(int node_num, const char* str)
{
	return ::putnmsg(&cfg, node_num, (char*)str) == 0;
}
