/* Synchronet file print/display routines */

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
#include "boolsrch.h"
#include "utf8.h"
#include "petdefs.h"
#include "sauce.h"
#include <utility>

#ifndef PRINTFILE_MAX_LINE_LEN
#define PRINTFILE_MAX_LINE_LEN (8 * 1024)
#endif
#ifndef PRINTFILE_MAX_FILE_LEN
#define PRINTFILE_MAX_FILE_LEN (2 * 1024 * 1024)
#endif


// The PETSCII control codes (e.g. colors) in 'str' that widest_line() and bstrlen() count as a column each
static size_t petscii_controls(const char* str, int mode)
{
	size_t count = 0;

	if (mode & P_PETSCII) {
		for (; *str != '\0'; ++str) {
			if ((*str & 0x7f) < ' ' && strchr("\r\n\b\x01\x1b", *str) == NULL)
				++count;
		}
	}
	return count;
}

/****************************************************************************/
/* like fgets(), excepts discards all carriage-returns						*/
/* (but in PETSCII, a CR ends a line, with or without a LF after it)		*/
/* and if cols is non-zero, stops reading when displayed width >= cols		*/
/****************************************************************************/
char* sbbs_t::fgetline(char* s, size_t size, int cols, FILE* stream, int mode)
{
	size_t len = 0;

	if (size == 0)
		return NULL;
	memset(s, 0, size);

	while (len + 1 < size) {
		int ch = fgetc(stream);
		if (ch == EOF)
			break;
		if (ch == '\r') {
			if (!(mode & P_PETSCII))
				continue;
			ch = fgetc(stream);
			if (ch != '\n' && fseek(stream, ch == EOF ? 0 : -1, SEEK_CUR) != 0) // also clears EOF
				return NULL;
			ch = '\n';
		}
		s[len++] = ch;
		if (ch == '\n')
			break;
		// An @-code is as wide as what it prints (a layout code: nothing)
		if (cols && len >= (size_t)cols
		    && ((mode & P_NOATCODES) ? term->bstrlen(s, mode) : widest_line(s, mode)) >= cols + petscii_controls(s, mode)) {
			if (mode & P_PETSCII) {
				// A CR after a full line leaves a blank row on a PETSCII terminal: a line of its own.
				// On others, it just ends this line.
				if (term->charset() != CHARSET_PETSCII && (ch = fgetc(stream)) != EOF) {
					if (fseek(stream, -1, SEEK_CUR) != 0)
						return NULL;
					if (ch == '\r')
						continue;
				}
				break;
			}
			ch = fgetc(stream);
			if (ch == '\r')
				ch = fgetc(stream);
			if (ch == EOF || ch == '\n')
				break;
			if (fseek(stream, -1, SEEK_CUR) != 0)
				return NULL;
			break;
		}
	}
	return len ? s : NULL;
}

