/*

 ircd/config.js

 This program is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 2 of the License, or
 (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details:
 https://www.gnu.org/licenses/old-licenses/gpl-2.0.txt

 Anything that handles manipulating the IRCd configuration.
 
 BE AWARE that this file is loaded directly by programs other than the
 IRCd, for example the UIFC interface for making config changes.

 Copyright 2003-2023 Randy Sommerfeld <cyan@synchro.net>

*/

/* Various permissions that can be set on an O:Line */
var OLINE_CAN_REHASH		=(1<<0);	/* r */
var OLINE_CAN_RESTART		=(1<<1);	/* R */
var OLINE_CAN_DIE			=(1<<2);	/* D */
var OLINE_CAN_GLOBOPS		=(1<<3);	/* g */
var OLINE_CAN_WALLOPS		=(1<<4);	/* w */
var OLINE_CAN_LOCOPS		=(1<<5);	/* l */
var OLINE_CAN_LSQUITCON	=(1<<6);	/* c */
var OLINE_CAN_GSQUITCON	=(1<<7);	/* C */
var OLINE_CAN_LKILL		=(1<<8);	/* k */
var OLINE_CAN_GKILL		=(1<<9);	/* K */
var OLINE_CAN_KLINE		=(1<<10);	/* b */
var OLINE_CAN_UNKLINE		=(1<<11);	/* B */
var OLINE_CAN_LGNOTICE	=(1<<12);	/* n */
var OLINE_CAN_GGNOTICE	=(1<<13);	/* N */
var OLINE_IS_ADMIN		=(1<<14);	/* A */
/* Synchronet IRCd doesn't have umode +a	RESERVED */
var OLINE_CAN_UMODEC		=(1<<16);	/* c */
var OLINE_CAN_CHATOPS		=(1<<19);	/* s */
var OLINE_CHECK_SYSPASSWD	=(1<<20);	/* S */
var OLINE_CAN_EVAL		=(1<<21);	/* x */
var OLINE_IS_GOPER		=(1<<22);	/*  "big O" */

/* Part of [Server], former N:Line */
var NLINE_CHECK_QWKPASSWD             =(1<<0);        // q
var NLINE_IS_QWKMASTER                =(1<<1);        // w
var NLINE_CHECK_WITH_QWKMASTER        =(1<<2);        // k

var TLS_Config = {ca_file:""};
var TLS_Ports = {};
/* Not consumed by the live ircd - only persisted here so ircdcfg.js can
   present/save it. The actual UDP syslog sender in ircd.js reads ircd.ini's
   [Syslog] section (or sbbs.ini's [Global]) directly at startup, before this
   config engine runs, so it works even if ircd.ini is otherwise unparsable. */
var Syslog_Config = {host:"", port:514, facility:"User", format:"RFC3164"};
var Clock_MaxSkew = 30;
var NetworkName = "Synchronet";
function IRC_files_defaults() {
	return {include_libs:"*", exclude_libs:"", include_dirs:"*", exclude_dirs:"", public_libs:"", public_dirs:"",
		guest:0, channels:"", address:"", bind:"0.0.0.0", address4:"", bind4:"", address6:"", bind6:"", port_first:0, port_last:0, tls:"optional",
		max_downloads:4, max_chats:4, max_queue:64, user_queue:8, page_size:25, timeout:60, jsexec:""};
}

var EmbeddedServices_Config = {enabled:false, nickserv:false, memoserv:false, fileserv:false, files:IRC_files_defaults(), bbs_require_tls:false, require_tls:false, host:"services.synchro.net", database:"", nick_expire_days:0, channel_expire_days:0, max_nicks:10};

function Epoch() {
	return parseInt(new Date().getTime()/1000);
}

function true_array_len(my_array) {
	var i;
	var counter = 0;
	for (i in my_array) {
		counter++;
	}
	return counter;
}

function create_ban_mask(str,kline) {
	var tmp_banstr = new Array;
	tmp_banstr[0] = "";
	tmp_banstr[1] = "";
	tmp_banstr[2] = "";
	var i;
	var bchar_counter = 0;
	var part_counter = 0; // BAN: 0!1@2 KLINE: 0@1
	var regexp="[A-Za-z\{\}\`\^\_\|\\]\\[\\\\0-9\-.*?\~:]";
	var finalstr;
	for (i in str) {
		if (str[i].match(regexp)) {
			tmp_banstr[part_counter] += str[i];
			bchar_counter++;
		} else if ((str[i] == "!") && (part_counter == 0) &&
			   !kline) {
			part_counter = 1;
			bchar_counter = 0;
		} else if ((str[i] == "@") && (part_counter == 1) &&
			   !kline) {
			part_counter = 2;
			bchar_counter = 0;
		} else if ((str[i] == "@") && (part_counter == 0)) {
			if (kline) {
				part_counter = 1;
			} else {
				tmp_banstr[1] = tmp_banstr[0];
				tmp_banstr[0] = "*";
				part_counter = 2;
			}
			bchar_counter = 0;
		}
	}
	if (!tmp_banstr[0] && !tmp_banstr[1] && !tmp_banstr[2])
		return 0;
	if (tmp_banstr[0].match(/[.]/) && !tmp_banstr[1] && !tmp_banstr[2]) {
		if (kline)
			tmp_banstr[1] = tmp_banstr[0];
		else
			tmp_banstr[2] = tmp_banstr[0];
		tmp_banstr[0] = "";
	}
	if (!tmp_banstr[0])
		tmp_banstr[0] = "*";
	if (!tmp_banstr[1])
		tmp_banstr[1] = "*";
	if (!tmp_banstr[2] && !kline)
		tmp_banstr[2] = "*";
	if (kline)
		finalstr = tmp_banstr[0].slice(0,10) + "@" + tmp_banstr[1].slice(0,80);
	else
		finalstr = format("%s!%s@%s",
			tmp_banstr[0].slice(0,MAX_NICKLEN),
			tmp_banstr[1].slice(0,10),
			tmp_banstr[2].slice(0,80)
		);
		while (finalstr.match(/[*][*]/)) {
			finalstr=finalstr.replace(/[*][*]/g,"*");
		}
	return finalstr;
}

function parse_nline_flags(flags) {
	var i;
	var nline_flags = 0;

	for (i in flags) {
		switch(flags[i]) {
			case "q":
				nline_flags |= NLINE_CHECK_QWKPASSWD;
				break;
			case "w":
				nline_flags |= NLINE_IS_QWKMASTER;
				break;
			case "k":
				nline_flags |= NLINE_CHECK_WITH_QWKMASTER;
				break;
			default:
				log(LOG_WARNING,format(
					"!WARNING Unknown N:Line flag '%s' in config.",
					flags[i]
				));
				break;
		}
	}
	return nline_flags;
}

