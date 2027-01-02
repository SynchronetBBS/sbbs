#ifndef TERMINAL_H
#define TERMINAL_H

#include "sbbs.h"
#include "utf8.h"
#include "unicode.h"
#ifdef __cplusplus
#include <array>
#include <bitset>
#include <map>
#include <string>
#include <utility>
#include <vector>
#endif

#ifdef __cplusplus

struct mouse_hotspot {          // Mouse hot-spot
	char     cmd[128];
	unsigned y;
	unsigned minx;
	unsigned maxx;
	bool     hungry;
};

struct lightbar {               // Display-file region marked with @BAR:cmd@ ... @BAR@
	std::string cmd;
	unsigned    x;                  // 0-based
	unsigned    y;                  // 0-based
	unsigned    width;
	uint        attr;               // attribute in effect at the start of the region
	std::string text;               // the region's source text (may contain Ctrl-A codes)
	bool        pad_left;           // a one-character command word with a space before it: highlight that space too
	bool        pad_right;          // ... and/or after it
};

struct marquee {                // Text scrolling through a field of one row while waiting for a key
	unsigned x;                     // 0-based
	unsigned y;                     // 0-based
	unsigned width;
	unsigned period;                // milliseconds per one-column step
	unsigned hold;                  // milliseconds to wait each time the text starts at the field's left
	std::string text;               // CP437 characters, with the gap (or padding) before the text repeats
	std::vector<uint> attrs;        // the attribute of each character
	size_t   offset;                // the character in the field's first column (text shorter than the field: the blank columns left of it)
	bool     bounce;                // back and forth, between the text's start and its end, instead of looping around
	uint     pad_attr;              // the attribute of the blanks around text shorter than the field
	bool     back;                  // bouncing back toward the start
	bool     glint;                 // not scrolling: a highlight sweeps across the text (at 'offset')
	uint     glint_attr;            // the highlight's (or a twinkling star's) foreground color
	bool     sparkle;               // a glint from right to left now and then, or a twinkle
	bool     twinkle;               // a sparkle of stars: one grows and shrinks now and then ('offset' is the frame, 0 between)
	size_t   spark;                 // the star twinkling
	unsigned wait;                  // milliseconds from a sparkle's last glint or twinkle to its next
	uint64_t last_step;
	std::string code;               // not scrolling: the @-code (with modifiers) whose current value is shown ('text' is what's drawn)
	unsigned interval;              // seconds between checks of its value
	time_t   last_check;            // in intervals
	unsigned lbuf_id;               // the line buffer its text is in (see Terminal::lbuf_id), or 0
	bool     ending;                // its line was saved, to be redrawn elsewhere: stops when next at rest
	bool at_rest() const { return glint ? offset > width : offset == 0; }   // drawn as it was at first
};

struct hint_field {              // Where lightbar hints are drawn: an @HINTHERE@ code or a script's choice
	unsigned x;                     // 0-based
	unsigned y;                     // 0-based
	unsigned width;
	int      align;                 // atcode_format::align: none (= left), left, right or center
	uint     attr;
};

struct savedline {
	char buf[LINE_BUFSIZE + 1];     /* Line buffer (i.e. ANSI-encoded) */
	uint beg_attr;                  /* Starting attribute of each line */
	uint end_attr;                  /* Ending attribute of each line */
	int column;                     /* Current column number */
};

enum output_rate {
	output_rate_unlimited,
	output_rate_300 = 300,
	output_rate_600 = 600,
	output_rate_1200 = 1200,
	output_rate_2400 = 2400,
	output_rate_4800 = 4800,
	output_rate_9600 = 9600,
	output_rate_19200 = 19200,
	output_rate_38400 = 38400,
	output_rate_57600 = 57600,
	output_rate_76800 = 76800,
	output_rate_115200 = 115200,
};

// Terminal mouse reporting mode (mouse_mode)
#define MOUSE_MODE_OFF  0       // No terminal mouse reporting enabled/expected
#define MOUSE_MODE_X10  (1<<0)  // X10 compatible mouse reporting enabled
#define MOUSE_MODE_NORM (1<<1)  // Normal tracking mode mouse reporting
#define MOUSE_MODE_BTN  (1<<2)  // Button-event tracking mode mouse reporting
#define MOUSE_MODE_ANY  (1<<3)  // Any-event tracking mode mouse reporting
#define MOUSE_MODE_EXT  (1<<4)  // SGR-encoded extended coordinate mouse reporting
#define MOUSE_MODE_ON   (MOUSE_MODE_NORM | MOUSE_MODE_EXT) // Default mouse "enabled" mode flags