/****************************************************************************/
/* Prints a file remotely and locally, interpreting ^A sequences, checks    */
/* for pauses, aborts and ANSI. 'str' is the path of the file to print      */
/* Called from functions menu and text_sec                                  */
/****************************************************************************/
bool sbbs_t::printfile(const char* inpath, int mode, int org_cols, JSObject* obj)
{
	char* buf;
	char  fpath[MAX_PATH + 1];
	char* p;
	int   file;
	BOOL  rip = FALSE;
	off_t l, length;
	auto  savcon = console;
	FILE *stream;

	if (*inpath == '\0')
		return false;
	if (FULLPATH(fpath, inpath, sizeof fpath) == NULL)
		SAFECOPY(fpath, inpath);
	if ((mode & P_MODS) && cfg.mods_dir[0] != '\0') {
		if (strncmp(fpath, cfg.text_dir, strlen(cfg.text_dir)) == 0) {
			char modpath[MAX_PATH + 1];
			snprintf(modpath, sizeof modpath, "%stext/%s", cfg.mods_dir, fpath + strlen(cfg.text_dir));
			if (fexistcase(modpath))
				SAFECOPY(fpath, modpath);
		}
	}
	(void)fexistcase(fpath);
	p = getfext(fpath);
	if (p != NULL) {
		if (stricmp(p, ".rip") == 0) {
			rip = TRUE;
			// It erases the text window with a RIP command, not a form-feed
			if (!(mode & P_NOPAUSE) && fexist(fpath))
				pause_before_clear();
			mode |= P_NOPAUSE;
		} else if (stricmp(p, ".seq") == 0) {
			mode |= P_PETSCII;
		} else if (stricmp(p, ".utf8") == 0) {
			mode |= P_UTF8;
		}
	}

	if (mode & P_NOABORT || rip) {
		if (online == ON_REMOTE) {
			rioctl(IOCM | ABORT);
			rioctl(IOCS | ABORT);
		}
		clearabort();
	}

	if (!(mode & P_NOXATTRS))
		mode |= (cfg.sys_misc & SM_XATTR_SUPPORT) << P_XATTR_SHIFT;

	if (rip) // Let's not eat the pipe codes used in RIP files
		mode &= ~(P_CELERITY);

	if ((stream = fnopen(&file, fpath, O_RDONLY | O_DENYNONE)) == NULL) {
		if (!(mode & P_NOERROR)) {
			lprintf(LOG_NOTICE, "!Error %d (%s) opening: %s"
			        , errno, strerror(errno), fpath);
			bputs(text[FileNotFound]);
			if (useron_is_sysop())
				bputs(fpath);
			term->newline();
		}
		return false;
	}

	length = filelength(file);
	if (length < 1) {
		fclose(stream);
		if (length < 0) {
			errormsg(WHERE, ERR_CHK, fpath, (int)length);
			return false;
		}
		return true;
	}

	struct sauce_charinfo sauce {};
	if (sauce_fread_charinfo(stream, /* type */ nullptr, &sauce)) {
		mode |= P_CPM_EOF;
		if (org_cols == 0 && sauce.width >= TERM_COLS_MIN && sauce.width <= TERM_COLS_MAX) {
			org_cols = sauce.width;
			mode |= P_WRAP;
		}
	}

	lprintf(LOG_DEBUG, "Printing file: %s", fpath);
	if (!(mode & P_NOCRLF) && term->row > 0 && !rip
	    && !((mode & P_NOSCROLL) && term->row + 1 >= term->rows)) {
		bputs(text[DisplayFileHdr]);
	}

	if ((mode & P_OPENCLOSE) && length <= PRINTFILE_MAX_FILE_LEN) {
		if ((buf = (char*)malloc((size_t)length + 1L)) == NULL) {
			fclose(stream);
			errormsg(WHERE, ERR_ALLOC, fpath, (int)length + 1L);
			return false;
		}
		l = fread(buf, 1, (size_t)length, stream);
		fclose(stream);
		if (l != length)
			errormsg(WHERE, ERR_READ, fpath, (int)length);
		else {
			buf[l] = 0;
			if ((mode & P_UTF8) && (term->charset() != CHARSET_UTF8))
				utf8_normalize_str(buf);
			putmsg(buf, mode, org_cols, obj);
		}
		free(buf);
	} else {    // Line-at-a-time mode
		uint             sys_status_sav = sys_status;
		enum output_rate output_rate = term->cur_output_rate;
		uint             org_line_delay = line_delay;
		uint             tmpatr = curatr;
		uint             orgcon = console;
		putmsg_layout    org_layout = layout;   // each line is a putmsgfrag(): keep the file's layout between them
		text_displayed_scope displayed_scope(text_displayed, text_included);

		attr_sp = 0;    /* clear any saved attributes */
		off_t*           offset = nullptr;
		size_t           line = 0;
		size_t           lines = 0;
		size_t           last_match = SIZE_MAX; // line of most recent search match (for 'n'/'N' continuation)
		char             key = 0;
		char             find_str[128] = {0};
		bool_expr_t*     find_expr = NULL; // compiled boolean expression for '/' search
		int              kmode = 0; // case-sensitive: 'n' (next match) and 'N' (previous match)
		if ((sys_status & SS_USERON) && !(useron.misc & (NOPAUSESPIN)))
			kmode |= K_SPIN;

		if (!pause_enabled() || (mode & P_NOSCROLL))
			mode &= ~P_SEEK;

		if (mode & P_SEEK)
			mode |= P_NOPAUSE;
		if (!(mode & P_SAVEATR))
			attr(LIGHTGRAY);
		if (mode & (P_NOPAUSE | P_NOSCROLL))
			sys_status |= SS_PAUSEOFF;
		if (mode & P_EARLYPAUSE)
			sys_status |= SS_EARLYPAUSE;

		if (length > PRINTFILE_MAX_LINE_LEN)
			length = PRINTFILE_MAX_LINE_LEN;
		if ((buf = (char*)malloc((size_t)length + 1L)) == NULL) {
			fclose(stream);
			errormsg(WHERE, ERR_ALLOC, fpath, (int)length + 1L);
			return false;
		}
		putmsg_box org_box = box;
		box = {};
		box.disabled = true;    // a box can't be measured a line at a time

		uint lncntr = 0; // term->lncntr doesn't increment for initial blank lines
		ansiParser.reset();
		layout = {};
		int  cols = (mode & P_SEEK) ? term->cols : 0;
		// Each line after @WORDWRAP@ (and before @WRAPOFF@) is word-wrapped, or from
		// the start with P_WORDWRAP. Not left in 'mode': putmsgfrag() clears it there
		// (by reference) after the first line it wraps.
		bool wordwrap = (mode & P_WORDWRAP) != 0;
		mode &= ~P_WORDWRAP;
		// With P_SEEK, a line longer than the screen is read (and paged) a screen-width piece
		// at a time, except a word-wrapped line, which is read whole to be wrapped as one.
		// The display state at the start of each line in offset[] is kept, for seeking.
		struct seek_state {
			bool wordwrap;
			putmsg_layout layout;
		};
		std::vector<seek_state> state;
		auto wrap_toggle = [&](bool& ww, const char* s) {
			if (mode & P_NOATCODES)
				return;
			const char* on = strstr(s, "@WORDWRAP@");
			const char* off = strstr(s, "@WRAPOFF@");
			if (on != NULL && (off == NULL || off < on))
				ww = true;
			else if (off != NULL)
				ww = false;
		};
		// Reads the next line without displaying it, advancing 'st' past it
		auto skip_line = [&](seek_state& st) {
			if (fgetline(buf, (size_t)length + 1, st.wordwrap ? 0 : cols, stream, mode) == NULL)
				return false;
			if (!(mode & P_NOATCODES))
				apply_layout_codes(buf, &st.layout);
			wrap_toggle(st.wordwrap, buf);
			return true;
		};
		// Records where line 'n' (the next to be added) starts, and the display state there
		auto add_line = [&](size_t n, off_t pos, const seek_state& st) {
			if (n != lines)     // known already (or not the next line)
				return true;
			++lines;
			if ((offset = static_cast<off_t*>(realloc_or_free(offset, lines * sizeof *offset))) == nullptr) {
				errormsg(WHERE, ERR_ALLOC, fpath, lines * sizeof *offset);
				return false;
			}
			offset[n] = pos;
			state.push_back(st);
			return true;
		};
		while (!feof(stream) && !msgabort()) {
			off_t o = ftello(stream);
			bool  at_eof = false;
			if (fgetline(buf, (size_t)length + 1, wordwrap ? 0 : cols, stream, mode) == NULL) {
				if (!(mode & P_SEEK))
					break;
				// P_SEEK at EOF: fall through to the prompt (don't exit silently and don't
				// reposition the screen — 'less'-style: leave content where it is).
				at_eof = true;
			}
			bool partial = false;   // a piece of a line longer than the buffer
			if (!at_eof) {
				size_t len = strlen(buf);
				bool   petscii_eol = (mode & P_PETSCII) && len > 0 && buf[len - 1] == '\n';
				if (len == (size_t)length && buf[len - 1] != '\n') {
					partial = true;
					if (buf[len - 1] == CTRL_A && fseeko(stream, -1, SEEK_CUR) == 0)
						buf[len - 1] = '\0';   // keep a Ctrl-A code whole
				}
				truncnl(buf);
				bool wrapping = wordwrap;
				wrap_toggle(wrapping, buf);
				if (wordwrap || wrapping) // word-wrapping adds its own line ends
					petscii_eol = false;
				if ((mode & P_SEEK) && line == lines && !add_line(line, o, { wordwrap, layout }))
					break;
				if ((mode & P_UTF8) && (term->charset() != CHARSET_UTF8))
					utf8_normalize_str(buf);
				uint screen_lines = 1;
				bool deferred = false;
				if ((mode & P_SEEK) && wordwrap && buf[0] != '\0') {
					// The screen lines the wrapped line takes: with too few left on this
					// page, display it on the next one (after the prompt) instead
					std::string text = std::string(buf) + "\r\n";
					char*       wrapoff = (mode & P_NOATCODES) ? NULL : strstr(&text[0], "@WRAPOFF@");
					if (wrapoff != NULL)
						*wrapoff = '\0';
					char*       wrapped = wrap_text(&text[0], mode, org_cols);
					if (wrapped != NULL) {
						screen_lines = 0;
						for (const char* p = wrapped; *p != '\0'; ++p) {
							if (*p == '\n')
								++screen_lines;
						}
						if (wrapoff != NULL)
							++screen_lines;
						free(wrapped);
					}
					if (lncntr > 0 && lncntr + screen_lines > (uint)term->rows - 1) {
						if (fseeko(stream, o, SEEK_SET) != 0) {
							errormsg(WHERE, ERR_SEEK, fpath, static_cast<int>(o));
							break;
						}
						--line;     // the line last displayed
						deferred = true;
					}
				}
				char result = '\0';
				if (deferred)
					lncntr = term->rows - 1;    // the page is full
				else if (wordwrap && buf[0] != '\0') {
					std::string wrap = std::string(buf) + "\r\n"; // wrapped lines end in CRLF
					mode |= P_WORDWRAP;
					result = putmsgfrag(wrap.data(), mode, org_cols, obj);
					mode &= ~P_WORDWRAP;
				} else {
					if (petscii_eol) // wherever the line left the cursor
						strcat(buf, "\r");
					result = putmsgfrag(buf, mode, org_cols, obj);
				}
				if (!deferred) {
					wrap_toggle(wordwrap, buf);
					if (result != '\0') // early-EOF?
						break;
					if (partial)
						continue;
					if (!petscii_eol && (mode & P_NOSCROLL) && term->row + 1 >= term->rows) {
						noscroll_stopped = true;
						break;
					}
					if (!petscii_eol && (term->bstrlen(buf, mode) < 1 || term->column > 0))
						term->newline();
					lncntr += screen_lines;
				}
			}
			if ((mode & P_SEEK) && (at_eof || lncntr >= term->rows - 1 || key == TERM_KEY_DOWN || key == '\r')) {
				size_t nextline = line;
				bool   reprompt;
				do {
					reprompt = false;
					lncntr = 0;
					nextline = line;
					int    curatr = term->curatr;
					double progress = (double)filelength(file) / ftell(stream);
					bprintf(P_ATCODES, text[SeekPrompt], (int)(progress ? (100.0 / progress) : 0), getfname(fpath));
					key = getkey(kmode);
					// 'N' is reserved here for backward search ('less'-style); only quit_key aborts.
					// TO_UPPERCASE() lets users press 'q' or 'Q' to quit (no longer using K_UPPER on getkey()).
					if (TO_UPPERCASE(key) == TO_UPPERCASE(quit_key()))
						sys_status |= SS_ABORT;
					attr(curatr);
					term->carriage_return();
					term->cleartoeol();
					switch (key) {
						case TERM_KEY_HOME:
							nextline = 0;
							break;
						case TERM_KEY_UP:
							if (line <= term->rows - 1)
								nextline = 0;
							else
								nextline = line - (term->rows - 1);
							break;
						case 'b':
						case 'B':
						case TERM_KEY_PAGEUP:
							if (line <= ((term->rows - 1) * 2) - 1)
								nextline = 0;
							else
								nextline = line - (((term->rows - 1) * 2) - 1);
							break;
						case TERM_KEY_END:
						{
							if (lines < 1)
								break;
							bputs(text[SeekingFile]);
							if (fseeko(stream, offset[lines - 1], SEEK_SET) != 0) {
								errormsg(WHERE, ERR_SEEK, fpath, static_cast<int>(offset[lines - 1]));
								break;
							}
							seek_state st = state[lines - 1];
							if (!skip_line(st))
								break;
							size_t     lastline = lines - 1;
							while (!feof(stream) && !msgabort()) {
								o = ftello(stream);
								seek_state at = st;
								if (!skip_line(st))
									break;
								++lastline;
								if (!add_line(lastline, o, at))
									break;
							}
							bputs(text[SeekingFileDone]);
							if (lines <= term->rows - 1)
								nextline = 0;
							else
								nextline = lines - (term->rows - 1);
							break;
						}
						case '/':
						case 'n':    // 'less'-style: next match (search forward)
						{
							if (key == '/') {
								bool_expr_t* new_expr = get_search_string(find_str, sizeof(find_str) - 1, K_LINE | K_NOCRLF);
								// K_NOCRLF leaves the cursor at end of input; clear the prompt line.
								term->carriage_return();
								term->cleartoeol();
								if (new_expr == NULL) {
									find_str[0] = '\0';
									bool_expr_free(find_expr);
									find_expr = NULL;
									reprompt = true;
									break;
								}
								bool_expr_free(find_expr);
								find_expr = new_expr;
							}
							if (find_expr == NULL) {
								reprompt = true;
								break;
							}
							// '/' starts a fresh search from the start of the file. 'n' continues
							// from the line right after the previous match (less-style), so matches
							// still visible on screen above the prompt are reachable. Falls back to
							// line+1 if there's no prior match (e.g., user navigated manually since).
							if (key == '/')
								last_match = SIZE_MAX;
							size_t     scan_line = (key == '/') ? 0
							                 : (last_match != SIZE_MAX) ? last_match + 1
							                                            : line + 1;
							bputs(text[SeekingFile]);
							off_t      saved_pos = ftello(stream);
							bool       found = false;
							seek_state st = (scan_line < lines) ? state[scan_line] : seek_state{ wordwrap, layout };
							if (scan_line < lines && fseeko(stream, offset[scan_line], SEEK_SET) != 0) {
								errormsg(WHERE, ERR_SEEK, fpath, static_cast<int>(offset[scan_line]));
								break;
							}
							while (!feof(stream) && !msgabort()) {
								off_t      scan_o = ftello(stream);
								seek_state at = st;
								if (!skip_line(st))
									break;
								if (!add_line(scan_line, scan_o, at))
									break;
								if (bool_expr_match(find_expr, buf)) {
									found = true;
									nextline = scan_line;
									break;
								}
								++scan_line;
							}
							bputs(text[SeekingFileDone]);
							if (offset == nullptr)
								break;
							if (found) {
								// Peek forward up to rows-1 lines past the match to see if it's
								// in the last page of the file. If so, position the display so
								// the screen shows the last full page (match near the bottom)
								// instead of just match + EOF (which leaves leftover content
								// above). Otherwise, match goes at the top of the screen ('less'
								// behavior).
								size_t target = scan_line;
								bool   near_eof = false;
								for (size_t i = 1; i < (size_t)(term->rows - 1); i++) {
									off_t      peek_o = ftello(stream);
									seek_state at = st;
									if (!skip_line(st)) {
										near_eof = true;
										break;
									}
									if (!add_line(scan_line + i, peek_o, at))
										break;
								}
								if (offset == nullptr)
									break;
								if (near_eof && lines > (size_t)(term->rows - 1))
									target = lines - (term->rows - 1);
								if (fseeko(stream, offset[target], SEEK_SET) != 0) {
									errormsg(WHERE, ERR_SEEK, fpath, static_cast<int>(offset[target]));
									break;
								}
								clearerr(stream);
								nextline = target;
								last_match = scan_line;
							} else {
								// Not found: restore file position, show message, and re-prompt
								// (don't advance the file display — 'less'-style).
								if (saved_pos >= 0)
									(void)fseeko(stream, saved_pos, SEEK_SET);
								clearerr(stream);
								bputs(text[FindStringNotFound]);
								reprompt = true;
							}
							break;
						}
						case 'N':    // 'less'-style: previous match (search backward)
						{
							if (find_str[0] == '\0') {
								reprompt = true;
								break;
							}
							bputs(text[SeekingFile]);
							off_t  saved_pos = ftello(stream);
							bool   found = false;
							// Search backward starting from before the previous match (less-style),
							// so 'N' steps through visible matches above the prompt.
							// offset[0..line] is populated (we've scrolled through those lines).
							size_t scan_start = (last_match != SIZE_MAX && last_match <= line) ? last_match : line;
							for (size_t i = scan_start; i > 0; ) {
								--i;
								if (fseeko(stream, offset[i], SEEK_SET) != 0) {
									errormsg(WHERE, ERR_SEEK, fpath, static_cast<int>(offset[i]));
									break;
								}
								seek_state st = state[i];
								if (!skip_line(st))
									break;
								if (strcasestr(buf, find_str) != NULL) {
									found = true;
									nextline = i;
									last_match = i;
									break;
								}
							}
							bputs(text[SeekingFileDone]);
							if (!found) {
								if (saved_pos >= 0)
									(void)fseeko(stream, saved_pos, SEEK_SET);
								clearerr(stream);
								bputs(text[FindStringNotFound]);
								reprompt = true;
							}
							break;
						}
						case '?':    // Display help (key listing); re-prompt afterward
							bputs(text[SeekHelp]);
							reprompt = true;
							break;
						case TERM_KEY_PAGEDN:
							if (feof(stream)) {
								// Already at EOF: stay (re-prompt) instead of advancing
								reprompt = true;
								break;
							}
						// Fall-through
						default:
						case TERM_KEY_DOWN:
							nextline = line + 1;
							break;
					}
				} while (reprompt && offset != nullptr && !msgabort());
				if (offset == nullptr)
					break;
				if (key != '/' && key != 'n' && key != 'N' && key != '?')
					last_match = SIZE_MAX;  // user navigated manually; clear search anchor
				if ((key == TERM_KEY_END || nextline != line + 1) && nextline < lines) {
					if (fseeko(stream, offset[nextline], 0) != 0) {
						errormsg(WHERE, ERR_SEEK, fpath, static_cast<int>(offset[nextline]));
						break;
					}
					wordwrap = state[nextline].wordwrap;
					layout = state[nextline].layout;
				}
				line = nextline;
			}
			else if (!at_eof)
				++line;
		}
		if (ansiParser.current_state() != ansiState_none)
			lprintf(LOG_DEBUG, "Incomplete ANSI stripped from end");
		memcpy(rainbow, cfg.rainbow, sizeof rainbow);
		free(buf);
		fclose(stream);
		free(offset);
		bool_expr_free(find_expr);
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
		layout = org_layout;
		box = std::move(org_box);
	}

	if ((mode & P_NOABORT || rip) && online == ON_REMOTE) {
		sync();
		rioctl(IOSM | ABORT);
	}
	if (rip) {  // may have set a text window, and its commands were counted as displayed text
		if (term->rip_full_rows == 0) {
			term->rip_full_rows = term->rows;
			term->rip_full_cols = term->cols;
		}
		term->row_known = false;    // until find_cursor()
		term->find_cursor();    // first: a key already typed would end getdims()'s wait for its response
		term->getdims();
		term->rip_buttons = term->supports(RIP);
		reset_pause();  // its commands aren't text to be read
	}
	console = savcon;

	return true;
}