function parse_oline_flags(flags) {
	var i;
	var oline_flags = 0;

	for (i in flags) {
		switch(flags[i]) {
			case "r":
				oline_flags |= OLINE_CAN_REHASH;
				break;
			case "R":
				oline_flags |= OLINE_CAN_RESTART;
				break;
			case "D":
				oline_flags |= OLINE_CAN_DIE;
				break;
			case "g":
				oline_flags |= OLINE_CAN_GLOBOPS;
				break;
			case "w":
				oline_flags |= OLINE_CAN_WALLOPS;
				break;
			case "l":
				oline_flags |= OLINE_CAN_LOCOPS;
				break;
			case "c":
				oline_flags |= OLINE_CAN_LSQUITCON;
				break;
			case "C":
				oline_flags |= OLINE_CAN_GSQUITCON;
				break;
			case "k":
				oline_flags |= OLINE_CAN_LKILL;
				break;
			case "K":
				oline_flags |= OLINE_CAN_GKILL;
				break;
			case "b":
				oline_flags |= OLINE_CAN_KLINE;
				break;
			case "B":
				oline_flags |= OLINE_CAN_UNKLINE;
				break;
			case "n":
				oline_flags |= OLINE_CAN_LGNOTICE;
				break;
			case "N":
				oline_flags |= OLINE_CAN_GGNOTICE;
				break;
			case "u":
				oline_flags |= OLINE_CAN_UMODEC;
				break;
			case "A":
				oline_flags |= OLINE_IS_ADMIN;
				break;
			case "a":
			case "f":
			case "F":
				break; // All reserved for future use.
			case "s":
				oline_flags |= OLINE_CAN_CHATOPS;
				break;
			case "S":
				oline_flags |= OLINE_CHECK_SYSPASSWD;
				break;
			case "x":
			case "X":
				oline_flags |= OLINE_CAN_EVAL;
				break;
			case "O":
				oline_flags |= OLINE_IS_GOPER;
				oline_flags |= OLINE_CAN_GSQUITCON;
				oline_flags |= OLINE_CAN_GKILL;
				oline_flags |= OLINE_CAN_GGNOTICE;
				oline_flags |= OLINE_CAN_CHATOPS;
			case "o":
				oline_flags |= OLINE_CAN_REHASH;
				oline_flags |= OLINE_CAN_GLOBOPS;
				oline_flags |= OLINE_CAN_WALLOPS;
				oline_flags |= OLINE_CAN_LOCOPS;
				oline_flags |= OLINE_CAN_LSQUITCON;
				oline_flags |= OLINE_CAN_LKILL;
				oline_flags |= OLINE_CAN_KLINE;
				oline_flags |= OLINE_CAN_UNKLINE;
				oline_flags |= OLINE_CAN_LGNOTICE;
				oline_flags |= OLINE_CAN_UMODEC;
				break;
			default:
				log(LOG_WARNING,format(
					"!WARNING Unknown O:Line flag '%s' in config.",
					flags[i]
				));
				break;
		}
	}
	return oline_flags;
}

/* Parsing runs synchronously against fresh tables. Preserve the active object
 * references until the candidate is complete; no timers, caches or services
 * are touched during staging, including when a parser throws. */
var IRC_Config_Loaded = false;
var ServerName, NetworkName, ServerDesc, Default_Port, Admin1,
	Admin2, Admin3, Die_Password, Restart_Password, CapabEnforce,
	TLS_Config, TLS_Ports, Syslog_Config, Clock_MaxSkew, EmbeddedServices_Config, CLines,
	HLines, ILines, KLines, NLines, OLines,
	PLines, QLines, ULines, YLines, ZLines,
	WLines, RBL, Config_Filename, Time_Config_Read;
function IRC_config_capture() {
	return {
		ServerName:ServerName, NetworkName:NetworkName, ServerDesc:ServerDesc, Default_Port:Default_Port,
		Admin1:Admin1, Admin2:Admin2, Admin3:Admin3, Die_Password:Die_Password,
		Restart_Password:Restart_Password, CapabEnforce:CapabEnforce, TLS_Config:TLS_Config, TLS_Ports:TLS_Ports,
		Syslog_Config:Syslog_Config, Clock_MaxSkew:Clock_MaxSkew, EmbeddedServices_Config:EmbeddedServices_Config, CLines:CLines, HLines:HLines,
		ILines:ILines, KLines:KLines, NLines:NLines, OLines:OLines,
		PLines:PLines, QLines:QLines, ULines:ULines, YLines:YLines,
		ZLines:ZLines, WLines:WLines, RBL:RBL, Config_Filename:Config_Filename,
		Time_Config_Read:Time_Config_Read
	};
}
function IRC_config_install(state) {
	ServerName = state.ServerName;
	NetworkName = state.NetworkName;
	ServerDesc = state.ServerDesc;
	Default_Port = state.Default_Port;
	Admin1 = state.Admin1;
	Admin2 = state.Admin2;
	Admin3 = state.Admin3;
	Die_Password = state.Die_Password;
	Restart_Password = state.Restart_Password;
	CapabEnforce = state.CapabEnforce;
	TLS_Config = state.TLS_Config;
	TLS_Ports = state.TLS_Ports;
	Syslog_Config = state.Syslog_Config;
	Clock_MaxSkew = state.Clock_MaxSkew;
	EmbeddedServices_Config = state.EmbeddedServices_Config;
	CLines = state.CLines;
	HLines = state.HLines;
	ILines = state.ILines;
	KLines = state.KLines;
	NLines = state.NLines;
	OLines = state.OLines;
	PLines = state.PLines;
	QLines = state.QLines;
	ULines = state.ULines;
	YLines = state.YLines;
	ZLines = state.ZLines;
	WLines = state.WLines;
	RBL = state.RBL;
	Config_Filename = state.Config_Filename;
	Time_Config_Read = state.Time_Config_Read;
}

function Clear_Config_Globals(staging) {
	if (!staging && typeof IRC_tls_clear_cache == "function") IRC_tls_clear_cache();
	TLS_Config = {ca_file:""}; TLS_Ports = {};
	Syslog_Config = {host:"", port:514, facility:"User", format:"RFC3164"};
	Clock_MaxSkew = 30;
	EmbeddedServices_Config = {enabled:false, nickserv:false, memoserv:false, fileserv:false, files:IRC_files_defaults(), bbs_require_tls:false, require_tls:false, host:"services.synchro.net", database:"", nick_expire_days:0, channel_expire_days:0, max_nicks:10};
	Admin1 = "";
	Admin2 = "";
	Admin3 = "";
	if (!staging && typeof CLines !== 'undefined') {
		for (i in CLines) {
			if (CLines[i].next_connect) {
				js.clearTimeout(CLines[i].next_connect);
				delete CLines[i].next_connect;
			}
		}
	}
	CLines = [];
	HLines = [];
	ILines = [];
	KLines = [];
	NLines = [];
	OLines = [];
	PLines = [];
	QLines = [];
	ULines = [];
	YLines = [];
	ZLines = [];
	WLines = [];
	RBL = [];
	Die_Password = "";
	Restart_Password = "";
}

/*
 * A configuration file names the local system with these macros rather than
 * hard-coding it, so the file shipped with Synchronet works unedited and
 * stays portable between hosts sharing a ctrl directory.
 *
 * Deliberately NOT expanded for ircdcfg.js or the .conf-to-.ini converter:
 * they write the file back out, and an expanded macro would freeze whichever
 * host happened to run them into the result.  system.host_name in particular
 * is set per-process by jsexec's -h, so there is no correct value to freeze.
 */
function expand_config_macros(str) {
	if (IRCDCFG_Editor)
		return str;
	str = str.replace(/SYSTEM_HOST_NAME/g, system.host_name);
	str = str.replace(/SYSTEM_NAME/g, system.name);
	str = str.replace(/VERSION_NOTICE/g, system.version_notice);
	if (typeof system.qwk_id !== 'undefined')
		str = str.replace(/SYSTEM_QWKID/g, system.qwk_id.toLowerCase());
	return str;
}

