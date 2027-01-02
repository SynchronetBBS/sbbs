#include "terminal.h"
#include "ansi_terminal.h"
#include "petscii_term.h"
#include "link_list.h"

void Terminal::clear_hotspots(void)
{
	bars.clear();
	mnebars.clear();
	mnebar_sel = -1;
	bar_attr = 0;
	bar_hot_attr = 0;
	bar_default.clear();
	hints.clear();
	hint_field_set = false;
	hover_cmd.clear();
	hover_word = false;
	hover_last.clear();
	int spots = listCountNodes(mouse_hotspots);
	if (spots) {
#if 0 //def _DEBUG
		sbbs->lprintf(LOG_DEBUG, "Clearing %ld mouse hot spots", spots);
#endif
		listFreeNodes(mouse_hotspots);
		if ((flags_ & MOUSE) && !(sbbs->console & CON_MOUSE_SCROLL))
			set_mouse(MOUSE_MODE_OFF);
	}
}

template <class T> static void scroll_regions(std::vector<T>& regions, unsigned count)
{
	for (auto it = regions.begin(); it != regions.end();) {
		if (it->y >= count) {
			it->y -= count;
			++it;
		}
		else
			it = regions.erase(it);
	}
}

// The attribute colors (bit N for color N) on the screen's rows
uint16_t Terminal::colors_used() const
{
	uint16_t colors = 0;

	for (uint16_t c : row_colors)
		colors |= c;
	return colors;
}

void Terminal::mark_row_colors(uint16_t colors)
{
	if (row_colors.size() != rows)
		row_colors.resize(rows);
	if (row < row_colors.size())
		row_colors[row] |= colors;
}

// The screen has been cleared
void Terminal::clear_row_colors(uint16_t colors)
{
	row_colors.assign(rows, colors);
	ext_colors_used.reset();
	marquees.clear();
	insert_shown = false;
}

// A palette entry (16-255) that nothing on the screen is drawn in (preferring
// pulse_entry), or -1. CTerm's extended palette has entries past the 256
// xterm colors, which nothing uses unless it defines them: 256 is the first.
int Terminal::unused_ext_color() const
{
	if (palette_ext)
		return 256;
	if (pulse_entry >= 16 && pulse_entry < 256 && !ext_colors_used[pulse_entry])
		return pulse_entry;
	for (int i = 255; i >= 16; i--) {
		if (!ext_colors_used[i])
			return i;
	}
	return -1;
}

// A character 'width' columns wide is being drawn at the cursor
void Terminal::drawn(unsigned width)
{
	if (marquee_drawing)
		return;
	for (auto it = marquees.begin(); it != marquees.end();) {
		if (it->y == row && column < it->x + it->width && column + width > it->x)
			it = marquees.erase(it);
		else
			++it;
	}
}

// Columns 'from' through 'to' of row 'y' have been erased: a marquee there
// would otherwise go on redrawing its text over whatever is printed later
void Terminal::erased(unsigned y, unsigned from, unsigned to)
{
	if (marquee_drawing)
		return;
	for (auto it = marquees.begin(); it != marquees.end();) {
		if (it->y == y && from < it->x + it->width && to >= it->x)
			it = marquees.erase(it);
		else
			++it;
	}
}

// A marquee's text has just been displayed
void Terminal::add_marquee(marquee m)
{
	// A full line buffer may not have all of it
	m.lbuf_id = (suspend_lbuf || lbuflen == 0 || lbuflen >= LINE_BUFSIZE) ? 0 : lbuf_id;
	marquees.push_back(std::move(m));
}

// Returns the marquees in the line buffer's text, as they were when it was
// displayed, with 'x' relative to where that text starts. The originals stop.
std::vector<marquee> Terminal::save_marquees()
{
	std::vector<marquee> saved;

	if (lbuflen == 0)
		return saved;
	for (auto it = marquees.begin(); it != marquees.end();) {
		if (it->lbuf_id != lbuf_id || it->y != row || it->x < lbuf_col || it->ending) {
			++it;
			continue;
		}
		marquee m = *it;
		m.x -= lbuf_col;
		m.back = false;
		m.offset = m.glint ? m.width + 1 : 0;
		if (!m.code.empty()) {  // the line's text has its first value: draw the current one
			m.text.clear();
			m.last_check = 0;
		}
		saved.push_back(std::move(m));
		if (!it->code.empty() || it->at_rest())
			it = marquees.erase(it);
		else {
			it->ending = true;  // e.g. not with a glint's highlight left part way across
			++it;
		}
	}
	return saved;
}

