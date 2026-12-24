// Optional final step of init-fidonet.js. Load in a private scope.
"use strict";

require("sbbsdefs.js", "EVENT_INIT");
require("fido_syscfg.js", "SBBSEchoCfg");

function checkAbort()
{
	if (js.terminated || (js.global.console && console.aborted))
		exit(1);
}

function ask(question)
{
	var yes = deny(question) === false;
	checkAbort();
	return yes;
}

function input(label, current, valid)
{
	while (true) {
		var value = prompt(label + (current ? " [" + current + "]" : ""));
		checkAbort();
		if (value === null) exit(1);
		value = (value || "").trim() || current;
		if (value && !/[\r\n]/.test(value) && (!valid || valid(value))) return value;
		alert("Invalid " + label);
	}
}

// Read the effective settings, then apply only the selected keys after
// confirmation. Opening the wizard must not create configuration files.
function settings(filename)
{
	var file = new File(file_cfgname(system.ctrl_dir, filename));
	var changes = [];
	if (file.exists && !file.open("r"))
		throw new Error("Cannot read " + file.name);
	return {
		sections:function() { return file.is_open ? file.iniGetSections() : []; },
		get:function(section, key, fallback) {
			for (var i = changes.length - 1; i >= 0; --i)
				if (changes[i][0] === section && changes[i][1] === key) return changes[i][2];
			return file.is_open ? file.iniGetValue(section, key, fallback) : fallback;
		},
		has:function(section) {
			return file.is_open && file.iniGetObject(section) !== null;
		},
		set:function(section, key, value) {
			changes.push([section, key, value]);
		},
		save:function() {
			if (file.is_open) file.close();
			if (!changes.length) return;
			if (!file.open(file.exists ? "r+" : "wx+"))
				throw new Error("Cannot update " + file.name);
			try {
				changes.forEach(function(change) {
					if (!file.iniSetValue(change[0], change[1], change[2]))
						throw new Error("Cannot set " + change[1] + " in " + file.name);
				});
			} finally { file.close(); }
			print("Updated " + file.name);
		},
		close:function() { if (file.is_open) file.close(); }
	};
}

function configureUpdates(tick, events, address, dirs, zone)
{
	print("TickIT can update the nodelist from your hub's secure TIC feed.");
	print("Arrange the subscription with your hub. This does not send a request.");
	if (!ask("Set up automatic nodelist updates through TickIT")) return;
	var diff = ask("Apply incremental NODEDIFF updates instead of full nodelist archives");
	if (diff) {
		print("Install the matching full nodelist first. Apply differences in order without gaps.");
		if (zone === 1)
			print("Zone 1 uses DIFFZIP for ZIP files and NODEDIFF for ARC files. Confirm your hub's tag.");
	}
	var area = input("TIC area tag", diff ? "NODEDIFF" : "NODELIST", function(s) { return /^[\w.-]+$/.test(s); });
	var handler = tick.get(area, "Handler", "");
	if (handler || tick.get(area, "HandlerArg", "")) {
		print("Keeping the existing TickIT handler for " + area + ". Verify its settings.");
		return;
	}
	var event = "event:TICKIT";
	if (events.has(event) && !/^\?tickit(?:\.js)?$/i.test(events.get(event, "cmd", ""))) {
		print("Custom TICKIT event found. Configure the nodelist handler manually.");
		return;
	}
	var pattern = function(s) { return /^[\w.*?-]+$/.test(s); };
	var match = input("Incoming filename pattern", diff ? "NODEDIFF.*" : "NODELIST.Z*", pattern);
	var nlmatch = input(diff ? "Uncompressed difference filename pattern" : "Nodelist filename pattern inside the archive",
		diff ? "NODEDIFF.???" : "NODELIST.???", pattern);
	if (!tick.get(area, "Dir", "") && !tick.get(area, "Path", "")) {
		var path = input("Directory for received nodelist archives", "../fido/nodelist/archive/");
		dirs.push(path);
		tick.set(area, "Path", path);
	}
	tick.set(area, "Handler", "tickit/nodelist_handler.js");
	var args = {domain:"fidonet", source:address, match:match, nlmatch:nlmatch};
	if (diff) args.nodediff = true;
	else args.verify = true;
	tick.set(area, "HandlerArg", JSON.stringify(args));
	if (!events.has(event)) {
		events.set(event, "cmd", "?tickit.js");
		events.set(event, "node_num", 1);
		events.set(event, "days", 0);
		events.set(event, "settings", EVENT_INIT);
	} else {
		var flags = events.get(event, "settings", 0);
		if ((flags & EVENT_DISABLED) && ask("Enable the existing disabled TICKIT event"))
			events.set(event, "settings", flags & ~EVENT_DISABLED);
	}
}