function Read_Config_File() {
	var file_handle, i, c, candidate, failure;
	var previous = IRC_config_capture(), filename = Config_Filename;
	var service_bans = !IRCDCFG_Editor && typeof KLines != "undefined"
		? KLines.filter(function(ban) { return ban.type == "A"; }) : [];

	if (filename && filename.length) {
		if(!(filename.indexOf('/')>=0 || filename.indexOf('\\')>=0))
			filename = system.ctrl_dir + filename;
	} else {
		filename = system.ctrl_dir + "ircd." + system.local_host_name + ".ini";
		if(!file_exists(filename))
			filename = system.ctrl_dir + "ircd." + system.local_host_name + ".conf";
		if(!file_exists(filename))
			filename = system.ctrl_dir + "ircd." + system.host_name + ".ini";
		if(!file_exists(filename))
			filename = system.ctrl_dir + "ircd." + system.host_name + ".conf";
		if(!file_exists(filename))
			filename = system.ctrl_dir + "ircd.ini";
		if(!file_exists(filename))
			filename = system.ctrl_dir + "ircd.conf";
	}
	if (!IRCDCFG_Editor) log(LOG_INFO, "Trying to read configuration from: " + filename);
	try {
		file_handle = new File(filename);
		var opened = file_handle.open("r");
		if (!opened && IRC_Config_Loaded && !IRCDCFG_Editor)
			throw new Error("Cannot open configuration file " + filename);
		Clear_Config_Globals(true);
		Config_Filename = filename;
		if (opened) {
			if (/\.ini$/i.test(filename)) read_ini_config(file_handle);
			else read_conf_config(file_handle);
			if (file_handle.error) throw new Error("Cannot read configuration file " + filename);
		} else {
			load_config_defaults();
			if (!IRCDCFG_Editor) log(LOG_NOTICE, "Couldn't open configuration file! Proceeding with defaults only.");
		}
		YLines[0] = new YLine(120,600,100,1000000);
		candidate = IRC_config_capture();
	} catch (error) { failure = error; }
	finally {
		if (file_handle && file_handle.is_open) file_handle.close();
		IRC_config_install(previous);
	}
	if (!candidate) {
		/* Startup and conversion/editor callers must still see parser errors. */
		if (!IRC_Config_Loaded || IRCDCFG_Editor) throw failure;
		log(LOG_ERR, "IRCd configuration was not reloaded; retaining active configuration: " + failure);
		return false;
	}
	/* Commit only after parsing succeeds. Pending callbacks must not use an
	   obsolete C-line or a CA object destroyed by this successful reload. */
	if (!IRCDCFG_Editor) {
		if (typeof IRC_cancel_outbound_connect == "function") IRC_cancel_outbound_connect();
		if (typeof IRC_tls_clear_cache == "function") IRC_tls_clear_cache();
		(previous.CLines || []).forEach(function(line) {
			if (line.next_connect) { js.clearTimeout(line.next_connect); delete line.next_connect; }
		});
	}
	IRC_config_install(candidate);
	Time_Config_Read = Epoch();
	IRC_Config_Loaded = true;
	if ((true_array_len(ILines) < 1) && !IRCDCFG_Editor)
		log(LOG_WARNING, "!WARNING Nobody appears to be allowed to connect - configure in [Allow]");
	if (IRCDCFG_Editor) return true;

	/* Rehash applies service trust to the existing network as well as
	   future introductions. Keep WHOIS and service aliases in agreement. */
	for (i in Servers)
		Servers[i].uline = ULine_Exists(Servers[i].nick);
	if (typeof Local_Servers != "undefined") for (i in Local_Servers) {
		var peer_config = Find_NLine(Local_Servers[i].nick);
		Local_Servers[i].protocol = peer_config ? peer_config.protocol : "synchronet";
	}
	if (typeof Users !== "undefined") {
		for (i in Users)
			Users[i].uline = !Users[i].local && ULine_Exists(Users[i].servername);
	}
	if (typeof IRC_services_rehash_state == "function") IRC_services_rehash_state();
	if (typeof IRC_reconcile_slines == "function") IRC_reconcile_slines();
	/* Full REHASH reloads local policy, retaining live bans owned by an
	   authority that is still trusted. REHASH AKILLS remains an explicit clear. */
	service_bans.forEach(function(ban) {
		if (ban.owner && ULine_Exists(ban.owner) && (!ban.expires || ban.expires > Epoch())) KLines.push(ban);
	});

	Scan_For_Banned_Clients();
	for (i in CLines) {
		c = CLines[i];
		if (c.servername.toLowerCase() == ServerName.toLowerCase()) {
			log(LOG_WARNING, format(
				"!WARNING Server %s is configured to link to itself. "
				+ "Remove its own [Server] section from %s.",
				c.servername,
				Config_Filename
			));
			continue;
		}
		if (!YLines[c.ircclass]) {
			log(LOG_WARNING, format(
				"!WARNING IRC Class %u defined for server %s doesn't exist. Using Class 0.",
				c.ircclass,
				c.servername
			));
			c.ircclass = 0;
		}
		if ((YLines[c.ircclass].connfreq > 0) && c.port && !Servers[c.servername.toLowerCase()])
			Reset_Autoconnect(c, 1 /* connect immediately */);
	}
	if (typeof IRC_Services !== "undefined" && IRC_Services) IRC_services_start();
	return true;
}

function NLine_Flags_String(bits) {
	var str = "";
	if (bits&NLINE_CHECK_QWKPASSWD)
		str += "q";
	if (bits&NLINE_IS_QWKMASTER)
		str += "w";
	if (bits&NLINE_CHECK_WITH_QWKMASTER)
		str += "k";
	return str;
}

function OLine_Flags_String(bits) {
	var str = "";
	if (   bits&OLINE_CAN_REHASH
		&& bits&OLINE_CAN_GLOBOPS
		&& bits&OLINE_CAN_WALLOPS
		&& bits&OLINE_CAN_LOCOPS
		&& bits&OLINE_CAN_LSQUITCON
		&& bits&OLINE_CAN_LKILL
		&& bits&OLINE_CAN_KLINE
		&& bits&OLINE_CAN_UNKLINE
		&& bits&OLINE_CAN_LGNOTICE
		&& bits&OLINE_CAN_UMODEC
	) {
		str = "o";
		if (bits&OLINE_IS_GOPER)
			str = "O";
	} else {
		if (bits&OLINE_CAN_REHASH)
			str += "r";
		if (bits&OLINE_CAN_GLOBOPS)
			str += "g";
		if (bits&OLINE_CAN_WALLOPS)
			str += "w";
		if (bits&OLINE_CAN_LOCOPS)
			str += "l";
		if (bits&OLINE_CAN_LSQUITCON)
			str += "c";
		if (bits&OLINE_CAN_GSQUITCON)
			str += "C";
		if (bits&OLINE_CAN_LKILL)
			str += "k";
		if (bits&OLINE_CAN_GKILL)
			str += "K";
		if (bits&OLINE_CAN_KLINE)
			str += "b";
		if (bits&OLINE_CAN_UNKLINE)
			str += "B";
		if (bits&OLINE_CAN_LGNOTICE)
			str += "n";
		if (bits&OLINE_CAN_GGNOTICE)
			str += "N";
		if (bits&OLINE_CAN_CHATOPS)
			str += "s";
	}
	/* Not covered by either shorthand */
	if (bits&OLINE_CAN_RESTART)
		str += "R";
	if (bits&OLINE_CAN_DIE)
		str += "D";
	if (bits&OLINE_IS_ADMIN)
		str += "A";
	if (bits&OLINE_CAN_EVAL)
		str += "x";
	if (bits&OLINE_CHECK_SYSPASSWD)
		str += "S";
	return str;
}

function Find_NLine(servername) {
	var i;

	for (i in NLines) {
		if (NLines[i].servername.toLowerCase() == servername.toLowerCase())
			return NLines[i];
	}
	return null;
}

function Find_CLine(servername) {
	var i;

	for (i in CLines) {
		if (CLines[i].servername.toLowerCase() == servername.toLowerCase())
			return CLines[i];
	}
	return null;
}

