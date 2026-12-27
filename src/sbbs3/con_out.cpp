/* Synchronet console output routines */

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
#include "utf8.h"
#include "unicode.h"
#include "petdefs.h"
#include "cp437defs.h"
#include "atcode_format.h"
#include <math.h>

char* sbbs_t::auto_utf8(const char* str, int& mode)
{
	// If the string starts with a UTF-8 BOM, set P_UTF8 mode and skip the BOM
	if (strncmp(str, "\xEF\xBB\xBF", 3) == 0) {
		mode |= P_UTF8;
		return (char*)str + 3;
	}
	if (mode & P_AUTO_UTF8) {
		if (!str_is_ascii(str) && utf8_str_is_valid(str))
			mode |= P_UTF8;
	}
	return (char*)str;
}

/****************************************************************************/
/* For P_WORDWRAP: called at the start of a word (str), before printing it. */
/* Starts a new line if the word won't fit on the rest of the current one   */
/* but would fit on a new one. Ctrl-A codes take no columns; with mnemonic, */
/* the '~' and '`' key markers take the columns of any key delimiters       */
/* printed in their place. With atcodes, @-codes are measured by the text   */
/* they print.                                                              */
/****************************************************************************/
void sbbs_t::wrap_before_word(const char* str, int mode, bool mnemonic, bool atcodes)
{
	if (term->column == 0)
		return;
	std::string word;
	char        expanded[256];
	for (const char* p = str; *p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n'; ++p) {
		if (*p == CTRL_A) {
			if (p[1] == '\0' || strchr("/\\[]LZ", p[1]) != NULL) // Line/screen control or EOF: the word ends
				break;
			++p;
			continue;
		}
		if (mnemonic && (*p == '~' || *p == '`') && p[1] > ' ') {
			// Printed as e.g. "(Q)" where the key can't be highlighted (see mnemonics())
			const char* delims = text[*p == '~' ? MnemonicKeyDelimiters : MnemonicStrictKeyDelimiters];
			if (!term->can_highlight() && strlen(delims) == 2) {
				++p;
				word += delims[0];
				word += *p;
				word += delims[1];
			}
			continue;
		}
		word += *p;
	}
	const char* cp = word.c_str();
	if (atcodes && strchr(cp, '@') != NULL) { // Measure what the @-codes print, up to a space in it
		cp = expand_atcodes(cp, expanded, sizeof expanded, /* msg: */ NULL, &mode, /* measure: */ true);
		expanded[strcspn(expanded, " \t\r\n")] = '\0';
	}
	size_t width = term->bstrlen(cp, mode);
	uint   cols = term->print_cols(mode);
	if (width > 0 && width < cols && term->column + width > cols - 1) {
		term->newline();
		if (wrap_indent > 0 && wrap_indent + width < cols)
			term->cursor_right(wrap_indent);
	}
}

/****************************************************************************/
/* Outputs a NULL terminated string locally and remotely (if applicable)    */
/* Handles ctrl-a codes, Telnet-escaping, column & line count, auto-pausing */
/* Supported P_* mode flags:
   P_PETSCII
   P_UTF8
   P_AUTO_UTF8
   P_NOATCODES
   P_TRUNCATE
   P_REMOTE
   P_WORDWRAP (start a word that won't fit on the current line on a new one)
 ****************************************************************************/
int sbbs_t::bputs(const char *str, int mode)
{
	int    i;
	size_t l = 0;

	if ((mode & P_REMOTE) && online != ON_REMOTE)
		return 0;

	if (online == ON_LOCAL)  /* script running as event */
		return lputs(LOG_INFO, str);

	wrap_indent_scope indent_scope(wrap_indent);

	uint cols = term->print_cols(mode);
	if (mode & P_CENTER) {
		size_t len = term->bstrlen(str);
		term->carriage_return();
		if (len < cols)
			term->cursor_right((cols - len) / 2);
	}
	str = auto_utf8(str, mode);
	size_t len = strlen(str);
	bool   word_start = true;
	bool   atcodes = false; // @-codes in str will be expanded when printed
	if ((mode & P_WORDWRAP) && !(mode & P_NOATCODES)) {
		atcodes = (str == mnestr || (mode & P_ATCODES));
		for (i = 0; !atcodes && i < TOTAL_TEXT; i++)
			atcodes = (str == text[i]);
	}
	while (l < len && online) {
		switch (str[l]) {
			case '\b':
			case '\r':
			case '\n':
			case FF:
			case CTRL_A:
				break;
			default: // printing char
				if ((mode & P_TRUNCATE) && term->column >= (cols - 1)) {
					l++;
					continue;
				}
		}
		if (str[l] == CTRL_A && str[l + 1] != 0) {
			l++;
			if (str[l] == 'Z')   /* EOF (uppercase 'Z' only) */
				break;
			if (str[l] == '~') { // Mouse hot-spot (hungry)
				l++;
				if (str[l] >= ' ')
					term->add_hotspot(str[l], /* hungry */ true);
				else
					term->add_hotspot('\r', /* hungry */ true);
				continue;
			}
			if (str[l] == '`' && str[l + 1] >= ' ') { // Mouse hot-spot (strict)
				l++;
				term->add_hotspot(str[l], /* hungry */ false);
				continue;
			}
			ctrl_a(str[l++]);
			continue;
		}
		if (mode & P_WORDWRAP) {
			if (str[l] == ' ' || str[l] == '\t' || str[l] == '\r' || str[l] == '\n') {
				word_start = true;
				// Not into the last column, where the cursor would wrap to column 0
				// (unindented) before the next word is measured
				if ((str[l] == ' ' || str[l] == '\t') && term->column >= cols - 1) {
					l++;
					continue;
				}
			} else {
				if (word_start)
					wrap_before_word(str + l, mode, /* mnemonic: */ false, atcodes);
				word_start = false;
			}
		}
		if (!(mode & P_NOATCODES) && str[l] == '@') {
			if (str == mnestr          /* Mnemonic string or */
			    || (mode & P_ATCODES) /* trusted parameters to formatted string */
				) {
				i = show_atcode(str + l);   /* return 0 if not valid @ code */
				l += i;                   /* i is length of code string */
				if (i)                   /* if valid string, go to top */
					continue;
			}
			for (i = 0; i < TOTAL_TEXT; i++)
				if (str == text[i])
					break;
			if (i < TOTAL_TEXT) {      /* Replacement text */
				i = show_atcode(str + l);
				l += i;
				if (i)
					continue;
			}
		}
		if (mode & P_PETSCII) {
			if (term->charset() == CHARSET_PETSCII)
				term_out(str[l++]);
			else
				petscii_to_ansibbs(str[l++]);
		} else if (str[l] == '\r' && str[l + 1] == '\n') {
			term->newline();
			l += 2;
		} else if ((str[l] & 0x80) && (mode & P_UTF8)) {
			if (term->charset() == CHARSET_UTF8)
				term_out(str[l++]);
			else
				l += print_utf8_as_cp437(str + l, len - l);
		} else
			outchar(str[l++]);
	}
	return l;
}

/* Perform PETSCII terminal output translation (from ASCII/CP437) */
unsigned char cp437_to_petscii(unsigned char ch)
{
	if (IS_ALPHA(ch))
		return ch ^ 0x20;   /* swap upper/lower case */
	switch (ch) {
		case '\1':      return '@';
		case '\x10':    return '>';
		case '\x11':    return '<';
		case '\x18':
		case '\x1e':    return PETSCII_UPARROW;
		case '\x19':
		case '\x1f':    return 'V';
		case '\x1a':    return '>';
		case '|':       return PETSCII_VERTLINE;
		case '\\':      return PETSCII_BACKSLASH;
		case '`':       return PETSCII_BACKTICK;
		case '~':       return PETSCII_TILDE;
		case '_':       return PETSCII_UNDERSCORE;
		case '{':       return '(';
		case '}':       return ')';
		case '\b':      return PETSCII_LEFT;
		case 156:       return PETSCII_BRITPOUND;
		case 251:       return PETSCII_CHECKMARK;
		case 176:       return PETSCII_LIGHTHASH;
		case 177:       return PETSCII_MEDIUMHASH;
		case 178:       return PETSCII_HEAVYHASH;
		case 219:       return PETSCII_SOLID;
		case 220:       return PETSCII_BOTTOMHALF;
		case 221:       return PETSCII_LEFTHALF;
		case 222:       return PETSCII_RIGHTHALF;
		case 223:       return PETSCII_TOPHALF;
		case 254:       return PETSCII_UPRLFTBOX;
		/* Line drawing chars */
		case 186:
		case 179:       return PETSCII_VERTLINE;
		case 205:
		case 196:       return PETSCII_HORZLINE;
		case 206:
		case 215:
		case 216:
		case 197:       return PETSCII_CROSS;
		case 188:
		case 189:
		case 190:
		case 217:       return '\xBD';
		case 201:
		case 213:
		case 214:
		case 218:       return '\xB0';
		case 183:
		case 184:
		case 187:
		case 191:       return '\xAE';
		case 200:
		case 211:
		case 212:
		case 192:       return '\xAD';
		case 198:
		case 199:
		case 204:
		case 195:       return '\xAB';
		case 180:
		case 181:
		case 182:
		case 185:       return '\xB3';
		case 203:
		case 209:
		case 210:
		case 194:       return '\xB2';
		case 202:
		case 207:
		case 208:
		case 193:       return '\xB1';
	}
	if (ch & 0x80)
		return exascii_to_ascii_char(ch);
	return ch;
}

