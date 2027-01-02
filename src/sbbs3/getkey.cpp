/* Synchronet single-key console functions */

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
#include "telnet.h" // TELNET_GA
#include "unicode.h"
#include "utf8.h"

/****************************************************************************/
/* Waits for remote or local user to hit a key. Inactivity timer is checked */
/* and hangs up if inactive for 4 minutes. Returns key hit, or uppercase of */
/* key hit if mode&K_UPPER or key out of KEY BUFFER. Does not print key.    */
/* Called from functions all over the place.                                */
// While a mnemonics prompt's command words are read: the terminal reports
// mouse movement (any-event tracking, if mouse reporting is on and that isn't
// already), so that moving the pointer onto a word selects it (see
// sbbs_t::mnebar_hover())
struct hover_tracking {
	sbbs_t*                      sbbs; // not its 'term', which may be replaced (and deleted) while waiting for a key
	bool                         on{false};
	const std::vector<lightbar>* saved_words;
	hover_tracking(sbbs_t* s, const std::vector<lightbar>* words, bool active = true) : sbbs(s), saved_words(s->term->hover_words) {
		if (!active)
			return;
		Terminal* term = sbbs->term;
		if (term->mouse_mode != MOUSE_MODE_OFF && !(term->mouse_mode & MOUSE_MODE_ANY)) {
			term->set_mouse(term->mouse_mode | MOUSE_MODE_ANY);
			on = true;
		}
		term->hover_words = words;
	}
	~hover_tracking() {
		Terminal* term = sbbs->term;
		term->hover_words = saved_words;
		if (on && (term->mouse_mode & MOUSE_MODE_ANY))
			term->set_mouse(term->mouse_mode & ~MOUSE_MODE_ANY);
	}
};

#define SPIN_STYLES     (SpinningCursor9 - SpinningCursor0 + 1)
#define SPIN_FRAMES_MAX 64
#define SPIN_MS         200    // default time per frame

struct spin_frame {
	char cp437;
	char utf8[UTF8_MAX_LEN + 1];    // empty: send the CP437 character
};

/****************************************************************************/
/* The frames of a spinning cursor: each character of 'str' (CP437, or		*/
/* UTF-8 when the string is valid UTF-8), with @U+code@ for a Unicode		*/
/* character, optionally with a CP437 fallback as in display files			*/
/* (@U+code:c@, @U+code,hex@ or @U+code!hex@).								*/
/* A leading @SPINDELAY:ms[:fallback_ms]@ sets the time per frame		*/
/* (fallback_ms: when the terminal shows a CP437 fallback instead of a		*/
/* Unicode frame).															*/
/* Returns 0 when a frame can't be shown in one column of the terminal.		*/
/****************************************************************************/
static size_t spin_frames(const char* str, bool utf8, spin_frame* frame, size_t max, unsigned* ms)
{
	bool     is_utf8 = !str_is_ascii(str) && utf8_str_is_valid(str);
	bool     fallback = false;
	unsigned frame_ms = SPIN_MS;
	unsigned fallback_ms = 0;
	size_t   n = 0;

	if (strncmp(str, "@SPINDELAY:", 11) == 0) {
		char* tp;
		frame_ms = strtoul(str + 11, &tp, 10);
		if (*tp == ':')
			fallback_ms = strtoul(tp + 1, &tp, 10);
		if (*tp != '@')
			return 0;
		str = tp + 1;
	}
	if (frame_ms < 20 || frame_ms > 2000)
		frame_ms = SPIN_MS;
	if (fallback_ms < 20 || fallback_ms > 2000)
		fallback_ms = frame_ms;

	while (*str != '\0' && n < max) {
		enum unicode_codepoint codepoint = UNICODE_UNDEFINED;
		char                   cp437 = 0;
		if (strncmp(str, "@U+", 3) == 0) {
			char* tp;
			codepoint = (enum unicode_codepoint)strtoul(str + 3, &tp, 16);
			if (*tp == ':' && tp[1] != '\0' && tp[1] != '@') {
				cp437 = tp[1];
				tp += 2;
			} else if (*tp == ',' || *tp == '!') {
				bool equivalent = (*tp == '!');
				cp437 = (char)strtoul(tp + 1, &tp, 16);
				if (equivalent && unicode_to_cp437(codepoint) != 0)
					cp437 = unicode_to_cp437(codepoint);
			} else
				cp437 = unicode_to_cp437(codepoint);
			if (*tp != '@')
				return 0;
			str = tp + 1;
		} else if (is_utf8 && (*str & 0x80)) {
			int len = utf8_getc(str, strlen(str), &codepoint);
			if (len < 1)
				return 0;
			cp437 = unicode_to_cp437(codepoint);
			str += len;
		} else
			cp437 = *str++;
		spin_frame& f = frame[n++];
		f = {};
		f.cp437 = cp437;
		if (utf8 && codepoint != UNICODE_UNDEFINED) {
			if (unicode_width(codepoint, 0) != 1
			    || utf8_putc(f.utf8, sizeof f.utf8 - 1, codepoint) < 1)
				return 0;
		} else if (cp437 == 0)
			return 0;
		else if (codepoint != UNICODE_UNDEFINED)
			fallback = true;
	}
	if (ms != NULL)
		*ms = fallback ? fallback_ms : frame_ms;
	return n;
}

/****************************************************************************/
/****************************************************************************/
char sbbs_t::getkey(int mode)
{
	switch (getkey_last) {
		case TERM_KEY_UP: case TERM_KEY_DOWN: case TERM_KEY_LEFT: case TERM_KEY_RIGHT:
		case TERM_KEY_HOME: case TERM_KEY_END: case TERM_KEY_PAGEUP: case TERM_KEY_PAGEDN:
		case TERM_KEY_HOVER: case '\t':
			if (spin_style >= 0)
				break;  // moving a lightbar: the same spinning cursor
		// fall-through
		default:
		{   // a style this terminal can show; an empty one is not used
			spin_frame frame[SPIN_FRAMES_MAX];
			int        style[SPIN_STYLES];
			int        styles = 0;
			bool       utf8 = (term->charset() == CHARSET_UTF8);
			for (int i = 0; i < SPIN_STYLES; ++i) {
				if (spin_frames(text[SpinningCursor0 + i], utf8, frame, SPIN_FRAMES_MAX, NULL) > 0)
					style[styles++] = i;
			}
			spin_style = styles > 0 ? style[sbbs_random(styles)] : -1;
		}
	}
	getkey_last = getkey_wait(mode);
	// Not for each character typed in a string
	if (term->rip_buttons && getkey_last != 0 && !(mode & K_GETSTR))
		term->check_rip_reset();
	return getkey_last;
}