function Write_Config_File(fn) {
	var f = new File(fn);
	var c, i, n, hub, linked, seen;

	/* Config files routinely accumulate the same entry twice - once from the
	   compiled-in defaults and once from the sysop.  Emit each only once. */
	function first_time(str) {
		if (seen.indexOf(str.toLowerCase()) >= 0)
			return false;
		seen.push(str.toLowerCase());
		return true;
	}

	if (!f.open('w'))
		return false;

	/* [Info] */
	f.writeln("[Info]");
	f.writeln(format("Servername=%s", ServerName));
	f.writeln(format("Networkname=%s", NetworkName));
	f.writeln(format("Description=%s", ServerDesc));
	f.writeln(format("Admin1=%s", Admin1));
	f.writeln(format("Admin2=%s", Admin2));
	f.writeln(format("Admin3=%s", Admin3));
	f.writeln("");

	f.writeln("[TLS]");
	if (TLS_Config.ca_file) f.writeln("CAFile=" + TLS_Config.ca_file);
	f.writeln("");

	/* [Syslog] - only used as a fallback when sbbs.ini's [Global] SyslogHost
	   is blank; see the comment at the top of ircd.js. Written out commented
	   and inert until a host is actually configured, so a fresh .ini (or one
	   converted from a legacy .conf, which never had this concept) documents
	   the option without silently enabling anything. */
	if (Syslog_Config.host) {
		f.writeln("[Syslog]");
		f.writeln("Host=" + Syslog_Config.host);
		f.writeln("Port=" + Syslog_Config.port);
		f.writeln("Facility=" + Syslog_Config.facility);
		f.writeln("Format=" + Syslog_Config.format);
	} else {
		f.writeln("; Forward log messages to a syslog server over UDP (blank/missing Host disables):");
		f.writeln("; Facility: User, Daemon, or Local0 - Local7");
		f.writeln("; Format: RFC3164 (BSD) or RFC5424 (IETF)");
		f.writeln(";[Syslog]");
		f.writeln(";Host=");
		f.writeln(";Port=514");
		f.writeln(";Facility=User");
		f.writeln(";Format=RFC3164");
	}
	f.writeln("");

	/* [Port] */
	f.writeln(format("[Port:%lu]", Default_Port));
	f.writeln("Default=true");
	if (TLS_Ports[Number(Default_Port)]) f.writeln("TLS=true");
	f.writeln("");
	for (i in PLines) {
		f.writeln(format("[Port:%lu]", PLines[i]));
		if (TLS_Ports[Number(PLines[i])]) f.writeln("TLS=true");
		f.writeln("");
	}

	/* [Class] */
	for (i in YLines) {
		if (i == 0)
			continue;
		f.writeln(format("[Class:%lu]", i));
		if (YLines[i].comment)
			f.writeln(format("Comment=%s", YLines[i].comment));
		f.writeln(format("PingFrequency=%lu", YLines[i].pingfreq));
		f.writeln(format("ConnectFrequency=%lu", YLines[i].connfreq));
		f.writeln(format("Maximum=%lu", YLines[i].maxlinks));
		f.writeln(format("SendQ=%lu", YLines[i].sendq));
		f.writeln("");
	}

	/* [Allow] */
	c = 0;
	for (i in ILines) {
		c++;
		f.writeln(format("[Allow:%lu]", c));
		f.writeln(format("Mask=%s", ILines[i].hostmask));
		if (ILines[i].password)
			f.writeln(format("Password=%s", ILines[i].password));
		f.writeln(format("Class=%lu", ILines[i].ircclass));
		if (ILines[i].port)
			f.writeln(format("Port=%lu", ILines[i].port));
		f.writeln("");
	}

	/* [Operator] */
	c = 0;
	for (i in OLines) {
		c++;
		f.writeln(format("[Operator:%lu]", c));
		f.writeln(format("Nick=%s", OLines[i].nick));
		f.writeln(format("Mask=%s", OLines[i].hostmask));
		f.writeln(format("Password=%s", OLines[i].password));
		f.writeln(format("Flags=%s", OLine_Flags_String(OLines[i].flags)));
		f.writeln(format("Class=%lu", OLines[i].ircclass));
		f.writeln("");
	}

	/* [Services] */
	c = 0;
	seen = [];
	for (i in ULines) {
		if (!first_time(ULines[i]))
			continue;
		c++;
		f.writeln(format("[Services:%lu]", c));
		f.writeln(format("Servername=%s", ULines[i]));
		f.writeln("");
	}
	/* An explicit empty trust list must not reload the compiled-in defaults. */
	if (!seen.length) {
		f.writeln("[Services]");
		f.writeln("Disabled=true");
		f.writeln("");
	}

	/* [Ban] */
	c = 0;
	seen = [];
	for (i in KLines) {
		if (KLines[i].type != "K")
			continue;
		if (!first_time(KLines[i].hostmask))
			continue;
		c++;
		f.writeln(format("[Ban:%lu]", c));
		f.writeln(format("Mask=%s", KLines[i].hostmask));
		f.writeln(format("Reason=%s", KLines[i].reason));
		f.writeln("");
	}
	/* Z:Lines have no [section] of their own; the nearest equivalent is a
	   ban on any user at the offending address. */
	for (i in ZLines) {
		if (!first_time("*@" + ZLines[i].ipmask))
			continue;
		c++;
		f.writeln(format("[Ban:%lu]", c));
		f.writeln(format("Mask=*@%s", ZLines[i].ipmask));
		f.writeln(format("Reason=%s", ZLines[i].reason));
		f.writeln("");
	}

	/* [Server] */
	c = 0;
	linked = [];
	seen = [];
	for (i in CLines) {
		if (!first_time(CLines[i].servername))
			continue;
		n = Find_NLine(CLines[i].servername);
		hub = HLine_Exists(CLines[i].servername);
		c++;
		f.writeln(format("[Server:%lu]", c));
		f.writeln(format("Servername=%s", CLines[i].servername));
		f.writeln(format("Hostname=%s", CLines[i].host));
		f.writeln(format("Port=%lu", CLines[i].port));
		f.writeln("TLS=" + !!(CLines[i].tls || (n && n.tls)));
		f.writeln("Protocol=" + (n && n.protocol || "synchronet"));
		if (n)
			f.writeln(format("InboundPassword=%s", n.password));
		f.writeln(format("OutboundPassword=%s", CLines[i].password));
		f.writeln(format("Class=%lu", CLines[i].ircclass));
		if (n && n.flags)
			f.writeln(format("Flags=%s", NLine_Flags_String(n.flags)));
		f.writeln(format("Hub=%s", hub ? true : false));
		f.writeln("");
		if (hub)
			linked.push(CLines[i].servername.toLowerCase());
	}
	/* Servers we only accept inbound connections from: Port=0 */
	for (i in NLines) {
		if (Find_CLine(NLines[i].servername))
			continue;
		if (!first_time(NLines[i].servername))
			continue;
		hub = HLine_Exists(NLines[i].servername);
		c++;
		f.writeln(format("[Server:%lu]", c));
		f.writeln(format("Servername=%s", NLines[i].servername));
		f.writeln(format("Hostname=%s", NLines[i].host));
		f.writeln("Port=0");
		f.writeln("TLS=" + !!NLines[i].tls);
		f.writeln("Protocol=" + (NLines[i].protocol || "synchronet"));
		f.writeln(format("Password=%s", NLines[i].password));
		f.writeln(format("Class=%lu", NLines[i].ircclass));
		if (NLines[i].flags)
			f.writeln(format("Flags=%s", NLine_Flags_String(NLines[i].flags)));
		f.writeln(format("Hub=%s", hub ? true : false));
		f.writeln("");
		if (hub)
			linked.push(NLines[i].servername.toLowerCase());
	}

	/* [Hub] - hubs not already declared by a [Server] section above */
	c = 0;
	for (i in HLines) {
		if (linked.indexOf(HLines[i].servername.toLowerCase()) >= 0)
			continue;
		c++;
		f.writeln(format("[Hub:%lu]", c));
		f.writeln(format("Servername=%s", HLines[i].servername));
		f.writeln("");
		linked.push(HLines[i].servername.toLowerCase());
	}

	/* [Restrict] */
	c = 0;
	seen = [];
	for (i in QLines) {
		if (!first_time(QLines[i].nick))
			continue;
		c++;
		f.writeln(format("[Restrict:%lu]", c));
		f.writeln(format("Mask=%s", QLines[i].nick));
		f.writeln(format("Reason=%s", QLines[i].reason));
		f.writeln("");
	}

	/* [RBL] */
	c = 0;
	for (i in RBL) {
		c++;
		f.writeln(format("[RBL:%lu]", c));
		f.writeln(format("Hostname=%s", RBL[i].hostname));
		if (RBL[i].good)
			f.writeln(format("GoodResponses=%s", RBL[i].good.join(",")));
		if (RBL[i].bad)
			f.writeln(format("BadResponses=%s", RBL[i].bad.join(",")));
		f.writeln("");
	}

	/* [WebIRC] */
	c = 0;
	for (i in WLines) {
		c++;
		f.writeln(format("[WebIRC:%lu]", c));
		f.writeln(format("Hostname=%s", WLines[i].hostname));
		f.writeln(format("Password=%s", WLines[i].password));
		f.writeln("");
	}

	/* [Capab] */
	f.writeln("[Capab]");
	f.writeln(format("Enforce=%s", CapabEnforce ? "true" : "false"));
	f.writeln("");
	f.writeln("[Clock]");
	f.writeln(format("MaxSkew=%u", Clock_MaxSkew));
	f.writeln("");

	f.writeln("[BBSServices]");
	f.writeln("NickServ=" + EmbeddedServices_Config.nickserv);
	f.writeln("MemoServ=" + EmbeddedServices_Config.memoserv);
	f.writeln("FileServ=" + EmbeddedServices_Config.fileserv);
	f.writeln("RequireTLS=" + EmbeddedServices_Config.bbs_require_tls);
	f.writeln("");
	f.writeln("[FileServ]");
	Object.keys(IRC_files_ini).forEach(function(key) { f.writeln(key + "=" + EmbeddedServices_Config.files[IRC_files_ini[key]]); });
	f.writeln("");
	f.writeln("[EmbeddedServices]");
	f.writeln("Enabled=" + EmbeddedServices_Config.enabled);
	f.writeln("RequireTLS=" + EmbeddedServices_Config.require_tls);
	f.writeln("Host=" + EmbeddedServices_Config.host);
	if (EmbeddedServices_Config.database) f.writeln("Database=" + EmbeddedServices_Config.database);
	f.writeln("MaxNicks=" + EmbeddedServices_Config.max_nicks);
	f.writeln("NickExpireDays=" + EmbeddedServices_Config.nick_expire_days);
	f.writeln("ChannelExpireDays=" + EmbeddedServices_Config.channel_expire_days);
	f.writeln("");
	f.close();

	return true;
}

