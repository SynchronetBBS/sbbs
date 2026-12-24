js.load_path_list.unshift(js.exec_dir + "../../load/");
if (typeof jsdoor_revision !== "undefined") {
	// JSDoor has no configured sbbsecho.ini. All test addresses include a domain.
	load("fido_syscfg.js");
	load("fidoaddr.js");
	var FIDO = {parse_addr:parse};
} else {
	load("fido.js");
}
load("fts1/routes.js");
load("fts1/stream.js");
load("fts1/telnet.js");

function check(test, description)
{
	if (!test) throw new Error(description);
}

function node(flags, zone, phone)
{
	var entry = {addr:(zone || 1) + ":999/2@fidonet", flags:{},
	    name:"Test", phone:phone || "-Unpublished-", flagList:flags.split(",")};
	entry.flagList.forEach(function(flag) {
		var colon = flag.indexOf(":");
		if (colon < 0) entry.flags[flag] = true;
		else entry.flags[flag.substr(0, colon)] = flag.substr(colon + 1);
	});
	return entry;
}

function openAt(entry, hour, minute, pstn)
{
	return fts1Available(entry, !pstn, new Date(Date.UTC(2026, 11, 24, hour, minute)));
}

var schedule = {mail_periods:"09:00-10:00, 23:30-00:15", mail_only:SBBSEchoCfg.prototype.mail_only};
function localHour(h, m) { return schedule.mail_only(new Date(Date.UTC(2026, 6, 1, h, m))); }
check(!localHour(8,59) && localHour(9,0) && !localHour(10,0), "local ZMH UTC boundaries");
check(!localHour(23,29) && localHour(23,30) && localHour(0,14) && !localHour(0,15), "midnight");
schedule.mail_periods = "24:00-01:00";
var invalid = false;
try { localHour(0,0); } catch (e) { invalid = true; }
check(invalid, "invalid UTC schedule");
var cm = node("CM,#02");
check(fts1MailPeriod(cm, new Date(Date.UTC(2026, 6, 1, 2, 30))) &&
    fts1MailPeriod(cm, new Date(Date.UTC(2026, 6, 1, 9, 59))) &&
    !fts1MailPeriod(cm, new Date(Date.UTC(2026, 6, 1, 10, 0))), "CM still observes dedicated periods");
var zones = {zone_periods:{1:"23:30-00:15"}};
function zoneHour(hour, minute) {
	return fts1Available(node("TAA"), true, new Date(Date.UTC(2026, 6, 1, hour, minute)), zones);
}
check(!zoneHour(9, 0) && zoneHour(23, 30) && zoneHour(0, 14) && !zoneHour(0, 15),
    "custom remote mail hour replaces the default");
var today = new Date(Date.UTC(2026, 0, 2));
check(fts1ListAge({daynum:365, year:2025}, 0, today) === 2 &&
    fts1ListAge({daynum:365}, today.getTime() / 1000, today) === 2 &&
    fts1ListAge({}, 0, today) === null, "nodelist freshness across New Year");
var window = node("TuB");
check(!openAt(window, 20, 29) && openAt(window, 20, 30), "Txy start");
check(openAt(window, 0, 59) && !openAt(window, 1, 0), "Txy midnight wrap");
check(openAt(node("UTAc"), 2, 29) && !openAt(node("UTAc"), 2, 30), "user T flag");
check(openAt(node("ICM"), 12, 0) && !openAt(node("ICM"), 12, 0, true), "ICM only on IP");
check(!openAt(node("TCP,TEL,TLS"), 12, 0), "non-time flags");
check(openAt(node("CM"), 12, 0, true), "CM includes PSTN");
check(openAt(node("#02!18#08"), 2, 30) && openAt(node("#02!18#08"), 17, 59) &&
    openAt(node("#02!18#08"), 8, 1), "extra mail periods");
check(openAt(node("!20"), 20, 59) && !openAt(node("!20"), 21, 0), "ordinary mail period");
[540, 150, 1020, 480].forEach(function(start, i) {
	var entry = node("", i + 1);
	function available(min) { return openAt(entry, Math.floor(min / 60), min % 60, true); }
	check(!available(start - 1) && available(start) && available(start + 59) &&
	    !available(start + 60), "zone mail hour " + (i + 1));
});
var other = node("");
other.addr = "1:999/2@other";
check(!openAt(other, 9, 0), "no implied mail hour outside FidoNet");
["down", "hold", "private"].forEach(function(key) {
	var entry = node("CM");
	entry[key] = true;
	check(!openAt(entry, 9, 5), "excluded " + key);
});