#define HOTSPOT_CURRENT_X UINT_MAX
#define HOTSPOT_CURRENT_Y UINT_MAX

class Terminal {
public:
	unsigned row{0};                   /* Current row */
	bool     row_known{true};          /* false: 'row' may be off, e.g. since an external program ran */
	bool     rip_buttons{false};       /* RIP buttons may be displayed: see check_rip_reset() */
	unsigned rip_full_rows{0};         /* Dimensions before the first RIP file (and its text window) */
	unsigned rip_full_cols{0};
	unsigned getxy_failures{0};        /* Consecutive cursor position requests not answered, for find_cursor() */
	unsigned column{80};               /* Current column counter (for line counter) */
	unsigned rows{24};                 /* Current number of Rows for User */
	unsigned cols{0};                  /* Current number of Columns for User */
	unsigned tabstop{8};               /* Current symmetric-tabstop (size) */
	unsigned lastcrcol{0};             /* Column when last CR occured (previously lastlinelen) */
	unsigned cterm_version{0};	   /* (MajorVer*1000) + MinorVer */
	unsigned cterm_fork{0};	   /* Third component of a forked CTerm's version report, 0 if not a fork */
	bool     audio_apc{false};	   /* Terminal answered the audio feature query */
	bool     audio_files{false};	   /* Terminal can decode audio files (libsndfile) */
	bool     sixel{false};	   /* Terminal reported Sixel graphics support */
	bool     ppm{false};	   /* Terminal can display PPM images via SyncTERM's APC commands */
	bool     jxl{false};	   /* Terminal can display JPEG XL images */
	bool     decscs{false};	   /* Terminal can change its output rate (DECSCS) */
	unsigned colors{16};       // Colors the terminal's SGR sequences reach: 16, 256 (38;5 and 48;5) or 16777216 (38;2 and 48;2 too)
	bool     palette_ext{false}; // CTerm extended palette
	bool     palette{false};     // the 16 colors' palette entries can be changed (OSC 4)
	uint16_t palette_known{0};   // bit N: palette_rgb[N] was read from the terminal
	std::array<uint32_t, 16> palette_rgb{}; // the user's 16 colors (0xRRGGBB)
	unsigned palette_level{256}; // the 16 colors' brightness now: 0 (black) to 256 (the user's colors)
	unsigned fade_in_ms{0};      // a fade-in (@FADEIN@) to run when the display ends
	bool     fade_cleared{false}; // restore the palette at the next clear screen (@FADEOUT@)
	int      pulse_color{-1};    // palette entry (0-15 in ANSI order, or pulse_entry) pulsing while waiting for a key, or -1
	unsigned pulse_period{1500}; // milliseconds per pulse cycle
	uint64_t pulse_start{0};
	uint64_t pulse_last{0};
	uint32_t pulse_rgb{0};       // pulse_entry's color (0xRRGGBB) at full brightness
	int      pulse_entry{-1};    // palette entry (16-255, or 256 in CTerm) that FG_PULSE text is drawn in, or -1
	std::bitset<256> ext_colors_used; // palette entries drawn in with 38;5 or 48;5 since the screen was cleared
	std::vector<uint16_t> row_colors; // per screen row, bit N: attribute color N drawn (or erased to) there
	unsigned lncntr{0};                /* Line Counter - for PAUSE */
	unsigned latr{ANSI_NORMAL};        /* Starting attribute of line buffer */
	unsigned lbuf_col{0};              /* Starting column of line buffer */
	unsigned lbuf_id{0};               /* Incremented when the line buffer begins anew */
	bool     lbuf_overwrite{false};    /* Line buffer began after moving back to column 0 */
	uint32_t curatr{ANSI_NORMAL};      /* Current Text Attributes Always */
	unsigned lbuflen{0};               /* Number of characters in line buffer */
	char     lbuf[LINE_BUFSIZE + 1]{}; /* Temp storage for each line output */
	enum output_rate cur_output_rate{output_rate_unlimited};
	enum output_rate saved_output_rate{output_rate_unlimited};
	bool     rate_suspended{false};
	unsigned mouse_mode{MOUSE_MODE_OFF};            // Mouse reporting mode flags
	struct mouse_hotspot* pause_hotspot{nullptr};   // the [Hit a key] prompt's, while it is displayed
	bool optimize_gotoxy{false};
	bool suspend_lbuf{0};
	bool insert_shown{false};           // the insert-mode indicator is on the screen
	unsigned lbuf_seq_start{0};         // lbuflen when the current sequence began
	bool     control_string_ended{false}; // a DCS/OSC/PM/APC/SOS just completed
	link_list_t *mouse_hotspots{nullptr};
	std::vector<lightbar> bars;
	uint bar_attr{0};                   // attribute of a selected lightbar (0 = unspecified)
	uint bar_hot_attr{0};               // attribute of a lightbar's command key (0 = unspecified)
	std::string bar_default;            // command of the lightbar to select first (empty = unspecified)
	std::map<std::string, std::string> hints; // lightbar command -> hint text (raw: Ctrl-A and @-codes unexpanded)
	struct hint_field hintfield{};
	bool hint_field_set{false};
	std::vector<lightbar> mnebars;      // command words of the last mnemonics() prompt
	std::vector<marquee> marquees;
	bool     marquee_drawing{false};
	unsigned mnebar_x{0};               // cursor position at the end of that prompt
	unsigned mnebar_y{0};
	int      mnebar_sel{-1};            // selected command word for getkey(K_LIGHTBAR)
	// With any-event mouse tracking (MOUSE_MODE_ANY) enabled, the pointer
	// moving onto a hot-spot is input: TERM_KEY_HOVER, with the hot-spot's
	// command in hover_cmd (until taken, e.g. by console.get_hover())
	std::string hover_cmd;
	bool        hover_word{false};      // hover_cmd is a command word of the mnemonics prompt being read
	std::string hover_last;             // what is under the pointer (empty: nothing)
	bool        hover_pos_known{false}; // the pointer position (hover_x, hover_y) has been reported since tracking began
	unsigned    hover_x{0};
	unsigned    hover_y{0};
	bool        hotspot_clicked{false};  // a mouse hot-spot was clicked (its sound is yet to be played)
	unsigned    click_keys{0};           // keys put in the input by a hot-spot click, yet to be read
	bool        click_sounded{false};    // the key just read is from a hot-spot click (whose sound was played)
	const std::vector<lightbar>* hover_words{nullptr}; // the prompt's command words being read (default: mnebars)

protected:
	sbbs_t* sbbs;
	uint32_t flags_{0};                 /* user.misc flags that impact the terminal */

private:
	link_list_t *savedlines{nullptr};
	std::vector<std::vector<marquee>> saved_marquees; // of each of the savedlines
	uint8_t utf8_remain{0};
	bool first_continuation{false};
	uint32_t codepoint{0};

public:

