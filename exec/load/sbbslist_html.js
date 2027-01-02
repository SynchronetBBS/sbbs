// Generates the HTML version of the Synchronet BBS List ("sbbslist.js html")
// @format.tab-size 4, @format.use-tabs true

// The browser-side script (filters, viewer, drawing of the login screens) is
// sbbslist_page.js, which is copied into the page along with lz-string.js, so
// that the page is a single file with no external dependencies.

var REVISION = "2.00";

var start = time();

var lib = argv[0];
var list = argv[1];
var query_string = argv[2];

if(lib == null || typeof lib != "object")
	lib = load(new Object, "sbbslist_lib.js");

if(list == undefined)
	list = lib.read_list();

if(this.query_string && query_string.length) {
	lib.sort_property = query_string;
	list.sort(lib.verify_compare);
}

load("portdefs.js");

// Entries can originate from other systems (imported from a message base), so
// only these URI schemes are ever made into links
var link_scheme = {
	telnet: "telnet",
	ssh:	"ssh",
	rlogin:	"rlogin",
	ftp:	"ftp",
	gopher:	"gopher",
	gemini:	"gemini",
	http:	"http",
	https:	"https",
	irc:	"irc",
	nntp:	"news",
	modem:	"tel"
};

function keys(obj)
{
	var out = [];
	for(var key in obj)
		out.push(key);
	return out;
}