function ULine_Exists(str) {
	var i;

	for (i in ULines) {
		if (ULines[i].toLowerCase() == str.toLowerCase())
			return true;
	}
	return false;
}

function QLine_Exists(str) {
	var i;

	for (i in QLines) {
		if (QLines[i].nick.toLowerCase() == str.toLowerCase())
			return true;
	}
	return false;
}

function HLine_Exists(str) {
	var i;

	for (i in HLines) {
		if (HLines[i].servername.toLowerCase() == str.toLowerCase())
			return true;
	}
	return false;
}

/* File.iniGetAllObjects() preserves spelling, unlike native INI lookups.
   Fold keys only: section arguments, passwords, paths and other values are data.
   Handlers also accept ordinary objects from the editor and other callers. */
function ini_keys(ini) {
	var result = Object.create(null);
	Object.keys(ini).forEach(function(key) { result[key.toLowerCase()] = ini[key]; });
	return result;
}

function ini_sections() {
	this.info = ini_Info;
	this.port = ini_Port;
	this.class = ini_Class;
	this.allow = ini_Allow;
	this.operator = ini_Operator;
	this.services = ini_Services;
	this.ban = ini_Ban;
	this.restrict = ini_Restrict;
	this.rbl = ini_RBL;
	this.webirc = ini_WebIRC;
	this.server = ini_Server;
	this.hub = ini_Hub;
	this.capab = ini_Capab;
	this.clock = ini_Clock;
	this.tls = ini_TLS;
	this.syslog = ini_Syslog;
	this.bbsservices = ini_BBSServices;
	this.fileserv = ini_FileServ;
	this.embeddedservices = ini_EmbeddedServices;
}

function ini_TLS(arg, ini) {
	ini = ini_keys(ini);
	if (ini.cafile !== undefined) TLS_Config.ca_file = String(ini.cafile);
}

/* Keep in sync with the FACILITIES map in ircd.js's own syslog sender -
   that early bootstrap code can't load this file (it runs before the rest
   of the config engine does), so it carries its own copy of this list. */
var SYSLOG_FACILITIES = ["Kern", "User", "Mail", "Daemon", "Auth", "Syslog", "Lpr",
	"News", "Uucp", "Cron", "AuthPriv", "Ftp",
	"Local0", "Local1", "Local2", "Local3", "Local4", "Local5", "Local6", "Local7"];

function ini_Syslog(arg, ini) {
	ini = ini_keys(ini);
	if (ini.host !== undefined) Syslog_Config.host = String(ini.host);
	if (ini.port !== undefined) {
		var port = Number(ini.port);
		if (isFinite(port) && port > 0 && port <= 65535 && Math.floor(port) == port)
			Syslog_Config.port = port;
		else
			log(LOG_WARNING, "Invalid [Syslog] Port; keeping " + Syslog_Config.port);
	}
	if (ini.facility !== undefined) {
		if (SYSLOG_FACILITIES.indexOf(String(ini.facility)) >= 0)
			Syslog_Config.facility = String(ini.facility);
		else
			log(LOG_WARNING, "Invalid [Syslog] Facility; keeping " + Syslog_Config.facility);
	}
	if (ini.format !== undefined) {
		if (/^RFC(3164|5424)$/i.test(String(ini.format)))
			Syslog_Config.format = String(ini.format).toUpperCase();
		else
			log(LOG_WARNING, "Invalid [Syslog] Format; keeping " + Syslog_Config.format);
	}
}

/* Invalid TLS values fail closed rather than silently enabling plaintext. */
function ini_tls(value, fallback) {
	if (value === undefined) return !!fallback;
	if (typeof value == "boolean") return value;
	if (/^(true|yes|1)$/i.test(String(value))) return true;
	if (/^(false|no|0)$/i.test(String(value))) return false;
	log(LOG_WARNING, "Invalid TLS setting; requiring TLS"); return true;
}

function ini_BBSServices(arg, ini) {
	ini = ini_keys(ini);
	if (ini.nickserv !== undefined) EmbeddedServices_Config.nickserv = ini_false_true(ini.nickserv);
	if (ini.memoserv !== undefined) EmbeddedServices_Config.memoserv = ini_false_true(ini.memoserv);
	if (ini.fileserv !== undefined) EmbeddedServices_Config.fileserv = ini_false_true(ini.fileserv);
	if (ini.requiretls !== undefined) EmbeddedServices_Config.bbs_require_tls = ini_tls(ini.requiretls, false);
}
function ini_EmbeddedServices(arg, ini) {
	ini = ini_keys(ini);
	if (ini.requiretls !== undefined) EmbeddedServices_Config.require_tls = ini_tls(ini.requiretls, false);
	if (ini.maxnicks !== undefined) {
		var max = Number(ini.maxnicks);
		if (isFinite(max) && max > 0 && max % 1 == 0) EmbeddedServices_Config.max_nicks = max;
		else log(LOG_WARNING, "Invalid [EmbeddedServices] MaxNicks; keeping " + EmbeddedServices_Config.max_nicks);
	}
	if (ini.enabled !== undefined) EmbeddedServices_Config.enabled = ini_false_true(ini.enabled);
	if (ini.host !== undefined) EmbeddedServices_Config.host = String(ini.host).toLowerCase();
	if (ini.database !== undefined) EmbeddedServices_Config.database = ini.database;
	[["NickExpireDays", "nick_expire_days"], ["ChannelExpireDays", "channel_expire_days"]].forEach(function(setting) {
		if (ini[setting[0].toLowerCase()] === undefined) return;
		var days = Number(ini[setting[0].toLowerCase()]);
		if (isFinite(days) && days >= 0 && Math.floor(days) == days && isFinite(days * 86400000))
			EmbeddedServices_Config[setting[1]] = days;
		else log(LOG_WARNING, "Invalid [EmbeddedServices] " + setting[0] + "; keeping " + EmbeddedServices_Config[setting[1]]);
	});
}