/* Perform PETSCII conversion to ANSI-BBS/CP437 */
int sbbs_t::petscii_to_ansibbs(unsigned char ch)
{
	if ((ch & 0xe0) == 0xc0)   /* "Codes $60-$7F are, actually, copies of codes $C0-$DF" */
		ch = 0x60 | (ch & 0x1f);
	if (IS_ALPHA(ch))
		return outchar(ch ^ 0x20);  /* swap upper/lower case */
	switch (ch) {
		case '\r':                  term->newline();      break;
		case PETSCII_HOME:          term->cursor_home();  break;
		case PETSCII_CLEAR:         return cls();
		case PETSCII_DELETE:        term->backspace();    break;
		case PETSCII_LEFT:          term->cursor_left();  break;
		case PETSCII_RIGHT:         term->cursor_right(); break;
		case PETSCII_UP:            term->cursor_up();    break;
		case PETSCII_DOWN:          term->cursor_down();  break;

		case PETSCII_BRITPOUND:     return outchar((char)156);
		case PETSCII_CHECKMARK:     return outchar((char)251);
		case PETSCII_CHECKERBRD:
		case PETSCII_LIGHTHASH:     return outchar((char)176);
		case 0x7e:
		case PETSCII_MEDIUMHASH:    return outchar((char)177);
		case PETSCII_HEAVYHASH:     return outchar((char)178);
		case PETSCII_SOLID:         return outchar((char)219);
		case PETSCII_BOTTOMHALF:    return outchar((char)220);
		case PETSCII_LEFTHALF:      return outchar((char)221);
		case PETSCII_RIGHTHALF:     return outchar((char)222);
		case PETSCII_TOPHALF:       return outchar((char)223);
		case PETSCII_LWRLFTBOX:
		case PETSCII_LWRRHTBOX:
		case PETSCII_UPRRHTBOX:
		case PETSCII_UPRLFTBOX:     return outchar((char)254);

		/* Line drawing chars */
		case 0x7D:
		case PETSCII_VERTLINE:      return outchar((char)179);
		case PETSCII_HORZLINE:      return outchar((char)196);
		case 0x7B:
		case PETSCII_CROSS:         return outchar((char)197);
		case (uchar)'\xBD':         return outchar((char)217);
		case (uchar)'\xB0':         return outchar((char)218);
		case (uchar)'\xAE':         return outchar((char)191);
		case (uchar)'\xAD':         return outchar((char)192);
		case (uchar)'\xAB':         return outchar((char)195);
		case (uchar)'\xB3':         return outchar((char)180);
		case (uchar)'\xB2':         return outchar((char)194);
		case (uchar)'\xB1':         return outchar((char)193);
		case PETSCII_BLACK:         return attr(BLACK);
		case PETSCII_WHITE:         return attr(WHITE);
		case PETSCII_RED:           return attr(RED);
		case PETSCII_GREEN:         return attr(GREEN);
		case PETSCII_BLUE:          return attr(BLUE);
		case PETSCII_ORANGE:        return attr(MAGENTA);
		case PETSCII_BROWN:         return attr(BROWN);
		case PETSCII_YELLOW:        return attr(YELLOW);
		case PETSCII_CYAN:          return attr(LIGHTCYAN);
		case PETSCII_LIGHTRED:      return attr(LIGHTRED);
		case PETSCII_DARKGRAY:      return attr(DARKGRAY);
		case PETSCII_MEDIUMGRAY:    return attr(CYAN);
		case PETSCII_LIGHTGREEN:    return attr(LIGHTGREEN);
		case PETSCII_LIGHTBLUE:     return attr(LIGHTBLUE);
		case PETSCII_LIGHTGRAY:     return attr(LIGHTGRAY);
		case PETSCII_PURPLE:        return attr(LIGHTMAGENTA);
		case PETSCII_REVERSE_ON:    return attr((curatr & 0x07) << 4);
		case PETSCII_REVERSE_OFF:   return attr(curatr >> 4);
		case PETSCII_FLASH_ON:      return attr(curatr | BLINK);
		case PETSCII_FLASH_OFF:     return attr(curatr & ~BLINK);
		default:
			if (ch & 0x80)
				return bprintf("#%3d", ch);
			return outchar(ch);
		case PETSCII_UPPERLOWER:
		case PETSCII_UPPERGRFX:
			/* Do nothing */
			return 0;
	}
	return 0;
}

// Return length of sequence
size_t sbbs_t::print_utf8_as_cp437(const char* str, size_t len)
{
	if (((*str) & 0x80) == 0) {
		outchar(*str);
		return sizeof(char);
	}
	enum unicode_codepoint codepoint = UNICODE_UNDEFINED;
	len = utf8_getc(str, len, &codepoint);
	if ((int)len < 2) {
		outchar(*str);  // Assume it's a CP437 character
		lprintf(LOG_DEBUG, "Invalid UTF-8 sequence: %02X (error = %d)", (uchar) * str, (int)len);
		return 1;
	}
	for (int i = 1; i < 0x100; i++) {
		if (cp437_unicode_tbl[i]
		    && cp437_unicode_tbl[i] == codepoint) {
			outchar(i);
			return len;
		}
	}
	size_t width = unicode_width(codepoint, unicode_zerowidth);
	char ch = unicode_to_cp437(codepoint);
	if (ch)
		outchar(ch);
	else if (width > 0) { // e.g. U+FE0F takes no column, as bstrlen() counts it
		outchar(CP437_INVERTED_QUESTION_MARK);
		char seq[32] = "";
		for (size_t i = 0; i < len; i++)
			snprintf(seq + strlen(seq), 4, "%02X ", (uchar) * (str + i));
		lprintf(LOG_DEBUG, "Unsupported UTF-8 sequence: %s (U+%X) width=%u", seq, codepoint, (uint)width);
	}
	for (size_t i = 1; i < width; ++i)
		outchar(' ');
	return len;
}


/****************************************************************************/
/* Raw put string (remotely)												*/
/* Performs Telnet IAC escaping												*/
/* Performs charset translations											*/
/* Performs saveline buffering (for restoreline)							*/
/* DOES NOT expand ctrl-A codes, track columns, lines, auto-pause, etc.     */
/****************************************************************************/
size_t sbbs_t::rputs(const char *str, size_t len)
{
	unsigned oldlc = term->lncntr;
	size_t ret = cp437_out(str, len);
	term->lncntr = oldlc;
	return ret;
}

/****************************************************************************/
/* Translated (non-binary) external program output: like rputs(), but a		*/
/* TAB or FF is only translated for terminals that would not otherwise		*/
/* interpret it as the (CP437/ANSI-BBS) program intended (#1513)			*/
/****************************************************************************/
size_t sbbs_t::xtrn_out(const char *str, size_t len)
{
	unsigned oldlc = term->lncntr;
	size_t   l;
	for (l = 0; l < len && online; l++) {
		size_t sent;
		switch (str[l]) {
			case '\t':
				if (term->charset() == CHARSET_PETSCII) {
					// No HT in PETSCII: expand to the 8-column stops the program expects
					sent = 1;
					if ((int)term->column < (int)term->cols - 1) {
						do {
							if (term_out(' ') != 1) {
								sent = 0;
								break;
							}
						} while ((int)term->column < (int)term->cols - 1 && term->column % 8);
					}
				} else
					sent = term_out(str[l]);
				break;
			case FF:
				if (term->charset() == CHARSET_CP437) {
					term->clear_hotspots();
					sent = term_out(str[l]);
				} else
					sent = cp437_out(str[l]);
				break;
			default:
				sent = cp437_out(str[l]);
				break;
		}
		if (sent == 0)
			break;
	}
	term->lncntr = oldlc;
	return l;
}

/*
 * Translates from CP437 to the current encoding and passes the result
 * to term_out()
 * Returns the number of bytes successfully consumed
 */
size_t sbbs_t::cp437_out(const char *str, size_t len)
{
	if (len == SIZE_MAX)
		len = strlen(str);
	for (size_t l = 0; l < len && online; l++) {
		if (cp437_out(str[l]) == 0)
			return l;
	}
	return len;
}

size_t sbbs_t::cp437_out(int ich)
{
	unsigned char ch {static_cast<unsigned char>(ich)};
	if (console & CON_ECHO_OFF)
		return 0;
	if (!online)
		return 0;
	if (ch == '\a' && (sys_status & SS_USERON) && (useron.misc & NO_SOUND))
		return 1;

	// Many of the low CP437 characters will print on many terminals,
	// so we may want to translate some of them.
	// Synchronet specifically has definitions for the following:
	//
	// BEL (0x07) Make a beeping noise
	// BS  (0x08) Move left one character, but do not wrap to
	//            previous line
	// LF  (0x0A) Move down one line, scrolling if on bottom row
	// CR  (0x0D) Move to the first position in the current line
	//
	// Further, the following are expected to be translated
	// earlier and should only arrive here via rputs()
	// TAB (0x09) Expanded to spaces to the next tabstop (defined by
	//            sbbs::tabstop)
	// FF  (0x0C) Clear the screen
	//
	// It is unclear what "should" happen when these arrive here,
	// but it should be consistent, likely they should be expanded.
	switch (ch) {
		case '\b':	// BS
			term->cursor_left();
			return 1;
		case '\t':	// TAB
		{
			int col = term->column;
			if (col < (int)(term->cols - 1) && term->tabstop > 0) {
				int target = col + 1;
				target += (term->tabstop - (target % term->tabstop)) % term->tabstop;
				if (target >= (int)term->cols)
					target = term->cols - 1;
				for (int i = col; i < target; i++)
					term_out(' ');
			}
			return 1;
		}

		case '\n':	// LF
			term->line_feed();
			return 1;
		case '\r':	// CR
			term->carriage_return();
			return 1;
		case FF:	// FF
			term->clearscreen();
			return 1;
	}

	if (glint_capturing && !term->marquee_drawing && ch != '\a') {
		glint_text += (char)ch;
		glint_attrs.push_back(curatr);
	}

	// UTF-8 Note that CP437 control-range codes map to symbols (e.g. 0x01 to
	//       U+263A), so characters below 0x80 go through the table too.
	if (term->charset() == CHARSET_UTF8) {
		// SO terminates ANSI music and must not become U+266B (#1344)
		if (ch != '\a' && !(ch == '\x0e' && term->in_music_string())) {
			char utf8[UTF8_MAX_LEN + 1];
			enum unicode_codepoint codepoint = cp437_unicode_tbl[ch];
			if (codepoint == 0)
				codepoint = static_cast<enum unicode_codepoint>(ch);
			int len = utf8_putc(utf8, sizeof(utf8), codepoint);

			if (len < 1)
				return 0;
			if (term_out(utf8, len) != (size_t)len)
				return 0;
			return 1;
		}
	}
	// PETSCII
	else if (term->charset() == CHARSET_PETSCII) {
		ch = cp437_to_petscii(ch);
		// TODO: This needs to be aware of the current state of reverse...
		//       It could cast sbbs->term to PETSCII_Terminal (ugh)
		if (ch == PETSCII_SOLID) {
			if (term_out(PETSCII_REVERSE_ON) != 1)
				return 0;
		}
		if (term_out(ch) != 1)
			return 0;
		if (ch == PETSCII_SOLID) {
			if (term_out(PETSCII_REVERSE_OFF) != 1)
				return 0;
		}
		return 1;
	}
	// CP437 or US-ASCII
	if ((term->charset() == CHARSET_ASCII) && (ch & 0x80))
		ch = exascii_to_ascii_char(ch);  /* seven bit table */
	if (term_out(ch) != 1)
		return 0;
	return 1;
}