	static uint32_t flags_fixup(uint32_t flags)
	{
		if (flags & UTF8) {
			// These bits are *never* available in UTF8 mode
			// Note that RIP is not inherently incompatible with UTF8
			flags &= ~(NO_EXASCII | PETSCII);
		}

		if (flags & RIP) {
			// ANSI is always available when RIP is
			flags |= ANSI;
		}

		if (!(flags & ANSI)) {
			// These bits are *only* available in ANSI mode
			// NOTE: COLOR is forced in PETSCII mode later
			flags &= ~(COLOR | RIP | ICE_COLOR | MOUSE);
		}
		else {
			// These bits are *never* available in ANSI mode
			flags &= ~(PETSCII);
		}

		if (flags & PETSCII) {
			// These bits are *never* available in PETSCII mode
			flags &= ~(RIP | ICE_COLOR | MOUSE | NO_EXASCII | UTF8);
			// These bits are *always* availabe in PETSCII mode
			flags |= COLOR;
		}
		return flags;
	}

	static uint32_t get_flags(sbbs_t *sbbsptr) {
		uint32_t flags;

		if (sbbsptr->sys_status & (SS_USERON | SS_NEWUSER)) {
			if (sbbsptr->useron.misc & AUTOTERM) {
				flags = sbbsptr->autoterm;
				flags |= sbbsptr->useron.misc & (NO_EXASCII | SWAP_DELETE | COLOR | ICE_COLOR | MOUSE);
				// The user's MOUSE flag allows mouse reporting, where the terminal hasn't said it can't
				if (sbbsptr->mouse_detected == 0)
					flags &= ~MOUSE;
			}
			else
				flags = sbbsptr->useron.misc;
			if (sbbsptr->screen_mouse_off)
				flags &= ~MOUSE;
		}
		else {
			flags = sbbsptr->autoterm;
			// No user (setting) yet: use the mouse if the terminal has said it can
			if (sbbsptr->login_mouse && sbbsptr->mouse_detected == 1)
				flags |= MOUSE;
		}
		flags &= TERM_FLAGS;
		// TODO: Get rows and cols
		return flags_fixup(flags);
	}

