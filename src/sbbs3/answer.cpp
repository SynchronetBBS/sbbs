/* Synchronet answer "caller" function */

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
#include "termaudio.h"
#include "telnet.h"
#include "petdefs.h"

extern "C" void client_on(SOCKET sock, client_t* client, BOOL update);

// The colors (256 or 16777216) a terminal type name, e.g. "xterm-256color",
// says the terminal supports (0: the name doesn't say)
static unsigned
term_name_colors(const char* name)
{
	char lwr[TELNET_TERM_MAXLEN + 1];
	SAFECOPY(lwr, name);
	strlwr(lwr);
	if (strstr(lwr, "truecolor") != NULL || strstr(lwr, "24bit") != NULL || strstr(lwr, "-direct") != NULL)
		return 16777216;
	if (strstr(lwr, "256color") != NULL)
		return 256;
	return 0;
}

// Parses a palette entry report, e.g. "]4;1;rgb:00/00/aa" (or with 1 to 4
// hex digits per component), into an index and 0xRRGGBB
static bool
parse_palette_report(const char* p, unsigned* index, uint32_t* rgb)
{
	char* end;

	if (strncmp(p, "]4;", 3) != 0)
		return false;
	*index = strtoul(p + 3, &end, 10);
	if (strncmp(end, ";rgb:", 5) != 0)
		return false;
	p = end + 5;
	*rgb = 0;
	for (int i = 0; i < 3; i++) {
		unsigned long val = strtoul(p, &end, 16);
		int           digits = (int)(end - p);
		if (digits < 1 || digits > 4 || (i < 2 && *end != '/'))
			return false;
		*rgb = (*rgb << 8) | (uint32_t)(val * 255 / ((1UL << (digits * 4)) - 1));
		p = end + 1;
	}
	return true;
}

// Does a device attributes reply, e.g. "[?62;4;22c" (DA1) or "[<0;1;4c" (CTDA),
// list attr? The first parameter (DA1's terminal class, CTDA's 0) is skipped.
static bool
da_reply_has_attr(const char* p, char intro, unsigned long attr)
{
	if (p[0] != '[' || p[1] != intro || *lastchar(p) != 'c')
		return false;
	p += 2;
	p += strspn(p, "0123456789");
	while (*p == ';') {
		char*         end;
		unsigned long val = strtoul(++p, &end, 10);
		if (end != p && val == attr)
			return true;
		p = end;
	}
	return false;
}

// Is this a device attributes reply from a terminal that handles DECSCS (select
// communication speed)? CTerm and the like reply with a private '=' or '<', and
// a DEC terminal with its class: 64 (VT420) and up. Others may print part of a
// DECSCS sequence (#1591).
static bool
da_reply_indicates_decscs(const char* p)
{
	if (*p != '[' || *lastchar(p) != 'c')
		return false;
	return p[1] == '=' || p[1] == '<' || (p[1] == '?' && strtoul(p + 2, NULL, 10) >= 64);
}

// Erases whatever a terminal printed of a request that it should have consumed
#define ERASE_PRINTED_REQUEST "\r\x1b[K"

const term_transport_info& get_transport_info(term_transport transport)
{
	static const term_transport_info telnet = { "Telnet", NODE_CONNECTION_TELNET };
	static const term_transport_info rlogin = { "RLogin", NODE_CONNECTION_RLOGIN };
	static const term_transport_info ssh    = { "SSH", NODE_CONNECTION_SSH };
	static const term_transport_info raw    = { "Raw", NODE_CONNECTION_RAW };

	switch (transport) {
		case term_transport::rlogin:
			return rlogin;
		case term_transport::ssh:
			return ssh;
		case term_transport::raw:
			return raw;
		case term_transport::telnet:
			break;
	}
	return telnet;
}

/****************************************************************************/
/* Sets everything that says how the client is connected					*/
/****************************************************************************/
void sbbs_t::set_transport(term_transport new_transport)
{
	const term_transport_info& info = get_transport_info(new_transport);

	transport = new_transport;
	SAFECOPY(client.protocol, info.name);
	SAFECOPY(connection, info.name);
	node_connection = info.node_connection;

	rlogin_auto_login = new_transport == term_transport::rlogin; // cleared by answer() if no user name is received

	// For Baja modules, which can change it: use the above instead
	sys_status = (sys_status & ~SS_TRANSPORT) | transport_status();
}