char sbbs_t::getkey_wait(int mode)
{
	uchar  ch, coldkey;
	uint   c = sbbs_random(5);
	time_t last_telnet_cmd = 0;

	spin_frame frame[SPIN_FRAMES_MAX];
	size_t     frames = 0;
	unsigned   spin_ms = SPIN_MS;

	if (term->fade_in_ms || term->palette_level < 256)
		palette_settle();   // never wait for a key with the screen faded out
	end_login_pause();

	if (online == ON_REMOTE && !input_thread_running)
		online = FALSE;
	if (!online) {
		YIELD();    // just in case someone is looping on getkey() when they shouldn't
		return 0;
	}
	clearabort();
	if ((sys_status & SS_USERON || action == NODE_DFLT) && !(mode & (K_GETSTR | K_NOSPIN)))
		mode |= (useron.misc & SPIN);
	if (!animation())
		mode &= ~K_SPIN;
	if (mode & K_SPIN) {
		if (spin_style >= 0)
			frames = spin_frames(text[SpinningCursor0 + spin_style], term->charset() == CHARSET_UTF8
			                     , frame, SPIN_FRAMES_MAX, &spin_ms);
		if (frames == 0)
			mode &= ~K_SPIN;
	}
	// A terminal may draw a Unicode frame wider than one column (as its font
	// has it), so return to the spinner's column rather than backspacing
	bool     spin_moves = false;
	unsigned spin_x = 0;
	for (size_t i = 0; i < frames; ++i) {
		if (frame[i].utf8[0] != '\0')
			spin_moves = term->can_move();
	}
	auto spin_goto = [&](unsigned x) {
		bool optimize_gotoxy = term->optimize_gotoxy;
		term->optimize_gotoxy = false;  // the cursor isn't where it's tracked after a wide frame
		term->move_to(x, term->row);
		term->optimize_gotoxy = optimize_gotoxy;
	};
	auto spin_erase = [&]() {
		if (spin_moves) {
			spin_goto(spin_x);
			// and the next column, should the frame have been wide
			bputs(spin_x + 2 < term->cols ? "  " : " ");
			spin_goto(spin_x);
			return;
		}
#if defined SPINNING_CURSOR_OVER_HARDWARE_CURSOR
		bputs(" \b");
#else
		term->backspace();
#endif
	};
	reset_pause();
	getkey_last_activity = time(NULL);
	if ((mode & K_LIGHTBAR) && term->mnebar_sel < 0)
		mnebar_select_default(term->mnebars, term->mnebar_sel);
	hover_tracking hover(this, nullptr, (mode & K_LIGHTBAR) && !term->mnebars.empty());
	spin_x = term->column;
#if !defined SPINNING_CURSOR_OVER_HARDWARE_CURSOR
	if (mode & K_SPIN)
		outchar(' ');
#endif
	do {
		if (sys_status & SS_ABORT) {
			if (mode & K_SPIN)
				spin_erase();
			return 0;
		}

		if (mode & K_SPIN) {
			const spin_frame& f = frame[(c++) % frames];
			if (spin_moves)
				spin_goto(spin_x);
#if !defined SPINNING_CURSOR_OVER_HARDWARE_CURSOR
			else
				outchar('\b');
#endif
			if (*f.utf8 != '\0')
				term_out(f.utf8);
			else
				outchar(f.cp437);
#if defined SPINNING_CURSOR_OVER_HARDWARE_CURSOR
			if (spin_moves)
				spin_goto(spin_x);
			else
				outchar('\b');
#else
			if (spin_moves)
				spin_goto(spin_x + 1);
#endif
		}
		if (term->pulse_color >= 0 || !term->marquees.empty()) {
			uint64_t until = xp_timer64() + (mode & K_SPIN ? spin_ms : 1000);
			do {
				palette_pulse_step();
				marquee_step();
				ch = inkey(mode & ~K_LIGHTBAR, 50);
			} while (ch == 0 && online && !(sys_status & SS_ABORT) && xp_timer64() < until);
		} else
			ch = inkey(mode & ~K_LIGHTBAR, mode & K_SPIN ? spin_ms : 1000);
		if (sys_status & SS_ABORT)
			continue;   // erase the spinning cursor (above) before returning
		now = time(NULL);
		if (ch) {
			if (ch == TERM_KEY_HOVER && !term->hover_cmd.empty()) {
				if ((mode & K_LIGHTBAR) && mnebar_hover(term->mnebars, term->mnebar_sel))
					continue;
				if (hover.on) {    // (reported only for this prompt)
					term->hover_cmd.clear();
					continue;
				}
			}
			if ((mode & K_LIGHTBAR) && !term->mnebars.empty()) {
				if (ch == '\t' && !(cfg.ctrlkey_passthru & (1 << CTRL_I)) && !mnebar_has_cmd(term->mnebars, '\t'))
					ch = TERM_KEY_RIGHT;    // Tab acts as Right-arrow unless it is a command key
				if (ch == TERM_KEY_LEFT || ch == TERM_KEY_RIGHT) {
					if (mode & K_SPIN)
						spin_erase();
					mnebar_move(term->mnebars, term->mnebar_sel, ch);
					continue;
				}
				if (mnebar_choose(term->mnebars, term->mnebar_sel, (char*)&ch, mode)) {
					if (mode & K_SPIN)
						spin_erase();
					return ch;
				}
				if (!term->click_sounded && mnebar_has_cmd(term->mnebars, ch))
					lightbar_sound(LightbarHotKeySound);
			}
			if (mode & K_NUMBER && IS_PRINTABLE(ch) && !IS_DIGIT(ch))
				continue;
			if (mode & K_ALPHA && IS_PRINTABLE(ch) && !IS_ALPHA(ch))
				continue;
			if (mode & K_NOEXASC && ch & 0x80)
				continue;
			if (mode & K_SPIN)
				spin_erase();
			if (mode & K_COLD && ch > ' ' && useron.misc & COLDKEYS) {
				if (mode & K_UPPER)
					outchar(toupper(ch));
				else
					outchar(ch);
				while ((coldkey = inkey(mode & ~K_LIGHTBAR, 1000)) == 0 && online && !(sys_status & SS_ABORT))
					;
				term->backspace();
				if (coldkey == BS || coldkey == DEL)
					continue;
				if (coldkey > ' ')
					ungetkey(coldkey);
			}
			if (mode & K_UPPER)
				return toupper(ch);
			return ch;
		}
		if (sys_status & SS_USERON && !(sys_status & SS_LCHAT))
			gettimeleft();
		else if (online && now - answertime > SEC_LOGON && !(sys_status & SS_LCHAT)) {
			console &= ~CON_PASSWORD;
			bputs(text[TakenTooLongToLogon]);
			hangup();
		}
		if (sys_status & SS_USERON && online && (timeleft / 60) < (5 - timeleft_warn)
		    && !useron_is_sysop() && !(sys_status & SS_LCHAT)) {
			timeleft_warn = 5 - (timeleft / 60);
			term->saveline();
			attr(LIGHTGRAY);
			bprintf(text[OnlyXminutesLeft]
			        , ((ushort)timeleft / 60) + 1, (timeleft / 60) ? "s" : nulstr);
			term->restoreline();
		}

		if (!(startup->options & BBS_OPT_NO_TELNET_GA)
		    && now != last_telnet_cmd && now - getkey_last_activity >= 60 && !((now - getkey_last_activity) % 60)) {
			// Let's make sure the socket is up
			// Sending will trigger a socket d/c detection
			send_telnet_cmd(TELNET_GA, 0);
			last_telnet_cmd = now;
		}

		time_t inactive = now - getkey_last_activity;
		if (online == ON_REMOTE && !(console & CON_NO_INACT)
		    && ((cfg.inactivity_warn && inactive >= cfg.max_getkey_inactivity * (cfg.inactivity_warn / 100.0))
		        || inactive >= cfg.max_getkey_inactivity)) {
			if ((sys_status & SS_USERON) && inactive < cfg.max_getkey_inactivity && *text[AreYouThere] != '\0') {
				term->saveline();
				bputs(text[AreYouThere]);
			}
			else
				bputs(text[InactivityAlert]);
			while (!inkey(K_NONE, 100) && online && now - getkey_last_activity < cfg.max_getkey_inactivity) {
				now = time(NULL);
			}
			if (now - getkey_last_activity >= cfg.max_getkey_inactivity) {
				if (online == ON_REMOTE) {
					console &= ~CON_PASSWORD;
				}
				bputs(text[CallBackWhenYoureThere]);
				logline(LOG_NOTICE, nulstr, "Maximum user input inactivity exceeded");
				hangup();
				return 0;
			}
			if ((sys_status & SS_USERON) && *text[AreYouThere] != '\0') {
				attr(LIGHTGRAY);
				term->carriage_return();
				term->cleartoeol();
				term->restoreline();
			}
			getkey_last_activity = now;
		}

	} while (online);

	return 0;
}