bool sbbs_t::printtail(const char* fname, int lines, int mode, int org_cols, JSObject* obj)
{
	char* buf;
	char  fpath[MAX_PATH + 1];
	char* p;
	FILE* fp;
	int   file, cur = 0;
	int   length, l;

	SAFECOPY(fpath, fname);
	(void)fexistcase(fpath);
	if (mode & P_NOABORT) {
		if (online == ON_REMOTE) {
			rioctl(IOCM | ABORT);
			rioctl(IOCS | ABORT);
		}
		clearabort();
	}
	if ((fp = fnopen(&file, fpath, O_RDONLY | O_DENYNONE)) == NULL) {
		if (!(mode & P_NOERROR)) {
			lprintf(LOG_NOTICE, "!Error %d (%s) opening: %s"
			        , errno, strerror(errno), fpath);
			bputs(text[FileNotFound]);
			if (useron_is_sysop())
				bputs(fpath);
			term->newline();
		}
		return false;
	}
	length = (int)filelength(file);
	if (length < 0) {
		fclose(fp);
		errormsg(WHERE, ERR_CHK, fpath, length);
		return false;
	}

	lprintf(LOG_DEBUG, "Printing tail: %s", fpath);
	if (!(mode & P_NOCRLF) && term->row > 0) {
		bputs(text[DisplayFileHdr]);
	}

	if (length > lines * PRINTFILE_MAX_LINE_LEN) {
		length = lines * PRINTFILE_MAX_LINE_LEN;
		(void)fseek(fp, -length, SEEK_END);
	}
	if ((buf = (char*)malloc(length + 1L)) == NULL) {
		fclose(fp);
		errormsg(WHERE, ERR_ALLOC, fpath, length + 1L);
		return false;
	}
	l = fread(buf, sizeof(char), length, fp);
	fclose(fp);
	if (l != length)
		errormsg(WHERE, ERR_READ, fpath, length);
	else {
		buf[l] = 0;
		p = (buf + l) - 1;
		if (*p == LF)
			p--;
		while (*p && p > buf) {
			if (*p == LF)
				cur++;
			if (cur >= lines) {
				p++;
				break;
			}
			p--;
		}
		putmsg(p, mode, org_cols, obj);
	}
	if (mode & P_NOABORT && online == ON_REMOTE) {
		sync();
		rioctl(IOSM | ABORT);
	}
	free(buf);
	return true;
}

