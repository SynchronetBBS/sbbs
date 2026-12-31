/* Synchronet telnet gateway routines */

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
#include "telnet.h"

struct TelnetProxy
{
	SOCKET sock;
	uint8_t local_option[0x100]{};
	uint8_t remote_option[0x100]{};
	sbbs_t* sbbs;
	size_t cmdlen = 0;
	uint8_t cmd[64];
	uint8_t outbuf[1024];

	TelnetProxy(SOCKET sock_, sbbs_t* sbbs_)
		: sock{sock_}, sbbs{sbbs_} {}

	void send(uint8_t cmd, uint8_t opt)
	{
		char buf[16];

		if (cmd < TELNET_WILL) {
			if (sbbs->startup->options & BBS_OPT_DEBUG_TELNET)
				sbbs->lprintf(LOG_DEBUG, "%s: %s", __FUNCTION__, telnet_cmd_desc(cmd));
			snprintf(buf, sizeof buf, "%c%c", TELNET_IAC, cmd);
			if (::sendsocket(sock, buf, 2) != 2)
				sbbs->lprintf(LOG_WARNING, "%s: Failed to send command: %s", __FUNCTION__, telnet_cmd_desc(cmd));
		}
		else {
			if (sbbs->startup->options & BBS_OPT_DEBUG_TELNET)
				sbbs->lprintf(LOG_DEBUG, "%s: %s %s", __FUNCTION__, telnet_cmd_desc(cmd), telnet_opt_desc(opt));
			snprintf(buf, sizeof buf, "%c%c%c", TELNET_IAC, cmd, opt);
			if (::sendsocket(sock, buf, 3) != 3)
				sbbs->lprintf(LOG_WARNING, "%s: Failed to send command: %s %s", __FUNCTION__, telnet_cmd_desc(cmd), telnet_opt_desc(opt));
		}
	}

	void request_opt(uint8_t cmd, uint8_t opt)
	{
		if ((cmd == TELNET_DO) || (cmd == TELNET_DONT)) { /* remote option */
			if (remote_option[opt] == telnet_opt_ack(cmd))
				return;                           /* already set in this mode, do nothing */
			remote_option[opt] = telnet_opt_ack(cmd);
		}
		else {                                            /* local option */
			if (local_option[opt] == telnet_opt_ack(cmd))
				return;                           /* already set in this mode, do nothing */
			local_option[opt] = telnet_opt_ack(cmd);
		}
		send(cmd, opt);
	}

