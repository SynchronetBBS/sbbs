// jsdocdump_test.js -- checks the JSON written by the jsdocdump tool.
// Run: jsexec exec/tests/jsdocs/jsdocdump_test.js <path-to-jsdocdump>
//
// jsdocdump exists only in a BUILD_JSDOCS=1 build (see the JS docs build
// variant in src/build/Common.gmake), so the path is a required argument.
// With no argument this prints SKIP (a visible non-run) and exits 0.
//
// SpiderMonkey 1.8.5: no let/const, no arrow functions, no Object.keys().

var checks = 0;
var failures = 0;

var VALID_TYPES = ["string", "number", "boolean", "object", "array", "date"];
// "object.property" names allowed to have no type (none: every property is typed).
var UNTYPED_ALLOWED = {};

function check(cond, what)
{
	checks++;
	if (!cond) {
		failures++;
		print("FAIL: " + what);
	}
}

function run(cmdline)
{
	var f = new File(cmdline);
	if (!f.popen("r"))
		return { ok: false, out: "" };
	var out = "";
	var chunk;
	// a pipe has no length, so read it in chunks until it is exhausted
	while ((chunk = f.read(65536)) !== null && chunk.length > 0)
		out += chunk;
	f.close();
	return { ok: true, out: out };
}

function find(list, name)
{
	var i, j;
	for (i = 0; i < list.length; i++)
		if (list[i].name === name)
			return list[i];
	return undefined;
}