/****************************************************************************/
/* Displays a menu file (e.g. from the text/menu directory)                 */
/* Pass a code including wildcards (* or ?) to display a randomly-chosen	*/
/* file matching the pattern in 'code'										*/
/****************************************************************************/
bool sbbs_t::menu(const char *code, int mode, JSObject* obj)
{
	char path[MAX_PATH + 1];

	if (*useron.lang != '\0' && strchr(code, '/') == NULL) {
		snprintf(path, sizeof path, "%s/%s", useron.lang, code);
		if (menu(path, mode | P_NOERROR, obj))
			return true;
	}

	if (strcspn(code, "*?") != strlen(code))
		return random_menu(code, mode, obj);

	clearabort();
	if (menu_file[0])
		SAFECOPY(path, menu_file);
	else {
		/* Resolve the entire terminal-type extension priority within the menu
		   subdirectory (if any) before falling back to the default menu dir, and
		   within the mods dir before the stock text dir, so a customized
		   lower-priority menu file isn't preempted by a stock higher-priority
		   file (issue #1182). */
		bool found = false;
		for (const char* subdir = menu_dir; !found; subdir = "") {
			for (int tier = 0; !found && tier < 2; tier++) {
				bool        mods = (tier == 0);
				const char *next = "msg";
				const char *last = "asc";
				do {
					if (term->supports(RIP) && menu_exists_in(code, "rip", subdir, mods, path)) {
						found = true;
						break;
					}
					if (term->supports(ANSI) && !term->supports(COLOR) && menu_exists_in(code, "mon", subdir, mods, path)) {
						found = true;
						break;
					}
					if (term->supports(ANSI) && menu_exists_in(code, "ans", subdir, mods, path)) {
						found = true;
						break;
					}
					if (term->charset() == CHARSET_PETSCII && menu_exists_in(code, "seq", subdir, mods, path)) {
						found = true;
						break;
					}
					if (term->charset() == CHARSET_ASCII) {
						next = "asc";
						last = "msg";
					}
					if (menu_exists_in(code, next, subdir, mods, path)) {
						found = true;
						break;
					}
					if (menu_exists_in(code, last, subdir, mods, path)) {
						found = true;
						break;
					}
				} while (0);
			}
			if (found)
				break;
			if (isfullpath(code) || *subdir == '\0') {
				if (!(mode & P_NOERROR)) {
					if (isfullpath(code))
						SAFEPRINTF(path, "%s.*", code);
					else
						SAFEPRINTF2(path, "%smenu/%s.*", cfg.text_dir, code);
					errormsg(WHERE, ERR_CHK, path);
				}
				return false;
			}
		}
	}

	mode |= P_OPENCLOSE | P_CPM_EOF;
	if (term->column == 0)
		mode |= P_NOCRLF;
	return printfile(path, mode, /* org_cols: */ 0, obj);
}

