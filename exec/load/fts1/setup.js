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
function settings(filename, exact)
{
	var file = new File(exact ? filename : file_cfgname(system.ctrl_dir, filename));
	var changes = [];
	if (file.exists && !file.open("r"))
		throw new Error("Cannot read " + file.name);
	var policy = filename === "sbbsecho.ini" && file.is_open ? SBBSEchoCfg.policy_sections(file) : null;
	return {
		sections:function() { return file.is_open ? file.iniGetSections() : []; },
		get:function(section, key, fallback) {
			for (var i = changes.length - 1; i >= 0; --i)
				if (changes[i][0] === section && changes[i][1] === key) return changes[i][2];
			if (section === null && policy)
				section = policy[key.toLowerCase()] || null;
			return file.is_open ? file.iniGetValue(section, key, fallback) : fallback;
		},
		has:function(section) {
			return file.is_open && file.iniGetObject(section) !== null;
		},
		changed:function(section, key) {
			return changes.some(function(change) {
				return change[0] === section && (key === undefined || change[1] === key);
			});
		},
		set:function(section, key, value) {
			changes.push([section, key, value]);
		},
		review:function() {
			if (changes.length) print(file.name);
			changes.forEach(function(change) {
				var section = change[0] ? "[" + change[0] + "] " : "";
				var value = /password|pwd|init|dial|handlerarg/i.test(change[1]) ? "(set)" : change[2];
				print("  " + section + change[1] + " = " + value);
			});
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

function configureUpdates(tick, events, address, dirs, zone, network, directory)
{
	print("TickIT can update the nodelist from your hub's secure TIC feed.");
	print("Arrange the subscription with your hub. This does not send a request.");
	if (!ask("Set up automatic nodelist updates through TickIT")) return;
	var diff = ask("Apply incremental NODEDIFF updates instead of full nodelist archives");
	if (diff) {
		print("Install the matching full nodelist first. Apply differences in order without gaps.");
		if (network === "fidonet" && zone === 1)
			print("Zone 1 uses DIFFZIP for ZIP files and NODEDIFF for ARC files. Confirm your hub's tag.");
	}
	var area = input("TIC area tag", network === "fidonet" ? (diff ? "NODEDIFF" : "NODELIST") : "",
		function(s) { return /^[\w.-]+$/.test(s); });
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
		var path = input("Directory for received nodelist archives", directory + "archive/");
		dirs.push(path);
		tick.set(area, "Path", path);
	}
	tick.set(area, "Handler", "tickit/nodelist_handler.js");
	var args = {domain:network, source:address, match:match, nlmatch:nlmatch};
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
		print("Choose step S below to enable matching loopback ports in sexpots.ini.");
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
	print("Choose step T below to edit dialing restrictions, block stale lists and limit call costs.");
}

// These are inherited defaults, including by destinations without a node
// section. Never turn on paid calling or relax a link's encryption here.
function configureRouting(echo)
{
	print("These [BinkP] defaults affect ALL domains. Keep an up-to-date nodelist for each.");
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
	// A negative pattern such as !~ can stop the search before an appended
	// entry. Put the exact name first and preserve the existing rules verbatim.
	var file = new File(system.text_dir + "name.can");
	var stage = new File(file.name + ".new");
	if (file_islink(file.name))
		throw new Error("Reserve " + name + " at the start of the linked " + file.name);
	if (!stage.open("wxb")) throw new Error("Cannot create " + stage.name);
	var installed = false;
	try {
		var rules = "";
		if (file.exists) {
			if (!file.open("rb")) throw new Error("Cannot read " + file.name);
			if (file.length) rules = file.read(file.length);
			if (typeof rules !== "string" || rules.length !== file.length)
				throw new Error("Short read of " + file.name);
			if (system.platform !== "Win32" && !file_chmod(stage.name, file_mode(file.name) & 511))
				throw new Error("Cannot preserve permissions on " + file.name);
		}
		var updated = name + (rules.indexOf("\r\n") >= 0 ? "\r\n" : "\n") + rules;
		if (!stage.write(updated) || !stage.flush() || stage.length !== updated.length)
			throw new Error("Cannot write " + stage.name);
		stage.close();
		if (file.is_open) file.close();
		if (!file_rename(stage.name, file.name, true)) throw new Error("Cannot replace " + file.name);
		installed = true;
	} finally {
		if (file.is_open) file.close();
		if (stage.is_open) stage.close();
		if (!installed) file_remove(stage.name);
	}
	if (!system.trashcan("name", name)) throw new Error("Cannot verify reservation for " + name);
	print("Reserved " + name + " in " + file.name);
}

function configureImi(echo, link, files, notes)
{
	require("fts1/routes.js", "fts1Mailbox");
	print("IMI uses Synchronet SMTP and one MIME attachment per message.");
	print("Both sending and receiving IMI require an up-to-date nodelist for each FTN.");
	print("A destination must list IMI:address or IMI with IEM:address. IEM alone is skipped.");
	print("Outbound order is BinkP, IFC, binary ITN, IMI, then an authorized modem.");
	var byDefault = echo.get("BinkP", "IMIFallback", false);
	if (!byDefault && ask("Enable IMI delivery by default for all nodelisted domains")) {
		byDefault = true;
		echo.set("BinkP", "IMIFallback", true);
	}
	var send = echo.get(link, "IMIFallback", byDefault);
	if (!send && ask("Enable IMI delivery for " + link)) {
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
function listing(local, sysop, customize, network)
{
	network = network || "fidonet";
	require("fts1/routes.js", "fts1Mailbox");
	var echo = settings("sbbsecho.ini");
	var services = settings("services.ini");
	var mail = settings("mailproc.ini");
	var fts = settings("fts1.ini");
	var lines = ["", "Proposed " + (network === "fidonet" ? "FidoNet" : network) + " nodelist information for your coordinator"];
	var flags = [], protocols = [];
	var phone = "-Unpublished-", speed = "300";
	function validHost(host) {
		var e = {phone:"", flags:{}, flagList:["INA:" + host, "IBN"]};
		return !/[,\s]/.test(host) && fts1BinkpRoutes(e).length === 1;
	}
	function portNumber(value) {
		return /^\d+$/.test(value) && value > 0 && value <= 65535;
	}
	function listenerPort(section, script) {
		if (!services.has(section) || !services.get(section, "Enabled", true) ||
		    services.get(section, "Command", "").toLowerCase() !== script ||
		    /\bTLS\b/i.test(services.get(section, "Options", ""))) return;
		var port = services.get(section, "Port", "");
		if (portNumber(port)) return port;
	}
	function listener(port, flag, standard) {
		if (!port) return;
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
		// install-binkit.js preserves older installations named [BinkIT].
		listener(listenerPort("BINKP", "binkit.js") || listenerPort("BinkIT", "binkit.js"), "IBN", 24554);
		if (fts.get("Mailer", "AllowUnknown", false))
			listener(listenerPort("FTS1-Mailer", "fts1mailer.js"), "IFC", 60179);
		if (protocols.length) {
			var host = system.inet_addr;
			if (customize) host = input("Public mailer hostname or IP (bracket IPv6)", host, validHost);
			if (validHost(host)) flags.push("INA:" + host);
			else lines.push("Supply the public INA address before submitting these flags.");
			flags = flags.concat(protocols);
		}
		var address = echo.get("BinkP", "IMIAddress", "");
		var section = "BinkIT-IMI";
		if (fts1Mailbox(address) &&
		    mail.get(section, "Command", "") === "binkit-imi.js %r" &&
		    mail.get(section, "To", "").toLowerCase() === address.toLowerCase() &&
		    !mail.get(section, "Disabled", false) && !mail.get(section, "PassThru", true) &&
		    !mail.get(section, "Native", false) && !mail.get(section, "Eval", "") &&
		    system.trashcan("name", address.split("@")[0])) {
			var status = listStatus(echo.get("domain:" + network, "NodeList", ""),
				echo.get(null, "NodeListMaxDays", 14));
			if (!status.usable)
				lines.push("Install an up-to-date " + network + " nodelist before advertising IMI.");
			else if (!customize || ask("Publish the incoming IMI address " + address))
				flags.push("IMI:" + address);
		}
		if (customize && ask("Publish a tested incoming FTN modem line")) {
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

function numberInRange(min, max)
{
	return function(s) { return /^\d+$/.test(s) && Number(s) >= min && Number(s) <= max; };
}

function configurePolicy(echo, tick, fidonet)
{
	function enable(file, section, key, label) {
		if (!file.get(section, key, false) && ask(label)) file.set(section, key, true);
	}
	print("These settings affect the entire system. Skip any you have not agreed with your links.");
	if (fidonet && echo.get(null, "MailOnlyUTC", ""))
		enable(echo, null, "VerifyMailOnly", "Check inbound Type-2 packets for netmail during MailOnlyUTC");
	else if (fidonet) print("Set MailOnlyUTC first for inbound netmail-only verification.");
	while (fidonet && ask("Override a remote zone's default mail hours")) {
		var zone = input("Remote zone number", "", numberInRange(1, 32767));
		var key = "Zone" + Number(zone) + "MailUTC";
		var periods = input("Coordinator's UTC periods (HH:MM-HH:MM, comma separated)",
			echo.get(null, key, ""), function(value) {
				try { SBBSEchoCfg.in_period(value, new Date(), key); }
				catch (e) { return false; }
				return true;
			});
		echo.set(null, key, periods);
	}
	enable(echo, "BinkP", "PLZ", "Offer FTS-1029 BinkP compression");
	enable(echo, "BinkP", "CRC", "Offer FTS-1030 BinkP file CRCs");
	enable(echo, null, "TraceTransitPing", "Report forwarded transit PINGs (TRACE) on agreed routes");
	enable(tick, null, "StrictFTS5006", "Require complete FTS-5006 fields on every incoming TIC");
}

// Use the shipped policy only for a new [Modem] section. Existing
// installations may have deliberately cleared or omitted either list.
function modemDenyDefaults(fts)
{
	if (fts.has("Modem")) return {};
	var template = new File(system.ctrl_dir + "fts1.ini.example");
	if (!template.exists) {
		print("Missing " + template.name + ". No default dialing restrictions are available.");
		return {};
	}
	if (!template.open("r")) throw new Error("Cannot read " + template.name);
	try {
		var defaults = {};
		["DenyCountryCodes", "DenyNumberPrefixes"].forEach(function(key) {
			defaults[key] = template.iniGetValue("Modem", key, "");
			if (!defaults[key]) throw new Error("Missing " + key + " in " + template.name);
		});
		return defaults;
	} finally { template.close(); }
}

function configureTolls(fts, echo, notes)
{
	require("fts1/config.js", "fts1ConfigNumber");
	require("fts1/tolls.js", "FTS1Tolls");
	print("Limits are shared across outbound modems. This step does not grant permission to dial.");
	var days = input("Nodelist age warning in days", echo.get(null, "NodeListMaxDays", "14"),
		numberInRange(1, 3650));
	echo.set(null, "NodeListMaxDays", Number(days));
	if (!echo.get(null, "InhibitStaleModem", false) && ask("Block dialing on stale or undated lists"))
		echo.set(null, "InhibitStaleModem", true);
	if (ask("Edit international dialing restrictions")) {
		print("Separate country codes with commas. Deny wins. A dash clears the list.");
		var defaults = modemDenyDefaults(fts);
		["AllowCountryCodes", "DenyCountryCodes", "DenyNumberPrefixes"].forEach(function(key) {
			var value = input(key, fts.get("Modem", key, "") || defaults[key] || "-", function(s) {
				if (s === "-") return true;
				try { fts1CountryList(s, key, key === "DenyNumberPrefixes"); }
				catch (e) { return false; }
				return true;
			});
			fts.set("Modem", key, value === "-" ? "" : value);
		});
	}
	if (!ask("Set a daily spending limit and maximum call duration")) return;
	print("Estimated costs use your provider's currency. Each call reserves its maximum cost.");
	var provider = input("Rate provider (fixed or voipms)", fts.get("Modem", "RateProvider", "fixed"),
		function(s) { return /^(fixed|voipms)$/i.test(s); }).toLowerCase();
	function amount(label, key) {
		var value = input(label, fts.get("Modem", key, ""), function(s) {
			try { return fts1Money(s, key) > 0; }
			catch (e) { return false; }
		});
		fts.set("Modem", key, value);
	}
	if (provider === "fixed") {
		amount("Conservative rate per minute for all allowed numbers", "FixedRatePerMinute");
		fts.set("Modem", "BillingIncrement", Number(input("Billing increment in seconds",
			fts.get("Modem", "BillingIncrement", "60"), numberInRange(1, 3600))));
	} else {
		print("Use the route matching your VoIP.ms trunk. No API request is made during setup.");
		fts.set("VoIPms", "Username", input("API username", fts.get("VoIPms", "Username", "")));
		fts.set("VoIPms", "Route", input("Route ID", fts.get("VoIPms", "Route", ""), numberInRange(0, 999999999)));
		if (!fts.get("VoIPms", "Password", "")) {
			print("Calls will be blocked until a dedicated API password is configured.");
			notes.push("Protect ctrl/fts1.ini and set Password under [VoIPms] before dialing.");
		}
		amount("Maximum permitted rate per minute", "MaxRatePerMinute");
	}
	fts.set("Modem", "RateProvider", provider);
	fts.set("Modem", "MaxCallSeconds", Number(input("Maximum seconds per call including setup",
		fts.get("Modem", "MaxCallSeconds", "600"), numberInRange(1, 86400))));
	amount("Maximum cost per local day", "MaxDailyCost");
	notes.push("Check carrier billing and review data/fts1-tolls.json after a test call.");
}

function allowUnknown(fts, echo)
{
	if (fts.get("Mailer", "AllowUnknown", false)) return true;
	if (!ask("Allow unknown callers to deliver to nonsecure inbound")) return false;
	var inbound = fts.get("Mailer", "Inbound", "") || echo.get(null, "Inbound", "../fido/nonsecure");
	var secure = fts.get("Mailer", "SecureInbound", "") || echo.get(null, "SecureInbound", "../fido/inbound");
	if (!inbound || !secure || backslash(fullpath(inbound)).toLowerCase() === backslash(fullpath(secure)).toLowerCase())
		throw new Error("Separate secure and nonsecure inbound directories first");
	fts.set("Mailer", "AllowUnknown", true);
	fts.set("Mailer", "AllowUnknownFreq", false);
	return true;
}

function configureSexpots(fts, echo, files, notes, raw)
{
	print("Use the existing INI for this SEXPOTS line. Back up the file and check SBBSCTRL.");
	var path = input("Path to the active sexpots.ini", system.exec_dir + "sexpots.ini",
		function(s) { return /^sexpots(?:\..+)?\.ini$/i.test(file_getname(s)) && file_exists(s) && !file_isdir(s); });
	var pots = settings(path, true);
	files.push(pots);
	var changed = false;
	if (fts.get("Modem", "Transport", "serial").toLowerCase() === "sexpots" &&
	    fts.get("Modem", "Enabled", false)) {
		var status = fts.get("Modem", "StatusPort", 15200);
		var data = fts.get("Modem", "DataPort", 15201);
		if (ask("Enable local SEXPOTS callout on 127.0.0.1 ports " + status + " and " + data)) {
			if (!numberInRange(1, 65535)(status) || !numberInRange(1, 65535)(data) || status === data)
				throw new Error("Check SEXPOTS modem ports in fts1.ini");
			pots.set("Callout", "Interface", "127.0.0.1");
			pots.set("Callout", "StatusPort", status);
			pots.set("Callout", "DataPort", data);
			pots.set("Callout", "CtrlDirectory", system.ctrl_dir);
			pots.set("Callout", "Enabled", true);
			changed = true;
		}
	}
	print("Answer checks for FTN mail before BBS login on this line only.");
	print("During MailOnlyUTC it hangs up human callers. Other BBS listeners are unaffected.");
	if (ask("Enable the FTN answer script on this nodelisted modem line")) {
		if (pots.get("Answer", "Script", "fts1answer.js") !== "fts1answer.js")
			throw new Error("Review the custom [Answer] script in " + path);
		var exe = system.exec_dir + (system.platform === "Win32" ? "jsexec.exe" : "jsexec");
		var program = input("Full JSexec path without quotes", pots.get("Answer", "Program", exe),
			function(s) { return !/"/.test(s) && file_exists(s) && !file_isdir(s); });
		var seconds = Number(input("Seconds to detect mail before login", fts.get("Mailer", "AnswerTimeout", "8"),
			numberInRange(1, 120)));
		fts.set("Mailer", "AnswerTimeout", seconds);
		if (!raw) allowUnknown(fts, echo);
		pots.set("Answer", "Program", fullpath(program));
		pots.set("Answer", "Script", "fts1answer.js");
		pots.set("Answer", "Timeout", Math.max(seconds + 10, pots.get("Answer", "Timeout", 20)));
		pots.set("Answer", "Enabled", true);
		changed = true;
	}
	if (changed) notes.push("Restart SEXPOTS with " + path + " and SBBSCTRL=" + system.ctrl_dir);
}

// Show the same age estimate BinkIT uses without parsing the whole list.
// A sysop can prepare the feed before the first full list has arrived.
function listStatus(path, limit)
{
	if (!path) return {usable:false, text:"Nodelist not configured"};
	var prefix = "Nodelist " + path;
	var file = new File(path);
	if (!file.open("r")) return {usable:false, text:prefix + " (missing or unreadable)"};
	try {
		require("fido.js", "FIDO");
		require("fts1/routes.js", "fts1ListAge");
		var first = file.readln(2048);
		if (!first) return {usable:false, text:prefix + " (empty or unreadable)"};
		var header = FIDO.nodelist_header(first) || {};
		var age = fts1ListAge(header, file_date(path));
		if (!(limit > 0)) limit = 14;
		var status = age === null || age < 0 ? "unknown or future edition" :
			(age > limit ? "STALE, " : "") + age + " days old";
		return {usable:age !== null && age >= 0 && age <= limit,
			text:prefix + " (" + status + ", verify current edition)"};
	} finally { file.close(); }
}

function reviewLink(echo, link, path, network, address, reminders)
{
	if (!path || !file_exists(path)) return;
	require("fido.js", "FIDO");
	require("fts1/routes.js", "fts1MailParent");
	var list;
	try {
		list = FIDO.parse_nodelist(path, false, network, true);
	} catch (error) {
		print("Cannot check hub flags in " + path + ". " + error);
		return;
	}
	var entry = list.entries[address + "@" + network];
	if (!entry) return;
	function warn(message) {
		print(message);
		reminders.push(message);
	}
	if (entry.down) warn(address + " is Down. Do not send or route mail to it.");
	else if (entry.private || entry.hold) {
		var parent = fts1MailParent(list, entry);
		warn(address + " is " + entry.keyword + ". " + (parent ?
			"Check routing agreements with " + parent.keyword + " " + parent.addr + "." :
			"Check routing agreements before sending NetMail."));
	}
	if (entry.flags.MN !== true) return;
	print(address + " lists MN. Compressed mail will not be processed automatically.");
	var archive = echo.get(link, "Archive", "");
	if (archive && archive.toLowerCase() !== "none") {
		if (ask("Change Archive=" + archive + " to Archive=None for " + address))
			echo.set(link, "Archive", "None");
		else
			warn("Review Archive=" + archive + " with " + address + " (MN).");
	}
}

function configure(zone, address, local, sysop, network)
{
	network = network || "fidonet";
	if (!/^[a-z0-9_~-]{1,8}$/.test(network))
		throw new Error("Check the FTN domain name for zone " + zone);
	var fidonet = network === "fidonet" && zone >= 1 && zone <= 4;
	var label = fidonet ? "FidoNet" : network;
	var directory = "../fido/nodelist/" + (fidonet ? "" : network + "/");
	var echo = settings("sbbsecho.ini");
	var fts = settings("fts1.ini");
	var services = settings("services.ini");
	var tick = settings("tickit.ini");
	var events = settings("xtrn.ini");
	var files = [fts, echo, tick, events, services];
	var dirs = [], reminders = [];
	var domain = "domain:" + network;
	var link = "node:" + address;
	var peer = link + "@" + network;
	if (echo.has(peer)) link = peer;
	if (!fts.has(peer) && fts.has("node:" + address)) peer = "node:" + address;
	var service = "FTS1-Mailer";
	var hours = echo.get(null, "MailOnlyUTC", "");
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
		echo.sections().forEach(function(section) {
			if (!/^domain:/i.test(section) || section.toLowerCase() === domain) return;
			var zones = echo.get(section, "Zones", "").split(/\s*,\s*/);
			if (zones.indexOf(String(zone)) >= 0 || zones.indexOf(address.split(":")[0]) >= 0)
				throw new Error("Review zone assignment in [" + section + "] first");
		});
		print("Configuring " + link + " for " + label + ". Local zone " + zone + ".");
		if (!echo.get(null, "BinkleyStyleOutbound", true))
			throw new Error("Enable BinkleyStyleOutbound or install BinkIT first");

		print("Blank input keeps the displayed value. Declining a step preserves its settings.");
		print("Nodelist checks and all fallback methods require an up-to-date " + label + " nodelist.");
		print("This includes IFC, binary Telnet (ITN), IMI email and modem calls.");
		print("Ordinary configured BinkP links can operate without a nodelist.");
		if (ask("Configure the " + label + " nodelist")) {
			list = input("Uncompressed nodelist path", list || directory + "NODELIST",
				function(s) { return !file_isdir(s) && !/[*?]/.test(s); });
			echo.sections().forEach(function(section) {
				if (!/^domain:/i.test(section) || section.toLowerCase() === domain) return;
				var other = echo.get(section, "NodeList", "");
				if (other && fullpath(other) === fullpath(list))
					throw new Error("Choose a separate nodelist path from [" + section + "]");
			});
			var zones = echo.get(domain, "Zones", "").split(/\s*,\s*/);
			if (!zones[0]) zones = [];
			[String(zone), address.split(":")[0]].forEach(function(z) {
				if (zones.indexOf(z) < 0) zones.push(z);
			});
			echo.set(domain, "Zones", zones.join(","));
			if (fidonet && !echo.has(domain)) echo.set(domain, "DNSSuffix", "binkp.net");
			echo.set(domain, "NodeList", list);
			dirs.push(fullpath(list).slice(0, -file_getname(list).length));
			configureUpdates(tick, events, address, dirs, zone, network, directory);
		}
		print(listStatus(list, echo.get(null, "NodeListMaxDays", 14)).text);
		reviewLink(echo, link, list, network, address, reminders);
		if (list) print("Install the latest full list and keep it updated before using these routes.");

		if (fidonet || hours) print("MailOnlyUTC limits all BinkIT and FTS mail sessions on this system to netmail.");
		if (!fidonet) print("Use the network's published availability flags. FidoNet zone hours do not apply.");
		if (fidonet && ask("Configure local Zone Mail Hour and additional UTC mail periods")) {
			var suggested = ["", "09:00-10:00", "02:30-03:30", "17:00-18:00", "08:00-09:00"];
			hours = input("UTC periods (HH:MM-HH:MM, comma separated)", hours || suggested[zone],
				function(value) {
					try { SBBSEchoCfg.prototype.mail_only.call({mail_periods:value}); }
					catch (e) { return false; }
					return true;
				});
			echo.set(null, "MailOnlyUTC", hours);
		}

		if (list && !honor && !fallback && !enabled("IMIFallback") && ask("Honor nodelist calling restrictions for " + address)) {
			echo.set(link, "HonorNodeList", true);
			honor = true;
		}
		if (list)
			print("BinkP encryption settings apply only to BinkP. Choose each fallback separately.");
		if (list && !fallback && ask("Enable Internet FTS fallback and nodelist checks for " + address)) {
			fallback = true;
			echo.set(link, "FTS1Fallback", true);
		}

		var raw = ask("Configure the incoming raw TCP / ifcico service");
		if (raw || (list && fallback)) {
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
			unlisted = allowUnknown(fts, echo);
			if (!unlisted && !fts.has("Mailer"))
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
		if (list && fallback)
			configureModem(fts, echo, link, address);

		print("Optional steps (combine letters, or press Enter to skip)");
		if (list) {
			print("  R  Direct delivery defaults for nodelisted destinations");
			print("  E  Internet mail (IMI / EmailPKT), outbound and incoming");
		} else print("Configure a nodelist to enable outbound fallback and IMI email.");
		print("  P  " + (fidonet ? "Mail-hour verification, remote hours, " : "") + "PLZ, CRC, TRACE and TIC checks");
		print("  S  SEXPOTS callout and incoming FTN modem handling");
		if (list) print("  T  Stale-list dialing protection, country filters and daily cost limit");
		print("  N  Customize your proposed nodelist entry after saving");
		var steps = input("Steps", "none", function(s) {
			return /^none$/i.test(s) || (list ? /^[repstn]+$/i : /^[psn]+$/i).test(s);
		}).toUpperCase();
		if (steps === "NONE") steps = "";
		if (steps.indexOf("R") >= 0) configureRouting(echo);
		if (steps.indexOf("E") >= 0) configureImi(echo, link, files, reminders);

		if (steps.indexOf("P") >= 0) configurePolicy(echo, tick, fidonet);
		if (steps.indexOf("T") >= 0) configureTolls(fts, echo, reminders);
		if (steps.indexOf("S") >= 0) configureSexpots(fts, echo, files, reminders, raw);
		unlisted = fts.get("Mailer", "AllowUnknown", false);

		// Step T is optional. Apply the same defaults when it was skipped.
		if (fts.changed("Modem") && !fts.changed("Modem", "DenyCountryCodes")) {
			var defaults = modemDenyDefaults(fts);
			Object.keys(defaults).forEach(function(key) { fts.set("Modem", key, defaults[key]); });
		}
		files.forEach(function(file) { if (file.review) file.review(); });
		if (!ask("Save the selected advanced mailer settings")) return ["Advanced mailer settings unchanged."];
		dirs.forEach(function(dir) {
			if (!mkpath(dir)) throw new Error("Cannot create " + dir);
		});
		honor = enabled("HonorNodeList");
		fallback = enabled("FTS1Fallback");
		var imi = enabled("IMIFallback");
		var limit = echo.get(null, "NodeListMaxDays", 14);
		files.forEach(function(file) { file.save(); });
	} finally {
		files.forEach(function(file) { file.close(); });
	}

	var notes = ["", fidonet ? "FidoNet Policy 4.07 readiness checks" : label + " mailer readiness checks",
		listStatus(list, limit).text,
		"Calling checks, IFC, ITN, IMI and modem fallback require an up-to-date nodelist for each FTN.",
		"Confirm the update feed and review failed deliveries and routing agreements.",
		"Hub " + address + " nodelist checks " + (honor || fallback || imi ? "on" : "off")
			+ ", FTS fallback " + (fallback && list ? "on" : "off")
			+ ", IMI fallback " + (imi && list ? "on" : "off"),
		"System-wide mail-only UTC periods " + (hours || "not configured"),
		"Raw FTS service " + (listening ? "enabled on TCP " + port : "disabled")
			+ ", unknown delivery " + (unlisted ? "allowed" : "disabled"),
		"Verify classic netmail delivery from another system and the published IFC port.",
		"For inbound modem calls, verify [Answer] in sexpots.ini with JSexec and fts1answer.js.",
		"See docs/fts1mailer.md and docs/sexpots.txt."];
	if (fidonet) notes.push("Clear user calls on shared nodelisted FidoNet lines before the event.");
	if (listening && !unlisted)
		notes.push("Only configured peers can deliver. Review public netmail reception for a listed node.");
	if (fallback && !password)
		notes.push("Check hub authentication. Protected BinkP links may need a separate FTS password.");
	return notes.concat(reminders, listing(local, sysop, steps.indexOf("N") >= 0, network));
}

this;