	static link_list_t *listPtrInit(int flags) {
		link_list_t *ret = new link_list_t;
		listInit(ret, flags);
		return ret;
	}

	static void listPtrFree(link_list_t *ll) {
		listFree(ll);
		delete ll;
	}

	Terminal() = delete;
	// Create from sbbs_t*, ie: "Create new"
	Terminal(sbbs_t *sbbsptr) : mouse_hotspots{listPtrInit(0)}, sbbs{sbbsptr},
	    flags_{get_flags(sbbsptr)}, savedlines{listPtrInit(0)} {}

	// Create from Terminal*, ie: Update
	Terminal(Terminal *t) : row{t->row}, column{t->column},
	    rows{t->rows}, cols{t->cols}, tabstop{t->tabstop}, lastcrcol{t->lastcrcol}, 
	    cterm_version{t->cterm_version}, cterm_fork{t->cterm_fork}, audio_apc{t->audio_apc},
	    audio_files{t->audio_files}, sixel{t->sixel}, ppm{t->ppm}, jxl{t->jxl}, decscs{t->decscs},
	    colors{t->colors}, palette_ext{t->palette_ext},
	    palette{t->palette}, palette_known{t->palette_known}, palette_rgb{t->palette_rgb},
	    palette_level{t->palette_level}, fade_in_ms{t->fade_in_ms},
	    fade_cleared{t->fade_cleared}, pulse_color{t->pulse_color}, pulse_period{t->pulse_period},
	    pulse_start{t->pulse_start}, pulse_last{t->pulse_last},
	    pulse_rgb{t->pulse_rgb}, pulse_entry{t->pulse_entry}, ext_colors_used{t->ext_colors_used}, row_colors{t->row_colors}, lncntr{t->lncntr}, latr{t->latr}, lbuf_col{t->lbuf_col}, lbuf_id{t->lbuf_id}, lbuf_overwrite{t->lbuf_overwrite}, curatr{t->curatr},
	    lbuflen{t->lbuflen}, cur_output_rate{t->cur_output_rate}, saved_output_rate{t->saved_output_rate},
	    rate_suspended{t->rate_suspended}, mouse_mode{t->mouse_mode}, pause_hotspot{t->pause_hotspot},
	    optimize_gotoxy{t->optimize_gotoxy}, suspend_lbuf{t->suspend_lbuf}, insert_shown{t->insert_shown},
	    mouse_hotspots{t->mouse_hotspots}, sbbs{t->sbbs}, flags_{get_flags(t->sbbs)},
	    savedlines{t->savedlines} {
		// Take ownership of lists so they're not destroyed
		t->mouse_hotspots = nullptr;
		t->savedlines = nullptr;
		bars = std::move(t->bars);
		bar_attr = t->bar_attr;
		bar_hot_attr = t->bar_hot_attr;
		bar_default = std::move(t->bar_default);
		hints = std::move(t->hints);
		hintfield = t->hintfield;
		hint_field_set = t->hint_field_set;
		mnebars = std::move(t->mnebars);
		marquees = std::move(t->marquees);
		saved_marquees = std::move(t->saved_marquees);
		row_known = t->row_known;
		rip_buttons = t->rip_buttons;
		rip_full_rows = t->rip_full_rows;
		rip_full_cols = t->rip_full_cols;
		getxy_failures = t->getxy_failures;
		mnebar_x = t->mnebar_x;
		mnebar_y = t->mnebar_y;
		mnebar_sel = t->mnebar_sel;
		// Copy line buffer
		memcpy(lbuf, t->lbuf, sizeof(lbuf));
		// TODO: This is pretty hacky...
		//       Calls the old set_mouse() with the current flags
		//       and mode.  We can't call the new one because it's
		//       virtual and we aren't constructed yet.
		//       Ideally this would disable the mouse if !supports(MOUSE)
		t->flags_ = flags_;
		t->set_mouse(mouse_mode);
	}