/*
 * Update column, row, line buffer, and line counter
 * Returns the number of bytes consumed
 */
size_t sbbs_t::term_out(const char *str, size_t len)
{
	if (len == SIZE_MAX)
		len = strlen(str);
	for (size_t l = 0; l < len && online; l++) {
		uchar ch = str[l];
		if (!term_out(ch))
			return l;
	}
	return len;
}

size_t sbbs_t::term_out(int ich)
{
	unsigned char ch{static_cast<unsigned char>(ich)};
	if (console & CON_ECHO_OFF)
		return 0;
	if (!online)
		return 0;
	// A sequence starting at this byte begins here in the line buffer.
	if (term->parser_idle())
		term->lbuf_seq_start = term->lbuflen;
	// We do this before parse_output() so parse_output() can
	// prevent \n from ending up at the start of the line buffer.
	if (term->lbuflen < LINE_BUFSIZE && !term->suspend_lbuf
	    && !term->in_control_string()) {
		if (term->lbuflen == 0) {
			term->latr = curatr;
			term->lbuf_col = term->column;
		}
		// Historically, beeps don't go into lbuf
		// hopefully nobody notices and cares, because this would mean
		// that BEL *must* be part of any charset we support... and it's
		// not part of C64 PETSCII.
		term->lbuf[term->lbuflen++] = ch;
	}
	bool send = term->parse_output(ch);
	// restoreline() replays the line buffer, so a control string must not
	// leave its introducer or terminator there: replaying "ESC _" alone
	// opens a string the terminal never sees closed.
	if (term->control_string_ended) {
		term->control_string_ended = false;
		if (term->lbuflen > term->lbuf_seq_start)
			term->lbuflen = term->lbuf_seq_start;
	}
	if (!send)
		return 1;
	if (ch == TELNET_IAC && !(telnet_mode & TELNET_MODE_OFF)) {
		if (outcom(TELNET_IAC))
			return 0;
	}
	if (outcom(ch))
		return 0;
	return 1;
}

/****************************************************************************/
/* Performs printf() using bbs bputs function								*/
/****************************************************************************/
int sbbs_t::bprintf(const char *fmt, ...)
{
	va_list argptr;
	char    sbuf[4096];

	if (strchr(fmt, '%') == NULL)
		return bputs(fmt);
	va_start(argptr, fmt);
	vsnprintf(sbuf, sizeof(sbuf), fmt, argptr);
	sbuf[sizeof(sbuf) - 1] = 0; /* force termination */
	va_end(argptr);
	return bputs(sbuf);
}

/****************************************************************************/
/* Performs printf() using bbs bputs function (with mode)					*/
/****************************************************************************/
static size_t bstrlen_cb(void* cbdata, const char* str, size_t max_cols, size_t* bytes)
{
	return ((Terminal*)cbdata)->bstrlen(str, P_UTF8, max_cols, bytes);
}

int sbbs_t::bprintf(int mode, const char *fmt, ...)
{
	va_list argptr;
	char    sbuf[4096];
	char    fbuf[512];

	if (strchr(fmt, '%') == NULL)
		return bputs(fmt, mode);
	unsigned saved_wrap_indent = wrap_indent;
	if ((mode & (P_WORDWRAP | P_INDENT)) == (P_WORDWRAP | P_INDENT)) {
		// Wrapped lines start at the column of the first formatted value
		std::string prefix(fmt, strcspn(fmt, "%"));
		size_t      nl = prefix.find_last_of('\n');
		if (nl == std::string::npos)
			wrap_indent = term->column + term->bstrlen(prefix.c_str(), mode);
		else
			wrap_indent = term->bstrlen(prefix.c_str() + nl + 1, mode);
	}
	va_start(argptr, fmt);
	if (mode & P_UTF8)
		fmt = fmt_col_widths(fbuf, sizeof fbuf, fmt, argptr, bstrlen_cb, term);
	vsnprintf(sbuf, sizeof(sbuf), fmt, argptr);
	sbuf[sizeof(sbuf) - 1] = 0; /* force termination */
	va_end(argptr);
	int result = bputs(sbuf, mode);
	wrap_indent = saved_wrap_indent;
	return result;
}

/****************************************************************************/
/* Performs printf() using bbs rputs function								*/
/****************************************************************************/
int sbbs_t::rprintf(const char *fmt, ...)
{
	va_list argptr;
	char    sbuf[4096];

	va_start(argptr, fmt);
	vsnprintf(sbuf, sizeof(sbuf), fmt, argptr);
	sbuf[sizeof(sbuf) - 1] = 0; /* force termination */
	va_end(argptr);
	return rputs(sbuf);
}

/****************************************************************************/
/* Performs printf() using bbs term_out functions						*/
/****************************************************************************/
int sbbs_t::term_printf(const char *fmt, ...)
{
	va_list argptr;
	char    sbuf[4096];

	va_start(argptr, fmt);
	vsnprintf(sbuf, sizeof(sbuf), fmt, argptr);
	sbuf[sizeof(sbuf) - 1] = 0; /* force termination */
	va_end(argptr);
	return term_out(sbuf);
}

char* sbbs_t::term_rows(user_t* user, char* str, size_t size)
{
	if (user->rows >= TERM_ROWS_MIN && user->rows <= TERM_ROWS_MAX)
		term->rows = user->rows;
	safe_snprintf(str, size, "%s%d %s", user->rows ? nulstr:text[TerminalAutoDetect], term->rows, text[TerminalRows]);
	return str;
}

char* sbbs_t::term_cols(user_t* user, char* str, size_t size)
{
	if (user->cols >= TERM_COLS_MIN && user->cols <= TERM_COLS_MAX)
		term->cols = user->cols;
	safe_snprintf(str, size, "%s%d %s", user->cols ? nulstr:text[TerminalAutoDetect], term->cols, text[TerminalColumns]);
	return str;
}

/****************************************************************************/
/* Returns verbose description of the terminal type	configuration for user	*/
/****************************************************************************/
char* sbbs_t::term_type(user_t* user, int term, char* str, size_t size)
{
	if (term & PETSCII)
		safe_snprintf(str, size, "%sCBM/PETSCII"
		              , (user->misc & AUTOTERM) ? text[TerminalAutoDetect] : nulstr);
	else
		safe_snprintf(str, size, "%s%s / %s %s%s%s"
		              , (user->misc & AUTOTERM) ? text[TerminalAutoDetect] : nulstr
		              , term_charset(term)
		              , term_type(term)
		              , (term & COLOR) ? (term & ICE_COLOR ? text[TerminalIceColor] : text[TerminalColor]) : text[TerminalMonochrome]
		              , (term & MOUSE) ? text[TerminalMouse] : ""
		              , (term & SWAP_DELETE) ? "DEL=BS" : nulstr);
	truncsp(str);
	return str;
}

/****************************************************************************/
/* Returns short description of the terminal type							*/
/****************************************************************************/
const char* sbbs_t::term_type(int term)
{
	if (term == -1)
		term = this->term->flags();
	if (term & PETSCII)
		return "PETSCII";
	if (term & RIP)
		return "RIP";
	if (term & ANSI)
		return "ANSI";
	return "DUMB";
}

/****************************************************************************/
/* Returns description of the terminal supported character set (charset)	*/
/****************************************************************************/
const char* sbbs_t::term_charset(int term)
{
	if (term == -1)
		return this->term->charset_str();
	if (term & PETSCII)
		return "CBM-ASCII";
	if (term & UTF8)
		return "UTF-8";
	if (term & NO_EXASCII)
		return "US-ASCII";
	return "CP437";
}

/****************************************************************************/
/* For node spying purposes													*/
/****************************************************************************/
bool sbbs_t::update_nodeterm(void)
{
	update_terminal(this);
	str_list_t ini = strListInit();
	iniSetInteger(&ini, ROOT_SECTION, "cols", term->cols, NULL);
	iniSetInteger(&ini, ROOT_SECTION, "rows", term->rows, NULL);
	iniSetString(&ini, ROOT_SECTION, "desc", terminal, NULL);
	iniSetString(&ini, ROOT_SECTION, "type", term_type(), NULL);
	iniSetString(&ini, ROOT_SECTION, "chars", term->charset_str(), NULL);
	iniSetHexInt(&ini, ROOT_SECTION, "flags", term->flags(), NULL);
	iniSetHexInt(&ini, ROOT_SECTION, "mouse", term->mouse_mode, NULL);
	iniSetHexInt(&ini, ROOT_SECTION, "console", console, NULL);
	if (term->cterm_version != 0) {
		char cterm[32];
		iniSetString(&ini, ROOT_SECTION, "cterm", term->cterm_version_str(cterm, sizeof cterm), NULL);
	}
	iniSetBool(&ini, ROOT_SECTION, "audio_files", term->audio_files, NULL);
	iniSetBool(&ini, ROOT_SECTION, "sixel", term->sixel, NULL);
	iniSetBool(&ini, ROOT_SECTION, "ppm", term->ppm, NULL);
	iniSetBool(&ini, ROOT_SECTION, "jxl", term->jxl, NULL);
	iniSetUInteger(&ini, ROOT_SECTION, "colors", term->colors, NULL);
	iniSetBool(&ini, ROOT_SECTION, "palette", term->palette, NULL);

	char  path[MAX_PATH + 1];
	SAFEPRINTF(path, "%sterminal.ini", cfg.node_dir);
	FILE* fp = iniOpenFile(path, /* for_modify: */ TRUE);
	bool  result = false;
	if (fp != NULL) {
		result = iniWriteFile(fp, ini);
		iniCloseFile(fp);
	}
	strListFree(&ini);

	if (mqtt->connected) {
		char str[256];
		char topic[128];
		SAFEPRINTF(topic, "node/%u/terminal", cfg.node_num);
		snprintf(str, sizeof(str), "%u\t%u\t%s\t%s\t%s\t%x\t%x\t%x"
		         , term->cols
		         , term->rows
		         , terminal
		         , term_type()
		         , term->charset_str()
		         , term->flags()
		         , term->mouse_mode
		         , console
		         );
		mqtt_pub_strval(mqtt, TOPIC_BBS, topic, str);
	}
	return result;
}