function ini_Clock(arg, ini) {
	ini = ini_keys(ini);
	if (ini.maxskew !== undefined) {
		var value = Number(ini.maxskew);
		if (isFinite(value) && value > 0 && Math.floor(value) == value)
			Clock_MaxSkew = value;
		else
			log(LOG_WARNING, "Invalid [Clock] MaxSkew; keeping " + Clock_MaxSkew);
	}
}

function ini_Capab(arg, ini) {
	ini = ini_keys(ini);
	if (ini.enforce !== undefined)
		CapabEnforce = ini_false_true(ini.enforce);
}

function ini_Info(arg, ini) {
	ini = ini_keys(ini);
	if (ini.servername)
		ServerName = ini.servername;
	/* One printable token keeps the 001 network name and 005 NETWORK
	   value identical. Backslashes introduce ISUPPORT escape sequences. */
	if (ini.networkname !== undefined) {
		var name = String(ini.networkname);
		if (!name) NetworkName = "Synchronet";
		else if (/^[\x21-\x7e]{1,64}$/.test(name) && name.indexOf("\\") < 0) NetworkName = name;
		else log(LOG_WARNING, "Invalid [Info] Networkname; use 1-64 printable ASCII characters without spaces or backslashes. Keeping " + NetworkName);
	}
	if (ini.description !== undefined)
		ServerDesc = ini.description;
	if (ini.admin1 !== undefined)
		Admin1 = ini.admin1;
	if (ini.admin2 !== undefined)
		Admin2 = ini.admin2;
	if (ini.admin3 !== undefined)
		Admin3 = ini.admin3;
}

/* Former M:Line and P:Line combined into one */
function ini_Port(arg, ini) {
	ini = ini_keys(ini);
	var port = parseInt(arg);
	if (port != arg) {
		log(LOG_WARNING,format(
			"!WARNING Possible malformed port number in .ini: %s vs %u - section ignored.",
			arg,
			port
		));
		return;
	}
	if (ini_tls(ini.tls !== undefined ? ini.tls : ini.ssl, port == 6697 || port == 994)) TLS_Ports[port] = true;
	if (ini_false_true(ini.default)) {
		Default_Port = arg;
		return;
	}
	PLines.push(arg);
	return;
}

/* Former Y:Line */
/* Eventually it'd be nice to move to named classes instead of numbers. */
function ini_Class(arg, ini) {
	ini = ini_keys(ini);
	var ircclass = parseInt(arg);

	if (ircclass != arg) {
		log(LOG_WARNING,format(
			"!WARNING Possible malformed IRC class in .ini: %s vs %u - section ignored.",
			arg,
			ircclass
		));
		return;
	}

	YLines[ircclass] = new YLine(
		ini_int_min_max(ini.pingfrequency, 1, 999, 60, format("PingFrequency IRC class %u",ircclass)),
		ini_int_min_max(ini.connectfrequency, 0, 9999, 60, format("ConnectFrequency IRC class %u",ircclass)),
		/* Maximum of 0 means unlimited */
		ini_int_min_max(ini.maximum, 0, 99999, 100, format("Maximum IRC class %u",ircclass)),
		ini_int_min_max(ini.sendq, 2048, 999999999, 1000000, format("SendQ IRC class %u",ircclass))
	);
	if (ini.comment)
		YLines[ircclass].comment = ini.comment;
}

/* Former I:Line */
function ini_Allow(arg, ini) {
	ini = ini_keys(ini);
	var ircclass, masks, port, i;

	if (!ini.mask) {
		log(LOG_WARNING,format(
			"!WARNING No mask found in [Allow:%s], ignoring this section.",
			arg
		))
		return;
	}

	ircclass = parseInt(ini.class);
	if (ircclass != ini.class) {
		log(LOG_WARNING,format(
			"!WARNING No IRC class or malformed IRC class in Allow:%s. Using class of 0.",
			arg
		));
		ircclass = 0;
	}

	/* Optional Port=N restricts this I:line to connections arriving on that port */
	port = 0;
	if (ini.port) {
		port = parseInt(ini.port);
		if (port != ini.port || port <= 0)
			port = 0;
	}

	masks = ini.mask.split(",");

	for (i in masks) {
		if (!masks[i].match("[@]")) {
			log(LOG_WARNING,format(
				"!WARNING Malformed mask in [Allow:%s]: %s. Ignoring.",
				arg,
				masks[i]
			));
			continue;
		}
		ILines.push(new ILine(
			masks[i],
			ini.password ? ini.password : null,
			masks[i], /* hostmask */
			port,     /* 0 = any port */
			ircclass
		));
	}
}

/* Former O:Line */
function ini_Operator(arg, ini) {
	ini = ini_keys(ini);
	var ircclass, masks, i, oline_flags;

	if (!ini.nick || !ini.mask || !ini.flags || !ini.class) {
		log(LOG_WARNING,format(
			"!WARNING Missing information from Operator:%s. Section ignored.",
			arg
		));
		return;
	}

	oline_flags = parse_oline_flags(ini.flags);

	/* The S flag authenticates against the BBS system password, so Password
	   is unused and expected to be absent. */
	if (!ini.password && !(oline_flags&OLINE_CHECK_SYSPASSWD)) {
		log(LOG_WARNING,format(
			"!WARNING No Password in Operator:%s, and no S flag to check the "
			+ "system password instead. Section ignored.",
			arg
		));
		return;
	}

	if (!ini.mask.match("[@]")) {
		log(LOG_WARNING,format(
			"!WARNING Malformed mask in Operator:%s. Proper format is user@hostname with wildcards.",
			arg
		));
		return;
	}

	ircclass = parseInt(ini.class);
	if (ircclass != ini.class) {
		log(LOG_WARNING,format(
			"!WARNING Malformed IRC Class in Operator:%s. Proceeding with Class 0.",
			arg
		));
		ircclass = 0;
	}

	masks = ini.mask.split(",");

	for (i in masks) {
		if (!masks[i].match("[@]")) {
			log(LOG_WARNING,format(
				"!WARNING Malformed mask in [Operator:%s] %s. Ignored.",
				arg,
				masks[i]
			));
			continue;
		}
		OLines.push(new OLine(
			masks[i],
			ini.password ? ini.password : "",
			ini.nick,
			oline_flags,
			ircclass
		));
	}

	return;
}

/* Former U:Line */
function ini_Services(arg, ini) {
	ini = ini_keys(ini);
	if (ini.servername && !ULine_Exists(ini.servername))
		ULines.push(ini.servername);
	return;
}

/* Former K:Line & Z:Line */
function ini_Ban(arg, ini) {
	ini = ini_keys(ini);
	var kline_mask, masks, i;

	if (!ini.mask) {
		log(LOG_WARNING,format(
			"!WARNING No mask provided in Ban:%s. Ignoring.",
			arg
		));
		return;
	}

	masks = ini.mask.split(",");

	for (i in masks) {
		kline_mask = create_ban_mask(masks[i], true /* kline */);

		if (!kline_mask) {
			log(LOG_WARNING,format(
					"!WARNING Invalid ban mask in [Ban:%s] %s Ignoring.",
					arg,
					masks[i]
			));
			continue;
		}

		KLines.push(new KLine(
			kline_mask,
			ini.reason ? ini.reason : "No reason provided.",
			"K" /* ban type: K, A, or Z. */
		));	
	}
}

/* Former H:Line */
/* Servermasks are deprecated */
function ini_Hub(arg, ini) {
	ini = ini_keys(ini);
	if (!ini.servername) {
		log(LOG_WARNING,format(
			"!WARNING No Servername in [Hub:%s]. Section ignored.",
			arg
		));
		return;
	}
	if (HLine_Exists(ini.servername))
		return;
	HLines.push(new HLine(
		"*", /* servermask permitted */
		ini.servername /* servername */
	));
	return;
}