function configureModem(fts, echo, link, address)
{
	print("Modem settings are shared. Use the SEXPOTS callout interface to borrow its line.");
	if (!ask("Permit paid modem calls to " + address + " after Internet routes fail")) return;
	var current = fts.get("Modem", "Transport", "serial").toLowerCase();
	var transport = input("Modem transport (serial or sexpots)", current,
		function(s) { return /^(serial|sexpots)$/i.test(s); }).toLowerCase();
	fts.set("Modem", "Transport", transport);
	if (transport === "sexpots") {
		print("Enable [Callout] on 127.0.0.1 in sexpots.ini with matching ports and the same control directory.");
		var port = function(s) { return /^\d+$/.test(s) && s >= 1 && s <= 65535; };
		var status = input("SEXPOTS status port", fts.get("Modem", "StatusPort", "15200"), port);
		var data = input("SEXPOTS data port", fts.get("Modem", "DataPort", "15201"),
			function(s) { return port(s) && Number(s) !== Number(status); });
		var wait = input("Seconds to wait for a busy line (0 defers immediately)",
			fts.get("Modem", "BusyTimeout", "0"), function(s) { return /^\d+$/.test(s) && s <= 600; });
		fts.set("Modem", "StatusPort", Number(status));
		fts.set("Modem", "DataPort", Number(data));
		fts.set("Modem", "BusyTimeout", Number(wait));
		print("For a registered D-Modem SIP account use ATX3DT%s with the appropriate dialing prefix.");
	} else {
		var device = input("Modem device", fts.get("Modem", "Device", ""));
		var baud = input("Serial baud rate", fts.get("Modem", "Baud", "115200"),
			function(s) { return /^\d+$/.test(s) && s >= 300 && s <= 921600; });
		var init = input("Modem initialization", fts.get("Modem", "Init", "ATZ"));
		fts.set("Modem", "Device", device);
		fts.set("Modem", "Baud", Number(baud));
		fts.set("Modem", "Init", init);
	}
	var dial = input("Dial command with one %s for the international number",
		current === transport ? fts.get("Modem", "Dial", "ATDT%s") : "ATDT%s",
		function(s) { return s.split("%s").length === 2; });
	fts.set("Modem", "Dial", dial);
	fts.set("Modem", "Enabled", true);
	echo.set(link, "FTS1Modem", true);
}

// These are inherited defaults, including by destinations without a node
// section. Never turn on paid calling or relax a link's encryption here.
function configureRouting(echo)
{
	print("These [BinkP] defaults affect ALL domains with a nodelist.");
	print("Explicit per-node settings win. SBBSecho still chooses the next hop.");
	print("A link needs a matching nodelist entry for each fallback.");
	if (!echo.get("BinkP", "HonorNodeList", false) && ask("Honor nodelist restrictions by default"))
		echo.set("BinkP", "HonorNodeList", true);
	if (!echo.get("BinkP", "FTS1Fallback", false) &&
	    ask("Allow raw IFC and binary Telnet (ITN) fallback by default"))
		echo.set("BinkP", "FTS1Fallback", true);
	print("A bare INA supplies no protocol. Use BinkpHost and BinkpPort only for agreed endpoints.");
}

function reserveName(name)
{
	if (system.matchuser(name) || system.alias(name) !== name)
		throw new Error("IMI name already assigned: " + name);
	if (system.trashcan("name", name)) return;
	var file = new File(system.text_dir + "name.can");
	if (!file.open("a")) throw new Error("Cannot reserve " + name + " in " + file.name);
	try {
		if (!file.writeln("\n" + name) || !file.flush())
			throw new Error("Cannot update " + file.name);
	} finally { file.close(); }
	print("Reserved " + name + " in " + file.name);
}

