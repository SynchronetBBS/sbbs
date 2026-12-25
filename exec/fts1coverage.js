// Offline audit of a FidoNet nodelist. No DNS lookups, calls or node details.
// jsexec fts1coverage.js /path/to/NODELIST.### [ISO UTC timestamp]
"use strict";
load("fido.js");
load("ftn_request.js");
load("fts1/routes.js");

var now = argv[1] ? new Date(argv[1]) : new Date();
if (!argv[0] || isNaN(now.getTime()))
	throw new Error("Expected a nodelist filename and optional UTC timestamp");
var list = FIDO.parse_nodelist(argv[0], false, "fidonet", true);
var addresses = Object.keys(list.entries);
var result = {
	edition:list.date, asOf:now.toISOString(), addresses:addresses.length,
	private:0, down:0, hold:0, candidates:0, primary:{}, gaps:{},
	binkpNeedsDNS:0, binkpDNSOnly:0, listedCallerOnly:0,
	openInternet:0, openModem:0, outsideHours:0,
	fileRequests:{bark:0, barkUpdate:0, wazoo:0, wazooUpdate:0},
	flags:{MO:0, MN:0, PING:0, TRACE:0, ENC:0},
	mailParents:{private:{}, hold:{}}
};

function count(group, key)
{
	group[key] = (group[key] || 0) + 1;
}

addresses.forEach(function(addr) {
	var entry = list.entries[addr], flags = entry.flags;
	var requests = FTNRequest.capabilities(flags);
	Object.keys(requests).forEach(function(key) {
		if (requests[key]) result.fileRequests[key]++;
	});
	Object.keys(result.flags).forEach(function(key) {
		if (flags[key] === true) result.flags[key]++;
	});
	if (entry.down) { result.down++; return; }
	if (entry.private || entry.hold) {
		var status = entry.private ? "private" : "hold";
		var parent = fts1MailParent(list, entry);
		result[status]++;
		count(result.mailParents[status], parent ? parent.keyword : "unknown");
		return;
	}
	result.candidates++;
	var endpoints = fts1BinkpRoutes(entry);
	var binkp = endpoints.length > 0;
	var dns = binkp && endpoints.every(function(r) { return !r.host; });
	if (dns) result.binkpNeedsDNS++;
	var routes = fts1InternetRoutes(entry);
	// Count each address once. Prefer a listed endpoint to a DNS guess.
	var type = binkp && !dns ? "IBN" : routes.length ? routes[0].type :
		fts1ImiAddress(entry) ? "IMI" : fts1Phone(entry.phone) ? "modem" : null;
	if (!type) {
		if (dns) result.binkpDNSOnly++;
		count(result.gaps, dns ? "IBN via DNS" : flags.IMI ? "IMI" :
			flags.IEM ? "IEM" : flags.IVM ? "IVM" : flags.IFT ? "IFT" :
			flags.INA ? "INA only" : "unspecified");
		return;
	}
	count(result.primary, type);
	if (flags.LO) result.listedCallerOnly++;
	if (!fts1Available(entry, type !== "modem", now)) result.outsideHours++;
	else if (type === "modem") result.openModem++;
	else result.openInternet++;
});
writeln(JSON.stringify(result, null, 2));