/* Former C:Line and N:Line */
function ini_Server(arg, ini) {
	ini = ini_keys(ini);
	var ircclass, port, tls;
	var protocol = ini.protocol === undefined ? "synchronet" : String(ini.protocol).toLowerCase();
	if (protocol != "synchronet" && protocol != "bahamut") {
		log(LOG_WARNING, "Invalid Protocol in [Server:" + arg + "]; section ignored");
		return;
	}

	if (!ini.servername || !ini.hostname || ini.class === undefined || ini.class === "") {
		log(LOG_WARNING,format(
			"!WARNING Missing information from [Server:%s], Section ignored.",
			arg
		));
		return;
	}

	if ((!ini.inboundpassword || !ini.outboundpassword) && !ini.password) {
		log(LOG_WARNING,format(
			"!WARNING No password provided for [Server:%s], Section ignored.",
			arg
		));
		return;
	}

	port = parseInt(ini.port);
	if (port != ini.port)
		port = 0;
	tls = ini_tls(ini.tls, false) || port == 6697 || port == 994;

	ircclass = parseInt(ini.class);
	if (ircclass != ini.class) {
		log(LOG_WARNING,format(
			"!WARNING Malformed IRC Class in [Server:%s], Using default class of 0.",
			arg
		));
		ircclass = 0;
	}

	if (ini_false_true(ini.hub) && !HLine_Exists(ini.servername))
		HLines.push(new HLine("*", ini.servername));

	CLines.push(new CLine(
		ini.hostname,
		ini.outboundpassword ? ini.outboundpassword : ini.password,
		ini.servername,
		port,
		ircclass,
		tls
	));
	NLines.push(new NLine(
		ini.hostname,
		ini.inboundpassword ? ini.inboundpassword : ini.password,
		ini.servername,
		parse_nline_flags(ini.flags),
		ircclass,
		tls,
		protocol
	));
}

/* Former Q:Lines */
function ini_Restrict(arg, ini) {
	ini = ini_keys(ini);
	var masks, i;

	if (!ini.mask) {
		log(LOG_WARNING,format(
			"!WARNING Missing Mask from Restrict:%s. Section ignored.",
			arg
		));
		return;
	}

	masks = ini.mask.split(",");

	for (i in masks) {
		if (QLine_Exists(masks[i]))
			continue;
		QLines.push(new QLine(
			masks[i],
			ini.reason ? ini.reason : "No reason provided."
		));
	}
}

function ini_RBL(arg, ini) {
	ini = ini_keys(ini);
	if (!ini.hostname) {
		log(LOG_WARNING,format(
			"!WARNING No Hostname in RBL:%s. Ignoring.",
			arg
		));
		return;
	}
	RBL.push(new RBL_Config_Object(ini.hostname, ini.goodresponses, ini.badresponses));
}

function ini_WebIRC(arg, ini) {
	ini = ini_keys(ini);
	if (!ini.hostname || !ini.password) {
		log(LOG_WARNING,format(
			"!WARNING [WebIRC:%s] requires both Hostname and Password. Section ignored.",
			arg
		));
		return;
	}
	WLines.push(new WLine(ini.hostname, ini.password));
}

function load_config_defaults(services_configured) {
	/*** M:Line ***/
	ServerName = format("%s.synchro.net", system.qwk_id.toLowerCase());
	NetworkName = "Synchronet";
	ServerDesc = system.name;
	Default_Port = 6667;
	/*** A:Line ***/
	Admin1 = format("%s (%s)", system.name, system.qwk_id);
	Admin2 = system.version_notice;
	Admin3 = format("Sysop- <sysop@%s>", system.host_name);
	/*** Y:Line *** ping freq, connect freq, max clients, max sendq bytes */
	YLines[0] = new YLine(120,600,100,1000000);
	/*** I:Line *** mask, password, hostmask, port, class */
	/*** U:Line ***/
	if (!services_configured) {
		ULines.push("services.synchro.net");
		ULines.push("stats.synchro.net");
	}
	/*** K:Line *** deliberately empty by default */
	/*** Z:Line *** deprecated and combined with above */
	/*** Q:Line ***/
	QLines.push(new QLine("*Serv", "Reserved for Services"));
	QLines.push(new QLine("Global", "Reserved for Services"));
	QLines.push(new QLine("IRCOp*", "Reserved for IRC Operators"));
	QLines.push(new QLine("Sysop", "Reserved for Sysop"));
	/*** H:Line ***/
	HLines.push(new HLine("*", "vert.synchro.net"));
	HLines.push(new HLine("*", "cvs.synchro.net"));
	HLines.push(new HLine("*", "hub.synchro.net"));
	/*** P:Line *** deliberately empty by default */
	/*** Capab ***/
	CapabEnforce = false;
}

function read_ini_config(conf) {
	var ini = conf.iniGetAllObjects("name", false, true).map(ini_keys);
	var Sections = new ini_sections();
	var i, k, s, services_configured = false;

	/* Info text may be deliberately cleared in the editor. Other sections
	   retain the existing policy of treating blank values as unspecified. */
	for (i in ini) {
		if (ini[i].name.split(":")[0].toLowerCase() == "info")
			continue;
		for (k in ini[i]) {
			if (k != "name" && ini[i][k] === "")
				delete ini[i][k];
		}
	}

	/* The presence of a Services section selects an explicit trust list,
	   even if all such sections are empty or disabled. */
	for (i in ini) {
		if (ini[i].name.split(":")[0].toLowerCase() == "services") {
			services_configured = true;
			break;
		}
	}
	load_config_defaults(services_configured);

	for (i in ini) {
		/* .ini files carry the same SYSTEM_* macros a .conf does, so a
		   converted file stays as portable as the .conf it came from. */
		for (k in ini[i]) {
			if (k != "name" && typeof ini[i][k] == "string")
				ini[i][k] = expand_config_macros(ini[i][k]);
		}
		if (ini_false_true(ini[i].disabled))
			continue;
		s = ini[i].name.split(":");
		s[0] = s[0].toLowerCase();
		/* EmbeddedServices.Enabled controls hosting the authority. Leaves
		   still need Host and policy settings when hosting is disabled. */
		if (s[0] != "embeddedservices" && !ini_true_false(ini[i].enabled))
			continue;
		if (Object.prototype.hasOwnProperty.call(Sections, s[0]))
			Sections[s[0]](s[1], ini[i]);
	}
}

function ini_int_min_max(str, min, max, def, desc) {
	var input = parseInt(str);
	if (input != str) {
		log(LOG_WARNING,format(
			"!WARNING Malformed value (%s vs. %u) in %s. Using default of %u.",
			str,
			input,
			desc,
			def
		));
		return def;
	}
	if (input < min) {
		log(LOG_WARNING,format(
			"!WARNING Value %u too low in %s. Using default of %u.",
			input,
			desc,
			def
		));
		return def;
	}
	if (input > max) {
		log(LOG_WARNING,format(
			"!WARNING Value %u too high in %s. Consider lowering it.",
			input,
			desc,
			def
		));
	}
	return input;
}

function ini_false_true(str) {
	if (typeof str === "boolean")
		return str;
	if (typeof str !== "string")
		return false;
	str = str.toUpperCase();
	switch (str[0]) {
		case "1":
		case "Y":
		case "T":
			return true;
		default:
			return false;
	}
}

function ini_true_false(str) {
	if (typeof str === "boolean")
		return str;
	if (typeof str !== "string")
		return true;
	str = str.toUpperCase();
	switch (str[0]) {
		case "0":
		case "N":
		case "F":
			return false;
		default:
			return true;
	}
}