//****************************************************************************
// Prompt the user for a boolean-search query, compile it, and return the
// resulting expression for the caller to use (and later free). Handles:
//   - '?' alone:        display textsrch.msg help menu, re-prompt
//   - syntax error:     print the error, show the help menu, re-prompt
//   - empty input/abort: return NULL
// On success, str contains the input string (e.g. for log/display use) and
// the returned bool_expr_t* is non-NULL. kmode is the getstr() flag set.
//****************************************************************************
bool_expr_t* sbbs_t::get_search_string(char* str, size_t maxlen, int kmode)
{
	while (online && !(sys_status & SS_ABORT)) {
		bputs(text[SearchStringPrompt]);
		if (getstr(str, maxlen, kmode) == 0)
			return NULL;
		if (strcmp(str, "?") == 0) {
			menu("textsrch");
			continue;
		}
		char*        errmsg = NULL;
		bool_expr_t* expr   = bool_expr_compile(str, &errmsg);
		if (expr != NULL) {
			free(errmsg);
			return expr;
		}
		bprintf(text[InvalidSearchExpression],
		        errmsg != NULL ? errmsg : "(?)");
		free(errmsg);
		menu("textsrch");
	}
	return NULL;
}

//****************************************************************************
// Check (return true) if a menu file exists with specified type/extension
// 'path' buffer must be at least (MAX_PATH + 1) bytes in size
//****************************************************************************
// Check (return true) if a menu file with the specified extension exists within
// the specified menu sub-directory (subdir may be ""), with no default-dir
// fallback.  When 'mods' is true, look under the mods dir instead of the stock
// text dir (again, with no fallback).  Sets 'path' to the matching file on
// success.
bool sbbs_t::menu_exists_in(const char *code, const char* ext, const char* subdir, bool mods, char* path)
{
	char prefix[MAX_PATH];
	if (isfullpath(code)) {
		if (mods)
			return false;
		SAFECOPY(prefix, code);
	} else {
		if (mods && cfg.mods_dir[0] == '\0')
			return false;
		char sub[MAX_PATH + 1];
		SAFECOPY(sub, subdir);
		backslash(sub);
		if (*code == '.')
			*sub = '\0';
		if (mods)
			SAFEPRINTF3(prefix, "%stext/menu/%s%s", cfg.mods_dir, sub, code);
		else
			SAFEPRINTF3(prefix, "%smenu/%s%s", cfg.text_dir, sub, code);
		if (FULLPATH(path, prefix, MAX_PATH) == NULL) // CID 648908
			return false;
		SAFECOPY(prefix, path);
	}
	// Display specified EXACT width file
	safe_snprintf(path, MAX_PATH, "%s.%ucol.%s", prefix, term->cols, ext);
	if (fexistcase(path))
		return true;
	// Display specified MINIMUM width file
	glob_t g = {0};
	safe_snprintf(path, MAX_PATH, "%s.c*.%s", prefix, ext);
	if (xp_globi(path, GLOB_NOESCAPE | GLOB_MARK, NULL, &g) == 0) {
		char*    p;
		char     term[MAX_PATH + 1];
		safe_snprintf(term, sizeof(term), ".%s", ext);
		size_t   skip = safe_snprintf(path, MAX_PATH, "%s.c", prefix);
		unsigned max = 0;
		for (size_t i = 0; i < g.gl_pathc; i++) {
			unsigned long c = strtoul(g.gl_pathv[i] + skip, &p, 10);
			if (stricmp(p, term) != 0) // Some other weird pattern ending in c*.<ext>
				continue;
			if (c <= this->term->cols && c > max) {
				max = c;
				safe_snprintf(path, MAX_PATH, "%s", g.gl_pathv[i]);
			}
		}
		globfree(&g);
		if (max > 0)
			return true;
	}

	safe_snprintf(path, MAX_PATH, "%s.%s", prefix, ext);
	return fexistcase(path) ? true : false;
}