/*
 * bputs  putmsg
 *   \      /
 *   outchar    rputs
 *      +---------|
 *            cp437_out     outcp
 *                +-----------+
 * putcom      term_out
 *    +-----------+
 *              outcom
 *                |
 *           RingBufWrite
 * 
 * In this model:
 * bputs() and putmsg() call term_out to bypass charset translations
 * (ie: PETSCII and UTF-8 output)
 * 
 * outchar() does tab, FF, rainbow, and auto-pause
 * 
 * rputs() effectively just calls cp437_out() and keeps the line counter
 *         unchanged.  It's used by console.print(), so keeping the
 *         behaviour unchanged may be important.
 * 
 * cp437_out() translates from cp437 to the terminal charset this
 *             specifically includes the control characters
 *             BEL, BS, TAB, LF, FF, CR, and DEL
 * 
 * outcp() calls term_out() if UTF-8 is supported, or bputs() if not
 * 
 * putcom() is used not only for text, but also to send telnet commands.
 *          The use for text could be replaced, but the use for IAC
 *          needs to be unchanged.
 * 
 * term_out() updates column and row, and maintains the line buffer
 * 
 * outcom() and RingBufWrite() are post-IAC expansion
 */

/****************************************************************************/
/* Outputs character														*/
/* Performs charset translations (e.g. EXASCII-to-ASCII, CP437-to-PETSCII)	*/
/* Performs terminal expansions and state parsing (e.g. FF to ESC[2JESC[H)	*/
/* Performs Telnet IAC escaping												*/
/* Performs tab expansion													*/
/* Performs column counting, line counting, and auto-pausing				*/
/* Performs saveline buffering (for restoreline)							*/
/****************************************************************************/
int sbbs_t::outchar(char ch)
{
	if (console & CON_ECHO_OFF)
		return 0;

	if (rainbow_index >= 0) {
		attr(rainbow[rainbow_index]);
		if (rainbow[rainbow_index + 1] == 0) {
			if (rainbow_wrap)
				rainbow_index = 0;
		} else
			++rainbow_index;
	}
	if ((console & CON_PASSWORD) && (uchar)ch >= ' ')
		ch = *text[PasswordChar];

	/*
	 * Auto-pause: once a screenful has been output, pause before anything
	 * scrolls the top line off the screen. Text printed on the last row
	 * scrolls nothing, so a prompt there that waits for input (which resets
	 * the line counter) isn't preceded by a needless pause.
	 */
	if (sys_status & SS_EARLYPAUSE) {
		// Pause before output on the last row (pre-v3.22 behavior)
		if (term->lncntr >= term->rows - 1 && term->column == 0 && ch != '\r' && ch != FF) {
			unsigned lost = term->lncntr - (term->rows - 1);
			term->lncntr = term->rows - 1;
			if (check_pause() && lost)
				lprintf(LOG_DEBUG, "line counter overflowed, %u lines scrolled", lost);
		}
	}
	else if (term->lncntr > term->rows - 1 && term->column == 0 && ch != '\r' && ch != FF) {
		// Already scrolled (e.g. a line wrapped at the right margin):
		// pause on the next pause-eligible line and log a debug message
		unsigned lost = term->lncntr - (term->rows - 1);
		term->lncntr = term->rows - 1;
		if (check_pause())
			lprintf(LOG_DEBUG, "line counter overflowed, %u lines scrolled", lost);
	}
	else if (term->lncntr == term->rows - 1) {
		if (ch == '\n') {
			newline_pause np = pause_after_newline ? NEWLINE_PAUSE_AFTER : pause_before_newline();
			pause_after_newline = false;
			if (np == NEWLINE_ABORTED)
				return 0;
			if (np == NEWLINE_PAUSE_AFTER) {
				cp437_out(ch);
				term->lncntr = term->rows - 1;
				check_pause();
				return 0;
			}
		}
		else if (ch == '\r') {
			// Presumably the end of the row's text, followed by a line feed:
			// pause now, while that text is in the line buffer
			if (term->column > 0) {
				newline_pause np = pause_before_newline();
				if (np == NEWLINE_ABORTED)
					return 0;
				pause_after_newline = (np == NEWLINE_PAUSE_AFTER);
			}
		}
		else if ((uchar)ch >= ' ' && term->column >= term->cols - 1 && term->parser_idle()) {
			// This character wraps to a new line. If the row can't be redrawn,
			// the pause follows the wrap (on the next character, above).
			if (pause_before_newline() == NEWLINE_ABORTED)
				return 0;
		}
	}

	if (ch == FF) {
		if (term->lncntr > 0 && term->row > 0) {
			bool bottom = term->row >= term->rows - 1 && term->column == 0;   // a LF would scroll
			reset_pause();
			if (!bottom)
				term->newline(); // Legacy behavior: FF does LF first, conditional-LF would have made more sense (but would be a behavior change)
			if (!(sys_status & SS_PAUSEOFF)) { // Intentionally ignore UPAUSE here
				pause();
				while (term->lncntr && online && !(sys_status & SS_ABORT))
					pause();
			}
		}
	}

	cp437_out(ch);
	return 0;
}

int sbbs_t::cls(bool autopause)
{
	if (!autopause)
		reset_pause();
	return outchar(FF);
}

void sbbs_t::reset_pause()
{
	term->lncntr = 0;
	pause_after_newline = false;
}

bool sbbs_t::pause_enabled() {
	return (((useron.misc ^ (console & CON_PAUSE)) & UPAUSE) || (sys_status & SS_PAUSEON))
		&& !(sys_status & (SS_PAUSEOFF | SS_ABORT));
}

// Before a new-line on the last row, which would scroll the top line off the
// screen: pause if due, with the prompt at the start of the row. Any text on
// the row is erased for the prompt, then redrawn from the line buffer as it
// was output, so nothing in it is expanded or interpreted again.
// Returns NEWLINE_PAUSE_AFTER when the row can't be redrawn: the caller is to
// pause after the new-line instead, on a line of its own. Returns
// NEWLINE_ABORTED when the user aborted at the pause: the row isn't redrawn,
// and the caller is to drop the new-line, leaving the cursor at the start of
// the row (as the pause before output on the last row did before v3.22).
sbbs_t::newline_pause sbbs_t::pause_before_newline() {
	if (term->lncntr != term->rows - 1 || !pause_enabled())
		return NEWLINE_PROCEED;
	if (sys_status & SS_EARLYPAUSE) {
		// Pre-v3.22: the prompt follows the row's text, if it fits
		if (term->column > 0 && term->column + pause_prompt_width(/* more: */ true) >= term->cols)
			return NEWLINE_PAUSE_AFTER;
		check_pause();
		return NEWLINE_PROCEED;
	}
	if (term->column == 0) {
		check_pause();
		return (sys_status & SS_ABORT) ? NEWLINE_ABORTED : NEWLINE_PROCEED;
	}
	if (term->lbuflen == 0 || term->lbuflen >= LINE_BUFSIZE || term->lbuf_col != 0
	    || term->lbuf_overwrite || memchr(term->lbuf, '\0', term->lbuflen) != nullptr
	    || *pause_prompt(/* more: */ true) == '@') // a prompt that pause() doesn't erase
		return NEWLINE_PAUSE_AFTER;
	char line[LINE_BUFSIZE + 1];
	snprintf(line, sizeof line, "%.*s", term->lbuflen, term->lbuf);
	uint32_t beg_attr = term->latr;
	uint32_t end_attr = term->curatr;
	uint     requested_attr = curatr;
	attr(LIGHTGRAY); // Don't let a background color bleed across the erased row
	unsigned lastcrcol = term->lastcrcol;
	term->carriage_return(); // not clearline(), which returns to the column on PETSCII
	term->cleartoeol();
	term->lastcrcol = lastcrcol;
	unsigned row = term->row;
	check_pause();
	if (sys_status & SS_ABORT) {
		curatr = requested_attr;
		return NEWLINE_ABORTED;
	}
	if (term->row != row || term->column != 0)
		return NEWLINE_PROCEED;
	attr(beg_attr);
	term->lbuflen = 0;
	term_out(line);
	term->curatr = end_attr;
	curatr = requested_attr;
	return NEWLINE_PROCEED;
}

bool sbbs_t::check_pause() {
	if (term->lncntr == term->rows - 1 && pause_enabled()) {
		reset_pause();
		pause(/* set_abort: */ !output_noabort, /* more: */ true);
		return true;
	}
	return false;
}

// For a caller about to output 'ch': pauses first if the screen has already
// scrolled past a screenful (see outchar()), so 'ch' isn't output after an
// abort. Printing on the last row scrolls nothing, so doesn't pause by itself.
// A form feed is left to outchar(), which pauses before clearing with the
// Pause prompt.
bool sbbs_t::aborted_at_pause(char ch) {
	if (ch == '\r' || ch == FF)
		return false;
	if (term->column != 0)
		return false;
	if (term->lncntr < term->rows - 1 || (term->lncntr == term->rows - 1 && !(sys_status & SS_EARLYPAUSE)))
		return false;
	term->lncntr = term->rows - 1;
	return check_pause() && (sys_status & SS_ABORT);
}

int sbbs_t::outcp(enum unicode_codepoint codepoint, const char* cp437_fallback)
{
	if (term->charset() == CHARSET_UTF8) {
		char str[UTF8_MAX_LEN];
		int  len = utf8_putc(str, sizeof(str), codepoint);
		if (len < 1)
			return len;
		term_out(str, len);
		return 0;
	}
	if (cp437_fallback == NULL)
		return 0;
	return bputs(cp437_fallback);
}

int sbbs_t::outcp(enum unicode_codepoint codepoint, char cp437_fallback)
{
	char str[2] = { cp437_fallback, '\0' };
	return outcp(codepoint, str);
}

void sbbs_t::wide(const char* str)
{
	while (*str != '\0') {
		if ((term->charset() == CHARSET_UTF8) && *str >= '!' && *str <= '~')
			outcp((enum unicode_codepoint)(UNICODE_FULLWIDTH_EXCLAMATION_MARK + (*str - '!')));
		else {
			outchar(*str);
			outchar(' ');
		}
		str++;
	}
}

/****************************************************************************/
/* Get the dimensions of the current user console, place into row and cols	*/
/****************************************************************************/
void sbbs_t::getdimensions()
{
	if (sys_status & SS_USERON) {
		term->getdims();
		if (useron.rows >= TERM_ROWS_MIN && useron.rows <= TERM_ROWS_MAX)
			term->rows = useron.rows;
		if (useron.cols >= TERM_COLS_MIN && useron.cols <= TERM_COLS_MAX)
			term->cols = useron.cols;
	}
}