	uint8_t* recv(uint8_t *inbuf, size_t inlen, ssize_t& outlen)
	{
		uint8_t  command;
		uint8_t  option;
		uint8_t *first_int = NULL;

		if (inlen < 1) {
			outlen = 0;
			return inbuf; /* no length? No interpretation */
		}

		first_int = (uint8_t *)memchr(inbuf, TELNET_IAC, inlen);
		if ((cmdlen == 0) && (first_int == NULL)) {
			outlen = inlen;
			return inbuf; /* no interpretation needed */
		}

		if (cmdlen == 0 /* If we haven't returned and cmdlen==0 then first_int is not NULL */) {
			outlen = first_int - inbuf;
			memcpy(outbuf, inbuf, outlen);
		}
		else {
			outlen = 0;
		}

		for (size_t i = outlen; i < inlen; i++) {
			if (remote_option[TELNET_BINARY_TX] != TELNET_WILL) {
				if ((cmdlen == 1) && (cmd[0] == '\r')) {
					outbuf[outlen++] = '\r';
					if ((inbuf[i] != 0) && (inbuf[i] != TELNET_IAC))
						outbuf[outlen++] = inbuf[i];
					cmdlen = 0;
					if (inbuf[i] != TELNET_IAC)
						continue;
				}
				if ((inbuf[i] == '\r') && (cmdlen == 0)) {
					cmd[cmdlen++] = '\r';
					continue;
				}
			}

			if ((inbuf[i] == TELNET_IAC) && (cmdlen == 1)) { /* escaped 255 */
				cmdlen = 0;
				outbuf[outlen++] = TELNET_IAC;
				continue;
			}
			if ((inbuf[i] == TELNET_IAC) || cmdlen) {
				if (cmdlen < sizeof(cmd))
					cmd[cmdlen++] = inbuf[i];

				command = cmd[1];
				option = cmd[2];

				if ((cmdlen >= 2) && (command == TELNET_SB)) {
					if ((inbuf[i] == TELNET_SE)
					    && (cmd[cmdlen - 2] == TELNET_IAC)) {
						/* sub-option terminated */
						if ((option == TELNET_TERM_TYPE) && (cmd[3] == TELNET_TERM_SEND)) {
							char buf[32];
							int  len = snprintf(buf, sizeof buf, "%c%c%c%c%s%c%c",
							                    TELNET_IAC, TELNET_SB,
							                    TELNET_TERM_TYPE, TELNET_TERM_IS,
							                    sbbs->term_type(),
							                    TELNET_IAC, TELNET_SE);

							if (::sendsocket(sock, buf, len) != len)
								sbbs->lprintf(LOG_WARNING, "%s: Failed to send TERM_TYPE command", __FUNCTION__);
							request_opt(TELNET_WILL, TELNET_NEGOTIATE_WINDOW_SIZE);
						}
						cmdlen = 0;
					}
				}
				else if ((cmdlen == 2) && (inbuf[i] < TELNET_WILL)) {
					cmdlen = 0;
				}
				else if (cmdlen >= 3) { /* telnet option negotiation */
					if (sbbs->startup->options & BBS_OPT_DEBUG_TELNET)
						sbbs->lprintf(LOG_DEBUG, "%s: %s %s", __FUNCTION__, telnet_cmd_desc(command), telnet_opt_desc(option));

					if ((command == TELNET_DO) || (command == TELNET_DONT)) { /* local options */
						if (local_option[option] != command) {
							switch (option) {
								case TELNET_BINARY_TX:
								case TELNET_TERM_TYPE:
								case TELNET_SUP_GA:
								case TELNET_NEGOTIATE_WINDOW_SIZE:
									local_option[option] = command;
									send(telnet_opt_ack(command), option);
									break;
								default: // unsupported local options
									if (command == TELNET_DO) /* NAK */
										send(telnet_opt_nak(command),
										     option);
									break;
							}
						}

						if ((command == TELNET_DO) && (option == TELNET_NEGOTIATE_WINDOW_SIZE)) {
							const uint8_t size[] = {
								(uint8_t)(sbbs->term->cols >> 8), (uint8_t)sbbs->term->cols,
								(uint8_t)(sbbs->term->rows >> 8), (uint8_t)sbbs->term->rows
							};
							uint8_t buf[32];
							int     len = 0;

							buf[len++] = TELNET_IAC;
							buf[len++] = TELNET_SB;
							buf[len++] = TELNET_NEGOTIATE_WINDOW_SIZE;
							for (uint8_t ch : size) {
								buf[len++] = ch;
								if (ch == TELNET_IAC)  // RFC 1073: a 255 is doubled
									buf[len++] = TELNET_IAC;
							}
							buf[len++] = TELNET_IAC;
							buf[len++] = TELNET_SE;
							if (sbbs->startup->options & BBS_OPT_DEBUG_TELNET)
								sbbs->lprintf(LOG_DEBUG, "%s: Window Size is %u x %u", __FUNCTION__, sbbs->term->cols, sbbs->term->rows);
							if (::sendsocket(sock, (char *)buf, len) != len)
								sbbs->lprintf(LOG_WARNING, "%s: Failed to send Window Size command", __FUNCTION__);
						}
					}
					else { /* WILL/WONT (remote options) */
						if (remote_option[option] != command) {
							switch (option) {
								case TELNET_BINARY_TX:
								case TELNET_ECHO:
								case TELNET_TERM_TYPE:
								case TELNET_SUP_GA:
								case TELNET_NEGOTIATE_WINDOW_SIZE:
									remote_option[option] = command;
									send(telnet_opt_ack(command), option);
									break;
								default: // unsupported remote options
									if (command == TELNET_WILL) /* NAK */
										send(telnet_opt_nak(command), option);
									break;
							}
						}
					}

					cmdlen = 0;
				}
			}
			else {
				outbuf[outlen++] = inbuf[i];
			}
		}
		return outbuf;
	}
}; // struct TelnetProxy