	// Create from sbbsptr* and Terminal*, ie: Create a copy
	Terminal(sbbs_t *sbbsptr, Terminal *t) : row{t->row}, column{t->column},
	    rows{t->rows}, cols{t->cols}, tabstop{t->tabstop}, lastcrcol{t->lastcrcol}, 
	    cterm_version{t->cterm_version}, cterm_fork{t->cterm_fork}, audio_apc{t->audio_apc},
	    audio_files{t->audio_files}, sixel{t->sixel}, ppm{t->ppm}, jxl{t->jxl}, decscs{t->decscs},
	    colors{t->colors}, palette_ext{t->palette_ext},
	    palette{t->palette}, palette_known{t->palette_known}, palette_rgb{t->palette_rgb},
	    palette_level{t->palette_level}, fade_in_ms{t->fade_in_ms},
	    fade_cleared{t->fade_cleared}, pulse_color{t->pulse_color}, pulse_period{t->pulse_period},
	    pulse_start{t->pulse_start}, pulse_last{t->pulse_last},
	    pulse_rgb{t->pulse_rgb}, pulse_entry{t->pulse_entry}, ext_colors_used{t->ext_colors_used}, row_colors{t->row_colors}, lncntr{t->lncntr}, latr{t->latr}, lbuf_col{t->lbuf_col}, lbuf_id{t->lbuf_id}, lbuf_overwrite{t->lbuf_overwrite}, curatr{t->curatr},
	    lbuflen{t->lbuflen}, cur_output_rate{t->cur_output_rate}, saved_output_rate{t->saved_output_rate},
	    rate_suspended{t->rate_suspended}, mouse_mode{t->mouse_mode}, pause_hotspot{t->pause_hotspot},
	    optimize_gotoxy{t->optimize_gotoxy}, suspend_lbuf{t->suspend_lbuf}, insert_shown{t->insert_shown},
	    mouse_hotspots{listPtrInit(0)}, sbbs{sbbsptr}, flags_{get_flags(t->sbbs)},
	    savedlines{listPtrInit(0)} {}

	virtual ~Terminal()
	{
		listPtrFree(mouse_hotspots);
		listPtrFree(savedlines);
	}

	// Was ansi()
	virtual const char *attrstr(unsigned atr) {
		return "";
	}

	// Was ansi() and ansi_attr()
	virtual char* attrstr(unsigned atr, unsigned curatr, char* str, size_t strsz) {
		if (strsz > 0)
			str[0] = 0;
		return str;
	}

	// Records the current colors as on the screen (when a character is drawn, if 'fg')
	virtual void mark_colors_used(bool fg) {}

	virtual bool getdims() {
		return false;
	}

	virtual bool getxy(unsigned* x, unsigned* y) {
		if (x)
			*x = column + 1;
		if (y)
			*y = row + 1;
		return true;
	}

	virtual bool gotoxy(unsigned x, unsigned y) {
		return false;
	}

	/*
	 * TODO: These start at zero, but gotoxy starts at 1
	 */
	virtual bool gotox(unsigned x) {
		return gotoxy(x + 1, row + 1);
	}

	virtual bool gotoy(unsigned y) {
		return gotoxy(column + 1, y + 1);
	}

	// Was ansi_save
	virtual bool save_cursor_pos() {
		return false;
	}

	// Was ansi_restore
	virtual bool restore_cursor_pos() {
		return false;
	}

	virtual void carriage_return() {
		sbbs->term_out('\r');
	}

	virtual void line_feed(unsigned count = 1) {
		for (unsigned i = 0; i < count; i++) {
			sbbs->term_out('\n');
			if (sbbs->line_delay)
				SLEEP(sbbs->line_delay);
		}
	}

	/*
	 * Destructive backspace.
	 */
	virtual void backspace(unsigned int count = 1) {
		for (unsigned i = 0; i < count; i++) {
			if (column > 0)
				sbbs->term_out("\b \b");
			else
				break;
		}
	}

	virtual void newline(unsigned count = 1, bool no_bg_attr = false) {
		// TODO: Original version did not increment row or lncntr
		//       It recursed through outchar()
		int saved_attr = curatr;
		// A pause can run a global hot key's module, which can replace (and
		// delete) this object: use only sbbs->term after one
		sbbs_t* sbbs = this->sbbs;
		if (no_bg_attr && (curatr & BG_LIGHTGRAY)) { // Don't allow background colors to bleed when scrolling
			sbbs->attr(LIGHTGRAY);
		}
		for (unsigned i = 0; i < count; i++) {
			sbbs_t::newline_pause np = sbbs->pause_before_newline();
			if (np == sbbs_t::NEWLINE_ABORTED)
				break;
			sbbs->term->carriage_return();
			sbbs->term->line_feed();
			if (np == sbbs_t::NEWLINE_PAUSE_AFTER) {
				sbbs->term->lncntr = sbbs->term->rows - 1;
				sbbs->check_pause();
			}
		}
		sbbs->attr(saved_attr);
	}

	virtual void clearscreen() {
		screen_cleared();
		sbbs->term_out(FF);
		lastcrcol = 0;
	}