function read_conf_config(conf) {
	var conf_line, arg, i, y_sendq;

	load_config_defaults();

	function fancy_split(line) {
		var ret = [];
		var i;
		var s = 0;
		var inb = false;
		var str;

		for (i = 0; i < line.length; i++) {
			if (line[i] == ':') {
				if (inb)
					continue;
				if (i > 0 && line[i-1] == ']')
					str = line.slice(s, i-1);
				else
					str = line.slice(s, i);
				ret.push(str);
				s = i + 1;
			}
			else if (!inb && line[i] == '[' && s == i) {
				inb = true;
				s = i + 1;
			}
			else if (line[i] == ']' && (i+1 == line.length || line[i+1] == ':')) {
				inb = false;
			}
		}
		if (s < line.length) {
			if (i > 0 && line[i-1] == ']')
				str = line.slice(s, i-1);
			else
				str = line.slice(s, i);
			ret.push(str);
		}

		return ret;
	}

	while (!conf.eof) {
		conf_line = conf.readln();
		/* A failed read never sets eof */
		if (conf_line === null)
			break;
		if (conf_line.match("[:]")) {
			arg = fancy_split(conf_line);
			for (i in arg) {
				arg[i] = expand_config_macros(arg[i]);
			}
		switch (conf_line[0].toUpperCase()) {
				case "A":
					if (!arg[3])
						break;
					Admin1 = arg[1];
					Admin2 = arg[2];
					Admin3 = arg[3];
					break;
				case "C":
					if (!arg[5])
						break;
					CLines.push(new CLine(arg[1],arg[2],arg[3],arg[4],parseInt(arg[5])));
					break;
				case "H":
					if (!arg[3])
						break;
					HLines.push(new HLine(arg[1],arg[3]));
					break;
				case "I":
					if (!arg[5] || !parseInt(arg[5]))
						break;
					/* Normalize port: "", "0", "*" all mean any port (stored as 0) */
					ILines.push(new ILine(arg[1],arg[2],arg[3],
						(parseInt(arg[4]) > 0 ? parseInt(arg[4]) : 0),
						parseInt(arg[5])));
					break;
				case "K":
					if (!arg[2])
						break;
					var kline_mask = create_ban_mask(arg[1],true);
					if (!kline_mask) {
						log(LOG_WARNING,"!WARNING Invalid K:Line (" + arg[1] + ")");
						break;
					}
					KLines.push(new KLine(kline_mask,arg[2],"K"));
					break;
				case "M":
					if (!arg[3])
						break;
					ServerName = arg[1];
					ServerDesc = arg[3];
					if (parseInt(arg[4]) > 0)
						Default_Port = parseInt(arg[4]);
					break;
				case "N":
					if (!arg[5])
						break;
					NLines.push(new NLine(arg[1],arg[2],arg[3],
						parse_nline_flags(arg[4]),arg[5]) );
					break;
				case "O":
					if (!arg[5])
						break;
					OLines.push(new OLine(arg[1],arg[2],arg[3],
						parse_oline_flags(arg[4]),parseInt(arg[5]) ));
					break;
				case "P":
					if (parseInt(arg[4]) > 0)
						PLines.push(parseInt(arg[4]));
					else
						log(LOG_WARNING, format(
							"!WARNING Malformed or missing port in P:Line: %s",
							conf_line
						));
					break;
				case "Q":
					if (!arg[3])
						break;
					QLines.push(new QLine(arg[3],arg[2]));
					break;
				case "U":
					if (!arg[1])
						break;
					ULines.push(arg[1]);
					break;
				case "W":
					if (!arg[2])
						break;
					WLines.push(new WLine(arg[1],arg[2]));
					break;
				case "X":
					Die_Password = arg[1];
					Restart_Password = arg[2];
					break;
				case "Y":
					if (!arg[5])
						break;
					y_sendq = parseInt(arg[5]);
					if (!y_sendq || y_sendq < 2048) {
						log(LOG_WARNING, format("Y:line class %s: sendq %s too small, clamped to 1000000", arg[1], arg[5]));
						y_sendq = 1000000;
					}
					YLines[parseInt(arg[1])] = new YLine(parseInt(arg[2]),
						parseInt(arg[3]),parseInt(arg[4]),y_sendq);
					break;
				case "Z":
					if (!arg[2])
						break;
					ZLines.push(new ZLine(arg[1],arg[2]));
					break;
				case "#":
				case ";":
				default:
					break;
			}
		}
	}
}

function CLine(host,password,servername,port,ircclass,tls) {
	this.host = host;
	this.password = password;
	this.tls = !!tls;
	this.servername = servername;
	this.port = port;
	this.ircclass = ircclass;
}

function HLine(allowedmask,servername) {
	this.allowedmask = allowedmask;
	this.servername = servername;
}

function ILine(ipmask,password,hostmask,port,ircclass) {
	this.ipmask = ipmask;
	this.password = password;
	this.hostmask = hostmask;
	this.port = port;
	this.ircclass = ircclass;
}

function KLine(hostmask,reason,type) {
	this.hostmask = hostmask;
	this.reason = reason;
	this.type = type;
}

function NLine(host,password,servername,flags,ircclass,tls,protocol) {
	this.host = host;
	this.password = password;
	this.tls = !!tls;
	this.protocol = protocol || "synchronet";
	this.servername = servername;
	this.flags = flags;
	this.ircclass = ircclass;
}

function OLine(hostmask,password,nick,flags,ircclass) {
	this.hostmask = hostmask;
	this.password = password;
	this.nick = nick;
	this.flags = flags;
	this.ircclass = ircclass;
}

function QLine(nick,reason) {
	this.nick = nick;
	this.reason = reason;
}

function YLine(pingfreq,connfreq,maxlinks,sendq) {
	this.pingfreq = pingfreq;
	this.connfreq = connfreq;
	this.maxlinks = maxlinks;
	this.sendq = sendq;
	this.active = 0;
}

function ZLine(ipmask,reason) {
	this.ipmask = ipmask;
	this.reason = reason;
}

function WLine(hostname,password) {
	this.hostname = hostname;
	this.password = password;
}

function RBL_Config_Object(hostname, good, bad) {
	this.hostname = hostname;
	this.good = good ? good.split(",") : "";
	this.bad = bad ? bad.split(",") : "";
}

/* No private worker tokens or filesystem paths are exposed by STATS. */
var IRC_files_ini = {IncludeLibs:"include_libs", ExcludeLibs:"exclude_libs", IncludeDirs:"include_dirs", ExcludeDirs:"exclude_dirs",
	PublicLibs:"public_libs", PublicDirs:"public_dirs", Guest:"guest", Channels:"channels", Address:"address", Bind:"bind",
	Address4:"address4", Bind4:"bind4", Address6:"address6", Bind6:"bind6",
	PortFirst:"port_first", PortLast:"port_last", TLS:"tls", MaxDownloads:"max_downloads", MaxChats:"max_chats",
	MaxQueue:"max_queue", UserQueue:"user_queue", PageSize:"page_size", Timeout:"timeout", JSexec:"jsexec"};
function ini_FileServ(arg, ini) {
	ini = ini_keys(ini);
	var c=EmbeddedServices_Config.files;
	Object.keys(IRC_files_ini).forEach(function(key) {
		if (ini[key.toLowerCase()]===undefined) return;
		var name=IRC_files_ini[key],value=ini[key.toLowerCase()];
		if (typeof c[name]=="number") {
			value=Number(value);
			var zero=["guest","port_first","port_last"].indexOf(name)>=0;
			var max=name=="port_first" || name=="port_last" ? 65535 : name=="timeout" ? 3600 : name=="guest" ? 1000000 : 256;
			if (!isFinite(value) || value%1 || value<(zero ? 0 : 1) || value>max) throw new Error("Invalid [FileServ] "+key);
		} else value=String(value);
		if (name=="tls") { value=value.toLowerCase();if (["off","optional","required"].indexOf(value)<0) throw new Error("Invalid [FileServ] TLS policy"); }
		c[name]=value;
	});
	if ((c.port_first==0)!=(c.port_last==0) || c.port_last<c.port_first || c.port_last-c.port_first>1024) throw new Error("Invalid [FileServ] DCC port range");
}