int sbbs_t::transport_status()
{
	if (transport == term_transport::ssh)
		return SS_SSH;
	return rlogin_auto_login ? SS_RLOGIN : 0;
}

uint sbbs_t::telnet_mode()
{
	return (telnet_active() ? 0 : TELNET_MODE_OFF) | (telnet_passthru ? TELNET_MODE_GATE : 0);
}

/****************************************************************************/
/* Only an SFTP channel is in use: the transport is still SSH.				*/
/* A user that logged-on to a terminal first is still an "SSH" user.		*/
/****************************************************************************/
void sbbs_t::set_sftp_session(bool sftp_logon)
{
	sftp_session = true;
	if (sftp_logon) {
		SAFECOPY(client.protocol, "SFTP");
		SAFECOPY(connection, client.protocol);
	}
}

/****************************************************************************/
/* A dial-up caller (e.g. via SexPOTS) is known by the modem's data rate	*/
/****************************************************************************/
void sbbs_t::set_dialup_rate(uint rate)
{
	// The highest values are the NODE_CONNECTION_* types, the lowest of which is SFTP
	node_connection = (ushort)MIN(rate, NODE_CONNECTION_SFTP - 1);
	SAFEPRINTF(connection, "%u", rate);
}

bool sbbs_t::answer()
{
	char      str[MAX_PATH + 1], str2[MAX_PATH + 1], c;
	char      tmp[MAX_PATH];
	char      path[MAX_PATH + 1];
	int       i, l, in;
	struct tm tm;
	max_socket_inactivity = startup->max_dumbterm_inactivity;
	useron.number = 0;
	answertime = logontime = starttime = now = time(NULL);
	/* Caller ID string is client IP address, by default (may be overridden later) */
	SAFECOPY(cid, client_ipaddr);

	memset(&tm, 0, sizeof(tm));
	localtime_r(&now, &tm);

	llprintf("@", "%-6s  %s %s %02d %u            Node %3u"
	              , tm_as_hhmm(&cfg, &tm, str2)
	              , wday[tm.tm_wday]
	              , mon[tm.tm_mon], tm.tm_mday, tm.tm_year + 1900, cfg.node_num);

	llprintf("@+", "%s  %s [%s]", connection, client_name, client_ipaddr);

	if (client_ident[0]) {
		llprintf("@*", "Identity: %s", client_ident);
	}

	// Full logins check the system password in login(), after the user password.
	bool full_login = false;
	auto allow_full_login = [this]() {
		return !term_output_disabled && useron.number
		    && !(sys_status & SS_QWKLOGON) && !(useron.rest & UREST_QWK_NODE);
	};

	if (transport == term_transport::rlogin) {
		if (incom(1000) == 0) {
			for (i = 0; i < (int)sizeof(str) - 1; i++) {
				in = incom(1000);
				if (in == 0 || in == NOINP)
					break;
				str[i] = in;
			}
			str[i] = 0;
			for (i = 0; i < (int)sizeof(str2) - 1; i++) {
				in = incom(1000);
				if (in == 0 || in == NOINP)
					break;
				str2[i] = in;
			}
			str2[i] = 0;
			for (i = 0; i < (int)sizeof(terminal) - 1; i++) {
				in = incom(1000);
				if (in == 0 || in == NOINP)
					break;
				terminal[i] = in;
			}
			terminal[i] = 0;
			lprintf(LOG_DEBUG, "RLogin: '%.*s' / '%.*s' / '%s'"
			        , LEN_ALIAS * 2, str
			        , LEN_ALIAS * 2, str2
			        , terminal);
			SAFECOPY(rlogin_term, terminal);
			SAFECOPY(rlogin_name, parse_login(str2));
			SAFECOPY(rlogin_pass, str);
			/* Truncate terminal speed (e.g. "/57600") from terminal-type string
			   (but keep full terminal type/speed string in rlogin_term): */
			truncstr(terminal, "/");
			useron.number = 0;
			bool lookup_failed = false;
			if (rlogin_name[0]) {
				int usernum = find_login_id(&cfg, rlogin_name);
				if (usernum < 0) {
					lprintf(LOG_ERR, "%04d %s !ERROR %d looking up user '%s'"
					        , client_socket.load(), client.protocol, usernum, rlogin_name);
					lookup_failed = true;
				}
				else
					useron.number = usernum;
			}
			if (useron.number) {
				int result = getuserdat(&cfg, &useron);
				if (result != USER_SUCCESS) {
					lprintf(LOG_ERR, "%04d %s !ERROR %d reading user data for '%s'"
					        , client_socket.load(), client.protocol, result, rlogin_name);
					useron.number = 0;
					lookup_failed = true;
				}
			}
			if (useron.number) {
				full_login = (startup->options & BBS_OPT_RLOGIN_FULL_LOGIN)
				    && strncmp(terminal, "xtrn=", 5) != 0 && allow_full_login();
				SAFEPRINTF(path, "%srlogin.cfg", cfg.ctrl_dir);
				if (!findstr(client.addr, path)) {
					SAFECOPY(tmp, rlogin_pass);
					for (i = 0; i < 3 && online; i++) {
						if (stricmp(tmp, useron.pass)) {
							if (cfg.sys_misc & SM_ECHO_PW)
								llprintf(LOG_NOTICE, "+!", "(%04u)  %-25s  FAILED Password attempt: '%s'"
								              , useron.number, useron.alias, tmp);
							else
								llprintf(LOG_NOTICE, "+!", "(%04u)  %-25s  FAILED Password attempt"
								              , useron.number, useron.alias);
							badlogin(useron.alias, tmp);
							rioctl(IOFI);       /* flush input buffer */
							bputs(text[InvalidLogon]);
							bputs(text[PasswordPrompt]);
							console |= CON_PASSWORD;
							getstr(tmp, LEN_PASS * 2, K_UPPER | K_LOWPRIO | K_TAB);
							console &= ~CON_PASSWORD;
						}
						else {
							if (!full_login && login_requires_sys_pass()) {
								rioctl(IOFI);       /* flush input buffer */
								if (!chksyspass())
									bputs(text[InvalidLogon]);
								else {
									i = 0;
									break;
								}
							}
							else {
								i = 0;
								break;
							}
						}
					}
					if (i) {
						if (stricmp(tmp, useron.pass)) {
							if (cfg.sys_misc & SM_ECHO_PW)
								llprintf(LOG_NOTICE, "+!", "(%04u)  %-25s  FAILED Password attempt: '%s'"
								              , useron.number, useron.alias, tmp);
							else
								llprintf(LOG_NOTICE, "+!", "(%04u)  %-25s  FAILED Password attempt"
								              , useron.number, useron.alias);
							badlogin(useron.alias, tmp);
							bputs(text[InvalidLogon]);
						}
						lprintf(LOG_DEBUG, "!CLIENT IP (%s) NOT LISTED in %s", client.addr, path);
						useron.number = 0;
						hangup();
					}
				}
			}
			else if (!lookup_failed) {
				if (cfg.sys_misc & SM_ECHO_PW)
					lprintf(LOG_NOTICE, "RLogin !UNKNOWN USER: '%s' (password: %s)", rlogin_name, rlogin_pass);
				else
					lprintf(LOG_NOTICE, "RLogin !UNKNOWN USER: '%s'", rlogin_name);
				badlogin(rlogin_name, rlogin_pass);
			}
		}
		if (rlogin_name[0] == 0) {
			lprintf(LOG_NOTICE, "!RLogin: No user name received");
			rlogin_auto_login = false;
			sys_status &= ~SS_RLOGIN;
		}
	}

	if (online && telnet_active()) {
		/* Disable Telnet Terminal Echo */
		request_telnet_opt(TELNET_WILL, TELNET_ECHO);
		/* Will suppress Go Ahead */
		request_telnet_opt(TELNET_WILL, TELNET_SUP_GA);
		/* Retrieve terminal type and speed from telnet client --RS */
		request_telnet_opt(TELNET_DO, TELNET_TERM_TYPE);
		request_telnet_opt(TELNET_DO, TELNET_TERM_SPEED);
		request_telnet_opt(TELNET_DO, TELNET_SEND_LOCATION);
		request_telnet_opt(TELNET_DO, TELNET_NEGOTIATE_WINDOW_SIZE);
		if (startup->options & BBS_OPT_TELNET_USERNAME)
			request_telnet_opt(TELNET_DO, TELNET_NEW_ENVIRON);
		/* Offer to report our view of the options (RFC 859) */
		request_telnet_opt(TELNET_WILL, TELNET_STATUS);
		/* The client's view is only logged, when debugging Telnet */
		if (startup->options & BBS_OPT_DEBUG_TELNET)
			request_telnet_opt(TELNET_DO, TELNET_STATUS);
	}
	if (transport == term_transport::ssh) {
		if (!answer_ssh()) {
			useron.number = 0;
			stop_ssh();
			return false;
		}
		if (term_output_disabled) {
			term->cols = 0;
			term->rows = 0;
			SAFECOPY(terminal, "sftp");
			term->mouse_mode = MOUSE_MODE_OFF;
			autoterm = 0;
			sys_status |= SS_USERON;
			set_sftp_session(/* sftp_logon: */ true);
			SAFECOPY(client.user, useron.alias);
			client.usernum = useron.number;
			client_on(client_socket, &client, /* update: */ TRUE);
			if (getnodedat(cfg.node_num, &thisnode, true)) {
				if ((useron.exempt & UEXEMPT_QUIET_NODE && useron.misc & QUIET))
					thisnode.status = NODE_QUIET;
				else
					thisnode.status = NODE_INUSE;
				thisnode.action = NODE_XFER;
				thisnode.connection = node_connection_type();
				thisnode.useron = useron.number;
				putnodedat(cfg.node_num, &thisnode);
			}
			SAFECOPY(useron.connection, connection);
			SAFECOPY(useron.ipaddr, client_ipaddr);
			SAFECOPY(useron.host, client_name);
			useron.logons++;
			putuserdat(&useron);
			llprintf("++", "(%04u)  %-25s  %s Logon"
			         , useron.number, useron.alias, client.protocol);
			max_socket_inactivity = startup->max_sftp_inactivity;
		}
		ssh_io_ready = true;
		full_login = (startup->options & BBS_OPT_SSH_FULL_LOGIN) && allow_full_login();
		if (full_login)
			bputs(ssh_banner.c_str());
		else if (!term_output_disabled && login_requires_sys_pass()) {
			rioctl(IOFI);       /* flush input buffer */
			if (!chksyspass()) {
				bputs(text[InvalidLogon]);
				hangup();
				useron.number = 0;
				return false;
			}
		}
	}

	/* Detect terminal type */
	if (!term_output_disabled) {
		// Grab telnet terminal if negotiated already
		if (telnet_active()) {
			// A PETSCII port ignores the terminal type, so waits for the
			// window size instead (e.g. 80x24 with SyncTERM's status line)
			bool petscii = (autoterm & PETSCII) != 0;
			unsigned loops = 0;
			// TODO: Any way to detect if the remote send a zero-length type?
			lprintf(LOG_DEBUG, "Waiting for telnet terminal negotiation");
			while (online) {
				/* Stop the input thread from writing to the telnet_* vars */
				pthread_mutex_lock(&input_thread_mutex);
				uchar naws = telnet_remote_option[TELNET_NEGOTIATE_WINDOW_SIZE];
				uchar ttype = telnet_remote_option[TELNET_TERM_TYPE];
				if (naws == TELNET_WILL) {
					if (telnet_cols >= TERM_COLS_MIN && telnet_cols <= TERM_COLS_MAX)
						term->cols = telnet_cols;
					if (telnet_rows >= TERM_ROWS_MIN && telnet_rows <= TERM_ROWS_MAX)
						term->rows = telnet_rows;
				}
				bool done;
				if (petscii)
					done = naws == TELNET_WONT || (naws == TELNET_WILL && (telnet_rows != 0 || telnet_cols != 0));
				else {
					if (telnet_terminal[0])
						SAFECOPY(terminal, telnet_terminal);
					done = telnet_terminal[0] || (ttype != TELNET_WILL && ttype != 0);
				}
				pthread_mutex_unlock(&input_thread_mutex);
				if (done || ++loops >= 30)
					break;
				if ((petscii ? naws : ttype) == 0 && loops >= 10)
					break;
				mswait(100);    // Allow some time for Telnet negotiation
			}
			lprintf(LOG_DEBUG, "Telnet terminal negotiation wait complete (%u loops)", loops);
		}
		rioctl(IOFI);       /* flush input buffer */
		safe_snprintf(str, sizeof(str), "%s  %s", VERSION_NOTICE, COPYRIGHT_NOTICE);
		// The width is known here only when the client reported it (e.g. Telnet NAWS)
		auto show_notice = [&]() {
			if (term->cols < TERM_COLS_DEFAULT) {
				term->center(VERSION_NOTICE);
				term->center(COPYRIGHT_NOTICE);
			} else
				term->center(str, P_80COLS);
		};
		if (strcmp(terminal, "PETSCII") == 0) {
			autoterm |= PETSCII;
			update_terminal(this);
		}
		if (autoterm & PETSCII) {
			SAFECOPY(terminal, "PETSCII");
			term_out(PETSCII_UPPERLOWER); // main.cpp sends it too soon for SSH
			reset_pause();
			cls();
			show_notice();
		} else {    /* ANSI+ terminal detection */
			/*
			 * TODO: Once this merges, it would be good to split the "ANSI detection"
			 *       out from feature detection (rows/cols/UTF8/CTerm/RIP/etc) so the
			 *       ANSI_Terminal class can be responsible for collecting the
			 *       details of the ANSI implementation.
			 */
			term_out( "\r\n"      /* locate cursor at column 1 */
			        "\x1b[s"    /* save cursor position (necessary for HyperTerm auto-ANSI) */
			        "\x1b[0c"   /* Request CTerm version, or device attributes (DA1) */
			        "\x1b[<0c"  /* Request CTerm device attributes (CTDA) */
			        // Some terminals (e.g. macOS Terminal.app) print part of the next 4 requests: erase each (#1582)
			        "\x1b[?1000$p" // Request mouse tracking mode (DECRQM)
			        ERASE_PRINTED_REQUEST
			        "\x1b_SyncTERM:Q;libsndfile\x1b\\"  /* Query terminal audio-file support */
			        ERASE_PRINTED_REQUEST
			        "\x1b_SyncTERM:Q;JXL\x1b\\"  /* Query terminal JPEG XL support */
			        ERASE_PRINTED_REQUEST
			        "\x1b[38;2;1;2;3m" // a 24-bit color, reported back by the next request where supported
			        "\x1bP$qm\x1b\\" // Request SGR state (DECRQSS)
			        "\x1b[0m"   // don't erase with the attributes set above
			        ERASE_PRINTED_REQUEST
			        "\x1b]4;0;?;1;?;2;?;3;?;4;?;5;?;6;?;7;?;8;?;9;?;10;?;11;?;12;?;13;?;14;?;15;?\x1b\\" // Request palette (OSC 4)
			        "\x1b[255B" /* locate cursor as far down as possible */
			        "\x1b[255C" /* locate cursor as far right as possible */
			        "\x1b[30;40m" // black on black
			        "\b_"       /* need a printable char at this location to actually move cursor */
			        "\x1b[6n"   /* Get cursor position */
			        "\x1b[u"    /* restore cursor position */
			        "\x1b[!_"   /* RIP? */
			        "\x1b[H"    /* home cursor */
			        "\xC"       /* clears the screen, or is a line feed (e.g. xterm, Windows Terminal): reported below */
			        "\r"        /* Move cursor left */
			        "\xe2\x81\xa0"  // UTF-8 Word Joiner (U+2060), not obsolete ZWNBSP (#1284)
			        "\x1b[6n"   /* Get cursor position (again) */
			        "\x1b[0m"   /* "Normal" colors */
			        "\x1b[2J"   /* clear screen */
			        "\x1b[H"    /* home cursor */
			        "\xC"       /* clear screen (in case not ANSI) */
			        "\r"        /* Move cursor left (in case previous char printed) */
			        );
			char resp[2048];
			char resp_esc[sizeof(resp) * 4];
			i = l = 0;
			term->row = 0;
			reset_pause();
			show_notice();

			while (i++ < 50 && l < (int)sizeof(resp) - 1) {     /* wait up to 5 seconds for response */
				c = incom(100) & 0x7f;
				if (c == 0)
					continue;
				i = 0;
				if (l == 0 && c != ESC)  // response must begin with escape char
					continue;
				resp[l++] = c;
				if (c == 'R') {   /* break immediately if ANSI response */
					mswait(500);
					break;
				}
			}

			while ((c = (incom(100) & 0x7f)) != 0 && l < (int)sizeof(resp) - 1)
				resp[l++] = c;
			resp[l] = 0;

			if (l) {
				truncsp(resp);
				c_escape_str(resp, resp_esc, sizeof(resp_esc) - 1, true);
				lprintf(LOG_DEBUG, "received terminal auto-detection response: '%s'", resp_esc);

				if (strstr(resp, "RIPSCRIP")) {
					if (terminal[0] == 0)
						SAFECOPY(terminal, "RIP");
					logline("@R", strstr(resp, "RIPSCRIP"));
					autoterm |= (RIP | COLOR | ANSI);
				}

				char*    tokenizer = NULL;
				char*    p = strtok_r(resp, "\x1b", &tokenizer);
				unsigned cursor_pos_report = 0;
				bool     ctda_pixelops = false;
				while (p != NULL) {
					int      x, y;
					unsigned fork = 0;
					unsigned jxl_state;
					unsigned mouse_mode_state;

					if (terminal[0] == 0)
						SAFECOPY(terminal, "ANSI");
					autoterm |= (ANSI | COLOR);
					unsigned palette_index;
					uint32_t palette_rgb;
					if (parse_palette_report(p, &palette_index, &palette_rgb)) {
						term->palette = true;
						if (palette_index < term->palette_rgb.size()) {
							term->palette_rgb[palette_index] = palette_rgb;
							term->palette_known |= (1 << palette_index);
						}
					}
					if (da_reply_indicates_decscs(p))
						term->decscs = true;
					if (da_reply_has_attr(p, '<', 3))
						term->palette = true;
					if (da_reply_has_attr(p, '<', 6)) {
						lprintf(LOG_DEBUG, "received CTerm device attributes report: extended palette (256 and 24-bit colors)");
						term->palette_ext = true;
						term->colors = 16777216;
					}
					if (strncmp(p, "P1$r", 4) == 0 && *lastchar(p) == 'm') {   // DECRQSS reply: the SGR state
						lprintf(LOG_DEBUG, "received SGR state report: '%s'", p + 4);
						// Either separator: "38;2;1;2;3", "38:2:1:2:3" or "38:2::1:2:3" (with a color space)
						if (strstr(p, "38;2;1;2;3") || strstr(p, "38:2:1:2:3") || strstr(p, "38:2::1:2:3"))
							term->colors = 16777216;
						else if ((strstr(p, "38;5;") || strstr(p, "38:5:")) && term->colors < 256)
							term->colors = 256;  // converted to the nearest 256-color palette entry
					}
					if (sscanf(p, "[%u;%uR", &y, &x) == 2) {
						cursor_pos_report++;
						lprintf(LOG_DEBUG, "received ANSI cursor position report [%u]: %ux%u"
						        , cursor_pos_report, x, y);
						if (cursor_pos_report == 1) {
							/* Sanity check the coordinates in the response: */
							if (x >= TERM_COLS_MIN && x <= TERM_COLS_MAX)
								term->cols = x;
							if (y >= TERM_ROWS_MIN && y <= TERM_ROWS_MAX)
								term->rows = y;
						} else {    // second report
							if (x < 3) { // Word Joiner didn't move cursor (more than one column)
								autoterm |= UTF8;
								unicode_zerowidth = x - 1;
							}
							// The form feed sent after clearing the screen moved the cursor down
							if (y == 2)
								term->row++;
						}
					} else if (sscanf(p, "[=67;84;101;114;109;%u;%u;%u", &x, &y, &fork) >= 2 && *lastchar(p) == 'c') {
						// A forked CTerm (e.g. TERMinator) reports a third component: its own revision
						if (fork != 0)
							lprintf(LOG_INFO, "received CTerm version report: %u.%u.%u (fork)", x, y, fork);
						else
							lprintf(LOG_INFO, "received CTerm version report: %u.%u", x, y);
						term->cterm_version = (x * 1000) + y;
						term->cterm_fork = fork;
					} else if (sscanf(p, "[=1;%u", &jxl_state) == 1 && strcmp(lastchar(p) - 1, "-n") == 0) {
						lprintf(LOG_DEBUG, "received terminal JPEG XL support report: %u", jxl_state);
						term->jxl = (jxl_state == 1);
					} else if (sscanf(p, "[?1000;%u$y", &mouse_mode_state) == 1) {
						// 0 = mode not recognized, 1/2 = set/reset, 3/4 = permanently set/reset
						lprintf(LOG_DEBUG, "received mouse tracking mode report: %u", mouse_mode_state);
						mouse_detected = (mouse_mode_state >= 1 && mouse_mode_state <= 3);
					} else if (da_reply_has_attr(p, '?', 4)) {
						lprintf(LOG_DEBUG, "received device attributes report: Sixel supported");
						term->sixel = true;
					} else if (da_reply_has_attr(p, '<', 4)) {
						lprintf(LOG_DEBUG, "received CTerm device attributes report: pixel operations supported");
						term->sixel = true;
						ctda_pixelops = true;
					} else {
						int audio_state = termaudio_parse_audio_state(p);
						if (audio_state >= 0) {
							lprintf(LOG_DEBUG, "received terminal audio state report: libsndfile=%d"
							        , audio_state);
							term->audio_apc = true;
							term->audio_files = (audio_state == 1);
						}
					}
					p = strtok_r(NULL, "\x1b", &tokenizer);
				}
				// SyncTERM's APC PPM commands arrived in CTerm 1.316
				term->ppm = ctda_pixelops && term->cterm_version >= 1316;
				// Many terminals that answer neither request say it in their name
				unsigned name_colors = MAX(term_name_colors(terminal), MAX(term_name_colors(telnet_terminal), term_name_colors(rlogin_term)));
				if (name_colors > term->colors) {
					lprintf(LOG_DEBUG, "terminal type name indicates %u colors", name_colors);
					term->colors = name_colors;
				}
				if (term->colors > 16)
					lprintf(LOG_DEBUG, "terminal supports %u colors", term->colors);
				if (term->palette) {
					int reported = 0;
					for (unsigned i = 0; i < term->palette_rgb.size(); i++)
						reported += (term->palette_known >> i) & 1;
					lprintf(LOG_DEBUG, "terminal palette can be changed (%d of its 16 colors reported)", reported);
				}
			}

			rioctl(IOFI); /* flush left-over or late response chars */

			if (!autoterm) {
				autoterm |= NO_EXASCII;
				if (resp[0]) {
					c_escape_str(resp, resp_esc, sizeof(resp_esc) - 1, true);
					lprintf(LOG_NOTICE, "terminal auto-detection failed, response: '%s'", resp_esc);
				}
			}
			if (terminal[0])
				lprintf(LOG_DEBUG, "auto-detected terminal type: %ux%u %s", term->cols, term->rows, terminal);
			else
				SAFECOPY(terminal, "DUMB");
		}

		/* AutoLogon via IP or Caller ID here */
		if (!useron.number && !auto_login()
		    && (startup->options & BBS_OPT_AUTO_LOGON) && client_ipaddr[0]) {
			useron.number = finduserstr(0, USER_IPADDR, client_ipaddr);
			if (useron.number) {
				getuserdat(&cfg, &useron);
				if (!(useron.misc & AUTOLOGON) || !(useron.exempt & UEXEMPT_AUTOLOGON))
					useron.number = 0;
			}
		}

		if (useron.number && !user_is_active(&useron)) {
			lprintf(LOG_NOTICE, "!DELETED or INACTIVE user #%u", useron.number);
			bputs(text[UnknownUser]);
			badlogin(useron.alias, /* passwd: */ NULL);
			useron.number = 0;
			hangup();
		}

		if (!online) {
			useron.number = 0;
			return false;
		}

		if (telnet_active()) {
			/* Stop the input thread from writing to the telnet_* vars */
			pthread_mutex_lock(&input_thread_mutex);

			if (telnet_cmds_received) {
				if (telnet_speed > 0) {
					lprintf(LOG_INFO, "Telnet Speed: %u bps", telnet_speed.load());
					cur_rate = telnet_speed;
					cur_cps = telnet_speed / 10;
				}
				if (stricmp(telnet_terminal, "sexpots") == 0) { /* dial-up connection (via SexPOTS) */
					llprintf("@S", "%s connection detected at %u bps", terminal, cur_rate);
					set_dialup_rate(cur_rate);
					SAFECOPY(cid, "Unknown");
					SAFECOPY(client_name, "Unknown");
					if (telnet_location[0]) {            /* Caller-ID info provided */
						llprintf("@*", "CID: %s", telnet_location);
						SAFECOPY(cid, telnet_location);
						truncstr(cid, " ");              /* Only include phone number in CID */
						char* p = telnet_location;
						FIND_WHITESPACE(p);
						SKIP_WHITESPACE(p);
						if (*p) {
							SAFECOPY(client_name, p);    /* CID name, if provided (maybe 'P' or 'O' if private or out-of-area) */
						}
					}
					SAFECOPY(client.addr, cid);
					SAFECOPY(client.host, client_name);
					client_on(client_socket, &client, TRUE /* update */);
				} else {
					if (telnet_location[0]) {            /* Telnet Location info provided */
						lprintf(LOG_INFO, "Telnet Location: %s", telnet_location);
						if (trashcan(telnet_location, "ip-silent")) {
							pthread_mutex_unlock(&input_thread_mutex);
							hangup();
							return false;
						}
						if (trashcan(telnet_location, "ip")) {
							pthread_mutex_unlock(&input_thread_mutex);
							lprintf(LOG_NOTICE, "%04d %s !TELNET LOCATION BLOCKED in ip.can: %s"
							        , client_socket.load(), client.protocol, telnet_location);
							hangup();
							return false;
						}
						SAFECOPY(cid, telnet_location);
					}
				}
				if (telnet_terminal[0])
					SAFECOPY(terminal, telnet_terminal);
				if (telnet_cols >= TERM_COLS_MIN && telnet_cols <= TERM_COLS_MAX)
					term->cols = telnet_cols;
				if (telnet_rows >= TERM_ROWS_MIN && telnet_rows <= TERM_ROWS_MAX)
					term->rows = telnet_rows;
			} else {
				lprintf(LOG_NOTICE, "no Telnet commands received, reverting to Raw TCP mode");
				set_transport(term_transport::raw);
				client_on(client_socket, &client, /* update: */ TRUE);
			}
			pthread_mutex_unlock(&input_thread_mutex);

			if (!useron.number) {
				char name[sizeof telnet_user];
				{
					std::lock_guard<std::mutex> lock(telnet_opt_mutex);
					SAFECOPY(name, telnet_user);
				}
				if (name[0]) {
					// Some clients send the user's name on their own computer: that's not a failed login
					// attempt here. Always prompting for a password is to not reveal which names exist.
					const char* id = (*name == '*' || *name == '!') ? name + 1 : name;  // see parse_login()
					if ((cfg.sys_login & LOGIN_PWPROMPT) || find_login_id(&cfg, id) > 0) {
						lprintf(LOG_INFO, "Telnet user name: '%s'", name);
						SAFECOPY(rlogin_name, name);    // for the login module
					} else
						lprintf(LOG_INFO, "Telnet user name ignored (unknown user): '%s'", name);
				}
			}
		}
		lprintf(LOG_INFO, "terminal type: %ux%u %s %s", term->cols, term->rows, term_charset(autoterm), terminal);
		SAFECOPY(client_ipaddr, cid);   /* Over-ride IP address with Caller-ID info */
		SAFECOPY(useron.host, client_name);
	}

	update_nodeterm();

	if (!term_output_disabled) {
		pending_login_t authenticated{};
		// (an unknown name from a Telnet client is left to the login prompt)
		if (!useron.number
		    && auto_login()
		    && rlogin_name[0] != 0
		    && !(cfg.sys_misc & SM_CLOSED)
		    && find_login_id(&cfg, rlogin_name) == 0
		    && !::trashcan(&cfg, rlogin_name, "name")) {
			lprintf(LOG_INFO, "%s !UNKNOWN specified username: '%s', starting new user sign-up", client.protocol, rlogin_name);
			bprintf("%s: %s\r\n", text[UNKNOWN_USER], rlogin_name);
			if (!newuser())
				llprintf(LOG_NOTICE, "N-", "%s !New user registration canceled", client.protocol);
		} else if (full_login) {
			// Start the login module as for a manual login, with only the alias
			// supplied. Keep the authenticated account number out of script control.
			authenticated.number = useron.number;
			SAFECOPY(authenticated.alias, useron.alias);
			SAFECOPY(rlogin_name, useron.alias);
			rlogin_pass[0] = 0;
			useron = {};
			SAFECOPY(useron.host, client_name);
		}

		if (autoterm != NO_EXASCII)
			max_socket_inactivity = startup->max_login_inactivity;

		if (!useron.number) {    /* manual/regular login */

			/* Display ANSWER screen */
			rioctl(IOSM | PAUSE);
			sys_status |= SS_PAUSEON;
			menu("../answer");  // Should use P_NOABORT ?
			// Pausing stays forced on through the login prompt, until getkey()
			pause_on_until_input = true;
			pending_login = authenticated;
			if (online && (i = exec_mod(&cfg.login_mod)) != 0)
				lprintf(LOG_ERR, "Error %d executing login module", i);
			pending_login = {};
			end_login_pause();
		} else  /* auto login here */
			logon();
	}

	if (!useron.number)
		hangup();

	if (!online)
		return false;

	if (!(sys_status & SS_USERON)) {
		errormsg(WHERE, ERR_CHK, "User not logged on", sys_status);
		hangup();
		return false;
	}

	if (!term_output_disabled)
		max_socket_inactivity = startup->max_session_inactivity;
	return true;
}