	virtual void cleartoeos() {}
	virtual void cleartoeol() {
		unsigned int col = column;
		cursor_right(cols - col);
		cursor_left(column - col);
	}
	virtual void clearline() {
		unsigned saved_lastcrcol = lastcrcol;
		carriage_return();
		cleartoeol();
		lastcrcol = saved_lastcrcol;
	}

	virtual void cursor_home() {}
	virtual void cursor_up(unsigned count = 1) {}
	virtual void cursor_down(unsigned count = 1) {
		line_feed(count);
	}

	virtual void cursor_right(unsigned count = 1) {
		for (unsigned i = 0; i < count; i++) {
			if (column < (cols - 1))
				sbbs->term_out(' ');
			else
				break;
		}
	}

	virtual void cursor_left(unsigned count = 1) {
		for (unsigned i = 0; i < count; i++) {
			if (column > 0)
				sbbs->term_out('\b');
			else
				break;
		}
	}
	virtual void set_output_rate(enum output_rate speed) {}

	/* True while output is inside a DCS/OSC/PM/APC control string. */
	virtual bool in_control_string() { return false; }

	/* True when no control sequence is in progress. */
	virtual bool parser_idle() { return true; }

	/* True while output is inside an ANSI music string. */
	virtual bool in_music_string() { return false; }

	/* SyncTERM paces every wire byte against the emulated rate, so a
	   bulk control string must not be sent under it. */
	void suspend_output_rate() {
		if (rate_suspended || cur_output_rate == output_rate_unlimited)
			return;
		saved_output_rate = cur_output_rate;
		set_output_rate(output_rate_unlimited);
		rate_suspended = true;
	}
	void restore_output_rate() {
		if (!rate_suspended)
			return;
		set_output_rate(saved_output_rate);
		rate_suspended = false;
	}

	virtual uint print_cols(int mode) {
		uint cols = this->cols;
		if ((mode & P_80COLS) && cols > 80)
			cols = 80;
		return cols;
	}
	virtual void center(const char *instr, int mode = 0) {
		sbbs_t* sbbs = this->sbbs; // expanding @-codes or pausing may replace this object: see newline()
		uint cols = print_cols(mode);
		char *str = strdup(instr);
		truncsp(str);
		// Only P_UTF8 affects the width of what bputs() prints here: the
		// xattr code sets bstrlen() knows about are consumed by putmsg(), not bputs()
		const char* measured = str;
		char expanded[256];
		if ((mode & P_ATCODES) && strchr(str, '@') != NULL) {
			int pmode = mode;
			measured = sbbs->expand_atcodes(str, expanded, sizeof expanded, /* msg: */ NULL, &pmode, /* measure: */ true);
		}
		size_t len = sbbs->term->bstrlen(measured, mode & P_UTF8);
		sbbs->term->carriage_return();
		if (len < cols)
			sbbs->term->cursor_right((cols - len) / 2);
		sbbs->bputs(str, mode);
		free(str);
		sbbs->term->newline();
	}

	/****************************************************************************/
	/* Returns the printed columns from 'str' accounting for Ctrl-A codes       */
	/* Stops before exceeding 'max_cols' printed columns, never splitting a     */
	/* multi-byte sequence; the number of bytes consumed is returned through    */
	/* 'bytes' (when not NULL).                                                 */
	/****************************************************************************/
	virtual size_t bstrlen(const char *str, int mode = 0, size_t max_cols = SIZE_MAX, size_t* bytes = NULL)
	{
		const char* org = str;
		str = sbbs->auto_utf8(str, mode);
		size_t      count = 0;
		const char* end = str + strlen(str);
		while (str < end) {
			int len = 1;
			if (*str == CTRL_A) {
				str++;
				if (*str == 0 || *str == 'Z')    // EOF
					break;
				if (*str == '[') { // CR
					size_t next = bstrlen(str + 1, mode);
					if (next > count)
						count = next;
					break;
				}
				if (*str == ']') // LF
					break;
				else if (*str == '<' && count) // ND-Backspace
					count--;
				else if (*str == '/' && count) // Conditional newline
					break;
			} else if ((mode & P_PCBOARD) && *str == '@' && *(str + 1) == 'X' && IS_UPPERHEXDIGIT(*(str + 2)) && IS_UPPERHEXDIGIT(*(str + 3))) {
				len = 4;
			} else if ((mode & P_WILDCAT) && *str == '@' && IS_UPPERHEXDIGIT(*(str + 1)) && IS_UPPERHEXDIGIT(*(str + 2)) && *(str + 3) == '@') {
				len = 4;
			} else if ((mode & P_RENEGADE) && *str == '|' && IS_DIGIT(*(str + 1)) && IS_DIGIT(*(str + 2))) {
				len = 3;
			} else if ((mode & P_CELERITY) && *str == '|' && IS_ALPHA(*(str + 1))) {
				len = 2;
			} else if ((mode & P_WWIV) && *str == CTRL_C && IS_DIGIT(*(str + 1))) {
				len = 2;
			} else if (((*str) & 0x80) && (mode & P_UTF8)) {
				enum unicode_codepoint codepoint = UNICODE_UNDEFINED;
				len = utf8_getc(str, end - str, &codepoint);
				if (len < 1)
					break;
				size_t width = unicode_width(codepoint, sbbs->unicode_zerowidth);
				if (count + width > max_cols)
					break;
				count += width;
			} else if (*str == '\b') {
				if (count)
					count--;
			} else if (*str == '\r') {
				size_t next = bstrlen(str + 1, mode);
				if (next > count)
					count = next;
				break;
			} else if (*str == '\n')
				break;
			else {
				if (count + 1 > max_cols)
					break;
				count++;
			}
			str += len;
		}
		if (bytes != NULL)
			*bytes = str - org;
		return count;
	}