bool sbbs_t::menu_exists(const char *code, const char* ext, char* path)
{
	char pathbuf[MAX_PATH + 1];
	if (path == NULL)
		path = pathbuf;

	if (menu_file[0]) {
		strncpy(path, menu_file, MAX_PATH);
		return fexistcase(path) ? true : false;
	}

	/* Either <menu>.asc or <menu>.msg or <menu>.ans is required */
	static const char* required_exts[] = { "asc", "msg", "ans" };
	const char* const* exts = required_exts;
	size_t             total_exts = sizeof required_exts / sizeof required_exts[0];
	if (ext != NULL) {
		exts = &ext;
		total_exts = 1;
	}

	/* A full path (e.g. data/dirs/<code>) is usually absent, and each
	   case-insensitive lookup below would scan its (large) directory */
	if (isfullpath(code)) {
		glob_t      g = {0};
		bool        found = false;
		SAFEPRINTF(pathbuf, "%s.*", code);
		if (xp_globi(pathbuf, GLOB_NOSORT, NULL, &g) == 0) {
			for (size_t i = 0; i < g.gl_pathc && !found; i++) {
				const char* p = getfext(g.gl_pathv[i]);
				for (size_t e = 0; p != NULL && e < total_exts && !found; e++)
					found = stricmp(p + 1, exts[e]) == 0;
			}
		}
		globfree(&g);
		if (!found)
			return false;
	}

	/* If a menu subdirectory is in effect, search it exhaustively (all required
	   extensions) before falling back to the default menu dir, and search the
	   mods dir exhaustively before the stock text dir, so a customized
	   lower-priority extension isn't preempted by a stock file of a
	   higher-priority extension (issue #1182). */
	for (const char* subdir = menu_dir; ; subdir = "") {
		for (int tier = 0; tier < 2; tier++) {
			bool mods = (tier == 0);
			for (size_t e = 0; e < total_exts; e++) {
				if (menu_exists_in(code, exts[e], subdir, mods, path))
					return true;
			}
		}
		if (isfullpath(code) || *subdir == '\0')
			return false;
	}
}