var multi = node("INA:one.example.org,INA:two.example.org,IBN,IBN:[2001:db8::1]:123,IBN:one.example.org");
var endpoints = fts1BinkpRoutes(multi);
check(endpoints.length === 3 && endpoints[0].host === "one.example.org" &&
    endpoints[1].host === "two.example.org" && endpoints[2].host === "2001:db8::1" &&
    endpoints[2].port === 123, "all distinct BinkP addresses in list order");
check(fts1BinkpRoutes(multi, "override.example.org", 1234).length === 1 &&
    fts1BinkpRoutes(multi, "override.example.org", 1234)[0].port === 1234, "configured host and port");
check(fts1BinkpRoutes(node("INA:one.example.org,INA:two.example.org"), undefined, 1234).length === 2,
    "configured BinkP port with default hosts");
check(fts1BinkpRoutes(node("IBN:1234"))[0].host === undefined, "BinkP DNS lookup");
check(!fts1BinkpRoutes(node("IBN:0,IBN:example.org:65536")).length, "invalid BinkP ports");
var ipv6 = node("INO4,INA:192.0.2.1,INA:[2001:db8::1],IBN,IFC,ITN");
check(fts1BinkpRoutes(ipv6).length === 1 && fts1BinkpRoutes(ipv6)[0].host === "2001:db8::1" &&
    fts1InternetRoutes(ipv6).length === 2, "INO4 applies to all Internet calls");

var routes = fts1InternetRoutes(node("INA:example.org,IBN:123,ITN,IFC,INA:mail.example.org,IFC:444,ITN:host.example.org:333"));
check(routes.length === 4 && routes[0].port === 60179 && routes[0].host === "example.org" &&
    routes[1].port === 444 && routes[1].host === "mail.example.org" &&
    routes[2].port === 23 && routes[3].host === "host.example.org" && routes[3].port === 333,
    "explicit and default endpoints, raw preferred");
routes = fts1InternetRoutes(node("IBN,IFC:555,INA:one.example.org,INA:two.example.org"));
check(routes.length === 2 && routes[0].host === "one.example.org" &&
    routes[1].host === "two.example.org" && routes[1].port === 555, "multiple addresses after protocol");
check(fts1InternetRoutes(node("IP,TCP,IVM,IBN:example.org,IFC,ITN")).length === 0, "no guessed endpoint");
check(fts1InternetRoutes(node("INA:mail.example.org,ITN:0,IFC:65536,IFC:host.example.org:bad")).length === 0,
    "invalid ports");
check(fts1InternetRoutes(node("IFC", 1, "000-192-0-2-42"))[0].host === "192.0.2.42", "encoded IPv4");
check(fts1InternetRoutes(node("ITN:[2001:db8::1]:2323"))[0].host === "2001:db8::1", "IPv6 literal");
check(fts1Phone("1-555-010-0000") === "15550100000", "dial digits");
["000-192-0-2-42", "1-23", "-Unpublished-", "1-555-010-0000;ATH", "12345678\rATD9"].forEach(function(num) {
	check(!fts1Phone(num), "undialable number");
});

var legacyHost = node("ITN,IVM,IEM:sysop@example.org");
legacyHost.name = "mail.example.org";
check(fts1InternetRoutes(legacyHost)[0].host === legacyHost.name, "IEM email does not hide dotted name");
legacyHost.name = "Test";
check(fts1InternetRoutes(legacyHost).length === 0, "email is not a Telnet host");

var raw = {input:"\xff\xfb\x00\xff\xfd\x00\xff\xfb\x01\xff\xfa\x22\xff\xff\xff\xf0\xff\xff", output:"",
	recv:function() { var c = this.input[0]; this.input = this.input.slice(1); return c; },
	send:function(data) { this.output += data[0]; return 1; }};
var telnet = new FTS1Telnet(raw, 5);
check(telnet.recv(1, 5) === "\xff", "fragmented Telnet commands and subnegotiation");
telnet.send("a\xffb");
check(raw.output.slice(-7) === "\xff\xfe\x01a\xff\xffb", "decline echo and escape IAC on partial writes");
print("FTS1 nodelist and Telnet tests passed");