// The kind of element at the start of a mnemonics() string, and its length
enum mnemonic_token {
	MNE_TEXT,           // a displayed character
	MNE_KEY,            // ~X: command key X (hungry mouse hot-spot)
	MNE_STRICT_KEY,     // `X: command key X (strict mouse hot-spot)
	MNE_ENTER,          // ~ followed by a control character: Enter hot-spot
	MNE_CTRL_A,         // Ctrl-A code
	MNE_EOF,            // Ctrl-AZ
};

static enum mnemonic_token mnemonic_scan(const char* p, size_t* len)
{
	*len = 1;
	if (p[0] == '~') {
		if (p[1] == '\0')
			return MNE_ENTER;
		*len = 2;
		return (p[1] < ' ') ? MNE_ENTER : MNE_KEY;
	}
	if (p[0] == '`' && p[1] != '\0') {
		*len = 2;
		return MNE_STRICT_KEY;
	}
	if (p[0] == CTRL_A && p[1] != '\0') {
		*len = 2;
		return (p[1] == 'Z') ? MNE_EOF : MNE_CTRL_A;
	}
	return MNE_TEXT;
}

static bool mnemonic_word_char(char ch)
{
	return IS_ALPHANUMERIC(ch) || ch == '-' || ch == '\'' || ch == '_' || (ch & 0x80);
}

// Whether 'str' (just past an opening delimiter) is one word, with at most
// one command key, and the 'close' delimiter: a "[Default]" word, what the
// Enter key does
static bool mnemonic_bracketed_word(const char* str, char close)
{
	bool   key = false;
	bool   text = false;
	size_t len;

	for (; *str != '\0'; str += len) {
		switch (mnemonic_scan(str, &len)) {
			case MNE_CTRL_A:
				break;
			case MNE_KEY:
			case MNE_STRICT_KEY:
				if (key)
					return false;
				key = true;
				break;
			case MNE_TEXT:
				if (*str == close)
					return key || text;
				if (!mnemonic_word_char(*str))
					return false;
				text = true;
				break;
			default:
				return false;
		}
	}
	return false;
}

// A command word of a mnemonics() string: the word containing a command key,
// or the [bracketed] default word (between 'delims', when two characters),
// as a range of the string
struct mnemonic_word {
	size_t start;
	size_t end;
	char   cmd;                     // command key, or CR for the default word
};

static std::vector<mnemonic_word> mnemonic_words(const char* str, const char* delims)
{
	std::vector<mnemonic_word> words;
	mnemonic_word              word{};
	bool                       in_word = false;
	char                       key = 0;
	bool                       dflt = false;
	size_t                     len;
	bool                       use_delims = delims != NULL && strlen(delims) == 2;

	auto end_word = [&]() {
		if (in_word && (key || dflt)) {
			word.cmd = dflt ? '\r' : key;
			words.push_back(word);
		}
		in_word = false;
		key = 0;
		dflt = false;
	};
	auto extend = [&](size_t l) {
		if (!in_word) {
			in_word = true;
			word.start = l;
		}
		word.end = l + len;
	};

	for (size_t l = 0; str[l] != '\0'; l += len) {
		switch (mnemonic_scan(str + l, &len)) {
			case MNE_EOF:
				end_word();
				return words;
			case MNE_CTRL_A:
				break;
			case MNE_KEY:
			case MNE_STRICT_KEY:
				if (key)
					end_word();
				key = str[l + 1];
				extend(l);
				break;
			case MNE_ENTER:
				end_word();
				break;
			case MNE_TEXT:
				if (mnemonic_word_char(str[l]))
					extend(l);
				else {
					end_word();
					if (use_delims && str[l] == delims[0]
					    && mnemonic_bracketed_word(str + l + 1, delims[1]))
						dflt = true;
				}
				break;
		}
	}
	end_word();
	return words;
}