/****************************************************************************/
/* performs the correct attribute modifications for the Ctrl-A code			*/
/****************************************************************************/
void sbbs_t::ctrl_a(char x)
{
	char	   tmp[64];

	if (x && (uchar)x <= CTRL_Z) {    /* Ctrl-A through Ctrl-Z for users with MF only */
		if (!(useron.flags1 & FLAG(x + 64)))
			console ^= (CON_ECHO_OFF);
		return;
	}
	switch (TO_UPPERCASE(x)) {
		case '!':   /* level 10 or higher */
			if (useron.level < 10)
				console ^= CON_ECHO_OFF;
			break;
		case '@':   /* level 20 or higher */
			if (useron.level < 20)
				console ^= CON_ECHO_OFF;
			break;
		case '#':   /* level 30 or higher */
			if (useron.level < 30)
				console ^= CON_ECHO_OFF;
			break;
		case '$':   /* level 40 or higher */
			if (useron.level < 40)
				console ^= CON_ECHO_OFF;
			break;
		case '%':   /* level 50 or higher */
			if (useron.level < 50)
				console ^= CON_ECHO_OFF;
			break;
		case '^':   /* level 60 or higher */
			if (useron.level < 60)
				console ^= CON_ECHO_OFF;
			break;
		case '&':   /* level 70 or higher */
			if (useron.level < 70)
				console ^= CON_ECHO_OFF;
			break;
		case '*':   /* level 80 or higher */
			if (useron.level < 80)
				console ^= CON_ECHO_OFF;
			break;
		case '(':   /* level 90 or higher */
			if (useron.level < 90)
				console ^= CON_ECHO_OFF;
			break;
		case ')':   /* turn echo back on */
			console &= ~CON_ECHO_OFF;
			break;
	}
	if (console & CON_ECHO_OFF)
		return;

	if ((uchar)x > 0x7f) {
		term->cursor_right((uchar)x - 0x7f);
		return;
	}
	if (valid_ctrl_a_attr(x))
		rainbow_index = -1;
	if (x != '-' || attr_sp == 0) {
		uint atr = curatr;
		if (ctrl_a_attr(x, atr)) {
			attr(atr);
			return;
		}
	}
	switch (TO_UPPERCASE(x)) {
		case '+':   /* push current attribute */
			if (attr_sp < (int)(sizeof(attr_stack) / sizeof(attr_stack[0])))
				attr_stack[attr_sp++] = curatr;
			break;
		case '-':   /* pop current attribute */
			attr(attr_stack[--attr_sp]);
			break;
		case 'P':   /* Pause */
			pause();
			break;
		case 'Q':   /* Pause reset */
			reset_pause();
			break;
		case 'T':   /* Time */
			bputs(time_as_hhmmss(&cfg, time(nullptr), tmp, sizeof tmp));
			break;
		case 'D':   /* Date */
			now = time(NULL);
			bputs(datestr(now));
			break;
		case ',':   /* Delay 1/10 sec */
			mswait(100);
			break;
		case ';':   /* Delay 1/2 sec */
			mswait(500);
			break;
		case '.':   /* Delay 2 secs */
			mswait(2000);
			break;
		case 'S':   /* Synchronize */
			sync();
			break;
		case 'J':   /* clear to end-of-screen */
			term->cleartoeos();
			break;
		case 'L':   /* CLS (form feed) */
			cls();
			break;
		case '\'':  /* Home cursor */
		case '`':   // usurped by strict hot-spot
			term->cursor_home();
			break;
		case '>':   /* CLREOL */
			term->cleartoeol();
			break;
		case '<':   /* Non-destructive backspace */
			term->cursor_left();
			break;
		case '/':   /* Conditional new-line */
			term->cond_newline();
			break;
		case '\\':  /* Conditional New-line / Continuation prefix (if cols < 80) */
			if (term->cols < TERM_COLS_DEFAULT)
				term->cond_contline();
			// At column 0 (also after a line break before this code, or when the text
			// just filled the line and the terminal wrapped it), go to the hanging
			// indent; spaces, since a terminal waiting to wrap at the right margin
			// wouldn't move the cursor right
			if (term->column == 0 && wrap_indent > 0 && wrap_indent < term->cols) {
				for (unsigned i = 0; i < wrap_indent; ++i)
					outchar(' ');
			}
			break;
		case '|':   /* Hanging indent: lines continued in the rest of the string start at this column */
			wrap_indent = term->column;
			break;
		case '?':   /* Conditional blank-line */
			term->cond_blankline();
			break;
		case '[':   /* Carriage return */
			term->carriage_return();
			break;
		case ']':   /* Line feed */
			term->line_feed();
			break;
		case 'A':   /* Ctrl-A */
			outchar(CTRL_A);
			break;
		case 'Z':   /* Ctrl-Z */
			outchar(CTRL_Z);
			break;
		case 'X':   // Rainbow
			if (rainbow[rainbow_index + 1] != 0)
				++rainbow_index;
			rainbow_wrap = (x == 'X');
			break;
	}
}

/****************************************************************************/
/* The attribute that Ctrl-A code 'x' selects, starting from 'atr'			*/
/* Returns false if 'x' isn't an attribute code								*/
/****************************************************************************/
bool sbbs_t::ctrl_a_attr(char x, uint& atr)
{
	if (IS_DIGIT(x))    /* background color */
		atr &= (BG_BRIGHT | BLINK | 0x0f);
	switch (TO_UPPERCASE(x)) {
		case '-':   /* optimized "normal" */
			if (atr & (HIGH | BLINK | BG_LIGHTGRAY))
				atr = LIGHTGRAY;
			break;
		case '_':
			if (atr & (BLINK | BG_LIGHTGRAY))
				atr = LIGHTGRAY;
			break;
		case 'H':   /* High intensity */
			atr |= HIGH;
			break;
		case 'I':
			atr |= BLINK;
			break;
		case 'E': /* Bright Background */
			atr |= BG_BRIGHT;
			break;
		case 'F':   /* Blink, only if alt Blink Font is loaded */
			if (((atr & HIGH) && (console & CON_HBLINK_FONT)) || (!(atr & HIGH) && (console & CON_BLINK_FONT)))
				atr |= BLINK;
			else if (x == 'F' && !(atr & HIGH))    /* otherwise, set HIGH attribute (only if capital 'F') */
				atr |= HIGH;
			break;
		case 'N':   /* Normal */
			atr = LIGHTGRAY;
			break;
		case 'R':
			atr = (atr & (BG_BRIGHT | 0xf8)) | RED;
			break;
		case 'G':
			atr = (atr & (BG_BRIGHT | 0xf8)) | GREEN;
			break;
		case 'B':
			atr = (atr & (BG_BRIGHT | 0xf8)) | BLUE;
			break;
		case 'W':   /* White */
			atr = (atr & (BG_BRIGHT | 0xf8)) | LIGHTGRAY;
			break;
		case 'C':
			atr = (atr & (BG_BRIGHT | 0xf8)) | CYAN;
			break;
		case 'M':
			atr = (atr & (BG_BRIGHT | 0xf8)) | MAGENTA;
			break;
		case 'Y':   /* Yellow */
			atr = (atr & (BG_BRIGHT | 0xf8)) | BROWN;
			break;
		case 'K':   /* Black */
			atr = (atr & (BG_BRIGHT | 0xf8)) | BLACK;
			break;
		case '0':   /* Black Background */
			break;
		case '1':   /* Red Background */
			atr |= BG_RED;
			break;
		case '2':   /* Green Background */
			atr |= BG_GREEN;
			break;
		case '3':   /* Yellow Background */
			atr |= BG_BROWN;
			break;
		case '4':   /* Blue Background */
			atr |= BG_BLUE;
			break;
		case '5':   /* Magenta Background */
			atr |= BG_MAGENTA;
			break;
		case '6':   /* Cyan Background */
			atr |= BG_CYAN;
			break;
		case '7':   /* White Background */
			atr |= BG_LIGHTGRAY;
			break;
		case 'U':   /* User Theme */
			atr = cfg.color[x == 'u' ? clr_userlow : clr_userhigh];
			break;
		case 'V':   /* Mnemonics */
			atr = cfg.color[x == 'v' ? clr_mnelow : clr_mnehigh];
			break;
		default:
			return false;
	}
	return true;
}

/****************************************************************************/
/* Sends terminal control codes to change remote terminal colors/attributes */
/****************************************************************************/
int sbbs_t::attr(uint atr)
{
	char str[128];

	if (atr != curatr) {
		term->attrstr(atr, str, sizeof(str));
		term_out(str);
		curatr = atr;
	}
	return 0;
}

/****************************************************************************/
/* Checks to see if user has hit abort (Ctrl-C). Returns 1 if user aborted. */
/* When 'clear' is false (the default), preserves SS_ABORT flag state.		*/
/****************************************************************************/
bool sbbs_t::msgabort(bool clear)
{
	static uint counter;

	if (sys_status & SS_SYSPAGE && !(++counter % 100))
		sbbs_beep(400 + sbbs_random(800), 10);

	if (sys_status & SS_ABORT) {
		if (clear)
			clearabort();
		return true;
	}
	if (!online)
		return true;
	return false;
}

void sbbs_t::clearabort()
{
	if (sys_status & SS_ABORT) {
		reset_pause();
		sys_status &= ~SS_ABORT;
	}
}

int sbbs_t::backfill(const char* instr, float pct, int full_attr, int empty_attr)
{
	uint  atr;
	uint  save_atr = curatr;
	int   len;
	char* str = strip_ctrl(instr, NULL);

	len = strlen(str);
	if (!(term->can_highlight()))
		bputs(str, P_REMOTE);
	else {
		for (int i = 0; i < len; i++) {
			if (((float)(i + 1) / len) * 100.0 <= pct)
				atr = full_attr;
			else
				atr = empty_attr;
			if (curatr != atr)
				attr(atr);
			outchar(str[i]);
		}
		attr(save_atr);
	}
	free(str);
	return len;
}