function configureImi(echo, link, encrypted, files, notes)
{
	require("fts1/routes.js", "fts1Mailbox");
	print("IMI uses Synchronet SMTP and one MIME attachment per message.");
	print("A destination must list IMI:address or IMI with IEM:address. IEM alone is skipped.");
	print("Outbound order is BinkP, IFC, binary ITN, IMI, then an authorized modem.");
	var byDefault = echo.get("BinkP", "IMIFallback", false);
	if (!byDefault && ask("Enable IMI delivery by default for all nodelisted domains")) {
		byDefault = true;
		echo.set("BinkP", "IMIFallback", true);
	}
	var send = !encrypted && echo.get(link, "IMIFallback", byDefault);
	if (!encrypted && !send && ask("Enable IMI delivery for " + link)) {
		send = true;
		echo.set(link, "IMIFallback", true);
	}
	var receive = ask("Receive IMI through a dedicated local SMTP address");
	if (!byDefault && !send && !receive) return;
	var current = echo.get("BinkP", "IMIAddress", "");
	print("Use an unused local address on a domain served here. It is shared by all IMI links.");
	var mailbox = current || input("Dedicated IMI address", "", function(s) {
		if (!fts1Mailbox(s)) return false;
		var name = s.split("@")[0];
		return !system.matchuser(name) && system.alias(name) === name && system.alias(s) === s;
	});
	if (!fts1Mailbox(mailbox)) throw new Error("Review [BinkP] IMIAddress in sbbsecho.ini");
	if (!current) echo.set("BinkP", "IMIAddress", mailbox);
	if (send) {
		var subject = echo.get(link, "IMISubject", "FTNbundle");
		var value = input("IMI subject agreed with " + link, subject, function(s) { return /^[ -~]{1,128}$/.test(s); });
		if (value !== subject) echo.set(link, "IMISubject", value);
	}
	notes.push("IMI address " + mailbox + ". Check SendMail delivery and SMTP size limits.");
	if (!receive) return;

	var name = mailbox.split("@")[0];
	if (system.matchuser(name) || system.alias(name) !== name || system.alias(mailbox) !== mailbox)
		throw new Error("IMI address conflicts with a user or alias");
	var inbound = echo.get(null, "Inbound", "../fido/nonsecure");
	var secure = echo.get(null, "SecureInbound", "../fido/inbound");
	if (!inbound || !secure || backslash(fullpath(inbound)).toLowerCase() === backslash(fullpath(secure)).toLowerCase())
		throw new Error("Separate SBBSecho secure and nonsecure inbound directories first");

	var mail = settings("mailproc.ini");
	files.push(mail);
	var section = "BinkIT-IMI";
	var command = "binkit-imi.js %r";
	mail.sections().forEach(function(other) {
		if (other.toLowerCase() === section.toLowerCase()) return;
		var to = mail.get(other, "To", "").split(/\s*,\s*/);
		if (system.findstr(to, mailbox) || system.findstr(to, name))
			throw new Error("Review conflicting recipient in mailproc.ini [" + other + "]");
	});
	if (mail.has(section)) {
		if (mail.get(section, "Command", "") !== command ||
		    mail.get(section, "To", "").toLowerCase() !== mailbox.toLowerCase() ||
		    mail.get(section, "PassThru", true) || mail.get(section, "Native", false) ||
		    mail.get(section, "Eval", "") || mail.get(section, "Disabled", false))
			throw new Error("Review existing [BinkIT-IMI] in mailproc.ini before enabling reception");
	} else {
		mail.set(section, "Command", command);
		mail.set(section, "To", mailbox);
		mail.set(section, "PassThru", false);
	}
	if (!system.trashcan("name", name)) {
		print("Saving will reserve " + name + " in text/name.can to prevent user registration.");
		files.unshift({save:function() { reserveName(name); }, close:function() {}});
	}
	print("Only a single recipient and a listed IMI sender qualify. Files go to nonsecure inbound.");
	notes.push("Recycle the mail server. Test nonsecure inbound before publishing IMI:" + mailbox);
}