// A selected command word without a configured (attr.ini mnebar) attribute
static uint reversed_attr(uint atr)
{
	uint fg = atr & 0x07;
	uint bg = (atr >> 4) & 0x07;

	if (fg == bg)
		return BG_LIGHTGRAY | BLACK;
	return (fg << 4) | bg;
}

/****************************************************************************/
/* Outputs a string highlighting characters preceded by a tilde             */
/****************************************************************************/
void sbbs_t::mnemonics(const char *instr, int mode)
{
	char   keys[128] = "";
	size_t l;
	size_t len;

	// The [default] word of the last prompt, if a navigation key left it
	// selected (see mnebar_choose()): selected again, without a flash, if
	// this is the same prompt redisplayed in the same place
	lightbar shown{};
	if (term->mnebar_sel >= 0 && term->mnebar_sel < (int)term->mnebars.size()
	    && term->mnebars[term->mnebar_sel].cmd[0] == CR)
		shown = term->mnebars[term->mnebar_sel];
	term->mnebars.clear();
	term->mnebar_sel = -1;
	mode |= P_WORDWRAP; // A prompt too long for the line continues on the next at a word boundary
	if (!strchr(instr, '~')) {
		mnestr = instr;
		bputs(instr, mode);
		return;
	}
	bool ctrl_a_codes = contains_ctrl_a_attr(instr);
	if (!ctrl_a_codes) {
		const char* last = lastchar(instr);
		if (instr[0] == '@' && *last == '@' && strchr(instr + 1, '@') == last && strchr(instr, ' ') == NULL) {
			mnestr = instr;
			bputs(instr, mode);
			return;
		}
	}

	mneattr_low = cfg.color[clr_mnelow];
	mneattr_high = cfg.color[clr_mnehigh];
	mneattr_cmd = cfg.color[clr_mnecmd];
	mnebar_ctrl_a = ctrl_a_codes;

	char str[256];
	expand_atcodes(instr, str, sizeof str, /* msg: */ NULL, &mode);
	mnebar_pmode = mode;
	l = 0L;
	attr(mneattr_low);

	bool                       use_bars = term->can_highlight() && term->can_move();
	std::vector<mnemonic_word> words = mnemonic_words(str, text[MnemonicDefaultDelimiters]);
	size_t                     w = 0;
	bool                       in_word = false;
	lightbar                   bar{};
	char                       last_text = 0;   // the last character of text displayed (0: a command key)

	auto end_word = [&]() {
		const mnemonic_word& word = words[w];
		if (term->row == bar.y && term->column > bar.x) {
			if (word.cmd == '\r')
				term->add_hotspot('\r', /* hungry: */ false, bar.x, term->column - 1, bar.y);
			bool dupe = false;
			for (const auto& b : term->mnebars) {
				if (b.cmd[0] == word.cmd)
					dupe = true;
			}
			if (use_bars && !dupe) {
				bar.cmd = word.cmd;
				bar.width = term->column - bar.x;
				bar.text.assign(str + word.start, word.end - word.start);
				// A lone command key (e.g. the Q of "or Q to Quit") is hard to
				// see as a bar: include the spaces around it in the highlight
				if (word.end - word.start != 2 || str[word.start] == CTRL_A)
					bar.pad_left = false;
				bar.pad_right = false;
				for (size_t n = l; bar.pad_left && str[n] != '\0';) {
					size_t nlen;
					enum mnemonic_token nt = mnemonic_scan(str + n, &nlen);
					if (nt == MNE_CTRL_A) {
						n += nlen;
						continue;
					}
					bar.pad_right = (nt == MNE_TEXT && str[n] == ' ');
					break;
				}
				if (!bar.pad_right)
					bar.pad_left = false;
				term->mnebars.push_back(bar);
			}
		}
		in_word = false;
		++w;
	};

	bool word_start = true;
	while (str[l]) {
		if (in_word && l >= words[w].end)
			end_word();
		if (mode & P_WORDWRAP) {    // Before a mnemonic word's position is recorded (below)
			if (str[l] == ' ' || str[l] == '\t' || str[l] == '\r' || str[l] == '\n')
				word_start = true;
			else if (str[l] != CTRL_A) {
				if (word_start)
					wrap_before_word(str + l, mode, /* mnemonic: */ true);
				word_start = false;
			}
		}
		if (!in_word && w < words.size() && l >= words[w].start) {
			in_word = true;
			bar.x = term->column;
			bar.y = term->row;
			bar.attr = curatr;
			bar.pad_left = bar.x > 0 && last_text == ' ';
		}
		enum mnemonic_token token = mnemonic_scan(str + l, &len);
		if (token == MNE_EOF)
			break;
		switch (token) {
			case MNE_ENTER:
				term->add_hotspot('\r', /* hungry: */ true);
				l += len;
				break;
			case MNE_KEY:
			case MNE_STRICT_KEY:
			{
				const char* delims = text[token == MNE_KEY ? MnemonicKeyDelimiters : MnemonicStrictKeyDelimiters];
				bool        bracket = !term->can_highlight() && strlen(delims) == 2;
				if (bracket)
					outchar(delims[0]);
				l++;
				if (strchr(keys, str[l]))
					lprintf(LOG_WARNING, "Duplicate mnemonic key '%c' in string: %s", str[l], instr);
				else if (strlen(keys) < sizeof keys - 1)
					snprintf(keys + strlen(keys), sizeof(keys) - strlen(keys), "%c", str[l]);
				if (!ctrl_a_codes)
					attr(mneattr_high);
				term->add_hotspot(str[l], /* hungry: */ token == MNE_KEY);
				outchar(str[l]);
				l++;
				if (bracket)
					outchar(delims[1]);
				if (!ctrl_a_codes)
					attr(mneattr_low);
				last_text = 0;
				break;
			}
			case MNE_CTRL_A:
				ctrl_a(str[l + 1]);
				l += len;
				break;
			default:
				if ((str[l] & 0x80) && (mode & P_UTF8)) {
					if (term->charset() == CHARSET_UTF8)
						term_out(str[l++]);
					else
						l += print_utf8_as_cp437(str + l, strlen(str + l));
				} else {
					last_text = str[l];
					outchar(str[l++]);
				}
				break;
		}
	}
	if (in_word)
		end_word();
	if (!ctrl_a_codes)
		attr(mneattr_cmd);
	term->mnebar_x = term->column;
	term->mnebar_y = term->row;
	if (!shown.cmd.empty()) {
		for (size_t b = 0; b < term->mnebars.size(); ++b) {
			const lightbar& bar = term->mnebars[b];
			if (bar.cmd[0] == CR && bar.x == shown.x && bar.y == shown.y && bar.text == shown.text) {
				mnebar_draw(bar, true);
				term->mnebar_sel = (int)b;
			}
		}
	}
}

