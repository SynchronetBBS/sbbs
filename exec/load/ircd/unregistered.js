/*

 ircd/unregistered.js

 This program is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 2 of the License, or
 (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details:
 https://www.gnu.org/licenses/old-licenses/gpl-2.0.txt

 How unregistered clients are handled in the IRCd.

 Copyright 2003-2023 Randy Sommerfeld <cyan@synchro.net>

*/

////////// Objects //////////
function Unregistered_Client(id,socket) {
	////////// VARIABLES
	// Bools/Flags that change depending on connection state.
	this.pinged = false;
	this.local = true;			// FIXME: this is redundant.
	// Variables containing user/server information as we receive it.
	this.id = id;
	this.nick = "*";
	this.realname = "";
	this.uprefix = "";
	this.password = "";
	this.ircclass = 0;
	this.idletime = system.timer;
	this.connecttime = Epoch();
	this.sent_msgs = 0;
	this.sent_bytes = 0;
	this.recv_msgs = 0;
	this.recv_bytes = 0;
	this.ip = socket.remote_ip_address;
	/* Render IPv4 in IPv6 addresses as IPv4 */
	if (this.ip.toUpperCase().slice(0,7) == "::FFFF:") {
		this.ip = this.ip.slice(7);
	}
	this.hostname = this.ip;
	this.pending_resolve = false;
	this.dns_pending = Epoch();
	this.rbl_pending = !socket.outbound;
	this.webirc_done = false;
	// Variables (consts, really) that point to various state information
	this.socket = socket;
	this.socket.irc = this;
	////////// FUNCTIONS
	this.work = Unregistered_Commands;
	this.quit = Unregistered_Quit;
	this.check_timeout = IRCClient_check_timeout;
	this.welcome = Unregistered_Welcome;
	this.QWK_Master_Authentication = QWK_Master_Authentication;
	this.rawout = rawout;
	this.originatorout = originatorout;
	this.ircout = ircout;
	this.sendq = new IRC_Queue(this);
	this.recvq = new IRC_Queue(this);
	this.server_notice = IRCClient_server_notice;
	this.check_nickname = IRCClient_check_nickname;
	this.Unregistered_Check_User_Registration = Unregistered_Check_User_Registration;
	this.numeric = IRCClient_numeric;
	this.numeric451 = IRCClient_numeric451;
	this.numeric461 = IRCClient_numeric461;
	this.numeric462 = IRCClient_numeric462;
	this.pinginterval = js.setInterval(
		IRCClient_check_timeout,
		YLines[0].pingfreq * 1000,
		this
	);
	if (this.socket.outbound) {
		this.dns_pending = false;
		return 0;
	}
	log(LOG_NOTICE, format("%04u Accepted new connection: %s port %s",
		socket.descriptor,
		this.ip,
		socket.remote_port
	));
	if (   (this.ip.slice(0,4) == "127.")
		|| (this.ip.slice(0,3) == "10.")
		|| (this.ip.slice(0,8) == "192.168.")
		|| (this.ip.slice(0,7) == "100.64.")
		|| (this.ip.slice(0,7) == "172.16." )
		|| (this.ip.slice(0,2) == "::")
		|| (this.ip.slice(0,2).toUpperCase() == "FC")
		|| (this.ip.slice(0,2).toUpperCase() == "FD")
		|| (this.ip.slice(0,2).toUpperCase() == "FE")
	) {
		this.hostname = ServerName;
		this.dns_pending = false;
	} else {
		this.reverse_resolver = function(resp) {
			if (!this.socket.is_connected) {
				log(LOG_DEBUG,format("[UNREG] RDNS reply discarded because socket closed."));
				return false;
			}
			if (!this.dns_pending) {
				log(LOG_DEBUG,format("[UNREG] WARNING: Received extraneous RDNS reply."));
				return false;
			}
			if ((resp === undefined) || (resp === null) || (resp[0] === undefined)) {
				/* Fall through */
			} else if (resp[0].search(/[.]/) == -1 || resp[0].search(/[.]local$/i) > -1) {
				log(LOG_DEBUG,format("[UNREG] Local network detected, using servername."));
				this.hostname = ServerName;
			} else {
				this.hostname = resp[0];
				log(LOG_DEBUG,format("[UNREG] Resolving RDNS reply: %s", resp[0]));
				if (this.socket.family == PF_INET6) {
					DNS_Resolver.resolveIPv6(resp[0], this.forward_resolver, this);
				} else {
					DNS_Resolver.resolveIPv4(resp[0], this.forward_resolver, this);
				}
				return true;
			}
			this.dns_pending = false;
			this.Unregistered_Check_User_Registration();
			return false;
		}
		this.forward_resolver = function(resp) {
			if (!this.socket.is_connected) {
				log(LOG_DEBUG,format("[UNREG] DNS reply discarded because socket closed."));
				return false;
			}
			if (!this.dns_pending) {
				log(LOG_DEBUG,format("[UNREG] WARNING: Received extraneous DNS reply."));
				return false;
			}
			if ((resp === undefined) || (resp === null)) {
				log(LOG_DEBUG,format("[UNREG] DNS reply timed out."));
				this.hostname = this.ip;
			} else {
				log(LOG_DEBUG,format("[UNREG] Received DNS reply: %s", resp[0]));
				if ((resp[0] === undefined) || (resp[0] != this.ip)) {
					this.hostname = this.ip;
				}
			}
			this.dns_pending = false;
			this.Unregistered_Check_User_Registration();
			return true;
		}
		log(LOG_DEBUG,format("[UNREG] Resolving IP: %s", this.ip));
		DNS_Resolver.reverse(this.ip, this.reverse_resolver, this);
	}
	this.server_notice(format("*** %s (%s) Ready.",
		VERSION,
		ServerDesc
	));
}

