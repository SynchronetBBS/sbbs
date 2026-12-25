/* FidoNet nodelist operating conditions, mail periods and transport flags. */
// FTS-5000 section 5.3. Identify a parent for review only. The list
// cannot tell us whether the sysop has a routing agreement with it.
function fts1MailParent(list, entry)
{
	if (entry.down || !(entry.private || entry.hold)) return null;
	var hub = list.entries[entry.hub];
	if (hub && hub.keyword === "Hub" && hub.addr !== entry.addr) return hub;
	var host = list.entries[entry.addr.replace(/\/\d+/, "/0")];
	if (!host || host.addr === entry.addr) return null;
	if (host.keyword === "Host" || (entry.hold &&
	    (host.keyword === "Region" || host.keyword === "Zone"))) return host;
	return null;
}

// Dedicated periods apply even to continuously available systems.
function fts1MailPeriod(entry, now, cfg)
{
	now = now || new Date();
	var minute = now.getUTCHours() * 60 + now.getUTCMinutes();
	function mailHour(hour) {
		// The #02 and #18 designators have special start times.
		var start = hour === 2 ? 150 : hour === 18 ? 1020 : hour * 60;
		return minute >= start && minute < start + 60;
	}
	var addr = FIDO.parse_addr(entry.addr);
	if (addr.domain === "fidonet") {
		var periods = cfg && cfg.zone_periods && cfg.zone_periods[addr.zone];
		if (periods ? SBBSEchoCfg.in_period(periods, now, "Zone" + addr.zone + "MailUTC") :
		    mailHour({1:9, 2:2, 3:18, 4:8}[addr.zone])) return true;
	}
	return Object.keys(entry.flags).some(function(flag) {
		if (!/^([#!]([01]\d|2[0-3]))+$/.test(flag)) return false;
		for (var i = 1; i < flag.length; i += 3)
			if (mailHour(Number(flag.substr(i, 2)))) return true;
		return false;
	});
}

function fts1Available(entry, internet, now, cfg)
{
	if (!entry || entry.down || entry.hold || entry.private) return false;
	var flags = entry.flags;
	if (flags.CM || (internet && flags.ICM)) return true;
	now = now || new Date();
	if (fts1MailPeriod(entry, now, cfg)) return true;
	var minute = now.getUTCHours() * 60 + now.getUTCMinutes();
	function halfHour(c) {
		return (c.toUpperCase().charCodeAt(0) - 65) * 60 +
		    (c === c.toLowerCase() ? 30 : 0);
	}
	return Object.keys(flags).some(function(flag) {
		var m = /^U?T([A-Xa-x])([A-Xa-x])$/.exec(flag);
		if (!m || /^U?(TCP|TEL|TLS)$/.test(flag)) return false;
		var start = halfHour(m[1]), end = halfHour(m[2]);
		return start > end ? minute >= start || minute < end :
		    minute >= start && minute < end;
	});
}

function fts1Phone(number)
{
	// Never pass nodelist punctuation, modem commands or encoded IPs to ATD.
	if (!/^[1-9]\d*(-\d+)*$/.test(number)) return null;
	var digits = number.replace(/-/g, "");
	return digits.length >= 7 && digits.length <= 15 ? digits : null;
}

function fts1InternetRoutes(entry, binkp)
{
	var routes = [], seen = {};
	var encoded = /^000-(\d+)-(\d+)-(\d+)-(\d+)$/.exec(entry.phone);
	// Some lists use IEM for an email address. It must not mask a
	// usable hostname in the system name field.
	var legacy = validHost(entry.flags.IEM) ? entry.flags.IEM : entry.name;
	if (encoded) legacy = encoded.slice(1).map(Number).join(".");
	// Some lists put one or more INA flags after the protocol flags.
	// Consecutive INA values supply alternative addresses for that group.
	function addresses(index) {
		var names = [];
		while (index < entry.flagList.length && /^INA:/.test(entry.flagList[index]))
			names.push(entry.flagList[index++].slice(4));
		return names;
	}
	var first = 0;
	while (first < entry.flagList.length && !/^INA:/.test(entry.flagList[first])) first++;
	var hosts = first === entry.flagList.length ? [legacy] : addresses(first);
	function validHost(name) {
		if (typeof name !== "string" || name.length > 253) return false;
		if (/^[0-9.]+$/.test(name))
			return name.split(".").length === 4 && name.split(".").every(function(part) {
				return /^(0|[1-9]\d{0,2})$/.test(part) && Number(part) < 256;
			});
		return /^([a-z0-9][a-z0-9-]*\.)+[a-z0-9][a-z0-9-]*\.?$/i.test(name)
		    || /^\[[a-f0-9:]*:[a-f0-9:]+\]$/i.test(name);
	}
	// A protocol flag can supply just a port, or its own host[:port].
	entry.flagList.forEach(function(flag, index) {
		var match = /^([^:]+)(?::(.+))?$/.exec(flag);
		if (!match) return;
		var type = match[1], value = match[2];
		if (type === "INA") {
			if (!index || !/^INA:/.test(entry.flagList[index - 1])) hosts = addresses(index);
			return;
		}
		if (type === "TEL" || type === "TELNET") type = "ITN";
		if (type === "BND") type = "IBN";
		if (binkp ? type !== "IBN" : type !== "IFC" && type !== "ITN") return;
		var names = hosts, port = binkp ? 24554 : type === "IFC" ? 60179 : 23;
		if (value) {
			if (/^\d+$/.test(value)) port = Number(value);
			else {
				var parts = /^(\[[^\]]+\]|[^:]+)(?::(\d+))?$/.exec(value);
				if (!parts) return;
				names = [parts[1]];
				if (parts[2]) port = Number(parts[2]);
			}
		}
		if (port < 1 || port > 65535) return;
		// A bare IBN with no listed host uses the FTN DNS suffix.
		if (binkp && names === hosts && first === entry.flagList.length && !validHost(legacy))
			names = [undefined];
		names.forEach(function(name) {
			if (name !== undefined) {
				if (!validHost(name)) return;
				if (entry.flags.INO4 && /^[0-9.]+$/.test(name)) return;
				name = name.replace(/^\[|\]$/g, "");
			}
			var key = type + ":" + String(name).toLowerCase() + ":" + port;
			if (seen[key]) return;
			seen[key] = true;
			routes.push({type:type, host:name, port:port});
		});
	});
	if (binkp) return routes;
	return routes.filter(function(r) { return r.type === "IFC"; })
	    .concat(routes.filter(function(r) { return r.type === "ITN"; }));
}

// Explicit settings override only the corresponding part of an endpoint.
// Never silently substitute an advertised host for a configured host.
function fts1BinkpRoutes(entry, host, port)
{
	if (!entry.flags.IBN && port && !host) {
		// A configured port still permits all listed default addresses.
		entry = Object.create(entry);
		entry.flagList = ["IBN"].concat(entry.flagList);
	}
	var routes = fts1InternetRoutes(entry, true);
	if (host)
		return [{host:host.replace(/^\[|\]$/g, ""), port:port || (routes.length ? routes[0].port : 24554)}];
	if (!port) return routes;
	var seen = {};
	return routes.filter(function(route) {
		route.port = port;
		var key = String(route.host).toLowerCase();
		if (seen[key]) return false;
		seen[key] = true;
		return true;
	});
}

// Count UTC calendar days since publication. For lists without an issue
// year, use the last modification date as an upper bound on freshness.
function fts1ListAge(list, modified, now)
{
	now = now || new Date();
	var today = Date.UTC(now.getUTCFullYear(), now.getUTCMonth(), now.getUTCDate());
	var day = 86400000;
	if (list.daynum && list.year)
		return (today - Date.UTC(list.year, 0, list.daynum)) / day;
	if (!(modified > 0)) return null;
	var published = Math.floor(modified / 86400) * day;
	if (list.daynum) {
		var year = new Date(published).getUTCFullYear();
		var issue = Date.UTC(year, 0, list.daynum);
		if (issue > published + 7 * day) issue = Date.UTC(year - 1, 0, list.daynum);
		published = Math.min(published, issue);
	}
	return (today - published) / day;
}

function fts1StaleList(domain, cfg)
{
	var domains = FIDO.FTNDomains;
	var list = domains.routingList[domain];
	var file = domains.nodeListFN[domain];
	var age = fts1ListAge(list, file_date(file));
	var limit = cfg.list_age_days > 0 ? cfg.list_age_days : 14;
	if (age !== null && age >= 0 && age <= limit) return false;
	if (!list.warned) {
		log(LOG_WARNING, "Check nodelist " + file + " (" +
		    (age === null || age < 0 ? "unknown or future edition" : age + " days old") +
		    ", limit " + limit + " days)" + (cfg.inhibit_stale ? ", modem dialing disabled" : ""));
		list.warned = true;
	}
	return true;
}

// FTS-5001.006. IEM supplies a default address, never a protocol.
// Accept ordinary Internet mailboxes only, without routing or display syntax.
function fts1Mailbox(value)
{
	return typeof value === "string" && value.length <= 127 &&
	    /^[a-z0-9_+-]+(?:\.[a-z0-9_+-]+)*@[a-z0-9](?:[a-z0-9-]*[a-z0-9])?(?:\.[a-z0-9](?:[a-z0-9-]*[a-z0-9])?)+$/i.test(value);
}

function fts1ImiAddress(entry)
{
	if (!entry || entry.private || entry.hold || entry.down || !entry.flags.IMI) return null;
	var address = entry.flags.IMI === true ? entry.flags.IEM : entry.flags.IMI;
	return fts1Mailbox(address) ? address : null;
}