/****************************************************************************/
/* Redisplays a command word of the last mnemonics() prompt, selected or not */
/****************************************************************************/
void sbbs_t::mnebar_draw(const lightbar& bar, bool selected)
{
	unsigned x = term->column;
	unsigned y = term->row;
	uint     saved_attr = curatr;
	size_t   len;

	term->move_to(bar.x - (bar.pad_left ? 1 : 0), bar.y);
	if (selected)
		attr(cfg.color[clr_mnebar] ? cfg.color[clr_mnebar] : reversed_attr(bar.attr));
	else
		attr(bar.attr);
	if (bar.pad_left)
		outchar(' ');
	bool glint = selected && cfg.color[clr_glint] && glint_start();
	for (const char* p = bar.text.c_str(); *p != '\0'; p += len) {
		switch (mnemonic_scan(p, &len)) {
			case MNE_CTRL_A:
				if (!selected)
					ctrl_a(p[1]);
				break;
			case MNE_KEY:
			case MNE_STRICT_KEY:
				if (!selected && !mnebar_ctrl_a)
					attr(mneattr_high);
				outchar(p[1]);
				if (!selected && !mnebar_ctrl_a)
					attr(mneattr_low);
				break;
			case MNE_TEXT:
				if ((*p & 0x80) && (mnebar_pmode & P_UTF8)) {
					if (term->charset() == CHARSET_UTF8)
						term_out(*p);
					else if ((len = print_utf8_as_cp437(p, strlen(p))) < 1)
						len = 1;
				} else
					outchar(*p);
				break;
			default:
				break;
		}
	}
	if (bar.pad_right)
		outchar(' ');
	if (glint)
		glint_end(cfg.color[clr_glint]);
	term->move_to(x, y);
	attr(saved_attr);
}

// Selects (highlights) the [default] command word, if there is one
void sbbs_t::mnebar_select_default(std::vector<lightbar>& bars, int& sel)
{
	for (size_t b = 0; b < bars.size(); ++b) {
		if (bars[b].cmd[0] == CR) {
			sel = (int)b;
			mnebar_draw(bars[sel], true);
		}
	}
}

// Returns true if any command word of the bars has the specified command key:
// for the [default] word (whose command is Enter), the key marked in its text too
bool sbbs_t::mnebar_has_cmd(const std::vector<lightbar>& bars, char key)
{
	for (const lightbar& bar : bars) {
		if (bar.cmd.empty())
			continue;
		if (toupper(bar.cmd[0]) == toupper(key))
			return true;
		if (bar.cmd[0] != CR)
			continue;
		size_t len;
		for (const char* p = bar.text.c_str(); *p != '\0'; p += len) {
			enum mnemonic_token token = mnemonic_scan(p, &len);
			if ((token == MNE_KEY || token == MNE_STRICT_KEY) && toupper(p[1]) == toupper(key))
				return true;
		}
	}
	return false;
}

// Moves the selection for a Left or Right arrow key, wrapping at the ends
void sbbs_t::mnebar_move(std::vector<lightbar>& bars, int& sel, char key)
{
	int count = (int)bars.size();

	if (sel >= count)
		sel = -1;
	if (sel >= 0)
		mnebar_draw(bars[sel], false);
	int was = sel;
	if (sel < 0)
		sel = (key == TERM_KEY_LEFT) ? count - 1 : 0;
	else
		sel = (sel + ((key == TERM_KEY_LEFT) ? count - 1 : 1)) % count;
	mnebar_draw(bars[sel], true);
	if (sel != was)
		lightbar_sound(LightbarMoveSound);
}

// Any other key clears the selection, except that a navigation key leaves
// the [default] word selected (the caller is likely to stay at, or
// redisplay, the same prompt: unselecting it would flash); Enter becomes
// the selected word's command key (returns true)
// For TERM_KEY_HOVER: when the mouse pointer moved onto one of the command
// words, selects it (returns true)
bool sbbs_t::mnebar_hover(std::vector<lightbar>& bars, int& sel)
{
	if (!term->hover_word)
		return false;
	for (size_t b = 0; b < bars.size(); ++b) {
		if (bars[b].cmd != term->hover_cmd)
			continue;
		if (sel != (int)b) {
			if (sel >= 0 && sel < (int)bars.size())
				mnebar_draw(bars[sel], false);
			sel = (int)b;
			mnebar_draw(bars[sel], true);
			lightbar_sound(LightbarHoverSound);
		}
		term->hover_cmd.clear();
		term->hover_word = false;
		return true;
	}
	return false;
}

bool sbbs_t::mnebar_choose(std::vector<lightbar>& bars, int& sel, char* ch, int mode)
{
	bool chosen = false;

	if (sel < 0 || sel >= (int)bars.size()) {
		sel = -1;
		return false;
	}
	if (bars[sel].cmd[0] == CR) {
		switch (*ch) {
			case TERM_KEY_UP:
			case TERM_KEY_DOWN:
			case TERM_KEY_HOME:
			case TERM_KEY_END:
			case TERM_KEY_PAGEUP:
			case TERM_KEY_PAGEDN:
			case TERM_KEY_HOVER:
				return false;
		}
	}
	mnebar_draw(bars[sel], false);
	if (*ch == CR) {
		*ch = bars[sel].cmd[0];
		if (mode & K_UPPER)
			*ch = toupper(*ch);
		chosen = true;
		if (!term->click_sounded)
			lightbar_sound(LightbarChooseSound);
	}
	sel = -1;
	return chosen;
}

