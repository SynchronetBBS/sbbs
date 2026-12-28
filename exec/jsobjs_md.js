// jsobjs_md.js -- writes the Synchronet JavaScript object model reference as
// one Markdown file (docs/jsobjs.md) from the JSON produced by the jsdocdump
// tool (BUILD_JSDOCS build).  The page's selection and order of objects are
// used as is (jsobjs_html.js: hollow placeholder objects left out, aliases
// folded into their targets), and the descriptions are the Markdown stored in
// the JSON, written unchanged.
//
// Usage: jsexec jsobjs_md.js <registry.json> <out.md>
//
// SpiderMonkey 1.8.5: no let/const, no arrow functions, no Object.keys().

var JSOBJS_HTML_NO_MAIN = true;
if (typeof render !== "function")
	load(js.exec_dir + "jsobjs_html.js");

function md_code(s)
{
	return "`" + String(s) + "`";
}

// Heading slug as GitHub renders it: lowercase, spaces to hyphens, other
// punctuation dropped.
function md_slug(name)
{
	return String(name).toLowerCase().replace(/[^a-z0-9_ -]/g, "").replace(/ /g, "-");
}

// Pipe tables the descriptions write without a header row get an empty one,
// so Markdown viewers show them as tables.
function md_tables(s)
{
	var lines = String(s).split("\n"), out = [], i, j, n, k, head, sep;

	for (i = 0; i < lines.length; i++) {
		if (/^\|/.test(lines[i]) && (i === 0 || !/^\|/.test(lines[i - 1]))) {
			j = i;
			while (j < lines.length && /^\|/.test(lines[j]))
				j++;
			if (!(j - i > 1 && /^\|\s*:?-+:?\s*(\|\s*:?-+:?\s*)*\|?\s*$/.test(lines[i + 1]))) {
				n = lines[i].replace(/\\\|/g, "").split("|").length - 2;
				head = "|";
				sep = "|";
				for (k = 0; k < n; k++) {
					head += "   |";
					sep += "---|";
				}
				out.push(head);
				out.push(sep);
			}
		}
		out.push(lines[i]);
	}
	return out.join("\n");
}

// A description for use after a bullet: continuation lines are indented.
function md_indent(s)
{
	return String(s).replace(/\n/g, "\n  ");
}

// Links in descriptions point at the HTML page's anchors (#Object, or
// #Object-properties and so on); here they point at the object's heading.
function md_links(s, names)
{
	return md_tables(s).replace(/\]\(#([^)\s]*)\)/g, function (all, id) {
		var base = id.replace(/-(properties|methods|constants)$/, "");
		return "](#" + md_slug(names[base] !== undefined ? names[base] : base) + ")";
	});
}

function md_names(list, suffix)
{
	var i, r = [];

	for (i = 0; i < list.length; i++)
		r.push(md_code(list[i] + suffix));
	return r.join(", ");
}