/****************************************************************************/
/* Displays a random menu file (e.g. from the text/menu directory)          */
/****************************************************************************/
bool sbbs_t::random_menu(const char *name, int mode, JSObject* obj)
{
	char       path[MAX_PATH + 1];
	glob_t     g = {0};
	str_list_t names = NULL;

	char       stockpath[MAX_PATH + 1];
	SAFEPRINTF2(stockpath, "%smenu/%s", cfg.text_dir, name);
	// Resolve "menu/.." lexically, as printfile() will, not via a symlinked menu dir
	if (FULLPATH(path, stockpath, sizeof path) == NULL)
		SAFECOPY(path, stockpath);
	if (cfg.mods_dir[0] != '\0') {
		char modpath[MAX_PATH + 1];
		char tmppath[MAX_PATH + 1];
		SAFEPRINTF2(modpath, "%stext/menu/%s", cfg.mods_dir, name);
		FULLPATH(tmppath, modpath, sizeof tmppath);
		SAFECOPY(modpath, tmppath);
		if (fexist(modpath))
			SAFECOPY(path, modpath);
	}
	if (glob(path, GLOB_NOESCAPE | GLOB_MARK, NULL, &g) != 0) {
		return false;
	}
	for (size_t i = 0; i < g.gl_pathc; i++) {
		char* ext = strchr(getfname(g.gl_pathv[i]), '.'); // intentionally not using getfext() - issue #380
		if (ext == NULL)
			continue;
		*ext = 0;
		strListPush(&names, g.gl_pathv[i]);
	}
	globfree(&g);
	strListDedupe(&names, /* case_sensitive: */ true);
	bool   result = false;
	size_t count = strListCount(names);
	while (count > 0) {
		size_t i = sbbs_random(count);
		if (menu_exists(names[i], NULL, path)) {
			result = menu(names[i], mode, obj);
			if (result == true)
				break;
		}
		strListFastDelete(names, i, 1);
		--count;
	}
	strListFree(&names);
	return result;
}