/*****************************************************************************/
// Expands Sole-LF to CR/LF
/*****************************************************************************/
static uint8_t* expand_lf(uint8_t* inbuf, size_t inlen, uint8_t* outbuf, size_t& outlen)
{
	size_t i, j;

	if (outlen < 1 || outbuf == nullptr)
		return nullptr;
	for (i = j = 0; i < inlen && j < (outlen - 1); ++i) {
		if (inbuf[i] == '\n' && (i == 0 || inbuf[i - 1] != '\r'))
			outbuf[j++] = '\r';
		outbuf[j++] = inbuf[i];
	}
	outlen = j;
	return outbuf;
}

bool sbbs_t::telnet_gate(char* destaddr, uint mode, unsigned timeout, str_list_t send_strings, char* client_user_name, char* server_user_name, char* term_type)
{
	char*        p;
	uchar        buf[512];
	int          i;
	ssize_t      rd;
	uint         attempts;
	u_long       l;
	bool         gotline;
	ushort       port;
	uint         ip_addr;
	uint         save_console;
	SOCKET       remote_socket;
	SOCKADDR_IN  addr;
	TelnetProxy* proxy = nullptr;

	if (mode & TG_RLOGIN)
		port = 513;
	else
		port = IPPORT_TELNET;

	p = strchr(destaddr, ':');
	if (p != NULL) {
		*p = 0;
		port = atoi(p + 1);
	}

	ip_addr = resolve_ipv4(destaddr);
	if (ip_addr == INADDR_NONE) {
		lprintf(LOG_NOTICE, "!TELGATE Failed to resolve address: %s", destaddr);
		bprintf("!Failed to resolve address: %s\r\n", destaddr);
		return false;
	}

	if ((remote_socket = open_socket(PF_INET, SOCK_STREAM, client.protocol)) == INVALID_SOCKET) {
		errormsg(WHERE, ERR_OPEN, "socket", SOCKET_ERRNO, socket_strerror(SOCKET_ERRNO));
		return false;
	}

	memset(&addr, 0, sizeof(addr));
	addr.sin_addr.s_addr = startup->outgoing4.s_addr;
	addr.sin_family = AF_INET;

	if ((i = bind(remote_socket, (struct sockaddr *) &addr, sizeof (addr))) != 0) {
		lprintf(LOG_NOTICE, "!TELGATE ERROR %d (%d: %s) binding to socket %d"
			, i, SOCKET_ERRNO, socket_strerror(SOCKET_ERRNO), remote_socket);
		bprintf("!ERROR %d (%d: %s) binding to socket\r\n"
			, i, SOCKET_ERRNO, socket_strerror(SOCKET_ERRNO));
		close_socket(remote_socket);
		return false;
	}

	memset(&addr, 0, sizeof(addr));
	addr.sin_addr.s_addr = ip_addr;
	addr.sin_family = AF_INET;
	addr.sin_port   = htons(port);

	l = 1;
	if ((i = ioctlsocket(remote_socket, FIONBIO, &l)) != 0) {
		lprintf(LOG_NOTICE, "!TELGATE ERROR %d (%d: %s) disabling socket blocking"
		        , i, SOCKET_ERRNO, socket_strerror(SOCKET_ERRNO));
		close_socket(remote_socket);
		return false;
	}

	lprintf(LOG_INFO, "%s gate to %s port %u on socket %d"
	        , mode & TG_RLOGIN ? "RLogin" : "Telnet"
	        , destaddr, port, remote_socket);

	if ((i = nonblocking_connect(remote_socket, (struct sockaddr *)&addr, sizeof(addr), timeout)) != 0) {
		lprintf(LOG_NOTICE, "!TELGATE ERROR %d (%d: %s) connecting to server: %s"
		        , i, SOCKET_ERRNO, socket_strerror(SOCKET_ERRNO), destaddr);
		bprintf("!ERROR %d (%d: %s) connecting to server: %s\r\n"
		        , i, SOCKET_ERRNO, socket_strerror(SOCKET_ERRNO), destaddr);
		close_socket(remote_socket);
		return false;
	}

	// A hot-key, or a module run from the menu, can open another gateway from within this one
	const term_gateway outer_gateway = gateway;
	const bool outer_passthru = telnet_passthru;
	telnet_passthru = false;
	gateway = (mode & TG_RLOGIN) ? term_gateway::rlogin : ((mode & TG_RAW) ? term_gateway::raw : term_gateway::telnet);

	if (!(mode & TG_CTRLKEYS))
		console |= CON_RAW_IN;

	// Telnet commands can only be passed-through between a Telnet client and a Telnet server
	if (!telnet_active() || gateway != term_gateway::telnet)
		mode &= ~TG_PASSTHRU;
	// Each side that uses Telnet needs 0xFF in the data doubled (when passed-through, it already is)
	const bool escape_to_client = telnet_active() && !(mode & TG_PASSTHRU);
	const bool escape_to_remote = gateway == term_gateway::telnet && !(mode & TG_PASSTHRU);

	if (mode & TG_RLOGIN) {
		if (client_user_name == NULL)
			client_user_name = (mode & TG_RLOGINSWAP) ? useron.name : useron.alias;
		if (server_user_name == NULL)
			server_user_name = (mode & TG_RLOGINSWAP) ? useron.alias : useron.name;
		p = (char*)buf;
		*(p++) = 0;
		p += snprintf(p, 128, "%s", client_user_name);
		p++;    // Add NULL
		p += snprintf(p, 128, "%s", server_user_name);
		p++;    // Add NULL
		if (term_type != NULL)
			p += snprintf(p, 128, "%s", term_type);
		else
			p += snprintf(p, 128, "%s/%u", terminal, cur_rate);
		p++;    // Add NULL
		l = p - (char*)buf;
		if (sendsocket(remote_socket, (char*)buf, l) != (ssize_t)l)
			lprintf(LOG_WARNING, "Error %d (%s) sending %lu bytes to server: %s"
				, SOCKET_ERRNO, socket_strerror(SOCKET_ERRNO), l, destaddr);
		mode |= TG_NOLF;  /* Send LF (to remote host) when Telnet client sends CRLF (when not in binary mode) */
	} else if (!(mode & TG_RAW)) {
		proxy = new TelnetProxy(remote_socket, this);
		if (!(mode & TG_ECHO))
			proxy->request_opt(TELNET_DO, TELNET_ECHO);
	}

	/* This is required for gating to Unix telnetd */
	if (mode & TG_NOTERMTYPE)
		request_telnet_opt(TELNET_DONT, TELNET_TERM_TYPE, 3000); // Re-negotiation of terminal type

	/* Text/NVT mode by default (for Ctrl-] menu support) */
	bool remote_was_binary_tx = (telnet_remote_option[TELNET_BINARY_TX] == TELNET_WILL);
	request_telnet_opt(TELNET_DONT, TELNET_BINARY_TX, 3000);
	if (mode & TG_PASSTHRU)
		telnet_passthru = true;

	if (send_strings != NULL) {
		for (i = 0; send_strings[i] != NULL; ++i) {
			ssize_t     len = strlen(send_strings[i]);
			std::string str(send_strings[i], len);
			if (gateway == term_gateway::telnet) { // even when passing-through: this isn't from the client
				for (size_t n = 0; (n = str.find((char)TELNET_IAC, n)) != std::string::npos; n += 2)
					str.insert(n, 1, (char)TELNET_IAC);
				len = str.length();
			}
			if (sendsocket(remote_socket, str.data(), len) != len)
				lprintf(LOG_WARNING, "Error %d (%s) sending %d character to server: %s"
					, SOCKET_ERRNO, socket_strerror(SOCKET_ERRNO), (int)len, destaddr);
		}
	}

	bool    last_rx_cr = false; // for TG_NOLF, across reads (#1528)
	// Caller input the remote's non-blocking socket hasn't accepted yet: no more
	// is read until it's sent, but output from the remote keeps flowing (#1529)
	uchar   pending[sizeof(buf) * 2]; // room to double every 0xFF
	ssize_t pending_len = 0;
	ssize_t pending_sent = 0;
	time_t  stalled_since = 0;
	time_t  last_node_check = 0;
	ssize_t unread = 0; // bytes left in buf after a key handled here
	bool    line_ended = false; // the last key was the CR of a line
	bool    disconnect = false;
	while (online) {
		if (!(mode & TG_NOCHKTIME))
			gettimeleft();
		rd = 0;
		if (unread > 0) {
			rd = unread;
			unread = 0;
		}
		else if (pending_len == 0) {
			// In line mode, leave the rest of the line(s) for getstr()
			bool linemode = (mode & TG_LINEMODE) && telnet_remote_option[TELNET_BINARY_TX] != TELNET_WILL;
			rd = RingBufRead(&inbuf, buf, linemode ? 1 : sizeof(buf) - 1);
			if (linemode && rd) {
				if (line_ended && *buf == '\n') { // of a CRLF
					line_ended = false;
					continue;
				}
				line_ended = false;
				if (*buf == '\r') {
					if (RingBufPeek(&inbuf, buf + 1, 1) == 1 && buf[1] == '\n')
						rd += RingBufRead(&inbuf, buf + 1, 1);
					else
						line_ended = true;
				}
			}
		}
		if (rd) {
			if (telnet_remote_option[TELNET_BINARY_TX] != TELNET_WILL) {
				bool handled = false; // the first key was for us, not the remote
				if (*buf == CTRL_CLOSE_BRACKET) {
					save_console = console;
					console &= ~CON_RAW_IN;   // Allow Ctrl-U/Ctrl-P
					term->newline();
					while (online) {
						sync();
						mnemonics(text[TelnetGatewayPrompt]);
						switch (getkeys("DELPQ", 0)) {
							case 'D':
								disconnect = true;
								break;
							case 'E':
								mode ^= TG_ECHO;
								bprintf(text[EchoIsNow]
								        , mode & TG_ECHO
								    ? text[On]:text[Off]);
								continue;
							case 'L':
								whos_online(true);
								continue;
							case 'P':
								nodemsg();
								continue;
						}
						break;
					}
					attr(LIGHTGRAY);
					console = save_console;
					if (disconnect)
						break;
					handled = true;
				}
				// Not ESC (it would consume the rest of an arrow or function key's
				// sequence), Ctrl-C or NUL: those are for the remote
				else if (*buf < ' ' && *buf != ESC && *buf != TERM_KEY_ABORT && *buf != '\0'
				         && (mode & TG_CTRLKEYS) && !(cfg.ctrlkey_passthru & (1 << *buf)))
					handled = (handle_ctrlkey(*buf, K_NONE) == 0);
				if (handled) {
					last_rx_cr = false;
					unread = rd - 1;
					memmove(buf, buf + 1, unread);
					continue;
				}
				gotline = false;
				if ((mode & TG_LINEMODE) && buf[0] != '\r') {
					ungetkey(buf[0]);
					l = K_CHAT;
					if (!(mode & TG_ECHO))
						l |= K_NOECHO;
					*buf = '\0';
					rd = getstr((char*)buf, sizeof(buf) - 3, l);  // room for CRLF
					if (!rd)
						continue;
					SAFECAT(buf, crlf);
					rd += 2;
					gotline = true;
					line_ended = true;
				}
				if ((mode & TG_CRLF) && buf[rd - 1] == '\r')
					buf[rd++] = '\n';
				else if (mode & TG_NOLF) { // CRLF, or a Telnet client's CR NUL, is one Enter key
					ssize_t len = 0;
					for (ssize_t n = 0; n < rd; n++) {
						if (last_rx_cr && (buf[n] == '\n' || (buf[n] == '\0' && telnet_active()))) {
							last_rx_cr = false;
							continue;
						}
						last_rx_cr = (buf[n] == '\r');
						buf[len++] = buf[n];
					}
					rd = len;
				}
				if (!gotline && (mode & TG_ECHO) && rd) {
					// Local echo: RingBufWrite() stores only what fits, so wait for
					// the output thread to make room for the remainder (#1325)
					uchar   echo_buf[sizeof(buf) * 2];
					uchar*  echo = buf;
					ssize_t echo_len = rd;
					if (escape_to_client)
						// coverity[COPY_PASTE_ERROR:SUPPRESS] rd is the length of buf
						echo_len = telnet_expand(buf, rd, echo_buf, sizeof(echo_buf), /* expand_cr: */ false, &echo);
					ssize_t echoed = 0;
					for (attempts = 0; attempts < 60 && online; attempts++) {
						echoed += RingBufWrite(&outbuf, echo + echoed, echo_len - echoed);
						if (echoed >= echo_len)
							break;
						flush_output(OUTCOM_RETRY_DELAY);
					}
				}
			} /* Not Telnet Binary mode */
			else
				last_rx_cr = false;
			if (rd > 0) {
				uchar* escaped = buf;
				if (escape_to_remote)
					rd = telnet_expand(buf, rd, pending, sizeof(pending), /* expand_cr: */ false, &escaped);
				if (escaped != pending)
					memcpy(pending, buf, rd);
				pending_len = rd;
				pending_sent = 0;
			}
		}
		if (pending_sent < pending_len) {
			// coverity[INTEGER_OVERFLOW:SUPPRESS] pending_sent < pending_len
			i = sendsocket(remote_socket, (char*)pending + pending_sent, pending_len - pending_sent);
			if (i > 0) {
				pending_sent += i;
				stalled_since = 0;
				if (pending_sent >= pending_len)
					pending_len = pending_sent = 0;
			} else if (i < 0 && SOCKET_ERRNO != EWOULDBLOCK) {
				lprintf(LOG_NOTICE, "!TELGATE ERROR %d (%s) sending on socket %d"
					, SOCKET_ERRNO, socket_strerror(SOCKET_ERRNO), remote_socket);
				break;
			} else if (stalled_since == 0)
				stalled_since = time(NULL);
			else if (time(NULL) - stalled_since >= 30) {
				lprintf(LOG_NOTICE, "Telnet gate timed-out sending %d of %d bytes to %s"
				        , (int)(pending_len - pending_sent), (int)pending_len, destaddr);
				break;
			}
		}
		// Receive only as much from the remote as the output buffer can hold:
		// RingBufWrite() silently drops whatever doesn't fit (#1325)
		size_t avail = RingBufFree(&outbuf);
		if (escape_to_client || (mode & TG_EXPANDLF))
			avail /= 2;     // doubling each 0xFF and expand_lf() may, together, double the data
		if (avail > sizeof(buf))
			avail = sizeof(buf);
		rd = 0;
		if (avail > 0) {
			rd = recv(remote_socket, (char*)buf, avail, 0);
			if (rd < 0 && SOCKET_ERRNO != EWOULDBLOCK) {
				lprintf(LOG_NOTICE, "!TELGATE ERROR %d (%s) receiving on socket %d"
				        , SOCKET_ERRNO, socket_strerror(SOCKET_ERRNO), remote_socket);
				break;
			}
			if (!rd) {
				lprintf(LOG_INFO, "Telnet gate disconnected");
				break;
			}
		}
		if (rd < 1) { // Nothing received or no room in the output buffer for it
			time_t now = time(NULL);
			if (now != last_node_check) { // not every pass: each reads node.dab
				last_node_check = now;
				if (mode & TG_NODESYNC) {
					sync();
				} else {
					// Check if the node has been interrupted
					getnodedat(cfg.node_num, &thisnode);
					if (thisnode.misc & NODE_INTR)
						break;
				}
			}
			YIELD();
			continue;
		}
		uint8_t* p = buf;
		if (!(mode & (TG_RLOGIN | TG_PASSTHRU | TG_RAW)))
			p = proxy->recv(buf, rd, rd);
		size_t  len = rd;
		uint8_t expanded_buf[sizeof(buf) * 2];
		if (mode & TG_EXPANDLF) {
			len = sizeof(expanded_buf);
			p = expand_lf(p, rd, expanded_buf, len);
		}
		uint8_t escaped_buf[sizeof(buf) * 2];
		if (escape_to_client)
			len = telnet_expand(p, len, escaped_buf, sizeof(escaped_buf), /* expand_cr: */ false, &p);
		RingBufWrite(&outbuf, p, len);
	}
	console &= ~CON_RAW_IN;
	telnet_passthru = outer_passthru;
	gateway = outer_gateway;
	term->marquees.clear();     // the remote system drew on the screen without the BBS knowing where
	term->row_known = false;

	/* Disable Telnet Terminal Echo */
	request_telnet_opt(TELNET_WILL, TELNET_ECHO);
	if (remote_was_binary_tx)
		request_telnet_opt(TELNET_DO, TELNET_BINARY_TX);

	close_socket(remote_socket);
	term->find_cursor();

	lprintf(LOG_INFO, "Telnet gate to %s finished", destaddr);
	delete proxy;
	return true;
}