// The line buffer's text has been redrawn, starting at column 'x' of row 'y':
// resume its marquees there
void Terminal::restore_marquees(std::vector<marquee> saved, unsigned x, unsigned y)
{
	if (row != y)
		return;
	for (auto& m : saved) {
		m.x += x;
		m.y = y;
		if (m.x + m.width > cols)
			continue;
		if (!m.code.empty()) {  // only the last displayed of a code is kept current
			for (auto it = marquees.begin(); it != marquees.end();) {
				if (it->code == m.code)
					it = marquees.erase(it);
				else
					++it;
			}
		}
		m.last_step = xp_timer64();
		add_marquee(std::move(m));
	}
}

void Terminal::scroll_row_colors(unsigned count)
{
	if (count > 0)
		insert_shown = false;   // it was on the top row
	if (count >= row_colors.size()) {
		row_colors.assign(rows, 0);
		return;
	}
	row_colors.erase(row_colors.begin(), row_colors.begin() + count);
	row_colors.insert(row_colors.end(), count, 0);
}

void Terminal::scroll_hotspots(unsigned count)
{
	scroll_regions(bars, count);
	size_t mnebar_count = mnebars.size();
	scroll_regions(mnebars, count);
	if (mnebars.size() != mnebar_count)
		mnebar_sel = -1;
	unsigned spots = 0;
	unsigned remain = 0;
	list_node_t* node = mouse_hotspots->first;
	while (node != NULL) {
		struct mouse_hotspot* spot = (struct mouse_hotspot*)node->data;
		list_node_t* next = node->next;
		if (spot->y >= count) {
			spot->y -= count;
			remain++;
		}
		else {
			listRemoveNode(mouse_hotspots, node, true);
		}
		spots++;
		node = next;
	}
#ifdef _DEBUG
	if (spots)
		sbbs->lprintf(LOG_DEBUG, "Scrolled %u mouse hot-spots %u rows (%u remain)", spots, count, remain);
#endif
	if (remain < 1 && (flags_ & MOUSE))
		clear_hotspots();
}

struct mouse_hotspot* Terminal::add_hotspot(struct mouse_hotspot* spot)
{
	if (!(sbbs->cfg.sys_misc & SM_MOUSE_HOT) || !supports(MOUSE))
		return nullptr;
	if (sbbs->console & CON_ECHO_OFF) // Not displayed (e.g. Ctrl-A level-gated text)
		return nullptr;
	if (spot->y == HOTSPOT_CURRENT_Y)
		spot->y = row;
	if (spot->minx == HOTSPOT_CURRENT_X)
		spot->minx = column;
	if (spot->maxx == HOTSPOT_CURRENT_X)
		spot->maxx = cols - 1;
#if 0 //def _DEBUG
	char         dbg[128];
	sbbs->lprintf(LOG_DEBUG, "Adding mouse hot spot %ld-%ld x %ld = '%s'"
		, spot->minx, spot->maxx, spot->y, c_escape_str(spot->cmd, dbg, sizeof(dbg) - 1, /* Ctrl-only? */ true));
#endif
	list_node_t* node = listInsertNodeData(mouse_hotspots, spot, sizeof(*spot));
	if (node == nullptr)
		return nullptr;
	set_mouse(mouse_mode | MOUSE_MODE_ON);  // (keeping any-event tracking, if on)
	return (struct mouse_hotspot*)node->data;
}

struct mouse_hotspot* Terminal::add_hotspot(char cmd, bool hungry, unsigned minx, unsigned maxx, unsigned y)
{
	if (!(flags_ & MOUSE))
		return nullptr;
	struct mouse_hotspot spot = {};
	spot.cmd[0] = cmd;
	spot.minx = (minx == HOTSPOT_CURRENT_X) ? column : minx;
	spot.maxx = (maxx == HOTSPOT_CURRENT_X) ? spot.minx : maxx; // one column, not the rest of the row
	spot.y = y;
	spot.hungry = hungry;
	return add_hotspot(&spot);
}