function Unregistered_Commands(cmdline) {
	cmdline = cmdline.slice(0,512); /* 512 bytes per RFC1459 */

	log(LOG_DEBUG,"[UNREG]: " + IRC_log_command(cmdline));

	var clockticks = system.timer;
	var i, cmd, p, err_peer, err_str;

	cmd = IRC_parse(cmdline);

	if (!cmd.verb)
		return 0;

	if (cmd.verb.match(/^[0-9]+/))
		return 0;

	p = cmd.params;

	switch(cmd.verb) {
		case "PING":
			if (!p[0]) {
				this.numeric(409,":No origin specified.");
				break;
			}
			this.rawout("PONG " + ServerName + " :" + p[0]);
			break;
		case "CAP":
			break;
		case "CAPAB":
			if (!this.their_capab) this.their_capab = [];
			this.their_capab = this.their_capab.concat(p.slice());
			break;
		case "NICK":
			if (!p[0]) {
				this.numeric(431, ":No nickname given.");
				break;
			}
			p[0] = p[0].slice(0,MAX_NICKLEN);
			if (this.check_nickname(p[0]))
				this.nick = p[0];
			this.Unregistered_Check_User_Registration();
			break;
		case "PASS":
			if (!p[0] || this.password)
				break;
			this.password = p[0];
			break;
		case "WEBIRC":
			/* WEBIRC <password> <gatewayname> <hostname> <ip>
			   Trusted web-gateway tells us the real client IP/hostname.
			   Must arrive before registration completes. */
			if (this.webirc_done) {
				log(LOG_WARNING, format(
					"[UNREG] %04u WEBIRC ignored: already accepted",
					this.socket.descriptor
				));
				break;
			}
			/* A gateway's WEBIRC that is malformed or not accepted closes
			   the connection: continuing would register the client under
			   the gateway's IP, out of reach of bans on its own IP. */
			if (!p[3]) {
				this.numeric461("WEBIRC");
				this.quit("WEBIRC rejected");
				return 0;
			}
			var w, allowed = false;
			for (w in WLines) {
				if (WLines[w].hostname == this.ip
				    && WLines[w].password == p[0]) {
					allowed = true;
					break;
				}
			}
			if (!allowed) {
				log(LOG_WARNING, format(
					"[UNREG] %04u WEBIRC from %s rejected: untrusted gateway or bad password",
					this.socket.descriptor,
					this.ip
				));
				this.quit("WEBIRC rejected");
				return 0;
			}
			log(LOG_NOTICE, format(
				"[UNREG] %04u WEBIRC accepted: %s -> %s (host=%s gw=%s)",
				this.socket.descriptor,
				this.ip,
				p[3],
				p[2],
				p[1]
			));
			this.ip = p[3];
			/* Render IPv4 in IPv6 addresses as IPv4 */
			if (this.ip.toUpperCase().slice(0,7) == "::FFFF:") {
				this.ip = this.ip.slice(7);
			}
			this.hostname = p[2];
			/* Z:Lines and RBLs were checked against the gateway's IP on
			   accept */
			if (IP_Banned(this.ip)) {
				this.numeric(465, ":You've been banned from this server.");
				this.quit("You've been banned from this server.");
				return 0;
			}
			/* Cancel any in-flight RDNS; any pending callback will see
			   dns_pending=false and discard its reply. */
			this.dns_pending = false;
			this.webirc_done = true;
			IRC_start_rbl_check(this, this.ip);
			break;
		case "PONG":
			this.pinged = false;
			break;
		case "ERROR":
			/* A peer refusing our handshake says why with ERROR; answering
			   it with a numeric is meaningless and the link is going away. */
			err_peer = this.cline ? this.cline.servername : this.hostname;
			err_str = p[0] ? p[0] : "No error message received.";
			log(LOG_WARNING, format(
				"[UNREG] %04u ERROR from %s: %s",
				this.socket.descriptor,
				err_peer,
				err_str
			));
			umode_notice(USERMODE_ROUTING, "Routing", format(
				"ERROR from %s: %s",
				err_peer,
				err_str
			));
			break;
		case "SERVER":
			if (this.nick != "*") {
				this.numeric462();
				break;
			}
			if (!p[2]) {
				this.numeric461("SERVER");
				break;
			}
			if (p[0].toLowerCase() == ServerName.toLowerCase()) {
				umode_notice(USERMODE_ROUTING,"Routing",format(
					"Refusing link from %s: server name %s matches my own.",
					this.hostname,
					p[0]
				));
				this.quit("Server name matches my own.");
				return 0;
			}
			if (Servers[p[0].toLowerCase()] && !(IRC_Services && IRC_Services.owns_server(p[0]))) {
				this.quit("Server already exists.");
				return 0;
			}
			if (parseInt(p[1]) < 2) {
				if (this.cline && this.socket.irc_tls_verified && this.cline.servername.toLowerCase() != p[0].toLowerCase()) {
					this.quit("TLS link introduced an unexpected server name."); return false;
				}
				for (i in NLines) {
					if (NLines[i].tls && wildmatch(p[0], NLines[i].servername) && !this.socket.ssl_session) {
						this.quit("TLS is required for this server link."); return false;
					}
				}
				for (i in NLines) {
					if (   (NLines[i].flags&NLINE_CHECK_QWKPASSWD)
						&& wildmatch(p[0],NLines[i].servername)
						&& Check_QWK_Password(
							p[0].slice(0,p[0].indexOf(".")).toUpperCase(),
							this.password
						   )
					) {
						if (   YLines[NLines[i].ircclass].maxlinks
							&& YLines[NLines[i].ircclass].active
							   >= YLines[NLines[i].ircclass].maxlinks
						) {
							umode_notice(USERMODE_ROUTING, "Routing", format(
								"Too many links for server %s on class %s; dropping connection.",
								p[0], NLines[i].ircclass
							));
							this.quit("Too many links on this IRC class.");
							return 0;
						}
						Register_Unregistered_Local_Server(this, p, NLines[i]);
						return true;
					}
					if (   (NLines[i].flags&NLINE_CHECK_WITH_QWKMASTER)
						&& wildmatch(p[0],NLines[i].servername)
						&& this.QWK_Master_Authentication(
							p[0].slice(0,p[0].indexOf(".")).toUpperCase()
						)
					) {
						this.quit("QWK relaying not yet implemented.");
						return true;
					}
					if (   (NLines[i].password == this.password)
						&& (wildmatch(p[0],NLines[i].servername))
					) {
						if (   YLines[NLines[i].ircclass].maxlinks
							&& YLines[NLines[i].ircclass].active
							   >= YLines[NLines[i].ircclass].maxlinks
						) {
							umode_notice(USERMODE_ROUTING, "Routing", format(
								"Too many links for server %s on class %s; dropping connection.",
								p[0], NLines[i].ircclass
							));
							this.quit("Too many links on this IRC class.");
							return 0;
						}
						Register_Unregistered_Local_Server(this, p, NLines[i]);
						return true;
					}
				}
			}
			this.quit("No matching server configuration found.");
			break;
		case "USER":
			if (this.uprefix)
				break;
			if (!p[3]) {
				this.numeric461("USER");
				break;
			}
			this.realname = p[3].slice(0,MAX_REALNAME);
			this.login_id = p[0];
			this.uprefix = parse_username(p[0]);
			this.Unregistered_Check_User_Registration();
			break;
		case "QUIT":
			this.quit();
			return 0;
		case "NOTICE":
			break; /* Drop silently */
		default:
			this.numeric451();
			return 0;
	}

	/* This part only executed if the command was legal. */
	if (!Profile[cmd.verb])
		Profile[cmd.verb] = new StatsM();
	Profile[cmd.verb].executions++;
	Profile[cmd.verb].ticks += system.timer - clockticks;
}