void sbbs_t::progress(const char* text, int count, int total, int interval)
{
	char   str[128];

	if (cfg.node_num == 0)
		return; // Don't output this for events
	double now = xp_timer();
	if (count > 0 && count < total && (now - last_progress) * 1000 < interval)
		return;
	if (text == NULL)
		text = "";
	float pct = total && count < total ? ((float)count / total) * 100.0F : 100.0F;
	SAFEPRINTF2(str, "[ %-8s %5.1f%% ]", text, pct);
	term->cond_newline();
	term->cursor_left(backfill(str, pct, cfg.color[clr_progress_full], cfg.color[clr_progress_empty]));
	last_progress = now;
}

/****************************************************************************/
/* Fades the 16 colors' palette entries from their current brightness to	*/
/* 'level' (0 = black, 256 = the user's colors) over 'ms' milliseconds		*/
/* Returns false if the terminal's palette can't be changed					*/
/****************************************************************************/
// The user's color (0xRRGGBB) for palette entry 'i' (0-15), as reported at logon,
// else the CGA color. Palette entries are in ANSI (SGR 30-37) order, not attribute order.
static uint32_t palette_color(Terminal* term, unsigned i)
{
	static const uint32_t cga[16] = {
		0x000000, 0xAA0000, 0x00AA00, 0xAA5500, 0x0000AA, 0xAA00AA, 0x00AAAA, 0xAAAAAA,
		0x555555, 0xFF5555, 0x55FF55, 0xFFFF55, 0x5555FF, 0xFF55FF, 0x55FFFF, 0xFFFFFF,
	};

	return (term->palette_known & (1 << i)) ? term->palette_rgb[i] : cga[i & 15];
}

// The palette entry (ANSI order) of foreground attribute color 'color' (0-15)
static int attr_palette_entry(int color)
{
	static const int ansi[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };

	return ansi[color & 7] | (color & 8);
}

// Appends ";<i>;rgb:RR/GG/BB" for palette entry 'i' at brightness 'level' (0-256)
static int palette_entry_str(Terminal* term, unsigned i, int level, char* str, size_t size)
{
	uint32_t rgb = i < 16 ? palette_color(term, i) : term->pulse_rgb;

	return snprintf(str, size, ";%u;rgb:%02x/%02x/%02x", i
	                , ((rgb >> 16) & 0xff) * level / 256
	                , ((rgb >> 8) & 0xff) * level / 256
	                , (rgb & 0xff) * level / 256);
}

bool sbbs_t::palette_fade(unsigned level, unsigned ms)
{
	if (!term->palette || !term->supports(ANSI))
		return false;
	if (level > 256)
		level = 256;
	int from = term->palette_level;
	if (from == (int)level)
		return true;
	unsigned steps = ms / 25;
	if (steps < 1)
		steps = 1;
	if (steps > 64)
		steps = 64;
	flush_output(5000);    // what's displayed so far, before the first step
	for (unsigned step = 1; step <= steps && online; step++) {
		int  lvl = from + (((int)level - from) * (int)step) / (int)steps;
		char seq[512];
		int  len = snprintf(seq, sizeof seq, "\x1b]4");
		for (unsigned i = 0; i < 16; i++)
			len += palette_entry_str(term, i, lvl, seq + len, sizeof seq - len);
		snprintf(seq + len, sizeof seq - len, "\x1b\\");
		term_out(seq);
		if (step < steps)
			mswait(ms / steps);
	}
	term->palette_level = level;
	term->fade_cleared = false;
	return true;
}

/****************************************************************************/
/* Runs a pending fade-in, or restores a faded palette at once				*/
/****************************************************************************/
void sbbs_t::palette_settle(void)
{
	unsigned ms = term->fade_in_ms;

	term->fade_in_ms = 0;
	if (term->palette_level < 256)
		palette_fade(256, ms);
}

/****************************************************************************/
/* Pulses foreground attribute color 'color' (0-15) while waiting for a	*/
/* key, or stops the pulse (and restores it) when 'color' is negative		*/
/* Returns false if the terminal's palette can't be changed					*/
/****************************************************************************/
// Is this foreground color (attribute bits) the one palette_pulse() is pulsing?
bool sbbs_t::pulsing(uint fg)
{
	if (fg & FG_PULSE)
		return term->pulse_entry >= 0 && term->pulse_color == term->pulse_entry;
	return term->pulse_color >= 0 && term->pulse_color == attr_palette_entry(fg & 0x0f);
}

bool sbbs_t::palette_pulse(int color, unsigned period_ms)
{
	if (!term->palette || !term->supports(ANSI) || (color >= 0 && !animation()))
		return false;
	palette_pulse_entry(color >= 0 ? attr_palette_entry(color) : -1, period_ms);
	return true;
}

// Pulses palette entry 'entry' (ANSI order, or Terminal::pulse_entry), or stops
// the pulse when 'entry' is negative
void sbbs_t::palette_pulse_entry(int entry, unsigned period_ms)
{
	int old = term->pulse_color;
	term->pulse_color = -1;
	if (old >= 0 && old != entry) {
		char seq[64];
		int  len = snprintf(seq, sizeof seq, "\x1b]4");
		len += palette_entry_str(term, old, term->palette_level, seq + len, sizeof seq - len);
		snprintf(seq + len, sizeof seq - len, "\x1b\\");
		term_out(seq);
	}
	if (entry >= 0) {
		term->pulse_color = entry;
		term->pulse_period = period_ms < 200 ? 200 : period_ms;
		if (old != term->pulse_color)
			term->pulse_start = xp_timer64();
	}
}

/****************************************************************************/
/* Steps a pulse (palette_pulse) along, if one is due						*/
/****************************************************************************/
void sbbs_t::palette_pulse_step(void)
{
	if (term->pulse_color < 0 || term->palette_level < 256)
		return;
	uint64_t now = xp_timer64();
	if (now - term->pulse_last < 50)
		return;
	term->pulse_last = now;
	// Brightness follows a cosine from 100% down to 35% and back
	double phase = (double)((now - term->pulse_start) % term->pulse_period) / term->pulse_period;
	int    level = (int)(256 * (0.675 + 0.325 * cos(2 * 3.14159265358979 * phase)));
	char   seq[64];
	int    len = snprintf(seq, sizeof seq, "\x1b]4");
	len += palette_entry_str(term, term->pulse_color, level, seq + len, sizeof seq - len);
	snprintf(seq + len, sizeof seq - len, "\x1b\\");
	term_out(seq);
}

#define MARQUEE_PERIOD_DEFAULT  150
#define MARQUEE_PERIOD_MIN      50
#define MARQUEE_HOLD_DEFAULT    1000
#define GLINT_PERIOD_DEFAULT    60
#define GLINT_HOLD_DEFAULT      3000
#define GLINT_FIRST_DELAY       500     // before the first sweep
#define SPARKLE_PERIOD_DEFAULT  150
#define SPARKLE_HOLD_DEFAULT    4000
#define SPARKLE_FRAMES          6       // of a twinkle; the last redraws the star as it was
#define MARQUEE_GAP             "   "

/****************************************************************************/
/* Can text scroll through a marquee on this terminal and connection?		*/
/****************************************************************************/
// Neither the system nor the user has turned Animation off (the user's is
// the "no spinning cursor" setting)
bool sbbs_t::animation(void)
{
	return cfg.animation && !((sys_status & SS_USERON) && (useron.misc & NOPAUSESPIN));
}

bool sbbs_t::marquee_animates(void)
{
	if (!term->can_move() || !animation())
		return false;
	unsigned rate = term->cur_output_rate ? term->cur_output_rate : cur_rate;
	return rate == 0 || rate >= 9600;
}

/****************************************************************************/
/* Displays 'text' (with Ctrl-A attribute codes) in a field 'width' columns	*/
/* wide at the cursor, scrolling through it while waiting for a key when	*/
/* the text isn't exactly as wide as the field and the terminal can			*/
/* animate it.																*/
/* 'period' is the milliseconds per step (0 = default), 'hold' the			*/
/* milliseconds to wait when the text starts at the left (-1 = default).	*/
/* With MARQUEE_BOUNCE, the text slides back and forth between its start	*/
/* and its end (waiting at each) instead of looping around, and text		*/
/* shorter than the field bounces between the field's edges. Looping text	*/
/* shorter than the field is padded to the field's width. With				*/
/* MARQUEE_TICKER, the text leaves the field before it comes back in at		*/
/* the right. 'align' (an atcode_format alignment) places text shorter		*/
/* than the field instead, without moving it.								*/
/* Returns true if it moves.												*/
/****************************************************************************/
bool sbbs_t::marquee(const char* text, unsigned width, unsigned period, int hold, enum marquee_style style, bool utf8, int align)
{
	struct marquee m{};
	uint           atr = curatr;
	std::string    str = text;

	if (console & CON_ECHO_OFF)
		return false;
	if (utf8)
		utf8_to_cp437_inplace(&str[0]);
	for (const char* p = str.c_str(); *p != '\0'; ++p) {
		if (*p == CTRL_A) {
			if (p[1] == '\0')
				break;
			ctrl_a_attr(*(++p), atr);
			continue;
		}
		if (*p == '\r' || *p == '\n' || *p == '\t')
			m.text += ' ';
		else if ((uchar)*p < ' ')
			continue;
		else
			m.text += *p;
		m.attrs.push_back(atr);
	}
	if (term->column >= term->cols - 1)
		width = 0;
	else if (width > (term->cols - 1) - term->column)
		width = (term->cols - 1) - term->column;
	size_t lead = 0;    // blank columns left of text shorter than the field
	if (m.text.size() < width) {
		if (align == atcode_format::right)
			lead = width - m.text.size();
		else if (align == atcode_format::center)
			lead = (width - m.text.size()) / 2;
	}
	for (unsigned i = 0; i < width; ++i) {
		if (i >= lead && i - lead < m.text.size()) {
			attr(m.attrs[i - lead]);
			outchar(m.text[i - lead]);
		} else {
			attr(atr);
			outchar(' ');
		}
	}
	attr(atr);
	if (width < 1 || m.text.empty() || m.text.size() == width || !marquee_animates()
	    || term->column < width)
		return false;
	if (m.text.size() < width && align != atcode_format::none)
		return false;
	m.bounce = (style == MARQUEE_BOUNCE);
	m.pad_attr = atr;
	if (!m.bounce) {
		// Text shorter than the field loops through it padded to the field's width
		size_t gap = strlen(MARQUEE_GAP);
		if (style == MARQUEE_TICKER)
			gap = width;
		else if (m.text.size() + gap < width)
			gap = width - m.text.size();
		m.text.append(gap, ' ');
		m.attrs.insert(m.attrs.end(), gap, atr);
	}
	m.x = term->column - width;
	m.y = term->row;
	m.width = width;
	if (period == 0)
		period = MARQUEE_PERIOD_DEFAULT;
	m.period = (period < MARQUEE_PERIOD_MIN) ? MARQUEE_PERIOD_MIN : period;
	m.hold = (hold < 0) ? MARQUEE_HOLD_DEFAULT : hold;
	m.last_step = xp_timer64();
	term->marquees.push_back(std::move(m));
	return true;
}