// Added along with any hot-spots already displayed (e.g. a menu's, when a
// node message pauses at its prompt): remove only this one afterwards
struct mouse_hotspot* Terminal::add_pause_hotspot(char cmd)
{
	if (!(flags_ & MOUSE))
		return nullptr;
	struct mouse_hotspot spot = {};
	spot.cmd[0] = cmd;
	spot.minx = column;
	spot.maxx = column;
	spot.y = HOTSPOT_CURRENT_Y;
	spot.hungry = true;
	return add_hotspot(&spot);
}

void Terminal::remove_hotspot(const struct mouse_hotspot* spot)
{
	for (list_node_t* node = mouse_hotspots->first; node != nullptr; node = node->next) {
		if (node->data != spot)
			continue;
		listRemoveNode(mouse_hotspots, node, /* free_data: */ true);
		if (mouse_hotspots->first == nullptr && !(sbbs->console & CON_MOUSE_SCROLL))
			set_mouse(MOUSE_MODE_OFF);
		break;
	}
}

struct mouse_hotspot* Terminal::add_hotspot(int num, bool hungry, unsigned minx, unsigned maxx, unsigned y)
{
	if (!(flags_ & MOUSE))
		return nullptr;
	struct mouse_hotspot spot = {};
	SAFEPRINTF(spot.cmd, "%d\r", num);
	spot.minx = minx;
	spot.maxx = maxx;
	spot.y = y;
	spot.hungry = hungry;
	return add_hotspot(&spot);
}

struct mouse_hotspot* Terminal::add_hotspot(uint num, bool hungry, unsigned minx, unsigned maxx, unsigned y)
{
	if (!(flags_ & MOUSE))
		return nullptr;
	struct mouse_hotspot spot = {};
	SAFEPRINTF(spot.cmd, "%u\r", num);
	spot.minx = minx;
	spot.maxx = maxx;
	spot.y = y;
	spot.hungry = hungry;
	return add_hotspot(&spot);
}

struct mouse_hotspot* Terminal::add_hotspot(const char* cmd, bool hungry, unsigned minx, unsigned maxx, unsigned y)
{
	if (!(flags_ & MOUSE))
		return nullptr;
	struct mouse_hotspot spot = {};
	SAFECOPY(spot.cmd, cmd);
	spot.minx = minx;
	spot.maxx = maxx;
	spot.y = y;
	spot.hungry = hungry;
	return add_hotspot(&spot);
}

void Terminal::inc_row(unsigned count) {
	if (rows == 0)
		return;
	row += count;
	if (row >= rows) {
		scroll_hotspots((row - rows) + 1);
		scroll_row_colors((row - rows) + 1);
		scroll_regions(marquees, (row - rows) + 1);
		row = rows - 1;
	}
	if (lncntr || lastcrcol)
		lncntr += count;
	if (!suspend_lbuf)
		lbuflen = 0;
	lbuf_overwrite = false;
}