	// TODO: backfill?
	virtual const char* type() {
		return "DUMB";
	}

	virtual void set_mouse(unsigned flags) {}

	/*
	 * Returns true if the caller should send the char, false if
	 * this function handled it (ie: via term_out(), or stripping it)
	 */
	virtual bool parse_output(char ch) {
		if (utf8_increment(ch))
			return true;

		switch (ch) {
			case 0:  // NUL (has no CP437 glyph)
				return charset() == CHARSET_CP437;

			// Printable glyphs in CP437 (e.g. card suits, arrows), otherwise
			// zero-width characters we likely shouldn't send
			case 1:  // SOH
			case 2:  // STX
			case 3:  // ETX
			case 4:  // EOT
			case 5:  // ENQ
			case 6:  // ACK
			case 11: // VT - May be supported... TODO
			case 14: // SO (7-bit) or LS1 (8-bit)
			case 15: // SI (7-bit) or LS0 (8-bit)
			case 16: // DLE
			case 17: // DC1 / XON
			case 18: // DC2
			case 19: // DC3 / XOFF
			case 20: // DC4
			case 21: // NAK
			case 22: // SYN
			case 23: // STB
			case 24: // CAN
			case 25: // EM
			case 26: // SUB
			case 28: // FS
			case 29: // GS
			case 30: // RS
			case 31: // US
				if (charset() != CHARSET_CP437)
					return false;
				inc_column();
				return true;

			// Zero-width characters we want to pass through
			case 27: // ESC - This one is especially troubling, but we need to pass it for ANSI detection
				return true;
			case 7:  // BEL
				// Does not go into lbuf...
				return true;

			// Specials
			case 8:  // BS
				if (column)
					dec_column();
				return true;
			case 9:	// TAB
				// TODO: This makes the position unknown
				if (column < (cols - 1)) {
					inc_column();
					while ((column < (cols - 1)) && (column % 8))
						inc_column();
				}
				return true;
			case 10: // LF
				inc_row();
				return true;
			case 12: // FF
				// TODO: This makes the position unknown
				set_row();
				set_column();
				return true;
			case 13: // CR
				lastcrcol = column;
				if (sbbs->console & CON_CR_CLREOL)
					cleartoeol();
				set_column();
				return true;

			// Everything else is assumed one byte wide
			default:
				inc_column();
				return true;
		}
		return false;
	}

	/*
	 * Returns true if inkey() should return the value of ch
	 * Returns false if inkey() should parse as a ctrl character.
	 * 
	 * If ch is a sequence introducer, this should parse the whole
	 * sequence.  If the whole sequence can be replaced with a single
	 * control character, ch should be updated to that character, and
	 * the function should return true.
	 * 
	 * This can add additional characters by using ungetkeys? with
	 * insert as true.  However, to avoid infinite loops, when the
	 * first key this translates to is itself a control character,
	 * ch should be update to that one, and this should return true.
	 * 
	 * Will replace ch with a TERM_KEY_* or CTRL_*, value if it
	 * returns true.
	 * 
	 * ch is the control character that was received.
	 * mode is the mode passed to the inkey() call that received ch
	 */
	virtual bool parse_input_sequence(char& ch, int mode) { return false; }