function Unregistered_Check_User_Registration() {
	var usernum, bbsuser;

	if (!this.rbl_pending && !this.dns_pending && !this.socket.outbound && this.uprefix && this.nick != "*") {
		var identity = null;
		if (this.password && EmbeddedServices_Config.bbs_require_tls && !this.socket.ssl_session)
			this.ircout("NOTICE " + this.nick + " :BBS authentication requires TLS. Reconnect using a TLS port.");
		else if (this.password && system.matchuser !== undefined) {
			identity = IRC_services_authenticate(this.login_id || this.uprefix, this.password, String(system.qwk_id), ServerName);
			if (!identity) identity = IRC_services_authenticate(this.nick, this.password, String(system.qwk_id), ServerName);
			if (identity) {
				this.bbs_usernum = identity.number;
				var authenticated_user = new User(identity.number);
				authenticated_user.connection = "IRC"; authenticated_user.logontime = Epoch();
				if (EmbeddedServices_Config.nickserv || EmbeddedServices_Config.fileserv) {
					this.services_identity = identity; this.uprefix = identity.username;
				} else this.uprefix = parse_username(authenticated_user.handle);
			}
		}
		if (!identity) this.uprefix = "~" + this.uprefix;
		if (this.hostname)
			this.welcome();
	}
}