// Only incoming capabilities belong in a nodelist. Read the saved listener
// settings, never a link's outbound host, telephone number or permissions.
function listing(local, sysop, customize)
{
	require("fts1/routes.js", "fts1Mailbox");
	var echo = settings("sbbsecho.ini");
	var services = settings("services.ini");
	var mail = settings("mailproc.ini");
	var fts = settings("fts1.ini");
	var lines = ["", "Proposed FidoNet nodelist information for your coordinator"];
	var flags = [], protocols = [];
	var phone = "-Unpublished-", speed = "300";
	function validHost(host) {
		var e = {phone:"", flags:{}, flagList:["INA:" + host, "IBN"]};
		return !/[,\s]/.test(host) && fts1BinkpRoutes(e).length === 1;
	}
	function portNumber(value) {
		return /^\d+$/.test(value) && value > 0 && value <= 65535;
	}
	function listener(section, script, flag, standard) {
		if (!services.has(section) || !services.get(section, "Enabled", true) ||
		    services.get(section, "Command", "").toLowerCase() !== script ||
		    /\bTLS\b/i.test(services.get(section, "Options", ""))) return;
		var port = services.get(section, "Port", "");
		if (!portNumber(port)) return;
		if (customize) {
			if (!ask("Advertise incoming " + flag + " on this node")) return;
			port = input("Public " + flag + " TCP port", port, portNumber);
		}
		protocols.push(flag + (Number(port) === standard ? "" : ":" + Number(port)));
	}
	function field(label, value, limit) {
		function valid(s) { return /^[!-~]+$/.test(s) && s.indexOf(",") < 0 && s.length <= limit; }
		value = (value || "").trim().replace(/[,\s]+/g, "_");
		if (customize) {
			value = input(label + " (ASCII, use underscores for spaces)", value, function(s) {
				return valid(s.replace(/[,\s]+/g, "_"));
			}).replace(/[,\s]+/g, "_");
		}
		return valid(value) ? value : "";
	}
	try {
		if (customize) print("These answers affect the draft only. Enter public endpoints after port forwarding.");
		listener("BINKP", "binkit.js", "IBN", 24554);
		if (fts.get("Mailer", "AllowUnknown", false))
			listener("FTS1-Mailer", "fts1mailer.js", "IFC", 60179);
		if (protocols.length) {
			var host = system.inet_addr;
			if (customize) host = input("Public mailer hostname or IP (bracket IPv6)", host, validHost);
			if (validHost(host)) flags.push("INA:" + host);
			else lines.push("Supply the public INA address before submitting these flags.");
			flags = flags.concat(protocols);
		}
		var address = echo.get("BinkP", "IMIAddress", "");
		var section = "BinkIT-IMI";
		if (fts1Mailbox(address) && echo.get("domain:fidonet", "NodeList", "") &&
		    mail.get(section, "Command", "") === "binkit-imi.js %r" &&
		    mail.get(section, "To", "").toLowerCase() === address.toLowerCase() &&
		    !mail.get(section, "Disabled", false) && !mail.get(section, "PassThru", true) &&
		    !mail.get(section, "Native", false) && !mail.get(section, "Eval", "") &&
		    system.trashcan("name", address.split("@")[0]) &&
		    (!customize || ask("Publish the incoming IMI address " + address)))
			flags.push("IMI:" + address);
		if (customize && ask("Publish a tested incoming FidoNet modem line")) {
			phone = input("International number with dashes (country-area-number)", "", function(s) {
				return s.length <= 29 && s.indexOf("-") > 0 && fts1Phone(s);
			});
			speed = input("Listed modem speed", "9600", function(s) {
				return /^(300|1200|2400|4800|9600|14400|16800|19200|28800|33600)$/.test(s);
			});
		}
		if (!flags.length && phone === "-Unpublished-")
			return lines.concat("No public inbound mail route identified. Confirm a listener before listing.");
		if (customize) {
			if (ask("Accept mail continuously by every published method (CM)")) flags.unshift("CM");
			else if (flags.length && phone !== "-Unpublished-" &&
			    ask("Accept mail continuously by all Internet methods (ICM)")) flags.unshift("ICM");
		}
		lines.push("Suggested flags", flags.join(",") || "(add applicable modem flags)");
		if (!local || local.point || !local.node || local.node === 9999)
			return lines.concat("A member entry needs an assigned node number. Confirm the address with your coordinator.");
		var name = field("Public system name", system.name, 255);
		var place = field("City and region", system.location, 255);
		var operator = field("Public sysop name", sysop || echo.get("BinkP", "Sysop", system.operator), 36);
		if (name && place && operator && (!protocols.length || validHost(host)))
			lines.push("Draft member entry for " + local.zone + ":" + local.net + "/" + local.node,
			    ["", local.node, name, place, operator, phone, speed].concat(flags).join(","));
		else lines.push("Use step N to supply missing public details or ASCII spellings.");
		lines.push("Verify public addresses, ports, mail hours and any modem flags before submission. Nothing was published.");
		return lines;
	} finally {
		[echo, services, mail, fts].forEach(function(file) { file.close(); });
	}
}