	virtual bool saveline() {
		struct savedline line;
		line.beg_attr = latr;
		line.end_attr = curatr;
		line.column = column;
		snprintf(line.buf, sizeof(line.buf), "%.*s", lbuflen, lbuf);
		if (listPushNodeData(savedlines, &line, sizeof(line)) == NULL) {
			lbuflen = 0;
			return false;
		}
		saved_marquees.push_back(save_marquees());
		lbuflen = 0;
		return true;
	}

	virtual bool restoreline() {
		struct savedline* line = (struct savedline*)listPopNode(savedlines);
		if (line == NULL)
			return false;
		// Moved insert_indicator() to first to avoid messing
		// up the line buffer with it.
		// Now behaves differently on line 1 (where we should
		// never actually see it)
		insert_indicator();
		sbbs->attr(line->beg_attr);
		// Switch from rputs to term_out()
		// This way we don't need to re-encode
		lbuflen = 0;
		unsigned start_row = row;
		unsigned start_column = column;
		sbbs->term_out(line->buf);
		curatr = line->end_attr;
		sbbs->curatr = line->end_attr; // or the next attr() may send nothing
		if (!saved_marquees.empty()) {
			restore_marquees(std::move(saved_marquees.back()), start_column, start_row);
			saved_marquees.pop_back();
		}
		free(line);
		return true;
	}

	virtual bool can_highlight() {
		return false;
	}

	virtual bool can_move() {
		return false;
	}

	virtual bool can_mouse() {
		return false;
	}

	virtual bool is_monochrome() {
		return true;
	}

	virtual void updated() {}

	void clear_hotspots(void);
	void scroll_hotspots(unsigned count);
	uint16_t colors_used() const;
	int      unused_ext_color() const;
	void mark_row_colors(uint16_t colors);
	void clear_row_colors(uint16_t colors = 0);
	void scroll_row_colors(unsigned count);
	void drawn(unsigned width = 1);
	void erased(unsigned y, unsigned from, unsigned to);
	void add_marquee(marquee m);
	std::vector<marquee> save_marquees();
	void restore_marquees(std::vector<marquee> saved, unsigned x, unsigned y);

	struct mouse_hotspot* add_hotspot(struct mouse_hotspot* spot);
	struct mouse_hotspot* add_hotspot(char cmd, bool hungry = true, unsigned minx = HOTSPOT_CURRENT_X, unsigned maxx = HOTSPOT_CURRENT_X, unsigned y = HOTSPOT_CURRENT_Y);
	struct mouse_hotspot* add_hotspot(int num, bool hungry = true, unsigned minx = HOTSPOT_CURRENT_X, unsigned maxx = HOTSPOT_CURRENT_X, unsigned y = HOTSPOT_CURRENT_Y);
	struct mouse_hotspot* add_hotspot(uint num, bool hungry = true, unsigned minx = HOTSPOT_CURRENT_X, unsigned maxx = HOTSPOT_CURRENT_X, unsigned y = HOTSPOT_CURRENT_Y);
	struct mouse_hotspot* add_hotspot(const char* cmd, bool hungry = true, unsigned minx = HOTSPOT_CURRENT_X, unsigned maxx = HOTSPOT_CURRENT_X, unsigned y = HOTSPOT_CURRENT_Y);
	struct mouse_hotspot* add_pause_hotspot(char cmd);
	void remove_hotspot(const struct mouse_hotspot*);
	void inc_row(unsigned count = 1);
	void inc_column(unsigned count = 1);
	void dec_row(unsigned count = 1);
	void dec_column(unsigned count = 1);
	void set_row(unsigned val = 0);
	void set_column(unsigned val = 0);
	void move_to(unsigned x, unsigned y);
	bool find_cursor();
	void check_rip_reset();
	void cond_newline();
	void cond_blankline();
	void cond_contline();
	bool supports(unsigned cmp_flags);
	bool supports_any(unsigned cmp_flags);
	uint32_t charset();
	const char *charset_str();
	char *cterm_version_str(char *str, size_t strsz);
	list_node_t *find_hotspot(unsigned x, unsigned y);
	bool handle_mouse_move(unsigned x, unsigned y, char& ch);
	uint32_t flags(bool raw = false);
	void update_mouse_support();
	void screen_cleared();
	void insert_indicator();
	char *attrstr(unsigned newattr, char *str, size_t strsz);
	bool utf8_increment(unsigned char ch);
};

void update_terminal(sbbs_t *sbbsptr, Terminal *term);
void update_terminal(sbbs_t *sbbsptr);

#endif /* __cplusplus */

#endif /* TERMINAL_H */