/****************************************************************************/
/* Prompts user for Y or N (yes or no) and CR is interpreted as a Y         */
/* Returns true for Yes or false for No                                     */
/* Called from quite a few places                                           */
// Display a question prompt (text string) when no Confirm/Deny Prompt module
// was run: the question's leading new-lines and conditional blank line are
// displayed first, so that they precede the whole prompt (as in yesnobar)
void sbbs_t::question_prompt(const char* fmt, int mode)
{
	size_t skip = 0;

	while (strncmp(question + skip, "\r\n", 2) == 0) {
		term->newline();
		skip += 2;
	}
	if (strncmp(question + skip, "\x01?", 2) == 0) {
		bputs("\x01?", mode);
		skip += 2;
	}
	memmove(question, question + skip, strlen(question + skip) + 1);
	bprintf(mode | P_WORDWRAP, fmt, question);
}

/****************************************************************************/
bool sbbs_t::yesno(const char *str, int mode)
{
	char ch;

	if (*str == 0)
		return true;
	SAFECOPY(question, str);
	sync();
	bool invoked;
	// The module returns the answer (CONFIRM_YES or CONFIRM_NO), or 0 when
	// it stuffed the answer key instead (the legacy interface)
	int answer = exec_mod(&cfg.confirm_mod, &invoked, "%d %d", CONFIRM_YES, mode);
	if (!invoked || answer < 0)
		question_prompt(text[YesNoQuestion], mode);
	while (online) {
		bool aborted = (sys_status & SS_ABORT) != 0;
		if (aborted)
			ch = no_key();
		else if (answer == CONFIRM_YES)
			ch = yes_key();
		else if (answer == CONFIRM_NO)
			ch = no_key();
		else
			ch = getkey(K_UPPER | K_COLD);
		if (ch == yes_key() || ch == CR) {
			if (bputs(text[Yes], mode) && !(mode & P_NOCRLF))
				term->newline();
			if (!(mode & P_SAVEATR))
				attr(LIGHTGRAY);
			reset_pause();
			return true;
		}
		if (ch == no_key()) {
			if (bputs(text[aborted ? AbortedAnswer : No], mode) && !(mode & P_NOCRLF))
				term->newline();
			if (!(mode & P_SAVEATR))
				attr(LIGHTGRAY);
			reset_pause();
			return false;
		}
	}
	return true;
}

/****************************************************************************/
/* Prompts user for N or Y (no or yes) and CR is interpreted as a N         */
/* Returns true for No or false for Yes                                     */
/****************************************************************************/
bool sbbs_t::noyes(const char *str, int mode)
{
	char ch;

	if (*str == 0)
		return true;
	SAFECOPY(question, str);
	sync();
	bool invoked;
	// The module returns the answer (CONFIRM_YES or CONFIRM_NO), or 0 when
	// it stuffed the answer key instead (the legacy interface)
	int answer = exec_mod(&cfg.deny_mod, &invoked, "%d %d", CONFIRM_NO, mode);
	if (!invoked || answer < 0)
		question_prompt(text[NoYesQuestion], mode);
	while (online) {
		bool aborted = (sys_status & SS_ABORT) != 0;
		if (aborted)
			ch = no_key();
		else if (answer == CONFIRM_YES)
			ch = yes_key();
		else if (answer == CONFIRM_NO)
			ch = no_key();
		else
			ch = getkey(K_UPPER | K_COLD);
		if (ch == no_key() || ch == CR) {
			if (bputs(text[aborted ? AbortedAnswer : No], mode) && !(mode & P_NOCRLF))
				term->newline();
			if (!(mode & P_SAVEATR))
				attr(LIGHTGRAY);
			reset_pause();
			return true;
		}
		if (ch == yes_key()) {
			if (bputs(text[Yes], mode) && !(mode & P_NOCRLF))
				term->newline();
			if (!(mode & P_SAVEATR))
				attr(LIGHTGRAY);
			reset_pause();
			return false;
		}
	}
	return true;
}