function md_object(ob, names, out)
{
	var j, p, m, props, meths, pal = {}, mal = {}, meta, groups, grouped = {}, g, rest, d, n;

	out.push("## " + ob.name + "\n");
	if (ob.ver)
		out.push("Since " + version_text(ob.ver) + ".\n");
	if (ob.desc)
		out.push(md_links(ob.desc, names) + "\n");
	if (ob.ctor)
		out.push(md_links(ob.ctor, names) + "\n");
	props = visible(ob.properties, pal);
	meths = visible(ob.methods, mal);
	if (props.length) {
		out.push("### Properties\n");
		for (j = 0; j < props.length; j++) {
			p = props[j];
			meta = [];
			if (p.type)
				meta.push(p.type);
			if (p.readonly)
				meta.push("read-only");
			if (version_text(p.ver))
				meta.push(version_text(p.ver));
			if (pal[p.name])
				meta.push("also " + md_names(pal[p.name], ""));
			d = blank(p.desc) ? "" : ": " + md_indent(md_links(p.desc, names));
			out.push("- " + md_code(p.name) + (meta.length ? " (" + meta.join(", ") + ")" : "") + d);
		}
		out.push("");
	}
	if (meths.length) {
		out.push("### Methods\n");
		for (j = 0; j < meths.length; j++) {
			m = meths[j];
			out.push("#### " + md_code(m.name + "(" + (m.args || "") + ")") + "\n");
			meta = [];
			if (m.returns)
				meta.push("Returns " + md_code(m.returns) + ".");
			if (version_text(m.ver))
				meta.push("Since " + version_text(m.ver) + ".");
			if (mal[m.name])
				meta.push("Also " + md_names(mal[m.name], "()") + ".");
			if (meta.length)
				out.push(meta.join(" ") + "\n");
			if (!blank(m.desc))
				out.push(md_links(m.desc, names) + "\n");
		}
	}
	if (ob.constants.length) {
		out.push("### Constants\n");
		groups = ob.constant_groups instanceof Array ? ob.constant_groups : [];
		if (groups.length === 0) {
			n = [];
			for (j = 0; j < ob.constants.length; j++)
				n.push(ob.constants[j].name);
			out.push(md_names(n, "") + "\n");
		}
		else {
			for (g = 0; g < groups.length; g++) {
				out.push("#### " + groups[g].title + "\n");
				if (!blank(groups[g].desc))
					out.push(md_links(groups[g].desc, names) + "\n");
				for (j = 0; j < groups[g].names.length; j++)
					grouped[groups[g].names[j]] = true;
				out.push(md_names(groups[g].names, "") + "\n");
			}
			rest = [];
			for (j = 0; j < ob.constants.length; j++)
				if (!grouped[ob.constants[j].name])
					rest.push(ob.constants[j].name);
			if (rest.length)
				out.push("#### Other constants\n\n" + md_names(rest, "") + "\n");
		}
	}
}

function render_md(doc)
{
	var out = [], objects = [], names = {}, i, text;

	for (i = 0; i < doc.objects.length; i++)
		if (has_content(doc.objects[i])) {
			objects.push(doc.objects[i]);
			names[anchor_id(doc.objects[i].name)] = doc.objects[i].name;
		}
	out.push("# Synchronet JavaScript Object Model Reference\n");
	out.push("Generated for **Synchronet v" + doc.sbbs_version + "**"
	    + (doc.git_hash ? ", " + (doc.git_branch || "") + "/" + doc.git_hash + (doc.git_date ? " (" + doc.git_date + ")" : "") : "") + "\n");
	out.push("- Property and method version numbers (when available) indicate the Synchronet version when the item was added or modified.");
	out.push("- Optional method arguments are specified in `[brackets]` in the usage.");
	out.push("- Method arguments are positional, unless the method's description says that they are matched by type: to give an optional argument, give the ones before it too (e.g. with their default values).");
	out.push("- Method argument *types* (e.g. bool, string, number, object) are specified in the usage before the argument name: `number|string` is either type, `any` is any type.");
	out.push("- Methods documented as returning 'void' will always return `undefined`.");
	out.push("- Methods documented as returning 'undefined' may return one of multiple value types.\n");
	for (i = 0; i < objects.length; i++)
		md_object(objects[i], names, out);
	text = out.join("\n").replace(/\n{3,}/g, "\n\n").replace(/\n+$/, "");
	return text + "\n";
}

function md_main(args)
{
	var f, text, doc, out;

	if (args.length < 2) {
		print("usage: jsexec jsobjs_md.js <registry.json> <out.md>");
		return 1;
	}
	f = new File(args[0]);
	if (!f.open("r")) {
		print("jsobjs_md: cannot open " + args[0]);
		return 1;
	}
	text = f.read(f.length);
	f.close();
	try {
		doc = JSON.parse(text);
	} catch (e) {
		print("jsobjs_md: " + args[0] + " is not valid JSON: " + e);
		return 1;
	}
	if (doc === null || typeof doc !== "object" || doc.format !== 2 || doc.markup !== "markdown" || !(doc.objects instanceof Array)) {
		print("jsobjs_md: " + args[0] + " is not registry format 2 with markdown descriptions");
		return 1;
	}
	out = new File(args[1]);
	if (!out.open("wb")) {
		print("jsobjs_md: cannot create " + args[1]);
		return 1;
	}
	out.write(render_md(doc));
	out.close();
	print("jsobjs_md: wrote " + args[1] + " (" + doc.objects.length + " objects)");
	return 0;
}

if (typeof JSOBJS_MD_NO_MAIN === "undefined")
	exit(md_main(argv));