function main(tool)
{
	var r, doc, g, m, i, c, tmp, rc;
	var windows = /^Win/.test(system.platform);
	var q = windows ? '"' : "'";
	var cd;

	// Compact output, run with no SBBSCTRL and an empty scratch cwd: the tool
	// needs no config, session or JS runtime.
	tmp = system.temp_dir + "jsdocdump_test_" + time() + "/";
	mkdir(tmp);
	cd = "cd " + (windows ? "/d " : "") + q + tmp + q + " && " + (windows ? 'set "SBBSCTRL=" & ' : "unset SBBSCTRL && ");
	r = run(cd + q + tool + q + " -i 0");
	check(r.ok, "tool runs");
	try {
		doc = JSON.parse(r.out);
	} catch (e) {
		check(false, "output is valid JSON: " + e);
		return;
	}
	check(doc.format === 2, "format is 2");
	check(doc.markup === "markdown", "markup is markdown");
	var sig_methods = 0, sf, sa, mm, txt;
	for (i = 0; i < doc.objects.length; i++)
		for (j = 0; j < doc.objects[i].methods.length; j++) {
			mm = doc.objects[i].methods[j];
			if (!(mm.signatures instanceof Array)) {
				check(false, doc.objects[i].name + "." + mm.name + ": has signatures");
				continue;
			}
			sig_methods++;
			check(!/<\/?[a-z]/i.test(mm.args), doc.objects[i].name + "." + mm.name + ": args has no markup: " + mm.args);
			txt = [];
			for (sf = 0; sf < mm.signatures.length; sf++) {
				var parts = "";
				for (sa = 0; sa < mm.signatures[sf].length; sa++) {
					var ar = mm.signatures[sf][sa];
					check(ar.type || ar.name === "...", doc.objects[i].name + "." + mm.name + ": argument " + ar.name + " has a type");
					var piece = (ar.type ? ar.type + " " : "") + ar.name + (ar.rest ? "..." : "") + (ar.default ? "=" + (ar.placeholder ? "*" + ar.default + "*" : ar.default) : "");
					if (ar.optional)
						piece = sa === 0 ? "[" + piece + "]" : "[," + piece + "]";
					if (sa > 0)
						parts += (ar.optional || mm.signatures[sf][sa - 1].optional) ? " " : ", ";
					parts += piece;
				}
				txt.push(parts);
			}
			check(txt.join(" or ") === mm.args, doc.objects[i].name + "." + mm.name + ": args is the serialized signatures (" + mm.args + " vs " + txt.join(" or ") + ")");
		}
	check(sig_methods > 500, "methods carry signatures (" + sig_methods + ")");
	var all_desc = [], hh, dd;
	for (i = 0; i < doc.objects.length; i++) {
		var ob2 = doc.objects[i];
		all_desc.push([ob2.name, ob2.desc], [ob2.name + " ctor", ob2.ctor]);
		for (j = 0; j < ob2.properties.length; j++)
			all_desc.push([ob2.name + "." + ob2.properties[j].name, ob2.properties[j].desc]);
		for (j = 0; j < ob2.methods.length; j++)
			all_desc.push([ob2.name + "." + ob2.methods[j].name + "()", ob2.methods[j].desc]);
	}
	for (hh = 0; hh < all_desc.length; hh++) {
		dd = all_desc[hh][1];
		if (typeof dd != "string")
			continue;
		var ticks = dd.replace(/\\./g, "").split("`").length - 1;
		check(ticks % 2 === 0, all_desc[hh][0] + ": backticks are paired");
		check(!/<br|&lt;|&gt;/.test(dd), all_desc[hh][0] + ": no leftover markup text: " + dd.substr(0, 50));
		check(!/^\|(\s*\|)+\s*$/m.test(dd), all_desc[hh][0] + ": no empty table rows");
	}
	var html_tag = /<\/?(tt|i|b|br|p|ul|ol|li|table|tr|td|th|small|a|font)\b/i;
	for (i = 0; i < doc.objects.length; i++) {
		var ob = doc.objects[i], ds = [ ob.desc, ob.ctor ], gi, mi;
		for (gi = 0; ob.constant_groups instanceof Array && gi < ob.constant_groups.length; gi++)
			ds.push(ob.constant_groups[gi].desc);
		for (mi = 0; mi < ob.properties.length; mi++)
			ds.push(ob.properties[mi].desc);
		for (mi = 0; mi < ob.methods.length; mi++)
			ds.push(ob.methods[mi].desc);
		for (mi = 0; mi < ds.length; mi++)
			if (typeof ds[mi] == "string" && html_tag.test(ds[mi]))
				check(false, ob.name + ": a description still contains HTML: " + ds[mi].substr(0, 60));
	}
	g = find(doc.objects, "global");
	check(g !== undefined, "an object named global exists");
	if (g === undefined)
		return;

	for (i = 0; i < doc.objects.length; i++)
		check(doc.objects[i].ctor === null || typeof doc.objects[i].ctor === "string", doc.objects[i].name + ".ctor is string or null");

	for (i = 0; i < doc.objects.length; i++)
		check(["object", "class", "array"].indexOf(doc.objects[i].kind) >= 0, doc.objects[i].name + ".kind is object, class or array");
	check(find(doc.objects, "bbs").kind === "object", "bbs is an object");
	check(find(doc.objects, "User").kind === "class", "User is a class");
	check(find(doc.objects, "msg_area.grp_list").kind === "array", "msg_area.grp_list is an array");
	check(find(doc.objects, "system.node_list").kind === "array", "system.node_list is an array");

	// objects only the terminal server instantiates are registered too (the
	// equivalence test cannot compare them under jsexec)
	var names = ["js", "system", "system.stats", "system.node_list", "server", "client", "bbs", "console", "uifc", "conio",
	             "User", "User.stats", "User.security", "User.limits", "MsgBase", "FileBase", "File", "Archive", "Queue", "Socket", "ListeningSocket", "ConnectedSocket", "MQTT", "COM",
	             "SQLite", "SQLite.table", "SQLiteStatement", "SQLiteRow", "SQLiteValue", "SQLiteTable", "SQLiteRecord", "CryptContext", "CryptKeyset", "CryptCert"];
	var header_only = ["ListeningSocket", "ConnectedSocket", "SQLite.table"];    // documented by description alone
	for (i = 0; i < names.length; i++) {
		var o = find(doc.objects, names[i]);
		check(o !== undefined, "object " + names[i] + " is registered");
		if (o !== undefined) {
			if (header_only.indexOf(names[i]) < 0)
				check(o.properties.length + o.methods.length > 0, names[i] + " has members");
			check(typeof o.desc === "string" && o.desc.length > 0, names[i] + " has a description");
		}
	}

	// doc-only properties (hand-created at run time) of the converted objects
	var sysobj = find(doc.objects, "system");
	var sv = find(sysobj.properties, "version");
	check(sv !== undefined && sv.doc_only === true, "system.version is a doc-only property");
	check(sv !== undefined && sv.type === "string", "system.version has type string");
	check(sv !== undefined && sv.desc === "Synchronet version number (e.g. '3.10')", "system.version has its description");
	var sn = find(sysobj.properties, "name");
	check(sn !== undefined && sn.doc_only === false, "system.name is not doc-only");
	check(find(find(doc.objects, "console").properties, "bars").doc_only === true, "console.bars is a doc-only property");
	check(find(find(doc.objects, "client").properties, "socket").type === "object", "client.socket has type object");
	check(typeof doc.git_branch === "string" && doc.git_branch.length > 0, "the dump names the git branch");
	check(typeof doc.git_hash === "string" && /^~?[0-9a-f]{7,}$/.test(doc.git_hash), "the dump has the git commit hash");
	check(typeof doc.git_date === "string" && /^[A-Z][a-z]{2} \d\d \d{4} \d\d:\d\d$/.test(doc.git_date), "the dump has the git commit date");
	// types fixed after review: what the getter returns, not what a sample showed
	var pins = { "bbs.file_size": "number", "bbs.file_date": "number", "bbs.file_dir_number": "number", "bbs.file_attr": "number",
	    "bbs.file_credits": "number", "bbs.file_upload_date": "number", "bbs.file_download_date": "number",
	    "bbs.file_download_count": "number", "COM.last_error": "number", "Socket.last_error": "number",
	    "MsgBase.last_error": "string", "MsgBase.debug": "number", "SQLiteValue.blob": "object" };
	for (var pk in pins) {
		var po = find(doc.objects, pk.substring(0, pk.indexOf(".")));
		var pp = find(po.properties, pk.substring(pk.indexOf(".") + 1));
		check(pp !== undefined && pp.type === pins[pk], pk + " has type " + pins[pk]);
	}
	// versions fixed after review: the member existed long before the documentation commit that first names it
	var unresolved = [];
	var vpins = { "MsgBase.cfg.code": 31009, "MsgBase.cfg.ars": 31100, "MsgBase.cfg.print_mode": 31702, "MsgBase.cfg.fidonet_addr": 32000,
	    "MsgBase.cfg.grp_name": 31200, "MsgBase.cfg.area_tag": 31900, "global.user": 31000, "js.load_path_list": 31500 };
	for (var vk in vpins) {
		var vo = vk.substring(0, vk.lastIndexOf(".")), vn = vk.substring(vk.lastIndexOf(".") + 1);
		var vp = find(find(doc.objects, vo).properties, vn);
		check(vp !== undefined && vp.ver === vpins[vk], vk + " has version " + vpins[vk]);
	}
	// the objects come in the logical order the object model reference is read in
	var want_order = [ "global", "js", "system", "server", "client", "bbs", "console", "msg_area", "file_area", "xtrn_area", "User", "MsgBase",
	    "FileBase", "File", "Archive", "Queue", "Socket", "ConnectedSocket", "ListeningSocket", "MQTT", "SQLite", "SQLiteStatement", "SQLiteRow",
	    "SQLiteValue", "SQLiteTable", "SQLiteRecord", "COM", "conio", "CryptContext", "CryptKeyset", "CryptCert", "uifc" ];
	var got_order = [], seen_base = {};
	for (i = 0; i < doc.objects.length; i++) {
		var obase = doc.objects[i].name.replace(/[. (].*$/, "");
		if (!seen_base[obase]) {
			seen_base[obase] = true;
			got_order.push(obase);
		}
	}
	check(got_order.slice(0, want_order.length).join(",") == want_order.join(","), "objects are in logical order (got " + got_order.slice(0, want_order.length).join(",") + ")");
	for (i = 0; i < doc.objects.length; i++) {
		var oname = doc.objects[i].name, dot = oname.lastIndexOf("."), pidx = -1;
		for (j = 0; dot > 0 && j < doc.objects.length; j++)
			if (doc.objects[j].name == oname.substring(0, dot))
				pidx = j;
		if (pidx >= 0)
			check(pidx < i, oname + " follows its parent object");
	}
	// the objects of the web server, mail server and services libraries
	var libnames = [], libsum = 0;
	check(doc.libraries instanceof Array, "libraries is an array");
	for (i = 0; doc.libraries instanceof Array && i < doc.libraries.length; i++) {
		libnames.push(doc.libraries[i].name);
		libsum += doc.libraries[i].objects;
		// mailsrvr and services get their objects (and this check) in later tasks of the server-objects plan
		if (doc.libraries[i].name != "libftpsrvr")
			check(doc.libraries[i].objects > 0, "library " + doc.libraries[i].name + " registers objects");
	}
	check(libnames.join(",") == "libsbbs,websrvr,mailsrvr,services", "libraries are libsbbs, websrvr, mailsrvr, services (got " + libnames.join(",") + ")");
	check(libsum == doc.objects.length, "library object counts add up to the object count");
	var webprops = { "http_request": [ "path_info", "method", "virtual_path", "scheme", "real_path", "ars", "host", "http_ver", "vhost",
	    "remote_ip", "remote_host", "query_string", "request_string", "post_data", "lib", "dir" ], "http_reply": [ "status" ] };
	for (var wo in webprops) {
		var wob = find(doc.objects, wo);
		check(wob !== undefined, wo + " is documented");
		for (j = 0; wob !== undefined && j < webprops[wo].length; j++)
			check(find(wob.properties, webprops[wo][j]) !== undefined, wo + "." + webprops[wo][j] + " is documented");
	}
	var webdyn = [ "http_request.query", "http_request.header", "http_request.cookie", "http_reply.header" ];
	for (i = 0; i < webdyn.length; i++) {
		var dob = find(doc.objects, webdyn[i]);
		check(dob !== undefined && dob.properties.length == 0 && dob.desc.length > 0, webdyn[i] + " has a description and no fixed properties");
	}
	// the web server's additions to the global object
	var wg = find(doc.objects, "global (web server)");
	check(wg !== undefined, "global (web server) is documented");
	var wgm = [ "write", "writeln", "print", "log", "login", "set_cookie" ], wgp = [ "web_root_dir", "web_error_dir", "argv", "argc" ];
	for (j = 0; wg !== undefined && j < wgm.length; j++)
		check(find(wg.methods, wgm[j]) !== undefined, "global (web server)." + wgm[j] + "() is documented");
	for (j = 0; wg !== undefined && j < wgp.length; j++)
		check(find(wg.properties, wgp[j]) !== undefined, "global (web server)." + wgp[j] + " is documented");
	check(wg !== undefined && wg.methods.length == wgm.length && wg.properties.length == wgp.length, "global (web server) has exactly those members");
	check(wg !== undefined && find(wg.methods, "print") !== undefined && find(wg.methods, "print").alias_of === "writeln", "global (web server).print() is an alias of writeln()");
	// the mail processing script's globals
	var mg = find(doc.objects, "global (mail server)");
	check(mg !== undefined, "global (mail server) is documented");
	var mgm = [ "write", "writeln", "print", "log", "alert" ];
	var mgp = [ "message_text_filename", "new_message_text_filename", "log_text_filename", "recipient_address", "recipient_list_filename"
	    , "processing_error_filename", "sender_name", "sender_address", "reverse_path", "hello_name", "argv", "argc" ];
	for (j = 0; mg !== undefined && j < mgm.length; j++)
		check(find(mg.methods, mgm[j]) !== undefined, "global (mail server)." + mgm[j] + "() is documented");
	for (j = 0; mg !== undefined && j < mgp.length; j++)
		check(find(mg.properties, mgp[j]) !== undefined, "global (mail server)." + mgp[j] + " is documented");
	check(mg !== undefined && mg.methods.length == mgm.length && mg.properties.length == mgp.length, "global (mail server) has exactly those members");
	for (j = 0; mg !== undefined && j < 3; j++)
		check(find(mg.methods, mgm[j]) !== undefined && find(mg.methods, mgm[j]).alias_of === "log", "global (mail server)." + mgm[j] + "() is an alias of log()");
	for (j = 0; j < doc.libraries.length; j++)
		if (doc.libraries[j].name == "mailsrvr")
			check(doc.libraries[j].objects === 1, "the mail server library registers one object");
	// the services' globals and server methods
	var sg = find(doc.objects, "global (services)"), ss = find(doc.objects, "server (services)");
	check(sg !== undefined, "global (services) is documented");
	check(ss !== undefined, "server (services) is documented");
	var sgm = [ "read", "readln", "write", "writeln", "log", "login", "logout" ];
	for (j = 0; sg !== undefined && j < sgm.length; j++)
		check(find(sg.methods, sgm[j]) !== undefined && find(sg.methods, sgm[j]).alias_of === undefined, "global (services)." + sgm[j] + "() is documented, not an alias");
	for (j = 0, k = [ "argv", "argc", "logged_in", "datagram" ]; sg !== undefined && j < k.length; j++)
		check(find(sg.properties, k[j]) !== undefined, "global (services) documents " + k[j]);
	check(sg !== undefined && find(sg.methods, "print") === undefined, "global (services) does not document print() (Socket has no print method)");
	check(sg !== undefined && sg.methods.length == sgm.length && sg.properties.length == 4, "global (services) has exactly those members");
	var ssm = [ "client_add", "client_update", "client_remove" ];
	for (j = 0; ss !== undefined && j < ssm.length; j++)
		check(find(ss.methods, ssm[j]) !== undefined, "server (services)." + ssm[j] + "() is documented");
	check(ss !== undefined && ss.methods.length == ssm.length && ss.properties.length == 1 && ss.properties[0].name == "socket", "server (services) has those methods and the socket property");
	check(ss !== undefined && /server/.test(ss.desc), "server (services) says it adds to the server object");
	for (j = 0; j < doc.libraries.length; j++)
		if (doc.libraries[j].name == "services")
			check(doc.libraries[j].objects === 2, "the services library registers two objects");
	var hr = find(doc.objects, "http_reply");
	check(hr !== undefined && find(hr.properties, "fast") !== undefined, "http_reply.fast is documented");
	check(mg !== undefined && find(mg.methods, "log").returns === "string", "global (mail server).log() returns a string");
	check(wg !== undefined && find(wg.methods, "write").returns === "string" && find(wg.methods, "writeln").returns === "string", "global (web server) write() and writeln() return a string");
	// aliases name their target
	var apins = { "bbs.m.node_sync": "nodesync", "bbs.m.scan_posts": "scan_msgs", "bbs.p.timeleft": "time_left", "User.p.computer": "host_name" };
	for (var ak in apins) {
		var ap = ak.split(".");
		var am = find(find(doc.objects, ap[0])[ap[1] == "m" ? "methods" : "properties"], ap[2]);
		check(am !== undefined && am.alias_of === apins[ak], ak + " is an alias of " + apins[ak]);
	}
	for (i = 0; i < doc.objects.length; i++) {
		var aob = doc.objects[i], akinds = [ "properties", "methods" ];
		for (var ai = 0; ai < 2; ai++) {
			var alist = aob[akinds[ai]];
			for (j = 0; j < alist.length; j++) {
				if (alist[j].alias_of === undefined)
					continue;
				var at = find(alist, alist[j].alias_of);
				check(at !== undefined && at.alias_of === undefined, aob.name + "." + alist[j].name + " is an alias of a real member of its own object");
			}
		}
		for (j = 0; j < aob.methods.length; j++)
			if (aob.methods[j].returns == "alias" && aob.methods[j].alias_of === undefined)
				unresolved.push(aob.name + "." + aob.methods[j].name);
	}
	check(unresolved.length == 0, "every alias method names its target (unresolved: " + unresolved.join(", ") + ")");
	// the global object: properties the host creates, and the host's own functions
	var glob = find(doc.objects, "global");
	check(find(glob.properties, "user").doc_only === true, "global.user is a doc-only property");
	check(find(glob.properties, "argv").type === "array", "global.argv has type array");
	check(find(glob.properties, "errno").desc === "Last system error number", "global.errno has its description");
	check(find(glob.properties, "errno").ver === 31007, "global.errno has version 3.10h (31007)");
	check(find(glob.methods, "write_raw").ver === 31400, "global.write_raw is documented (host doc-only method)");
	check(find(glob.methods, "prompt").returns === "string", "global.prompt is documented (host doc-only method)");

	m = find(g.methods, "exit");
	check(m !== undefined, "global.exit exists");
	if (m !== undefined) {
		check(m.ver === 31100, "exit.ver is 31100 (311 in the table, as the run-time reports it)");
		check(m.returns === "void", "exit returns void");
		check(m.nargs === 0, "exit.nargs is 0");
	}
	c = find(g.constants, "LOG_ERR");
	check(c !== undefined && c.value === undefined, "constants carry no values (they differ between platforms)");
	check(g.constant_groups instanceof Array && g.constant_groups.length == 4, "global has four constant groups");
	if (g.constant_groups instanceof Array) {
		var seen = {}, gt = [];
		for (i = 0; i < g.constant_groups.length; i++) {
			gt.push(g.constant_groups[i].title);
			check(typeof g.constant_groups[i].desc == "string" && g.constant_groups[i].desc.length > 0, "constant group " + g.constant_groups[i].title + " has a description");
			for (j = 0; j < g.constant_groups[i].names.length; j++) {
				check(seen[g.constant_groups[i].names[j]] === undefined, "constant " + g.constant_groups[i].names[j] + " is in one group only");
				seen[g.constant_groups[i].names[j]] = true;
				check(find(g.constants, g.constant_groups[i].names[j]) !== undefined, "grouped constant " + g.constant_groups[i].names[j] + " exists");
			}
		}
		check(gt.join(",") == "Error numbers,Socket error numbers,Log levels,Other", "constant groups in order (got " + gt.join(",") + ")");
		for (i = 0; i < g.constants.length; i++)
			check(seen[g.constants[i].name] === true, "constant " + g.constants[i].name + " is in a group");
		check(find(g.constant_groups[0].names.map(function (n) { return { name: n }; }), "EINTR") !== undefined, "EINTR is an error number, not a socket error");
	}

	for (i = 0; i < g.properties.length; i++)
		check(typeof g.properties[i].enumerable === "boolean", "global." + g.properties[i].name + ".enumerable is a boolean");
	for (i = 0; i < doc.objects.length; i++)
		for (j = 0; j < doc.objects[i].properties.length; j++) {
			var pr = doc.objects[i].properties[j];
			check(typeof pr.doc_only === "boolean", doc.objects[i].name + "." + pr.name + ".doc_only is a boolean");
			check(pr.type === undefined || (typeof pr.type === "string" && pr.type.length > 0), doc.objects[i].name + "." + pr.name + ".type is omitted or a non-empty string");
			check(pr.ver > 0, doc.objects[i].name + "." + pr.name + " has a version");
			// hidden (non-enumerable) properties may go undescribed
			if (pr.enumerable && pr.alias_of === undefined)
				check(typeof pr.desc === "string" && /\S/.test(pr.desc), doc.objects[i].name + "." + pr.name + " has a description");
			// every property is typed, except those still listed in UNTYPED_ALLOWED
			if (UNTYPED_ALLOWED[doc.objects[i].name + "." + pr.name] === undefined)
				check(VALID_TYPES.indexOf(pr.type) >= 0, doc.objects[i].name + "." + pr.name + " has a type (string, number, boolean, object, array or date)");
			else
				check(pr.type === undefined, doc.objects[i].name + "." + pr.name + " is listed in UNTYPED_ALLOWED but has a type; remove it from the list");
		}

	for (i = 0; i < doc.objects.length; i++)
		for (j = 0; j < doc.objects[i].methods.length; j++) {
			check(!/^\s*\[?\s*,/.test(doc.objects[i].methods[j].args || ""), doc.objects[i].name + "." + doc.objects[i].methods[j].name + "() usage does not begin with a comma");
			check(doc.objects[i].methods[j].ver > 0, doc.objects[i].name + "." + doc.objects[i].methods[j].name + "() has a version");
			if (doc.objects[i].methods[j].alias_of === undefined)
				check(typeof doc.objects[i].methods[j].desc === "string" && /\S/.test(doc.objects[i].methods[j].desc), doc.objects[i].name + "." + doc.objects[i].methods[j].name + "() has a description");
		}

	for (i = 0; i < g.methods.length; i++) {
		m = g.methods[i];
		check(typeof m.name === "string" && m.name.length > 0, "method " + i + " has a name");
		check(m.desc === null || typeof m.desc === "string", m.name + ".desc is string or null");
		check(m.args === null || typeof m.args === "string", m.name + ".args is string or null");
	}

	// -o writes the same JSON to a file; an unwritable path fails
	r = run(cd + q + tool + q + " -i 0 -o " + q + tmp + "out.json" + q + " && echo rc=0 || echo rc=1");
	check(/rc=0\s*$/.test(r.out), "-o to a writable path exits 0");
	var f = new File(tmp + "out.json");
	check(f.open("r"), "-o file exists");
	var txt = f.exists ? f.read() : "";
	f.close();
	check(txt.length > 0 && JSON.stringify(JSON.parse(txt)) === JSON.stringify(doc), "-o file holds the same JSON");
	r = run(cd + q + tool + q + " -o /nonexistent-dir/x.json 2>&1 && echo rc=0 || echo rc=1");
	check(/rc=1\s*$/.test(r.out), "-o to an unwritable path exits nonzero");

	file_remove(tmp + "out.json");
	rmdir(tmp);
}

if (argv.length < 1) {
	print("SKIP: pass the jsdocdump path");
	print("checks run: 0");
	exit(0);
}
main(argv[0]);
print("checks run: " + checks + ", failures: " + failures);
if (failures > 0)
	throw new Error(failures + " check(s) failed");
exit(0);
