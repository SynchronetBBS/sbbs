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
		get:function(section, key, fallback) {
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

function configure(zone, address)
{
	var echo = settings("sbbsecho.ini");
	var fts = settings("fts1.ini");
	var services = settings("services.ini");
	var tick = settings("tickit.ini");
	var events = settings("xtrn.ini");
	var files = [fts, echo, tick, events, services];
	var dirs = [];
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
	var fallback = echo.get(link, "FTS1Fallback", echo.get("BinkP", "FTS1Fallback", false));
	var honor = echo.get(link, "HonorNodeList", echo.get("BinkP", "HonorNodeList", false));

	try {
		if (!echo.has(link)) throw new Error("Save the hub link before configuring the mailer");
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

		if (list && !honor && !fallback && ask("Honor nodelist calling restrictions for " + address)) {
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

		if (!ask("Save the selected advanced mailer settings")) return ["Advanced mailer settings unchanged."];
		dirs.forEach(function(dir) {
			if (!mkpath(dir)) throw new Error("Cannot create " + dir);
		});
		files.forEach(function(file) { file.save(); });
	} finally {
		files.forEach(function(file) { file.close(); });
	}

	var notes = ["", "FidoNet Policy 4.07 readiness checks",
		"Nodelist " + (list ? list + (file_exists(list) ? " (verify current edition)" : " (missing)") : "not configured"),
		"Confirm the update feed and review failed deliveries and routing agreements.",
		"Hub " + address + " nodelist checks " + (honor || fallback ? "on" : "off")
			+ ", FTS fallback " + (fallback && !encrypted ? "on" : "off"),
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
	return notes;
}

this;