function Unregistered_Quit(msg) {
	this.rbl_pending = false;
	this.recvq.purge();
	this.sendq.purge();
	if (msg && this.socket.is_connected)
		this.socket.send(format("ERROR :%s\r\n", msg));
	this.socket.clearOn("read", this.socket.callback_id);
	log(LOG_NOTICE,format(
		"%04u Connection closed.",
		this.socket.descriptor
	));
	IRC_close_socket(this.socket);
	if(server.clients != undefined)
		log(LOG_DEBUG,format("%d clients", server.clients));
	else
		log(LOG_INFO, format('[UNREG] QUIT ("%s")', msg));
	if (   typeof this.cline === 'object'
		&& YLines[this.ircclass].connfreq > 0
		&& this.cline.port > 0
		&& !Servers[this.cline.servername.toLowerCase()]
	) {
		Reset_Autoconnect(this.cline, YLines[this.ircclass].connfreq * 1000);
	}
	js.clearInterval(this.pinginterval);
	delete Assigned_IDs[this.id];
	delete Unregistered[this.id];
}

function Unregistered_Welcome() {
	var i, my_iline;
	if (typeof IRC_match_sline == "function") {
		var services_line = IRC_match_sline("Q", this.nick) || IRC_match_sline("G", this.realname);
		if (services_line) {
			this.numeric(465, ":S" + services_line.type + "LINE: " + services_line.reason);
			this.quit("S" + services_line.type + "LINE: " + services_line.reason);
			return 0;
		}
	}

	if (   isklined(this.uprefix + "@" + this.hostname)
		|| isklined(this.uprefix + "@" + this.ip)
	) {
		this.numeric(465, ":You've been K:Lined from this server.");
		this.quit("You've been K:Lined from this server.");
		return 0;
	}
	for (i in ILines) {
		if (   (wildmatch(this.uprefix + "@" + this.ip, ILines[i].ipmask))
			&& (wildmatch(this.uprefix + "@" + this.hostname, ILines[i].hostmask))
			&& (!ILines[i].port || ILines[i].port == this.socket.local_port)
		) {
			my_iline = ILines[i];
			break;
		}
	}
	if (!my_iline) {
		this.numeric(463, ":Your host isn't among the privileged.");
		this.quit("You are not authorized to use this server.");
		return 0;
	}
	if (my_iline.password && (my_iline.password!=this.password)) {
		this.numeric(464, ":Password Incorrect.");
		this.quit("Denied.");
		return 0;
	}
	/* TOCTOU: another connection may have claimed this nick during DNS/auth */
	if (Users[this.nick.toUpperCase()]) {
		/* Disconnect any existing IRC session for the same BBS account */
		if (   this.bbs_usernum
			&& Users[this.nick.toUpperCase()].bbs_usernum == this.bbs_usernum
		) {
			Users[this.nick.toUpperCase()].quit("Replaced by new connection.");
		} else {
			this.numeric(433, this.nick + " :Nickname is already in use.");
			this.quit("Nickname already in use.");
			return 0;
		}
	}
	Users[this.nick.toUpperCase()] = new IRC_User(this.id);
	var new_user = Users[this.nick.toUpperCase()];
	if (this.bbs_usernum)
		new_user.bbs_usernum = this.bbs_usernum;
	if (this.services_identity) new_user.services_identity = this.services_identity;
	Local_Users[this.id] = new_user;
	new_user.socket = this.socket;
	new_user.socket.irc = new_user;
	new_user.nick = this.nick;
	new_user.uprefix = this.uprefix;
	new_user.hostname = this.hostname;
	new_user.realname = this.realname;
	new_user.created = Epoch();
	new_user.ip = this.ip;
	new_user.ircclass = my_iline.ircclass;
	new_user.sendq = this.sendq;
	new_user.recvq = this.recvq;
	new_user.sendq.irc = new_user;
	new_user.recvq.irc = new_user;
	/* Remove the unregistered ping interval and install a new on based on Y:Line */
	js.clearInterval(this.pinginterval);
	new_user.pinginterval = js.setInterval(
		IRCClient_check_timeout,
		YLines[my_iline.ircclass].pingfreq * 1000,
		new_user
	);
	HCC_Counter++;
	if ( (true_array_len(Local_Users) + true_array_len(Local_Servers)) > HCC_Total)
		HCC_Total = true_array_len(Local_Users) + true_array_len(Local_Servers);
	if (true_array_len(Local_Users) > HCC_Users)
		HCC_Users = true_array_len(Local_Users);
	this.numeric("001", ":Welcome to the " + NetworkName + " IRC Service, " + new_user.nuh);
	this.numeric("002", ":Your host is " + ServerName + ", running version " + VERSION);
	this.numeric("003", format(":This server was created %s", SERVER_UPTIME_STRF));
	this.numeric("004", ServerName + " " + VERSION + " oiwbgscrkfydnhF beIiklmnpstovrRMOcjS");
	/* This needs to be rewritten so the server capabilities are rendered dynamically */
	this.numeric("005","NETWORK=" + NetworkName
		+ " MAXBANS=" + MAX_BANS
		+ " MAXCHANNELS=" + MAX_USER_CHANS
		+ " CHANNELLEN=" + MAX_CHANLEN
		+ " KICKLEN=" + MAX_KICKLEN
		+ " NICKLEN=" + MAX_NICKLEN
		+ " TOPICLEN=" + MAX_TOPICLEN
		+ " MODES=" + MAX_MODES
		+ " CHANTYPES=#&"
		+ " CHANLIMIT=#&:" + MAX_USER_CHANS
		+ " PREFIX=(ov)@+"
		+ " STATUSMSG=@+"
		+ " :are available on this server.");
	this.numeric("005","CASEMAPPING=ascii"
		+ " SILENCE=" + MAX_SILENCE
		+ " ELIST=cmnt"
		+ " CHANMODES=beI,k,lj,imnpstrRMOcS"
		+ " EXCEPTS=e INVEX=I EXTBAN=~,m"
		+ " MAXLIST=b:" + MAX_BANS + ",e:" + IRC_MAX_EXCEPTIONS + ",I:" + IRC_MAX_INVITEMASKS
		+ " TARGMAX=JOIN:,KICK:,KILL:,NOTICE:,PART:,PRIVMSG:,WHOIS:,WHOWAS: " /* FIXME */
		+ " :are available on this server.");
	this.numeric("005","AWAYLEN=" + MAX_AWAYLEN
		+ " :are available on this server.");
	new_user.lusers();
	new_user.motd();
	umode_notice(USERMODE_CLIENT,"Client",format(
		"Client connecting: %s (%s@%s) [%s] {%d}",
		this.nick,
		this.uprefix,
		this.hostname,
		this.ip,
		HCC_Counter
	));
	if (this.socket.irc_service_client && server.client_update !== undefined)
		server.client_update(this.socket, this.nick, this.hostname);
	IRC_bcast_nick(new_user);
	log(LOG_NOTICE, format(
		"New IRC user: %s (%s@%s)",
		this.nick,
		this.uprefix,
		this.hostname
	));
	/* we're no longer unregistered. */
	delete Unregistered[this.id];
}