// TODO: ANSI does *not* specify what happens at the end of a line, and
//       there are at least three common behaviours (in decreasing order
//       of popularity):
//       1) Do the DEC Last Column Flag thing where it hangs out in the
//          last column until a printing character is received, then
//          decides if it should wrap or not
//       2) Wrap immediately when printed to the last column
//       3) Stay in the last column and replace the character
//
//       We assume that #2 happens here, but most terminals do #1... which
//       usually looks like #2, but is slightly different.  Generally, any
//       terminal that does #1 can be switched to do #3, and most terminals
//       that do #2 can also do #3.
//
//       It's fairly simple in ANSI to detect which happens, but is not
//       possible for dumb terminals (though I don't think I've ever seen
//       anything but #2 there).  For things like VT52, PETSCII, and Mode7,
//       the behaviour is well established.
//
//       We can easily emulate #2 if we know if #1 or #3 is currently
//       occurring.  It's possible to emulate #1 with #2 as long as
//       insert character is available, though it's trickier.
//
//       The problem with emulating #2 is that it scrolls the screen when
//       the bottom-right cell is written to, which can have undesired
//       consequences.  It also requires the suppression of CRLF after
//       column 80 is written, which breaks the "a line is a line"
//       abstraction.
//
//       The best would be to switch to #3 when possible, and emulate #1
//       The behaviour would then match the most common implementations
//       and be well controlled.  If only #1 is available, we can still
//       always work as expected (modulo some variations between exact
//       flag clearing conditions), and be able to avoid the scroll.
//       Only terminals that implement #2 (rare) and don't allow switching
//       to #3 (I'm not aware of any) would have problems.
//
//       This would resolve the long-standing issue of printing to column
//       80 which almost every sysop that customizes their BBS has ran
//       across in the past.
//
//       The sticky wicket here is what to do about doors.  The vast
//       majority of them assume #2, but are tested with #1 they also
//       generally assume 80x24.  It would be interesting to have a mode
//       that (optionally) centres the door output in the current
//       terminal.
void Terminal::inc_column(unsigned count) {
	if (cols == 0)
		return;
	column += count;
	if (column >= cols)
		lastcrcol = cols;
	while (column >= cols) {
		if (!suspend_lbuf)
			lbuflen = 0;
		column -= cols;
		inc_row();
	}
}

void Terminal::dec_row(unsigned count) {
	// Never allow dec_row to scroll up
	if (count > row)
		count = row;
#if 0
	// NOTE: If we do allow scrolling up, scroll_hotspots needs to get signed
	if (count > row) {
		scroll_hotspots(row - count);
	}
#endif
	row -= count;
	if (count > lncntr)
		count = lncntr;
	lncntr -= count;
	if (!suspend_lbuf)
		lbuflen = 0;
	lbuf_overwrite = false;
}

void Terminal::dec_column(unsigned count) {
	// Never allow dec_column() to wrap
	if (count > column)
		count = column;
	column -= count;
	if (column == 0) {
		if (!suspend_lbuf)
			lbuflen = 0;
		lbuf_overwrite = true;
	}
}

void Terminal::set_row(unsigned val) {
	if (val >= rows)
		val = rows - 1;
	row = val;
	if (!row_known) {
		marquees.clear();   // their rows were relative to the old one
		row_known = true;
	}
	lncntr = 0;
	if (!suspend_lbuf)
		lbuflen = 0;
	lbuf_overwrite = false;
}

void Terminal::set_column(unsigned val) {
	if (val >= cols)
		val = cols - 1;
	column = val;
}

// Asks the terminal where its cursor is, after something other than the BBS
// (e.g. an external program) has moved it. Only a terminal that has answered
// before is asked, and not again after it twice didn't: each wait is seconds.
// Without an answer, 'row' stays unknown: see move_to().
bool Terminal::find_cursor()
{
	unsigned x = 0;
	unsigned y = 0;

	if (sbbs->online != ON_REMOTE || !(sbbs->autoterm & ANSI) || !supports(ANSI) || getxy_failures >= 2
	    || (sbbs->sys_status & SS_ABORT))   // getxy() would clear it
		return false;
	bool answered = getxy(&x, &y);
	if (x < 1 || y < 1 || !sbbs->online || (sbbs->sys_status & SS_ABORT)) {
		if (!answered)
			++getxy_failures;
		return false;
	}
	getxy_failures = 0;
	unsigned saved_lncntr = lncntr;
	set_row(y - 1);
	set_column(x - 1);
	lncntr = saved_lncntr;
	if (y > rows)   // the terminal's screen is taller than the user's setting
		row_known = false;
	return true;
}

// Called when a key is received while RIP buttons may be displayed. A click on a
// button with the "reset screen" flag clears the screen, removes the text window
// and the buttons, and homes the cursor, but the terminal sends only the button's
// command. So ask where the cursor is: if it has moved, that's what happened.
void Terminal::check_rip_reset()
{
	unsigned old_row = row;
	unsigned old_column = column;

	if (!find_cursor()) {
		marquees.clear();   // may not be on the screen any more
		row_known = false;
		return;
	}
	if (row == old_row && column == old_column)
		return;
	rip_buttons = false;
	rows = rip_full_rows;
	cols = rip_full_cols;
	marquees.clear();
	clear_hotspots();
	clear_row_colors(0);
	lncntr = 0;
	lastcrcol = 0;
}