/****************************************************************************/
/* Starts recording the characters displayed at the cursor, to glint them	*/
/* (with glint_end()). Returns false if a recording is already under way.	*/
/****************************************************************************/
bool sbbs_t::glint_start(void)
{
	if (glint_capturing)
		return false;
	glint_capturing = true;
	sparkle_capturing = false; // (a glint, unless the caller says otherwise)
	glint_x = term->column;
	glint_y = term->row;
	glint_text.clear();
	glint_attrs.clear();
	return true;
}

// Puts the characters glint_start() recorded, and where they are, in 'm', or
// returns false if there are none to animate
bool sbbs_t::glint_recorded(struct marquee& m, bool blanks)
{
	// Only what was drawn on one row, a column per character (e.g. not UTF-8 text sent as is)
	if (glint_text.empty() || term->row != glint_y || term->column < glint_x
	    || term->column - glint_x != glint_text.size() || !marquee_animates())
		return false;
	// Blanks with no background color at either end (e.g. a margin or padding) don't animate,
	// unless 'blanks' and that's all there is
	size_t first = 0;
	size_t end = glint_text.size();
	while (first < end && glint_text[first] == ' ' && (glint_attrs[first] & 0x70) == 0)
		++first;
	while (end > first && glint_text[end - 1] == ' ' && (glint_attrs[end - 1] & 0x70) == 0)
		--end;
	if (first == end) {
		if (!blanks || glint_text.find_first_not_of(' ') != std::string::npos)
			return false;
		first = 0;
		end = glint_text.size();
	}
	m.text = glint_text.substr(first, end - first);
	m.attrs.assign(glint_attrs.begin() + first, glint_attrs.begin() + end);
	m.x = glint_x + (unsigned)first;
	m.y = glint_y;
	m.width = (unsigned)m.text.size();
	return true;
}

/****************************************************************************/
/* Ends the recording glint_start() began: a highlight in 'glint_attr''s	*/
/* foreground color then sweeps across those characters, one every 'period'	*/
/* milliseconds (0 = default), every 'hold' milliseconds (-1 = default),	*/
/* while waiting for a key. Returns true if it does.						*/
/****************************************************************************/
bool sbbs_t::glint_end(uint glint_attr, unsigned period, int hold)
{
	struct marquee m{};

	if (!glint_capturing || sparkle_capturing)
		return false;
	glint_capturing = false;
	if (!glint_recorded(m))
		return false;
	m.glint = true;
	m.glint_attr = glint_attr;
	m.offset = m.width + 1;     // between sweeps
	if (period == 0)
		period = GLINT_PERIOD_DEFAULT;
	m.period = (period < MARQUEE_PERIOD_MIN) ? MARQUEE_PERIOD_MIN : period;
	m.hold = (hold < 0) ? GLINT_HOLD_DEFAULT : hold;
	m.last_step = xp_timer64();
	if (m.hold > GLINT_FIRST_DELAY)
		m.last_step -= m.hold - GLINT_FIRST_DELAY;
	term->marquees.push_back(std::move(m));
	return true;
}

// A star-like character, which a sparkle can change the shape of
static bool sparkle_shape(char ch)
{
	return ch == '.' || ch == '+' || ch == '*' || (uchar)ch == 0xF9 || (uchar)ch == 0xFA;
}

// A sparkle twinkles (as stars) when its text is all star-like characters, or all blanks
static bool sparkle_twinkles(const std::string& text)
{
	for (char ch : text) {
		if (ch != ' ' && !sparkle_shape(ch))
			return false;
	}
	return !text.empty();
}

/****************************************************************************/
/* Ends the recording glint_start() began, for a sparkle: now and then,		*/
/* about every 'hold' milliseconds (-1 = default), a glint sweeps across	*/
/* those characters from right to left, highlighted in 'sparkle_attr''s		*/
/* foreground, a step every 'period' milliseconds (0 = default), while		*/
/* waiting for a key. When they're all dots (or other star-like				*/
/* characters) or all blanks, a star grows and shrinks at one of them		*/
/* instead.																	*/
/* Returns true if they do.													*/
/****************************************************************************/
bool sbbs_t::sparkle_end(uint sparkle_attr, unsigned period, int hold)
{
	struct marquee m{};

	if (!glint_capturing || !sparkle_capturing)
		return false;
	glint_capturing = false;
	sparkle_capturing = false;
	if (!glint_recorded(m, /* blanks: */ true))
		return false;
	m.sparkle = true;
	m.twinkle = sparkle_twinkles(m.text);
	m.glint = !m.twinkle;
	m.glint_attr = sparkle_attr;
	if (m.glint)
		m.offset = m.width + 1; // between sweeps
	if (period == 0)
		period = m.twinkle ? SPARKLE_PERIOD_DEFAULT : GLINT_PERIOD_DEFAULT;
	m.period = (period < MARQUEE_PERIOD_MIN) ? MARQUEE_PERIOD_MIN : period;
	m.hold = (hold < 0) ? SPARKLE_HOLD_DEFAULT : hold;
	m.wait = sbbs_random(m.hold + 1);   // a random point in its cycle, so sparkles don't flash together
	m.last_step = xp_timer64();
	term->marquees.push_back(std::move(m));
	return true;
}

// The first of these foreground colors that shows on background 'bg' and
// isn't pulsing: 'color''s, bright white, bright yellow, black
uint sbbs_t::highlight_fg(uint color, uint bg)
{
	const uint choices[] = { color & 0x0f, WHITE | HIGH, YELLOW | HIGH, BLACK };
	for (uint c : choices) {
		if ((c & 0x07) != bg && !pulsing(c))
			return c;
	}
	return BLACK;
}

// A PETSCII terminal shows a cell with a background color reversed, in that
// color, without its foreground color: a glint has to change the background
static bool shown_reversed(Terminal* term, uint a)
{
	return term->charset() == CHARSET_PETSCII && !(a & REVERSED) && (a & (0x70 | BG_BRIGHT));
}

// Cell attribute 'a', highlighted in 'color' (a foreground color)
uint sbbs_t::glint_highlight(uint a, uint color)
{
	if (!shown_reversed(term, a))
		return (a & ~0x0f) | highlight_fg(color, (a >> 4) & 0x07);
	uint shown = ((a >> 4) & 0x07) | ((a & BG_BRIGHT) ? HIGH : 0);
	const uint choices[] = { color & 0x0f, WHITE | HIGH, YELLOW | HIGH };
	uint c = choices[0];
	for (uint choice : choices) {
		if (choice != shown && choice != BLACK) {
			c = choice;
			break;
		}
	}
	return (a & ~(0x70 | BG_BRIGHT)) | ((c & 0x07) << 4) | ((c & HIGH) ? BG_BRIGHT : 0);
}

// Cell attribute 'a' brightened, or dimmed if already bright, next to a glint's highlight
uint sbbs_t::glint_neighbor(uint a)
{
	if (shown_reversed(term, a)) {
		if ((a ^ BG_BRIGHT) & (0x70 | BG_BRIGHT))   // not dimmed to black (no longer reversed)
			a ^= BG_BRIGHT;
	} else if (((a ^ HIGH) & 0x0f) != ((a >> 4) & 0x07))   // e.g. not dark gray dimmed to black on black
		a ^= HIGH;
	return a;
}

/****************************************************************************/
/* Steps each marquee whose step is due, leaving the cursor, attribute and	*/
/* line counter as they were												*/
/****************************************************************************/
// Moves the cursor to 0-based column 'x' of row 'y'. PETSCII has no absolute
// positioning: gotoxy() goes home, then down and right a byte per row and
// column, so move from where the cursor is when that is shorter.
static void marquee_move(Terminal* term, unsigned x, unsigned y)
{
	if (term->charset() == CHARSET_PETSCII) {
		unsigned dy = (y > term->row) ? y - term->row : term->row - y;
		unsigned dx = (x > term->column) ? x - term->column : term->column - x;
		if (dy + dx <= 1 + y + x) {
			if (y > term->row)
				term->cursor_down(dy);
			else if (y < term->row)
				term->cursor_up(dy);
			if (x > term->column)
				term->cursor_right(dx);
			else if (x < term->column)
				term->cursor_left(dx);
			return;
		}
	}
	term->gotoxy(x + 1, y + 1);
}

// Draws the next frame of a twinkle, starting one (at a random star) when it is between twinkles
void sbbs_t::sparkle_step(struct marquee& m)
{
	static const char star[SPARKLE_FRAMES - 1] = { '\xFA', '+', '*', '+', '\xFA' };

	if (m.offset == 0) {
		bool                blank = m.text.find_first_not_of(' ') == std::string::npos;
		std::vector<size_t> can;
		for (size_t i = 0; i < m.text.size(); ++i) {
			if (blank || sparkle_shape(m.text[i]))
				can.push_back(i);
		}
		m.spark = can[sbbs_random((int)can.size())];
	}
	++m.offset;
	uint a = m.attrs[m.spark];
	char ch = m.text[m.spark];
	if (m.offset < SPARKLE_FRAMES) {    // (the last frame redraws it as it was)
		uint lit = glint_highlight(a, m.glint_attr);
		if (lit == a)   // already that bright: white, or yellow if already white
			lit = glint_highlight(a, ((a & 0x0f) == (WHITE | HIGH)) ? (YELLOW | HIGH) : (WHITE | HIGH));
		a = lit;
		ch = star[m.offset - 1];
	}
	marquee_move(term, m.x + (unsigned)m.spark, m.y);
	attr(a);
	cp437_out(ch);
	if (m.offset >= SPARKLE_FRAMES) {
		m.offset = 0;
		m.wait = m.hold * 3 / 4 + sbbs_random(m.hold / 2 + 1);    // a little irregular
	}
}

// How far a bouncing marquee's text moves: to show its end, or to reach the field's right edge
static size_t marquee_travel(const struct marquee& m)
{
	return (m.text.size() > m.width) ? m.text.size() - m.width : m.width - m.text.size();
}