function QWK_Master_Authentication(qwkid) {
    var i, s;

    for (i in NLines) {
        if (NLines[i].flags&NLINE_IS_QWKMASTER) {
            s = searchbyserver(NLines[i].servername);
            if (!s) {
				this.quit("No QWK master available for authentication.");
				return false;
			}
			s.rawout(format(
				":%s PASS %s :%s QWK",
				ServerName,
				NLines[i].password,
				qwkid
			));
			return true;
		}
	}
	return false;
}

function Register_Unregistered_Local_Server(unreg, p, nline) {
	var i, s;
	var is_uline = ULine_Exists(p[0]);
	/* Only relinquish the embedded namespace after the normal server
	   password/QWK authentication has succeeded. */
	if (IRC_Services && IRC_Services.owns_server(p[0])) IRC_Services.stop_central();

	if (!is_uline) {
		if (!unreg.their_capab || unreg.their_capab.indexOf("TSJOIN") < 0) {
			log(LOG_WARNING, format(
				"[IRCD] %s linked without TSJOIN capability",
				p[0]
			));
			umode_notice(USERMODE_OPER, "Notice", format(
				"WARNING: %s linked without TSJOIN; it may be running outdated code",
				p[0]
			));
			/* Keep both hubs and leaves linkable throughout this rollout,
			   even with an existing Enforce setting. Requiring the new
			   dialect must wait until the network has been upgraded. */
		}
	}

	if (typeof Servers[p[0].toLowerCase()] !== 'undefined')
		throw "Trying to overwrite existing server in Register_Unregistered_Local_Server()";

	if (typeof Local_Servers[p[0].toLowerCase()] !== 'undefined')
		throw "Trying to overwrite existing LOCAL server in Register_Unregistered_Local_Server()";

	Servers[p[0].toLowerCase()] = new IRC_Server();
	s = Servers[p[0].toLowerCase()];
	Local_Servers[p[0].toLowerCase()] = s;
	s.socket = unreg.socket;
	s.socket.irc = s;
	s.hops = p[1];
	s.info = p[2];
	s.parent = p[0];
	s.linkparent = ServerName;
	s.id = p[0].toLowerCase();
	s.flags = nline.flags;
	s.protocol = nline.protocol || "synchronet";
	s.nick = p[0];
	s.their_capab = unreg.their_capab || [];
	s.hostname = unreg.hostname;
	s.recvq = unreg.recvq;
	s.sendq = unreg.sendq;
	s.recvq.irc = s;
	s.sendq.irc = s;
	s.ircclass = nline.ircclass;

	for (i in HLines) {
		if (HLines[i].servername.toLowerCase() == p[0].toLowerCase()) {
			s.hub = true;
			break;
		}
	}
	s.uline = is_uline;

	/* Remove the unregistered ping interval and install a new on based on Y:Line */
	js.clearInterval(unreg.pinginterval);
	s.pinginterval = js.setInterval(
		IRCClient_check_timeout,
		YLines[s.ircclass].pingfreq * 1000,
		s
	);
	YLine_Increment(YLines[s.ircclass]);
	s.finalize_server_connect("TS");
	delete Unregistered[unreg.id];
	delete Assigned_IDs[unreg.id];
}