function encode_text(str)
{
	if(str === undefined || str === null)
		return "";
	// html_encode() does not encode apostrophes
	return html_encode(String(str)
		, /* ex-ascii: */	true
		, /* white-space: */	false
		, /* ansi: */		false
		, /* ctrl-a: */		false).replace(/'/g, "&#39;");
}

function encode_entities(str)
{
	return String(str).replace(/[\s\S]/g, function(s) {
		return "&#" + s.charCodeAt(0) + ";";
	});
}

function link(uri, text)
{
	return format('<a href="%s">', encode_text(encodeURI(uri))) + text + '</a>';
}

function local_date(date)
{
	date = new Date(date);
	if(isNaN(date.getTime()))
		return "";
	return format("%u-%02u-%02u", date.getFullYear(), date.getMonth() + 1, date.getDate());
}

function web_uri(bbs)
{
	var uri = truncsp(bbs.web_site || "");
	if(!uri.length)
		return "";
	if(uri.indexOf("://") < 0)
		uri = "http://" + uri;
	return /^https?:\/\/[^\s]+$/i.test(uri) ? uri : "";
}

function service_protocol(service)
{
	var protocol = String(service.protocol || "").toLowerCase().replace(/[:\/]+$/, "");
	return protocol == "dialup modem" ? "modem" : protocol;
}

function service_uri(service)
{
	var protocol = service_protocol(service);
	var address = truncsp(String(service.address || ""));

	if(!address.length || /\s/.test(address))
		return "";
	if(address.indexOf("://") > 0)
		return /^(https?|ftp|telnet|ssh|rlogin|gopher|gemini|irc):\/\//i.test(address) ? address : "";
	if(!link_scheme.hasOwnProperty(protocol))
		return "";
	if(protocol == "modem")
		return "tel:" + address;
	if(address.indexOf(":") >= 0)	// Port number already included?
		return /^[^:]+:\d+$/.test(address) ? link_scheme[protocol] + "://" + address : "";
	var port = parseInt(service.port, 10);
	return link_scheme[protocol] + "://" + address
		+ (port && port != standard_service_port[protocol] ? ":" + port : "");
}

function service_link(service)
{
	var uri = service_uri(service);
	var text = encode_text(service.address);
	return uri ? link(uri, text) : text;
}

function unique_services(bbs)
{
	var seen = {};
	return bbs.service.filter(function(service) {
		var key = JSON.stringify(service).toLowerCase();
		if(!service.address || seen.hasOwnProperty(key))
			return false;
		return seen[key] = true;
	});
}

// So that "DOVE-Net", "DoveNet" and "Dove_net" are all the same network
function network_key(name)
{
	return String(name).toUpperCase().replace(/[^A-Z0-9]/g, "");
}

function last_success(bbs)
{
	return (bbs.entry && bbs.entry.autoverify && bbs.entry.autoverify.last_success) || null;
}

function is_verified(bbs)
{
	return Boolean(last_success(bbs) && bbs.entry.autoverify.success);
}

function is_synchronet(bbs)
{
	if(bbs.software && bbs.software.substr(0, 10).toLowerCase() == "synchronet")
		return true;
	return is_verified(bbs) && String(last_success(bbs).result).indexOf("Synchronet BBS") == 0;
}

// Parse "Synchronet BBS for <os>  Version <version>"
function parse_result(bbs)
{
	var last = last_success(bbs);
	var match = last && /^Synchronet BBS for (\S+)\s+Version (\S+)/.exec(last.result);
	return match ? { os: match[1], version: match[2] } : null;
}

function status_text(bbs)
{
	var last = last_success(bbs);
	if(is_verified(bbs))
		return "Verified " + local_date(last.on);
	if(last)
		return "Not verified since " + local_date(last.on);
	if(bbs.entry.autoverify)
		return "Never verified";
	return "Not checked automatically";
}

function verification_detail(bbs)
{
	var verify = bbs.entry.autoverify;
	var out = [status_text(bbs)];

	if(is_verified(bbs))
		out.push(encode_text(verify.last_success.result));
	else if(verify && verify.last_failure)
		out.push("Last check " + local_date(verify.last_failure.on) + ": " + encode_text(verify.last_failure.result));
	if(!is_verified(bbs) && last_success(bbs))
		out.push("Last seen running " + encode_text(last_success(bbs).result));
	if(!is_verified(bbs) && bbs.entry.verified)
		out.push("Last verified " + local_date(bbs.entry.verified.on) + " by " + encode_text(bbs.entry.verified.by));
	if(is_verified(bbs) && verify.last_success.ip_address)
		out.push("IP address " + encode_text(verify.last_success.ip_address));
	var other = last_success(bbs) && last_success(bbs).other_services;
	if(is_verified(bbs) && other && other.tcp && other.tcp.length) {
		var address = verify.last_success.service.address;
		out.push("Also answers: " + other.tcp.map(function(name) {
			var uri = /^(ftp|gopher|nntp)$/.test(name) ? service_uri({ protocol: name, address: address }) : "";
			return uri ? link(uri, encode_text(name)) : encode_text(name);
		}).join(", "));
	}
	return out;
}

function thousands(num)
{
	return String(num).replace(/\B(?=(\d{3})+$)/g, ",");
}

function totals(bbs)
{
	var out = [];
	function add(val, singular, plural) {
		val = parseInt(val, 10);
		if(val > 0)
			out.push(thousands(val) + " " + (val == 1 ? singular : plural));
	}
	if(bbs.terminal)
		add(bbs.terminal.nodes, "node", "nodes");
	if(bbs.total) {
		add(bbs.total.doors, "door", "doors");
		add(bbs.total.subs, "message area", "message areas");
		add(bbs.total.msgs, "message", "messages");
		add(bbs.total.files, "file", "files");
	}
	return out;
}

function is_blank(bin)
{
	for(var i = 0; i < bin.length; i += 2) {
		if(!/[\x00 \xff]/.test(bin.charAt(i)) || (bin.charCodeAt(i + 1) & 0x70))
			return false;
	}
	return true;
}

// The captured login screen: 80 columns of character/attribute pairs,
// compressed, or an empty string if there's nothing to see
function screen_data(bbs)
{
	if(!bbs.preview || !bbs.preview.length)
		return "";
	var bin = lib.decode_preview(bbs.preview) || "";
	if(is_blank(bin))
		return "";
	var data;
	if(bbs.preview[0] == "!LZ")
		data = bbs.preview.slice(1).join("");
	else
		data = lib.compress_preview(bin).slice(1).join("");
	return /^[A-Za-z0-9+\/=]+$/.test(data) ? data : "";
}

function detail_list(title, items)
{
	if(!items.length)
		return;
	writeln('<div><h4>' + title + '</h4><ul><li>' + items.join('</li><li>') + '</li></ul></div>');
}

function bbs_entry(bbs)
{
	var services = unique_services(bbs);
	var name = encode_text(bbs.name);
	var anchor = encode_text(encodeURI(bbs.name.toLowerCase()));
	var description = bbs.description.join(" ").replace(/\s+/g, " ").replace(/^ | $/g, "");
	var since = bbs.first_online ? bbs.first_online.substring(0, 4) : "";
	var info = parse_result(bbs);
	var data = screen_data(bbs);
	var web = web_uri(bbs);
	var nets = {};

	bbs.network.forEach(function(net) {
		if(net.name && network_key(net.name))
			nets[network_key(net.name)] = true;
	});
	var search = [bbs.name, bbs.location, description, since, info ? "v" + info.version + " " + info.os : ""]
		.concat(bbs.sysop.map(function(sysop) { return sysop.name; }))
		.concat(bbs.network.map(function(net) { return net.name + " " + (net.address || ""); }))
		.concat(services.map(function(service) { return service.address + " " + service_protocol(service); }));

	writeln(format('<article id="%s" data-s="%s" data-net="|%s|" data-svc="|%s|" data-os="%s" data-ok="%u" data-since="%s" data-listed="%s">'
		, anchor
		, encode_text(search.join(" ").toLowerCase())
		, keys(nets).join("|")
		, encode_text(services.map(service_protocol).join("|"))
		, info ? encode_text(info.os) : ""
		, is_verified(bbs) ? 1 : 0
		, encode_text(since)
		, encode_text(bbs.entry.created && bbs.entry.created.on ? String(bbs.entry.created.on).substr(0, 10) : "")));

	if(data)
		writeln('<button type="button" class="screen" data-screen="' + data + '" aria-label="View the login screen of ' + name + '"></button>');
	else
		writeln('<div class="screen none">No login screen captured</div>');

	writeln('<div class="about">');
	writeln('<h3><a href="#' + anchor + '">' + name + '</a></h3>');
	var where = [];
	if(bbs.location)
		where.push(encode_text(bbs.location));
	if(since)
		where.push("since " + encode_text(since));
	writeln('<p class="where">' + where.join(", ") + '</p>');
	if(description)
		writeln('<p class="desc">' + encode_text(description) + '</p>');
	var primary = services.filter(function(service) {
		return /^(telnet|ssh|rlogin)$/.test(service_protocol(service)) && service_uri(service);
	})[0];
	if(primary)
		writeln('<p class="connect">' + link(service_uri(primary)
			, '<b>' + encode_text(service_protocol(primary)) + '</b> ' + encode_text(primary.address)
			+ (service_uri(primary).match(/:\d+$/) && String(primary.address).indexOf(":") < 0 ? ":" + parseInt(primary.port, 10) : "")) + '</p>');
	// A system that was never verified can only have a screen that came with its
	// imported entry, captured by the system itself ("sbbslist.js update -preview")
	if(data && bbs.imported && !last_success(bbs))
		writeln('<p class="source">Login screen provided by the sysop</p>');
	writeln('<p class="status' + (is_verified(bbs) ? ' ok' : '') + '">' + status_text(bbs) + '</p>');
	writeln('</div>');

	writeln('<div class="more">');
	detail_list("Connect", services.map(function(service) {
		var port = parseInt(service.port, 10);
		var protocol = service_protocol(service);
		return service_link(service) + ' <small>' + encode_text(protocol)
			+ (port && protocol != "modem" && port != standard_service_port[protocol] ? " port " + port : "")
			+ (service.description ? ", " + encode_text(service.description) : "") + '</small>';
	}).concat(web ? [link(web, encode_text(bbs.web_site)) + " <small>web site</small>"] : []));
	detail_list(bbs.sysop.length > 1 ? "Sysops" : "Sysop", bbs.sysop.filter(function(sysop) {
		return sysop.name;
	}).map(function(sysop) {
		if(sysop.email && sysop.email.length)
			return '<a href="' + encode_entities("mailto:" + sysop.email) + '">' + encode_text(sysop.name) + '</a>';
		return encode_text(sysop.name);
	}));
	detail_list("Networks", bbs.network.filter(function(net) {
		return net.name;
	}).map(function(net) {
		return encode_text(net.name) + (net.address ? ' <small>' + encode_text(net.address) + '</small>' : '');
	}));
	detail_list("On board", totals(bbs));
	detail_list("Last check", verification_detail(bbs));
	writeln('</div>');
	writeln('</article>');
}

// Returns an array of { key, label, count }, most common first
function sorted_counts(counts)
{
	return keys(counts).map(function(key) {
		return { key: key, label: counts[key].label || key, count: counts[key].count };
	}).sort(function(a, b) {
		return b.count - a.count || (a.label.toLowerCase() < b.label.toLowerCase() ? -1 : 1);
	});
}

function count(counts, key)
{
	if(!counts.hasOwnProperty(key))
		counts[key] = { count: 0 };
	counts[key].count++;
}

function gather_stats(list)
{
	var stats = { version: {}, os: {}, network: {} };
	var spelling = {};

	list.forEach(function(bbs) {
		var info = parse_result(bbs);
		if(info) {
			count(stats.version, info.version);
			count(stats.os, info.os);
		}
		var seen = {};
		bbs.network.forEach(function(net) {
			var key = network_key(net.name || "");
			if(!key)
				return;
			spelling[key] = spelling[key] || {};
			spelling[key][net.name] = (spelling[key][net.name] || 0) + 1;
			if(!seen.hasOwnProperty(key))
				count(stats.network, key);
			seen[key] = true;
		});
	});
	// Label each network with its most common spelling
	for(var key in spelling) {
		stats.network[key].label = keys(spelling[key]).sort(function(a, b) {
			return spelling[key][b] - spelling[key][a];
		})[0];
	}
	return {
		version: sorted_counts(stats.version),
		os: sorted_counts(stats.os),
		network: sorted_counts(stats.network)
	};
}

function bar_chart(title, note, items, max_items)
{
	var shown = items.slice(0, max_items);
	writeln('<div><h3>' + title + '</h3><p>' + note + '</p><dl>');
	shown.forEach(function(item) {
		writeln(format('<dt>%s</dt><dd><i style="width:%.1f%%"></i><span>%u</span></dd>'
			, encode_text(item.label), item.count * 100 / shown[0].count, item.count));
	});
	writeln('</dl>');
	if(items.length > shown.length)
		writeln('<p>And ' + (items.length - shown.length) + ' more.</p>');
	writeln('</div>');
}

function select(id, label, any, items)
{
	writeln('<label>' + label + '<select id="' + id + '"><option value="">' + any + '</option>');
	items.forEach(function(item) {
		writeln('<option value="' + encode_text(item.key) + '">' + encode_text(item.label)
			+ (item.count ? ' (' + item.count + ')' : '') + '</option>');
	});
	writeln('</select></label>');
}

// Returns the source of a load/*.js file, for inclusion in the page
function script_source(name)
{
	var dirs = [system.mods_dir, js.exec_dir, system.exec_dir];
	for(var i = 0; i < dirs.length; i++) {
		if(!dirs[i])
			continue;
		var file = new File(dirs[i] + "load/" + name);
		if(!file_exists(file.name) || !file.open("rb"))
			continue;
		var source = file.read();
		file.close();
		return source.replace(/<\/script/gi, "<\\/script");
	}
	throw new Error("Unable to read load/" + name);
}

var css = [
	':root{color-scheme:light dark;--bg:#fff;--ink:#14141f;--dim:#5a5a68;--line:#d2d2dc;--link:#0000a8;--panel:#ececf2;--ok:#007a3d;--bar:#00a8a8}',
	'@media(prefers-color-scheme:dark){:root{--bg:#15151d;--ink:#ededf3;--dim:#a8a8b8;--line:#3a3a4a;--link:#8fa8ff;--panel:#22222e;--ok:#54d98c}}',
	'*{box-sizing:border-box;min-width:0}',
	'html{scroll-padding-top:110px;-webkit-text-size-adjust:100%}',
	'body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 "Segoe UI",system-ui,-apple-system,Roboto,"Helvetica Neue",Arial,sans-serif}',
	'a{color:var(--link)}',
	'h1,h2,h3,h4,p,ul,dl,dd{margin:0;padding:0}',
	'button,input,select{font:inherit}',
	':focus-visible{outline:3px solid #ffff54;outline-offset:2px;box-shadow:0 0 0 2px #14141f}',
	'header,#bar,main,#stats,footer{padding-left:max(4vw,16px);padding-right:max(4vw,16px)}',
	/* Title and featured login screen, in the blue of a text-mode menu */
	'header{background:#0000a8;color:#fff;padding-top:clamp(20px,3vw,44px);padding-bottom:clamp(20px,3vw,44px)}',
	'header>div{max-width:1500px;margin:auto;display:grid;gap:clamp(20px,3vw,48px);align-items:center}',
	'html.js header>div{grid-template-columns:minmax(0,5fr) minmax(0,8fr)}',
	'header a{color:#fff}',
	'h1{font-size:clamp(32px,4vw,52px);line-height:1.05;font-weight:700;letter-spacing:-.02em;text-wrap:balance}',
	'header p{margin-top:14px;max-width:60ch}',
	'header .links a{margin-right:18px;display:inline-block;padding:4px 0}',
	'#feature{display:none}html.js #feature{display:block}',
	'#feature .cap{display:flex;gap:14px;align-items:center;justify-content:space-between;margin-top:10px}',
	'#feature .cap p{margin:0}#feature .cap b{font-size:20px;display:block;line-height:1.25}',
	'#another{flex:none;min-height:44px;padding:0 18px;border:0;background:#ffff54;color:#14141f;font-weight:600;cursor:pointer}',
	/* Login screens: 80x24 cells of 8x16 pixels */
	'.screen{display:block;width:100%;aspect-ratio:5/3;border:0;padding:0;background:#000;color:#a8a8a8;cursor:zoom-in;overflow:hidden}',
	'.screen canvas{display:block;width:100%;height:100%}',
	'.screen.none{display:grid;place-items:center;text-align:center;font-size:14px;cursor:default}',
	/* Filters */
	'#bar{display:none;position:sticky;top:0;z-index:2;background:var(--panel);border-bottom:1px solid var(--line);padding-top:10px;padding-bottom:10px}',
	'html.js #bar{display:block}',
	'#bar form{max-width:1500px;margin:auto;display:flex;flex-wrap:wrap;gap:8px 12px;align-items:flex-end}',
	'#bar label{display:block;font-size:13px;color:var(--dim)}',
	'#bar label.q{flex:1 1 220px}',
	'#bar input[type=search],#bar select{display:block;width:100%;height:44px;padding:0 10px;font-size:16px;color:var(--ink);background:var(--bg);border:1px solid var(--line);border-radius:3px}',
	'#bar label:not(.q):not(.check){flex:0 1 160px}',
	'#bar .check{display:flex;align-items:center;gap:8px;height:44px;font-size:15px;color:var(--ink);cursor:pointer}',
	'#bar .check input{width:20px;height:20px;margin:0}',
	'.view{display:flex;border:1px solid var(--line);border-radius:3px;overflow:hidden}',
	'.view button{height:42px;padding:0 14px;border:0;background:var(--bg);color:var(--ink);cursor:pointer}',
	'.view button[aria-pressed=true]{background:#0000a8;color:#fff}',
	'main{max-width:calc(1500px + 8vw);margin:auto;padding-top:18px;padding-bottom:56px}',
	'#count{color:var(--dim);margin-bottom:16px}',
	'#reset{border:0;background:none;color:var(--link);text-decoration:underline;cursor:pointer;padding:4px 8px}',
	/* The systems, as a gallery of login screens (the default) */
	'#systems{display:grid;gap:34px 26px;grid-template-columns:repeat(auto-fill,minmax(min(100%,370px),1fr))}',
	'article[hidden],[hidden]{display:none!important}',
	'article:target .screen{outline:4px solid #00a8a8;outline-offset:3px}',
	'article h3{font-size:19px;line-height:1.25;margin-top:10px;overflow-wrap:anywhere}',
	'article h3 a{color:inherit;text-decoration:none}article h3 a:hover{text-decoration:underline}',
	'.where,.source,.status{color:var(--dim);font-size:14px}',
	'.desc{margin-top:4px;font-size:15px;overflow-wrap:anywhere;display:-webkit-box;-webkit-box-orient:vertical;-webkit-line-clamp:2;overflow:hidden}',
	'.connect{margin-top:4px;overflow-wrap:anywhere}.connect b{font-weight:600}',
	'.status.ok{color:var(--ok)}',
	'.more{display:grid;gap:14px 28px;grid-template-columns:repeat(auto-fit,minmax(min(100%,190px),1fr));margin-top:10px;font-size:14px}',
	'html.js #systems:not(.list) .more{display:none}',
	'.more h4{font-size:14px;color:var(--dim);font-weight:600}',
	'.more ul{list-style:none}.more li{overflow-wrap:anywhere;padding:1px 0}.more small{font-size:13px;color:var(--dim)}',
	/* The systems, as a list with all the details */
	'#systems.list{display:block}',
	'.list article{display:grid;grid-template-columns:200px minmax(0,1fr) minmax(0,2.2fr);gap:6px 24px;padding:18px 0;border-top:1px solid var(--line)}',
	'.list h3,.list .more{margin-top:0}.list .connect{display:none}.list .desc{-webkit-line-clamp:5}',
	/* Full-size viewer */
	'dialog{width:min(1320px,100vw);max-width:100vw;max-height:100dvh;height:auto;margin:auto;padding:0;border:0;background:var(--bg);color:var(--ink);overflow:auto}',
	'dialog::backdrop{background:rgba(8,8,16,.86)}',
	'#v-screen{width:min(100%,calc(66dvh * 5 / 3));margin:auto;cursor:default}',
	'.stage{background:#000}',
	'.nav{display:flex;align-items:center;gap:8px;padding:8px 12px;background:#0000a8;color:#fff;position:sticky;top:0;z-index:1}',
	'.nav h2{flex:1;font-size:20px;line-height:1.2;overflow-wrap:anywhere}',
	'.nav button{min-height:44px;min-width:44px;padding:0 14px;border:1px solid #8f8fe0;background:none;color:#fff;cursor:pointer}',
	'.nav button:hover{background:#00007a}',
	'#v-about{padding:16px 20px 24px}#v-about .desc{display:block}#v-about h3,#v-about .connect,#v-about .status{display:none}',
	/* Statistics */
	'#stats{background:var(--panel);padding-top:40px;padding-bottom:48px}',
	'#stats>*{max-width:1500px;margin-left:auto;margin-right:auto}',
	'#stats h2{font-size:30px;line-height:1.1;margin-bottom:22px}',
	'.charts{display:grid;gap:32px 48px;grid-template-columns:repeat(auto-fit,minmax(min(100%,300px),1fr))}',
	'.charts h3{font-size:19px}.charts p{color:var(--dim);font-size:14px;margin-bottom:10px}',
	'dl{display:grid;grid-template-columns:auto minmax(0,1fr);gap:6px 12px;align-items:center;font-size:15px}',
	'dd{display:flex;align-items:center;gap:8px}dd i{display:block;height:18px;min-width:2px;background:var(--bar);flex:0 1 auto}dd span{flex:none}',
	'footer{padding-top:22px;padding-bottom:32px;font-size:14px;color:var(--dim)}',
	'@media(max-width:1000px){.list article{grid-template-columns:150px minmax(0,1fr)}.list .more{grid-column:1/-1}}',
	'@media(max-width:800px){html.js header>div{grid-template-columns:minmax(0,1fr)}#bar{position:static}html{scroll-padding-top:12px}#bar label:not(.q):not(.check){flex:1 1 40%}#bar label.q{flex:1 1 100%}}',
	'@media(max-width:520px){.list article{grid-template-columns:minmax(0,1fr)}.nav{flex-wrap:wrap}.nav h2{flex:1 0 100%;order:-1}.nav button{flex:1}}'
];

list = list.filter(is_synchronet);

var stats = gather_stats(list);
var verified = list.filter(is_verified).length;

writeln('<!DOCTYPE html>');
writeln('<html lang="en">');
writeln('<head>');
writeln('<meta charset="utf-8">');
writeln('<meta name="viewport" content="width=device-width, initial-scale=1">');
writeln('<title>Synchronet BBS List</title>');
writeln('<meta name="description" content="Bulletin board systems running Synchronet BBS Software, with their login screens and how to connect.">');
writeln('<style>');
writeln(css.join("\n"));
writeln('</style>');
writeln('<script>document.documentElement.className = "js";</script>');
writeln('</head>');
writeln('<body>');

writeln('<header><div>');
writeln('<div>');
writeln('<h1>Synchronet BBS List</h1>');
writeln(format('<p>%u bulletin board systems running ', list.length) + link("http://www.synchro.net", "Synchronet")
	+ format('. %u of them were online and verified at the last check.</p>', verified));
writeln('<p class="links">' + link("http://synchro.net/syncterm.lst", "Dialing directory for SyncTERM")
	+ link("http://syncterm.net", "Get SyncTERM") + '<a href="#stats">Statistics</a></p>');
writeln('</div>');
writeln('<div id="feature">');
writeln('<button type="button" class="screen" id="f-screen" aria-label="View the featured login screen"></button>');
writeln('<div class="cap"><p><b id="f-name"></b><span id="f-where"></span></p><button type="button" id="another">Show another</button></div>');
writeln('</div>');
writeln('</div></header>');

writeln('<div id="bar"><form role="search">');
writeln('<label class="q">Search<input type="search" id="q" placeholder="Name, sysop, place, version&hellip;" autocomplete="off"></label>');
select("net", "Network", "Any network", stats.network.filter(function(net) { return net.count > 1; }));
select("svc", "Connect by", "Any method", [
	{ key: "telnet", label: "Telnet" }, { key: "ssh", label: "SSH" }, { key: "rlogin", label: "RLogin" }, { key: "modem", label: "Modem" }]);
select("os", "Runs on", "Any system", stats.os);
writeln('<label>Sort by<select id="sort"><option value="">Recently active</option><option value="art">Artwork first</option><option value="name">Name</option>'
	+ '<option value="since">Longest running</option><option value="listed">Newest listing</option></select></label>');
writeln('<label class="check"><input type="checkbox" id="ok">Verified only</label>');
writeln('<div class="view" role="group" aria-label="View"><button type="button" id="as-screens" aria-pressed="true">Screens</button>'
	+ '<button type="button" id="as-list" aria-pressed="false">Details</button></div>');
writeln('</form></div>');

writeln('<main>');
writeln(format('<p id="count"><span id="shown" role="status">%u systems</span> <button type="button" id="reset" hidden>Clear filters</button></p>', list.length));
writeln('<div id="systems">');
list.forEach(bbs_entry);
writeln('</div>');
writeln('</main>');

writeln('<section id="stats">');
writeln('<h2>Statistics</h2>');
writeln('<div class="charts">');
bar_chart("Synchronet versions", "As reported when each system was last verified", stats.version, 12);
bar_chart("Operating systems", "As reported when each system was last verified", stats.os, 12);
bar_chart("Message networks", "Number of listed systems in each network", stats.network, 15);
writeln('</div>');
writeln('</section>');

writeln('<footer>');
writeln('<p>Exported from ' + link("http://" + system.inet_addr, encode_text(system.name)) + ' on ' + encode_text(Date()) + '</p>');
writeln('<p>Generated in ' + system.secondstr(time() - start) + ' by ' + encode_text(system.version_notice) + ', sbbslist_html.js ' + REVISION + '</p>');
writeln('</footer>');

writeln('<dialog id="viewer" aria-labelledby="v-name">');
writeln('<div class="nav"><h2 id="v-name"></h2><button type="button" id="prev">Previous</button>'
	+ '<button type="button" id="next">Next</button><button type="button" id="close">Close</button></div>');
writeln('<div class="stage"><div class="screen" id="v-screen"></div></div>');
writeln('<div id="v-about"></div>');
writeln('</dialog>');

writeln('<script>');
writeln(script_source("lz-string.js"));
writeln('</script>');
writeln('<script>');
writeln(script_source("sbbslist_page.js"));
writeln('</script>');
writeln('</body></html>');