// Moves the cursor to 0-based column 'x' of row 'y'. When 'row' may be off, the
// distance from it to 'y' is still right, so move up or down by that instead.
void Terminal::move_to(unsigned x, unsigned y)
{
	const bool petscii = charset() == CHARSET_PETSCII;
	unsigned   dy = (y > row) ? y - row : row - y;
	unsigned   dx = (x > column) ? x - column : column - x;

	// PETSCII has no absolute positioning: gotoxy() goes home, then down and right
	// a byte per row and column, so move from where the cursor is when that is shorter.
	if (row_known && !(petscii && dy + dx <= 1 + y + x)) {
		gotoxy(x + 1, y + 1);
		return;
	}
	if (y > row)
		cursor_down(dy);
	else if (y < row)
		cursor_up(dy);
	if (!petscii) { // the column may be off too (after a wide character)
		cursor_left(cols);
		cursor_right(x);
	} else if (x > column)
		cursor_right(dx);
	else if (x < column)
		cursor_left(dx);
	lncntr = 0;     // as gotoxy() does
}

void Terminal::cond_newline() {
	if (column > 0)
		newline(1, /* no_bg_attr */true);
}

void Terminal::cond_blankline() {
	cond_newline();
	if (lastcrcol)
		newline();
}

void Terminal::cond_contline() {
	if (column > 0 && cols < TERM_COLS_DEFAULT)
		sbbs->bputs(sbbs->text[LongLineContinuationPrefix]);
}

bool Terminal::supports(unsigned cmp_flags) {
	return (flags_ & cmp_flags) == cmp_flags;
}

bool Terminal::supports_any(unsigned cmp_flags) {
	return (flags_ & cmp_flags);
}

uint32_t Terminal::charset() {
	return (flags_ & CHARSET_FLAGS);
}

const char * Terminal::charset_str()
{
	switch(charset()) {
		case CHARSET_PETSCII:
			return "CBM-ASCII";
		case CHARSET_UTF8:
			return "UTF-8";
		case CHARSET_ASCII:
			return "US-ASCII";
		default:
			return "CP437";
	}
}

// "<major>.<minor>", or "<major>.<minor>.<fork>" from a forked CTerm, as the
// drop files write it; an empty string when the terminal isn't a CTerm
char * Terminal::cterm_version_str(char *str, size_t strsz)
{
	if (cterm_version == 0)
		*str = '\0';
	else if (cterm_fork != 0)
		snprintf(str, strsz, "%u.%u.%u", cterm_version / 1000, cterm_version % 1000, cterm_fork);
	else
		snprintf(str, strsz, "%u.%u", cterm_version / 1000, cterm_version % 1000);
	return str;
}

list_node_t *Terminal::find_hotspot(unsigned x, unsigned y)
{
	list_node_t *node;

	for (node = mouse_hotspots->first; node != nullptr; node = node->next) {
		struct mouse_hotspot* spot = (struct mouse_hotspot*)node->data;
		if (spot->y == y && x >= spot->minx && x <= spot->maxx)
			break;
	}
	if (node == nullptr) {
		for (node = mouse_hotspots->first; node != nullptr; node = node->next) {
			struct mouse_hotspot* spot = (struct mouse_hotspot*)node->data;
			if (spot->hungry && spot->y == y && x >= spot->minx)
				break;
		}
	}
	if (node == NULL) {
		for (node = mouse_hotspots->last; node != nullptr; node = node->prev) {
			struct mouse_hotspot* spot = (struct mouse_hotspot*)node->data;
			if (spot->hungry && spot->y == y && x <= spot->minx)
				break;
		}
	}

	return node;
}