/****************************************************************************/
/* Waits for remote or local user to hit a key among 'keys'.				*/
/* If 'keys' is NULL, *any* non-numeric key is valid input.					*/
/* 'max' is non-zero, allow that a decimal number input up to that size		*/
/* and return the value OR'd with 0x80000000.								*/
/* default mode value is K_UPPER											*/
/****************************************************************************/
int sbbs_t::getkeys(const char *keys, uint max, int mode)
{
	char  str[81]{};
	uchar ch, n = 0, c = 0;
	uint  i = 0;
	bool  chosen = false;           // selected with the lightbar

	if (keys != NULL) {
		SAFECOPY(str, keys);
	}
	// The command words of the mnemonics() prompt the cursor is still at the
	// end of, unless the arrow keys are among this prompt's command keys
	// With K_LIGHTBAR, the arrow keys keep their meaning as command keys of
	// the prompt (or of the list it belongs to) until Tab moves the focus to
	// the command words: Left, Right and Tab then select among them, Enter
	// chooses the selected one and any other key returns the focus
	bool                  focus_mode = (mode & K_LIGHTBAR) != 0;
	mode &= ~K_LIGHTBAR;
	std::vector<lightbar> bars;
	int                   sel = -1;
	if (term->row == term->mnebar_y && term->column == term->mnebar_x
	    && (focus_mode || (strchr(str, TERM_KEY_LEFT) == NULL && strchr(str, TERM_KEY_RIGHT) == NULL))) {
		for (const auto& bar : term->mnebars) {
			char cmd = bar.cmd[0];
			if (mode & K_UPPER)
				cmd = toupper(cmd);
			if (keys == NULL ? !IS_DIGIT(cmd)
			    : (strchr(str, cmd) != NULL || (cmd == CR && max)))
				bars.push_back(bar);
		}
	}
	term->mnebar_sel = -1;
	if (!focus_mode) {
		term->mnebars.clear();
		mnebar_select_default(bars, sel);
	}
	hover_tracking hover(this, &bars, !bars.empty());
	while (online) {
		ch = getkey(mode);
		if (ch == TERM_KEY_HOVER && !term->hover_cmd.empty()) {
			// A command word: selected, unless the focus is on a caller's list
			// that takes hover keys itself (to move the focus first, as with Tab)
			if (!bars.empty() && n == 0
			    && (!focus_mode || sel >= 0 || strchr(str, TERM_KEY_HOVER) == NULL)
			    && mnebar_hover(bars, sel))
				continue;
			if (!focus_mode || strchr(str, ch) == NULL) {
				term->hover_cmd.clear();
				continue;
			}
		}
		if (focus_mode && !bars.empty() && n == 0) {
			if (ch == '\t' && !(cfg.ctrlkey_passthru & (1 << CTRL_I)) && !mnebar_has_cmd(bars, '\t')
			    && strchr(str, '\t') == NULL) {
				// The word after the [default] one, else the first
				int dflt = -1;
				for (size_t b = 0; b < bars.size(); ++b) {
					if (bars[b].cmd[0] == CR)
						dflt = (int)b;
				}
				if (sel >= 0)
					mnebar_move(bars, sel, TERM_KEY_RIGHT);
				else {
					sel = (dflt + 1) % (int)bars.size();
					mnebar_draw(bars[sel], true);
					lightbar_sound(LightbarMoveSound);
				}
				continue;
			}
			if (sel >= 0) {
				if (ch == TERM_KEY_LEFT || ch == TERM_KEY_RIGHT) {
					mnebar_move(bars, sel, ch);
					continue;
				}
				if (ch != CR) {     // the focus returns to the caller's list
					mnebar_draw(bars[sel], false);
					sel = -1;
				}
			}
			chosen = mnebar_choose(bars, sel, (char*)&ch, mode);
		} else if (!bars.empty() && n == 0) {
			if (ch == '\t' && !(cfg.ctrlkey_passthru & (1 << CTRL_I)) && !mnebar_has_cmd(bars, '\t') && strchr(str, '\t') == NULL)
				ch = TERM_KEY_RIGHT;    // Tab acts as Right-arrow unless it is a command key
			if (ch == TERM_KEY_LEFT || ch == TERM_KEY_RIGHT) {
				mnebar_move(bars, sel, ch);
				continue;
			}
			chosen = mnebar_choose(bars, sel, (char*)&ch, mode);
		}
		if (max && ch > 0x7f)  /* extended ascii chars are digits to isdigit() */
			continue;
		if (sys_status & SS_ABORT) {   /* return -1 if Ctrl-C hit */
			if (!(mode & (K_NOECHO | K_NOCRLF))) {
				attr(LIGHTGRAY);
				term->newline();
			}
			reset_pause();
			return -1;
		}
		if (ch && !n && ((keys == NULL && !IS_DIGIT(ch)) || (strchr(str, ch)))) {  /* return character if in string */
			if (!chosen && !term->click_sounded && mnebar_has_cmd(bars, ch))
				lightbar_sound(LightbarHotKeySound);
			if (ch > ' ') {
				if (!(mode & K_NOECHO))
					outchar(ch);
				if ((useron.misc & COLDKEYS) && !chosen) {
					while (online && !(sys_status & SS_ABORT)) {
						c = getkey(0);
						if (c == CR || c == BS || c == DEL)
							break;
					}
					if (sys_status & SS_ABORT) {
						if (!(mode & (K_NOECHO | K_NOCRLF))) {
							term->newline();
						}
						return -1;
					}
					if (c == BS || c == DEL) {
						if (!(mode & K_NOECHO))
							term->backspace();
						continue;
					}
				}
				if (!(mode & (K_NOECHO | K_NOCRLF))) {
					attr(LIGHTGRAY);
					term->newline();
				}
				reset_pause();
			}
			return ch;
		}
		if (ch == CR && max) {             /* return 0 if no number */
			if (!(mode & (K_NOECHO | K_NOCRLF))) {
				attr(LIGHTGRAY);
				term->newline();
			}
			reset_pause();
			if (n) {
				if (!bars.empty() && !term->click_sounded)
					lightbar_sound(LightbarHotKeySound);
				return i | 0x80000000L;    /* return number plus high bit */
			}
			return 0;
		}
		if ((ch == BS || ch == DEL) && n) {
			if (!(mode & K_NOECHO))
				term->backspace();
			i /= 10;
			n--;
		}
		else if (max && IS_DIGIT(ch) && (i * 10) + (ch & 0xf) <= max && (ch != '0' || n)) {
			i *= 10;
			n++;
			i += ch & 0xf;
			if (!(mode & K_NOECHO))
				outchar(ch);
			if (i * 10 > max && !(useron.misc & COLDKEYS) && keybuf_level() < 1) {
				if (!(mode & (K_NOECHO | K_NOCRLF))) {
					attr(LIGHTGRAY);
					term->newline();
				}
				reset_pause();
				if (!bars.empty() && !term->click_sounded)
					lightbar_sound(LightbarHotKeySound);
				return i | 0x80000000L;
			}
		}
	}
	return -1;
}

/****************************************************************************/
/* Returns the Quit key: the first letter of the (translatable) Quit text,	*/
/* or, while command keys are declared, that letter resolved against them	*/
/* (0 when no letter is available)											*/
/****************************************************************************/
char sbbs_t::quit_key()
{
	if (cmd_keys_declared)
		return cur_quit_key;
	return toupper((uchar)*text[Quit]);
}

/****************************************************************************/
/* Declares (or with NULL/"", clears) the current prompt's command keys		*/
/****************************************************************************/
void sbbs_t::set_cmd_keys(const char* keys)
{
	if (keys == nullptr || *keys == '\0') {
		cmd_keys_declared = false;
		cur_cmd_keys[0] = '\0';
		return;
	}
	SAFECOPY(cur_cmd_keys, keys);
	strupr(cur_cmd_keys);
	cmd_keys_declared = true;
	char quit = toupper((uchar)*text[Quit]);
	if (quit != '\0' && strchr(cur_cmd_keys, quit) == NULL)
		cur_quit_key = quit;
	else if (strchr(cur_cmd_keys, 'Q') == NULL)
		cur_quit_key = 'Q';
	else {
		cur_quit_key = 0;
		lprintf(LOG_ERR, "No Quit key available: '%s' and 'Q' are both command keys (%s), language '%s'"
		        , text[Quit], cur_cmd_keys, useron.lang);
	}
}