function configure(zone, address, local, sysop)
{
	var echo = settings("sbbsecho.ini");
	var fts = settings("fts1.ini");
	var services = settings("services.ini");
	var tick = settings("tickit.ini");
	var events = settings("xtrn.ini");
	var files = [fts, echo, tick, events, services];
	var dirs = [], reminders = [];
	var domain = "domain:fidonet";
	var link = "node:" + address;
	var peer = link + "@fidonet";
	if (echo.has(peer)) link = peer;
	if (!fts.has(peer) && fts.has("node:" + address)) peer = "node:" + address;
	var service = "FTS1-Mailer";
	var hours = echo.get("FidoNet", "MailOnlyUTC", "");
	var list = echo.get(domain, "NodeList", "");
	var port = services.get(service, "Port", "60179");
	var listening = services.has(service) && services.get(service, "Enabled", true);
	var unlisted = fts.get("Mailer", "AllowUnknown", false);
	var password = fts.get(peer, "Password", "");
	var fallback = enabled("FTS1Fallback");
	var honor = enabled("HonorNodeList");
	function enabled(key) {
		return echo.get(link, key, echo.get("BinkP", key, false));
	}

	try {
		if (!echo.has(link)) throw new Error("Save the hub link before configuring the mailer");
		print("Configuring " + link + ". Local mail periods use zone " + zone + ".");
		if (!echo.get(null, "BinkleyStyleOutbound", true))
			throw new Error("Enable BinkleyStyleOutbound or install BinkIT first");

		print("Blank input keeps the displayed value. Declining a step preserves its settings.");
		if (ask("Configure the FidoNet nodelist")) {
			list = input("Uncompressed nodelist path", list || "../fido/nodelist/NODELIST",
				function(s) { return !file_isdir(s) && !/[*?]/.test(s); });
			var zones = echo.get(domain, "Zones", "").split(/\s*,\s*/);
			if (zones.indexOf(String(zone)) < 0)
				echo.set(domain, "Zones", zones[0] ? zones.concat(zone).join(",") : String(zone));
			if (!echo.has(domain)) echo.set(domain, "DNSSuffix", "binkp.net");
			echo.set(domain, "NodeList", list);
			dirs.push(fullpath(list).slice(0, -file_getname(list).length));
			configureUpdates(tick, events, address, dirs, zone);
		}

		print("MailOnlyUTC limits all BinkIT and FTS mail sessions on this system to netmail.");
		if (ask("Configure local Zone Mail Hour and additional UTC mail periods")) {
			var suggested = ["", "09:00-10:00", "02:30-03:30", "17:00-18:00", "08:00-09:00"];
			hours = input("UTC periods (HH:MM-HH:MM, comma separated)", hours || suggested[zone],
				function(value) {
					try { SBBSEchoCfg.prototype.mail_only.call({mail_periods:value}); }
					catch (e) { return false; }
					return true;
				});
			echo.set("FidoNet", "MailOnlyUTC", hours);
		}

		if (list && !honor && !fallback && !enabled("IMIFallback") && ask("Honor nodelist calling restrictions for " + address)) {
			echo.set(link, "HonorNodeList", true);
			honor = true;
		}
		var encrypted = echo.get(link, "BinkpTLS", false) || !echo.get(link, "BinkpAllowPlainText", true);
		if (list && encrypted)
			print("This link requires encryption. BinkIT will skip plaintext fallback.");
		if (list && !encrypted && !fallback && ask("Enable Internet FTS fallback and nodelist checks for " + address)) {
			fallback = true;
			echo.set(link, "FTS1Fallback", true);
		}

		var raw = ask("Configure the incoming raw TCP / ifcico service");
		if (raw || (list && fallback && !encrypted)) {
			print("FTS session passwords travel in clear text. Agree on a separate password with your hub.");
			if (!password && ask("Set a separate FTS session password for " + address)) {
				password = input("FTS password (1-8 printable characters without spaces)", "",
					function(s) { return /^[\x21-\x7e]{1,8}$/.test(s); });
				fts.set(peer, "Password", password);
				if (!fts.has(peer)) fts.set(peer, "AllowFreq", false);
			}
		}
		if (raw) {
			var command = services.get(service, "Command", "");
			if (command && command !== "fts1mailer.js")
				throw new Error("Custom FTS1-Mailer command found. Review services.ini manually");
			port = input("Raw TCP port", port, function(s) { return /^\d+$/.test(s) && s >= 1 && s <= 65535; });
			if (!unlisted && ask("Allow unknown callers to deliver to nonsecure inbound")) {
				var inbound = fts.get("Mailer", "Inbound", "") || echo.get(null, "Inbound", "../fido/nonsecure");
				var secure = fts.get("Mailer", "SecureInbound", "") || echo.get(null, "SecureInbound", "../fido/inbound");
				if (backslash(fullpath(inbound)) === backslash(fullpath(secure)))
					throw new Error("Separate secure and nonsecure inbound directories first");
				unlisted = true;
				fts.set("Mailer", "AllowUnknown", true);
				fts.set("Mailer", "AllowUnknownFreq", false);
			} else if (!fts.has("Mailer"))
				fts.set("Mailer", "AllowUnknown", false);
			if (!command) services.set(service, "Command", "fts1mailer.js");
			if (!services.has(service)) {
				services.set(service, "Protocol", "FTS1");
				services.set(service, "Options", "NO_HOST_LOOKUP");
			}
			services.set(service, "Port", Number(port));
			if (!listening) {
				listening = ask("Enable the incoming FTS1-Mailer service on TCP port " + port);
				services.set(service, "Enabled", listening);
			}
		}
		if (list && fallback && !encrypted)
			configureModem(fts, echo, link, address);

		print("Optional steps (combine letters, or press Enter to skip)");
		if (list) {
			print("  R  Direct delivery defaults for nodelisted destinations");
			print("  E  Internet mail (IMI / EmailPKT), outbound and incoming");
		} else print("Configure a nodelist to enable outbound fallback and IMI email.");
		print("  N  Customize your proposed nodelist entry after saving");
		var steps = input("Steps", "none", function(s) {
			return /^none$/i.test(s) || (list ? /^[ren]+$/i : /^n$/i).test(s);
		}).toUpperCase();
		if (steps === "NONE") steps = "";
		if (steps.indexOf("R") >= 0) configureRouting(echo);
		if (steps.indexOf("E") >= 0) configureImi(echo, link, encrypted, files, reminders);

		if (!ask("Save the selected advanced mailer settings")) return ["Advanced mailer settings unchanged."];
		dirs.forEach(function(dir) {
			if (!mkpath(dir)) throw new Error("Cannot create " + dir);
		});
		honor = enabled("HonorNodeList");
		fallback = enabled("FTS1Fallback");
		var imi = enabled("IMIFallback");
		files.forEach(function(file) { file.save(); });
	} finally {
		files.forEach(function(file) { file.close(); });
	}

	var notes = ["", "FidoNet Policy 4.07 readiness checks",
		"Nodelist " + (list ? list + (file_exists(list) ? " (verify current edition)" : " (missing)") : "not configured"),
		"Confirm the update feed and review failed deliveries and routing agreements.",
		"Hub " + address + " nodelist checks " + (honor || fallback || imi ? "on" : "off")
			+ ", FTS fallback " + (fallback && !encrypted && list ? "on" : "off")
			+ ", IMI fallback " + (imi && !encrypted && list ? "on" : "off"),
		"Mail-only UTC periods " + (hours || "not configured"),
		"Clear user calls on shared nodelisted FidoNet lines before the event.",
		"Raw FTS service " + (listening ? "enabled on TCP " + port : "disabled")
			+ ", unknown delivery " + (unlisted ? "allowed" : "disabled"),
		"Verify classic netmail delivery from another system and the published IFC port.",
		"For inbound modem calls, enable [Answer] in sexpots.ini with JSexec and fts1answer.js.",
		"See docs/fts1mailer.md and docs/sexpots.txt."];
	if (listening && !unlisted)
		notes.push("Only configured peers can deliver. Review public netmail reception for a listed node.");
	if (fallback && !password)
		notes.push("Check hub authentication. Protected BinkP links may need a separate FTS password.");
	return notes.concat(reminders, listing(local, sysop, steps.indexOf("N") >= 0));
}

this;
