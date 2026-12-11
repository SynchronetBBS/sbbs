// jsdocs_diff.js -- compares two jsdocdump JSON files.
// Usage: jsexec jsdocs_diff.js <before.json> <after.json>
//            [--allow-added obj,obj:member,...] [--allow-changed obj:member,...]
//
// Every object, property, method and constant of "before" must exist in
// "after" with the same values (objects: desc, ver, ctor; properties: ver,
// desc, readonly, enumerable; methods: nargs, returns, args, desc, ver;
// constants: value).  Anything only in "after" is an addition, and a changed
// or added item fails unless it is listed: "Object:member" for a member, a
// bare "Object" for a whole added object.  Keys that "after" adds to an
// existing item (type, doc_only, ...) are not compared.  Exit status 0 means
// no unlisted difference; each difference is printed on its own line.
//
// Used to prove that moving documentation between source files left the
// registry output unchanged.
//
// SpiderMonkey 1.8.5: no let/const, no arrow functions, no Object.keys().

function index_by_name(list)
{
	var map = {}, i;

	for (i = 0; i < (list || []).length; i++)
		map[list[i].name] = list[i];
	return map;
}

function in_list(list, value)
{
	return list.indexOf(value) >= 0;
}

var MEMBER_KINDS = {
	properties: { label: "property", fields: ["ver", "desc", "readonly", "enumerable"] },
	methods: { label: "method", fields: ["nargs", "returns", "args", "desc", "ver"] },
	constants: { label: "constant", fields: ["value"] }
};

function show(v)
{
	return v === undefined ? "undefined" : JSON.stringify(v);
}

function diff_registries(before, after, allowed_added, allowed_changed)
{
	var out = [], bobjs = index_by_name(before.objects), aobjs = index_by_name(after.objects);
	var oname, bo, ao, kind, spec, bm, am, mname, i, f, key;

	for (oname in bobjs) {
		bo = bobjs[oname];
		ao = aobjs[oname];
		if (ao === undefined) {
			out.push(oname + ": object removed");
			continue;
		}
		for (i = 0, f = ["desc", "ver", "ctor"]; i < f.length; i++)
			if (show(bo[f[i]]) !== show(ao[f[i]]) && !in_list(allowed_changed, oname))
				out.push(oname + ": " + f[i] + " changed from " + show(bo[f[i]]) + " to " + show(ao[f[i]]));
		for (kind in MEMBER_KINDS) {
			spec = MEMBER_KINDS[kind];
			bm = index_by_name(bo[kind]);
			am = index_by_name(ao[kind]);
			for (mname in bm) {
				key = oname + ":" + mname;
				if (am[mname] === undefined) {
					out.push(oname + ": " + spec.label + " " + mname + " removed");
					continue;
				}
				for (i = 0; i < spec.fields.length; i++) {
					f = spec.fields[i];
					if (show(bm[mname][f]) !== show(am[mname][f]) && !in_list(allowed_changed, key))
						out.push(oname + ": " + spec.label + " " + mname + " " + f + " changed from "
						    + show(bm[mname][f]) + " to " + show(am[mname][f]));
				}
			}
			for (mname in am)
				if (bm[mname] === undefined && !in_list(allowed_added, oname + ":" + mname) && !in_list(allowed_added, oname))
					out.push(oname + ": " + spec.label + " " + mname + " added");
		}
	}
	for (oname in aobjs)
		if (bobjs[oname] === undefined && !in_list(allowed_added, oname))
			out.push(oname + ": object added");
	return out;
}

function read_json(path)
{
	var f = new File(path), text;

	if (!f.open("r"))
		throw new Error("cannot open " + path);
	text = f.read(f.length);
	f.close();
	return JSON.parse(text);
}

function split_list(s)
{
	return s === undefined || s === "" ? [] : s.split(",");
}

function main(args)
{
	var i, allowed_added = [], allowed_changed = [], paths = [], before, after, d;

	for (i = 0; i < args.length; i++) {
		if (args[i] === "--allow-added" && i + 1 < args.length)
			allowed_added = split_list(args[++i]);
		else if (args[i] === "--allow-changed" && i + 1 < args.length)
			allowed_changed = split_list(args[++i]);
		else
			paths.push(args[i]);
	}
	if (paths.length !== 2) {
		print("usage: jsexec jsdocs_diff.js <before.json> <after.json> [--allow-added list] [--allow-changed list]");
		return 2;
	}
	try {
		before = read_json(paths[0]);
		after = read_json(paths[1]);
	} catch (e) {
		print("jsdocs_diff: " + e);
		return 2;
	}
	d = diff_registries(before, after, allowed_added, allowed_changed);
	for (i = 0; i < d.length; i++)
		print(d[i]);
	print("jsdocs_diff: " + d.length + " difference(s)");
	return d.length > 0 ? 1 : 0;
}

if (typeof REGISTRY_DIFF_NO_MAIN === "undefined")
	exit(main(argv));