/****************************************************************************/
/* Appends the Quit key (if there is one) to a getkeys() key list			*/
/****************************************************************************/
void sbbs_t::add_quit_key(char* keys, size_t size)
{
	char   quit = quit_key();
	size_t len = strlen(keys);

	if (quit != 0 && len + 1 < size) {
		keys[len] = quit;
		keys[len + 1] = '\0';
	}
}

cmd_keys_scope::cmd_keys_scope(sbbs_t* sbbs, const char* keys)
	: sbbs(sbbs), saved_declared(sbbs->cmd_keys_declared), saved_quit_key(sbbs->cur_quit_key)
{
	SAFECOPY(saved_keys, sbbs->cur_cmd_keys);
	sbbs->set_cmd_keys(keys);
}

cmd_keys_scope::~cmd_keys_scope()
{
	SAFECOPY(sbbs->cur_cmd_keys, saved_keys);
	sbbs->cmd_keys_declared = saved_declared;
	sbbs->cur_quit_key = saved_quit_key;
}

/****************************************************************************/
/* Prints PAUSE message and waits for a key stoke                           */
/* 'more' is true for the pause before more output on a full screen         */
/* Returns false if aborted by user											*/
/****************************************************************************/
const char* sbbs_t::pause_prompt(bool more)
{
	// MorePrompt names the abort key: not for output that can't be aborted
	return (more && !output_noabort && *text[MorePrompt]) ? text[MorePrompt] : text[Pause];
}

// The prompt's @-codes print other than their own length (e.g. @PULSE@ prints
// nothing, @NOCHAR@ one character), so measure what they expand to
size_t sbbs_t::pause_prompt_width(bool more)
{
	const char* prompt = pause_prompt(more);
	char        expanded[256];
	int         mode = 0;

	if (strchr(prompt, '@') != NULL)
		prompt = expand_atcodes(prompt, expanded, sizeof expanded, /* msg: */ NULL, &mode, /* measure: */ true);
	return term->bstrlen(prompt, mode);
}

bool sbbs_t::pause(bool set_abort, bool more)
{
	const char* prompt = pause_prompt(more);
	char   ch;
	uint   tempattrs = term->curatr; /* was lclatr(-1) */
	int    l = K_UPPER;
	size_t len;

	if ((sys_status & SS_ABORT) || pause_inside)
		return false;
	if (console & CON_ECHO_OFF) // in hidden (e.g. level-gated) text: the prompt would be hidden too
		return true;
	pause_inside = true;
	const bool displayed = text_displayed;  // the prompt, or a message received, isn't part of the text
	reset_pause();
	if (online == ON_REMOTE)
		rioctl(IOFI);
	term->pause_hotspot = term->add_pause_hotspot('\r');
	int      pulse_color = term->pulse_color;
	unsigned pulse_period = term->pulse_period;
	uint32_t pulse_rgb = term->pulse_rgb;
	len = pause_prompt_width(more);
	// The prompt is erased, so its colors must not stay counted as on screen
	// (where they'd steer the next @PULSE@ to another color)
	unsigned prompt_row = term->row;
	uint16_t prompt_row_colors = prompt_row < term->row_colors.size() ? term->row_colors[prompt_row] : 0;
	bputs(prompt);
	if (sys_status & SS_USERON && !(useron.misc & (NOPAUSESPIN)))
		l |= K_SPIN;
	ch = getkey(l);
	if (term->pulse_color != pulse_color) {   // the prompt's @PULSE@
		palette_pulse(-1);
		term->pulse_color = pulse_color;
		term->pulse_period = pulse_period;
		term->pulse_rgb = pulse_rgb;
	}
	if (term->pause_hotspot) {
		term->remove_hotspot(term->pause_hotspot);
		term->pause_hotspot = nullptr;
	}
	bool aborted = (ch == no_key() || ch == quit_key() || (sys_status & SS_ABORT));
	if (set_abort && aborted)
		sys_status |= SS_ABORT;
	if (prompt[0] != '@') {
		term->backspace(len);
		if (term->row == prompt_row && prompt_row < term->row_colors.size())
			term->row_colors[prompt_row] = prompt_row_colors;
	}
	getnodedat(cfg.node_num, &thisnode);
	nodesync();
	attr(tempattrs);
	if (ch == TERM_KEY_DOWN) // down arrow == display one more line
		term->lncntr = term->rows - 2;
	text_displayed = displayed;
	pause_inside = false;
	return !aborted;
}

/****************************************************************************/
/* Puts a character into the input buffer                                   */
/****************************************************************************/
bool sbbs_t::ungetkey(char ch, bool insert)
{
	char dbg[2] = {};
#if 0   /* this way breaks ansi_getxy() */
	RingBufWrite(&inbuf, (uchar*)&ch, sizeof(uchar));
#else
	if (keybuf_space()) {
		char* p = c_escape_char(ch);
		if (p == NULL) {
			dbg[0] = ch;
			p = dbg;
		}
		lprintf(LOG_DEBUG, "%s key into keybuf: %02X (%s)", insert ? "insert" : "append", ch, p);
		if (insert) {
			if (keybufbot == 0)
				keybufbot = KEY_BUFSIZE - 1;
			else
				keybufbot--;
			keybuf[keybufbot] = ch;
		} else {
			keybuf[keybuftop++] = ch;
			if (keybuftop == KEY_BUFSIZE)
				keybuftop = 0;
		}
		return true;
	}
	lprintf(LOG_WARNING, "No space in keyboard input buffer");
	return false;
#endif
}

/****************************************************************************/
/* Puts a string into the input buffer										*/
/****************************************************************************/
bool sbbs_t::ungetkeys(const char* str, bool insert)
{
	size_t i;

	for (i = 0; str[i] != '\0'; i++) {
		if (!ungetkey(str[i], insert))
			return false;
	}
	return true;
}

size_t sbbs_t::keybuf_space(void)
{
	return sizeof(keybuf) - (keybuf_level() + 1);
}

size_t sbbs_t::keybuf_level(void)
{
	if (keybufbot > keybuftop)
		return (sizeof(keybuf) - keybufbot) + keybuftop;
	return keybuftop - keybufbot;
}