// The mouse pointer moved to (x, y): when it moves onto a different command
// word of the mnemonics prompt being read (where its lightbar is drawn) or
// hot-spot (with any-event tracking enabled), returns true with ch =
// TERM_KEY_HOVER and its command in hover_cmd; otherwise the report is ignored
bool Terminal::handle_mouse_move(unsigned x, unsigned y, char& ch)
{
	// A terminal may report the pointer's position when the tracking is
	// enabled, or again where it already was: only a move selects anything
	bool moved = hover_pos_known && (x != hover_x || y != hover_y);
	hover_pos_known = true;
	hover_x = x;
	hover_y = y;
	std::string cmd;
	bool        word = false;
	bool        prompt_row = false; // the pointer is on the row of the prompt's command words
	for (const lightbar& bar : hover_words != nullptr ? *hover_words : mnebars) {
		unsigned left = bar.x - ((bar.pad_left && bar.x > 0) ? 1 : 0);
		unsigned right = bar.x + bar.width - 1 + (bar.pad_right ? 1 : 0);
		if (y == bar.y)
			prompt_row = true;
		if (bar.width > 0 && y == bar.y && x >= left && x <= right) {
			cmd = bar.cmd;
			word = true;
			break;
		}
	}
	// (not between the words: the hot-spots of their command keys extend
	// past them)
	if (!word && !prompt_row) {
		list_node_t* node = find_hotspot(x, y);
		if (node != nullptr)
			cmd = ((struct mouse_hotspot*)node->data)->cmd;
	}
	std::string target = (word ? "word:" : "spot:") + cmd;
	if (cmd.empty())
		target.clear();
	if (target == hover_last)
		return false;
	hover_last = std::move(target);
	if (cmd.empty() || !moved)
		return false;
	hover_cmd = std::move(cmd);
	hover_word = word;
	ch = TERM_KEY_HOVER;
	return true;
}

// Whether the mouse is used may have changed (login_mouse, screen_mouse_off). Unlike
// update_terminal(), doesn't replace this object, so may be called while it's
// in use (e.g. by an @-code in text that it's displaying).
void Terminal::update_mouse_support()
{
	const bool was_supported = supports(MOUSE);
	flags_ = (flags_ & ~MOUSE) | (get_flags(sbbs) & MOUSE);
	sbbs->input_term_flags = flags_;
	if (!supports(MOUSE))
		set_mouse(MOUSE_MODE_OFF);
	else if (!was_supported && listCountNodes(mouse_hotspots) > 0)  // still on the screen
		set_mouse(mouse_mode | MOUSE_MODE_ON);
}

// What applied to the screen that's being cleared no longer does
void Terminal::screen_cleared()
{
	clear_hotspots();
	if (sbbs->screen_mouse_off) {
		sbbs->screen_mouse_off = false;
		update_mouse_support();
	}
}

uint32_t Terminal::flags(bool raw)
{
	// Tuck away pointer to sbbs...
	sbbs_t *sbbs_p = sbbs;

	if (!raw) {
		uint32_t newflags = get_flags(sbbs);
		if (newflags != flags_)
			update_terminal(sbbs);
	}

	// We have potentially destructed ourselves now... use the new object.
	return sbbs_p->term->flags_;
}

void Terminal::insert_indicator() {
	bool insert = (sbbs->console & CON_INSERT) != 0;
	if (!insert && !insert_shown)   // nothing to erase: leave what's there alone
		return;
	// Defeat line buffer
	suspend_lbuf = true;
	if (save_cursor_pos() && gotoxy(cols, 1)) {
		const unsigned orig_atr{sbbs->curatr};
		if (insert) {
			sbbs->attr(BLINK | BLACK | (LIGHTGRAY << 4));
			sbbs->cp437_out('I');
		} else {
			sbbs->attr(LIGHTGRAY);
			sbbs->cp437_out(' ');
		}
		insert_shown = insert;
		restore_cursor_pos();
		sbbs->attr(orig_atr);
	}
	suspend_lbuf = false;
}

char *Terminal::attrstr(unsigned newattr, char *str, size_t strsz)
{
	return attrstr(newattr, curatr, str, strsz);
}

/*
 * Increments columns appropriately for UTF-8 codepoint
 * Parses the codepoint from successive uchars
 */