/****************************************************************************/
/* Keeps the value of the @-code 'code' (with its modifiers), just displayed	*/
/* from column 'x' of row 'y' to the cursor, up to date while waiting for a	*/
/* key: checked every 'interval' seconds and redrawn when it has changed.	*/
/* An older one of the same code stops (e.g. in an earlier prompt).			*/
/* Returns true if it will be.												*/
/****************************************************************************/
bool sbbs_t::animate_atcode(const char* code, unsigned x, unsigned y, uint atr, unsigned interval)
{
	// Values of a message or file that may be gone by then, or of a script's object
	static const char* const fixed[] = { "MSG_", "FILE_", "JS:" };

	for (const char* prefix : fixed) {
		if (strncmp(code, prefix, strlen(prefix)) == 0)
			return false;
	}
	if ((console & CON_ECHO_OFF) || term->row != y || term->column <= x || !marquee_animates())
		return false;
	for (auto it = term->marquees.begin(); it != term->marquees.end();) {
		if (it->code == code)
			it = term->marquees.erase(it);
		else
			++it;
	}
	struct marquee m{};
	m.code = code;
	m.x = x;
	m.y = y;
	m.width = term->column - x;
	m.pad_attr = atr;
	m.interval = interval;
	m.last_check = time(NULL) / interval;
	term->marquees.push_back(std::move(m));
	return true;
}

// The current value of an animated @-code, as wide as its field, or false if
// it can't be shown there
bool sbbs_t::animated_value(const struct marquee& m, std::string& value)
{
	char            buf[256];
	int             pmode = 0;
	const smbmsg_t* saved_msg = current_msg;
	auto            saved_file = current_file;

	current_msg = nullptr;
	current_file = nullptr;
	const char* p = formatted_atcode(m.code.c_str(), buf, sizeof buf, &pmode, /* measure: */ true);
	current_msg = saved_msg;
	current_file = saved_file;
	if (p == nullptr || (pmode & P_UTF8))
		return false;
	value = p;
	if (value.size() > m.width)
		return false;
	for (char ch : value) {
		if ((uchar)ch < ' ')
			return false;
	}
	value.append(m.width - value.size(), ' ');
	return true;
}

static bool marquee_due(const struct marquee& m, uint64_t now)
{
	if (!m.code.empty())    // marquee_step() checks these
		return false;
	unsigned wait = m.period;
	bool     at_end = m.bounce && m.offset >= marquee_travel(m);
	if (m.twinkle) {
		if (m.offset == 0)  // between twinkles
			wait = m.wait;
	} else if (m.glint) {
		unsigned between = m.sparkle ? m.wait : m.hold;
		if (m.offset > m.width && between > wait)   // between sweeps
			wait = between;
	} else if ((m.offset == 0 || at_end) && m.hold > wait)
		wait = m.hold;
	return now - m.last_step >= wait;
}

void sbbs_t::marquee_step(void)
{
	if (term->marquees.empty())
		return;
	uint64_t now = xp_timer64();
	bool     due = false;
	time_t   clock = time(NULL);
	std::vector<std::pair<size_t, std::string>> changed;    // animated values, by index
	for (size_t i = 0; i < term->marquees.size(); ++i) {
		auto& m = term->marquees[i];
		if (m.code.empty() || clock / m.interval == m.last_check)
			continue;
		m.last_check = clock / m.interval;
		std::string value;
		if (animated_value(m, value) && value != m.text) {
			changed.emplace_back(i, std::move(value));
			due = true;
		}
	}
	for (const auto& m : term->marquees) {
		if (marquee_due(m, now)) {
			due = true;
			break;
		}
	}
	if (!due)
		return;
	unsigned row = term->row;
	unsigned column = term->column;
	unsigned lncntr = term->lncntr;
	unsigned lastcrcol = term->lastcrcol;
	uint     atr = curatr;
	bool     suspend_lbuf = term->suspend_lbuf;
	bool     optimize_gotoxy = term->optimize_gotoxy;
	term->suspend_lbuf = true;
	term->optimize_gotoxy = false;  // no CR or LF: they can clear or scroll
	term->marquee_drawing = true;
	for (auto& change : changed) {
		auto&  m = term->marquees[change.first];
		size_t first = 0;
		size_t last = m.width - 1;
		if (!m.text.empty()) {  // only the characters that differ
			while (m.text[first] == change.second[first])
				++first;
			while (m.text[last] == change.second[last])
				--last;
		}
		m.text = std::move(change.second);
		marquee_move(term, m.x + (unsigned)first, m.y);
		attr(m.pad_attr);
		for (size_t i = first; i <= last; ++i)
			cp437_out(m.text[i]);
	}
	for (auto& m : term->marquees) {
		if (!marquee_due(m, now))
			continue;
		m.last_step = now;
		if (m.twinkle) {
			sparkle_step(m);
			continue;
		}
		if (m.glint) {
			// The highlight at 'offset', its neighbors bright: redraw the cells it changes
			m.offset = (m.offset > m.width) ? 0 : m.offset + 1;
			if (m.sparkle && m.offset > m.width)    // swept: rest a while, a little irregularly
				m.wait = m.hold * 3 / 4 + sbbs_random(m.hold / 2 + 1);
			size_t first = (m.offset >= 2) ? m.offset - 2 : 0;
			size_t last = (m.offset + 1 < m.width) ? m.offset + 1 : m.width - 1;
			if (first > last)
				continue;
			if (m.sparkle) {    // a sparkle sweeps from right to left: mirror the cells
				size_t mirrored_first = m.width - 1 - last;
				last = m.width - 1 - first;
				first = mirrored_first;
			}
			marquee_move(term, m.x + (unsigned)first, m.y);
			for (size_t cell = first; cell <= last; ++cell) {
				size_t i = m.sparkle ? m.width - 1 - cell : cell; // the cell's place in the sweep
				uint   a = m.attrs[cell];
				if (i == m.offset)
					a = glint_highlight(a, m.glint_attr);
				else if (i + 1 == m.offset || i == m.offset + 1)
					a = glint_neighbor(a);
				attr(a);
				cp437_out(m.text[cell]);
			}
			continue;
		}
		if (m.bounce) {
			if (m.offset == 0)
				m.back = false;
			else if (m.offset >= marquee_travel(m))
				m.back = true;
			m.offset += m.back ? -1 : 1;
			if (m.text.size() < m.width) {
				// Redraw the text and the column it left
				size_t first = m.back ? m.offset : m.offset - 1;
				marquee_move(term, m.x + (unsigned)first, m.y);
				for (size_t i = first; i <= first + m.text.size(); ++i) {
					if (i >= m.offset && i - m.offset < m.text.size()) {
						attr(m.attrs[i - m.offset]);
						cp437_out(m.text[i - m.offset]);
					} else {
						attr(m.pad_attr);
						cp437_out(' ');
					}
				}
				continue;
			}
		} else
			m.offset = (m.offset + 1) % m.text.size();
		marquee_move(term, m.x, m.y);
		for (unsigned i = 0; i < m.width; ++i) {
			size_t n = (m.offset + i) % m.text.size();
			attr(m.attrs[n]);
			cp437_out(m.text[n]);
		}
	}
	marquee_move(term, column, row);
	attr(atr);
	term->lncntr = lncntr;
	term->lastcrcol = lastcrcol;
	term->marquee_drawing = false;
	term->optimize_gotoxy = optimize_gotoxy;
	term->suspend_lbuf = suspend_lbuf;
}

// The number of attr.ini's "pulse" colors
static size_t pulse_color_count(const scfg_t& cfg)
{
	size_t count = 0;

	while (count < sizeof cfg.pulse_colors / sizeof cfg.pulse_colors[0] && cfg.pulse_colors[count])
		count++;
	return count;
}

/****************************************************************************/
/* Returns the first of attr.ini's "pulse" colors that isn't on the screen	*/
/* (on any row), or -1 if they're all in use. With 'next', the search		*/
/* starts after the color it last returned (wrapping), so successive calls	*/
/* rotate through the list													*/
/****************************************************************************/
int sbbs_t::unused_color(bool next)
{
	size_t count = pulse_color_count(cfg);
	size_t start = next && count ? pulse_next % count : 0;
	for (size_t n = 0; n < count; n++) {
		size_t i = (start + n) % count;
		int    color = cfg.pulse_colors[i] & 0x0f;
		if (!(term->colors_used() & (1 << color))) {
			if (next)
				pulse_next = i + 1;
			return color;
		}
	}
	return -1;
}

/****************************************************************************/
/* Pulses the text that follows, in a color that nothing else on the		*/
/* screen is drawn in. A 256-color terminal's text is drawn in a spare		*/
/* palette entry, which pulses instead: with 'current', made to look like	*/
/* the current foreground color, else like the first color in attr.ini's	*/
/* pulse list (or the next, with 'next'). Other terminals switch to the		*/
/* first color in the list that isn't on the screen (even with 'current':	*/
/* text after it in the current color would pulse too).						*/
/* Returns the color, or -1 if there's none (or the palette is fixed,	*/
/* or animations are off)													*/
/****************************************************************************/
int sbbs_t::pulse_unused_color(unsigned period_ms, bool next, bool current)
{
	int color = curatr & 0x0f;

	if (!term->palette || !term->supports(ANSI) || !animation())
		return -1;
	size_t count = pulse_color_count(cfg);
	int    entry = term->colors >= 256 ? term->unused_ext_color() : -1;
	if (entry < 0 || (!current && count < 1)) {
		if ((color = unused_color(next)) < 0)
			return -1;
		attr((curatr & ~(0x0f | FG_PULSE)) | color);
		palette_pulse(color, period_ms);
		return color;
	}
	if (!current) {
		size_t i = next ? pulse_next % count : 0;
		if (next)
			pulse_next = i + 1;
		color = cfg.pulse_colors[i] & 0x0f;
	}
	term->pulse_entry = entry;
	term->pulse_rgb = palette_color(term, attr_palette_entry(color));
	char seq[64];    // the entry's color before the text is drawn in it
	int  len = snprintf(seq, sizeof seq, "\x1b]4");
	len += palette_entry_str(term, entry, 256, seq + len, sizeof seq - len);
	snprintf(seq + len, sizeof seq - len, "\x1b\\");
	term_out(seq);
	attr((curatr & ~0x0f) | color | FG_PULSE);
	palette_pulse_entry(entry, period_ms);
	return color;
}