bool Terminal::utf8_increment(unsigned char ch)
{
	if (flags_ & UTF8) {
		// TODO: How many errors should be logged?
		if (utf8_remain > 0) {
			// First, check if this is overlong...
			if (first_continuation
			    && ((utf8_remain == 1 && ch < 0xA0)
			    || (utf8_remain == 2 && ch < 0x90)
			    || (utf8_remain == 3 && ch >= 0x90))) {
				sbbs->lprintf(LOG_WARNING, "Sending invalid UTF-8 codepoint");
				first_continuation = false;
				utf8_remain = 0;
			}
			else if ((ch & 0xc0) != 0x80) {
				first_continuation = false;
				utf8_remain = 0;
				sbbs->lprintf(LOG_WARNING, "Sending invalid UTF-8 codepoint");
			}
			else {
				first_continuation = false;
				utf8_remain--;
				codepoint <<= 6;
				codepoint |= (ch & 0x3f);
				if (utf8_remain)
					return true;
				mark_colors_used(true);
				if (!marquees.empty())
					drawn(unicode_width(static_cast<enum unicode_codepoint>(codepoint), sbbs->unicode_zerowidth));
				inc_column(unicode_width(static_cast<enum unicode_codepoint>(codepoint), sbbs->unicode_zerowidth));
				codepoint = 0;
				return true;
			}
		}
		else if ((ch & 0x80) != 0) {
			if ((ch == 0xc0) || (ch == 0xc1) || (ch > 0xF5)) {
				sbbs->lprintf(LOG_WARNING, "Sending invalid UTF-8 codepoint");
			}
			if ((ch & 0xe0) == 0xc0) {
				utf8_remain = 1;
				if (ch == 0xE0)
					first_continuation = true;
				codepoint = ch & 0x1F;
				return true;
			}
			else if ((ch & 0xf0) == 0xe0) {
				utf8_remain = 2;
				if (ch == 0xF0)
					first_continuation = true;
				codepoint = ch & 0x0F;
				return true;
			}
			else if ((ch & 0xf8) == 0xf0) {
				utf8_remain = 3;
				if (ch == 0xF4)
					first_continuation = true;
				codepoint = ch & 0x07;
				return true;
			}
			else
				sbbs->lprintf(LOG_WARNING, "Sending invalid UTF-8 codepoint");
		}
		if (utf8_remain)
			return true;
	}
	return false;
}

void update_terminal(sbbs_t *sbbsptr)
{
	uint32_t flags = Terminal::get_flags(sbbsptr);
	if (sbbsptr->term == nullptr) {
		if (flags & PETSCII)
			sbbsptr->term = new PETSCII_Terminal(sbbsptr);
		else if (flags & (ANSI))
			sbbsptr->term = new ANSI_Terminal(sbbsptr);
		else
			sbbsptr->term = new Terminal(sbbsptr);
	}
	else {
		// Stop any sound while the control strings to do so can still be sent
		if (sbbsptr->audio_cache_listed && sbbsptr->term->supports(ANSI) && !(flags & ANSI))
			sbbsptr->audio_flush_all();
		Terminal *newTerm;
		if (flags & PETSCII)
			newTerm = new PETSCII_Terminal(sbbsptr->term);
		else if (flags & (ANSI))
			newTerm = new ANSI_Terminal(sbbsptr->term);
		else
			newTerm = new Terminal(sbbsptr->term);
		delete sbbsptr->term;
		sbbsptr->term = newTerm;
	}
	sbbsptr->input_term_flags = sbbsptr->term->flags(/* raw: */ true);
	sbbsptr->term->updated();
}

void update_terminal(sbbs_t *sbbsptr, Terminal *term)
{
	uint32_t flags = term->flags(true);
	Terminal *newTerm;
	if (flags & PETSCII)
		newTerm = new PETSCII_Terminal(sbbsptr, term);
	else if (flags & (ANSI))
		newTerm = new ANSI_Terminal(sbbsptr, term);
	else
		newTerm = new Terminal(sbbsptr, term);
	if (sbbsptr->term)
		delete sbbsptr->term;
	sbbsptr->term = newTerm;
	sbbsptr->input_term_flags = sbbsptr->term->flags(/* raw: */ true);
	sbbsptr->term->updated();
}

extern "C" void update_terminal(void *sbbsptr, user_t *userptr)
{
	if (sbbsptr == nullptr || userptr == nullptr)
		return;
	sbbs_t *sbbs = static_cast<sbbs_t *>(sbbsptr);
	if (sbbs->useron.number == userptr->number)
		update_terminal(sbbs);
}
