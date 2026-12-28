// jsobjs_html.js -- writes the Synchronet JavaScript object model reference
// page from the JSON produced by the jsdocdump tool (BUILD_JSDOCS build).
//
// Descriptions are the Markdown strings from the C++ spec tables (the JSON's
// markup is "markdown"), rendered by exec/load/jsdocs_markdown.js; method
// usages are rendered from the parsed signatures; every other string is
// escaped.  Names and versions come from the
// registry and are never trusted as markup.
//
// SpiderMonkey 1.8.5: no let/const, no arrow functions, no Object.keys().

function esc(s)
{
	return String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
}

// 31100 -> "v3.11", 31101 -> "v3.11b" (the last two digits are the revision,
// 0 = none, 1 = 'b', 2 = 'c', ... as the retired exec/jsdocs.js printed them),
// 0 -> ""
function version_text(ver)
{
	if (!ver)
		return "";
	var major = Math.floor(ver / 10000);
	var minor = Math.floor((ver % 10000) / 100);
	var rev = ver % 100;
	return "v" + major + "." + (minor < 10 ? "0" : "") + minor + (rev ? String.fromCharCode(97 + rev) : "");
}

// An id that is safe in an attribute and in a URL fragment, unique per name.
// Loaded by path, not by bare name: the exec/load directory this checkout
// builds is not necessarily the install's. A test that loads this file
// from another directory loads the library first, by its own path.
if (typeof md_to_html !== "function")
	load(js.exec_dir + "load/jsdocs_markdown.js");

var anchor_ids = {};
function anchor_id(name)
{
	var id = String(name).replace(/[^A-Za-z0-9_.\-]/g, "_");
	if (anchor_ids[name] !== undefined)
		return anchor_ids[name];
	var base = id, n = 1, k, taken;
	do {
		taken = false;
		for (k in anchor_ids)
			if (anchor_ids[k] === id) {
				taken = true;
				break;
			}
		if (taken)
			id = base + "-" + (++n);
	} while (taken);
	anchor_ids[name] = id;
	return id;
}

function sorted_objects(objects)
{
	var list = objects.slice(0);
	list.sort(function (a, b) {
		if (a.name === "global")
			return b.name === "global" ? 0 : -1;
		if (b.name === "global")
			return 1;
		var x = a.name.toLowerCase(), y = b.name.toLowerCase();
		return x < y ? -1 : x > y ? 1 : 0;
	});
	return list;
}

// A method's usage as HTML: from the parsed signatures when present (types
// and placeholder defaults in italics, one normalized comma style, forms
// joined with " or "), else the plain args text.
function usage_html(m)
{
	var f, k, a, form, t, r = [], s;

	if (!(m.signatures instanceof Array))
		return esc(m.args || '');
	for (f = 0; f < m.signatures.length; f++) {
		form = m.signatures[f];
		s = '';
		for (k = 0; k < form.length; k++) {
			a = form[k];
			t = (a.type ? '<i>' + esc(a.type) + '</i> ' : '') + esc(a.name) + (a.rest ? '...' : '');
			if (a.default)
				t += '=' + (a.placeholder ? '<i>' + esc(a.default) + '</i>' : esc(a.default));
			if (a.optional)
				t = k === 0 ? '[' + t + ']' : '[,' + t + ']';
			if (k > 0)
				s += (a.optional || form[k - 1].optional) ? ' ' : ', ';
			s += t;
		}
		r.push(s);
	}
	return r.join(' or ');
}

// A description rendered from Markdown; a single paragraph comes back as
// bare inline HTML.
function md(s)
{
	return md_to_html(s);
}

// The same, as block-level HTML (a lone paragraph gets its <p>).
function md_block(s)
{
	var h = md_to_html(s);

	if (h === '' || /^<(p|ul|table)>/.test(h))
		return h;
	return '<p>' + h + '</p>';
}

// true when a description has nothing to show
function blank(desc)
{
	return desc === undefined || desc === null || /^\s*$/.test(desc);
}

// The members that get a row: aliases (alias_of set) are left out and
// collected by target name into <aliases> so the target's row can name them.
function visible(list, aliases)
{
	var i, rows = [];

	for (i = 0; i < list.length; i++) {
		if (list[i].alias_of) {
			if (!aliases[list[i].alias_of])
				aliases[list[i].alias_of] = [];
			aliases[list[i].alias_of].push(list[i].name);
		}
		else
			rows.push(list[i]);
	}
	return rows;
}

function also(names, suffix)
{
	var i, tts = [];

	if (!names)
		return '';
	for (i = 0; i < names.length; i++)
		tts.push('<tt>' + esc(names[i]) + suffix + '</tt>');
	return '<br><span class="also">also ' + tts.join(', ') + '</span>';
}

// Empty anchors named as the retired page named its sections (#bbs_object,
// #Socket_class, #msg_area.grp_list_array, #bbs_object_methods ...) so that
// existing links keep working.
function legacy_anchors(name, suffix)
{
	var base = String(name).replace(/ \(class\)$/, '_class').replace(/[^A-Za-z0-9_.]/g, '_'), kinds = ['object', 'class', 'array'], i, r = '';

	for (i = 0; i < kinds.length; i++)
		r += '<a name="' + base + '_' + kinds[i] + suffix + '"></a>';
	return r;
}

// The name the page shows for an object, with its kind: "bbs object",
// "User class", "msg_area.grp_list array"; the static part of a class,
// registered as "X (class)", is "X class object".
function object_label(ob)
{
	if (/ \(class\)$/.test(ob.name))
		return ob.name.replace(/ \(class\)$/, ' class object');
	return ob.name + ' ' + (ob.kind === 'class' || ob.kind === 'array' ? ob.kind : 'object');
}

// What a usage is prefixed with: the object name ("Socket.connect(...)"),
// minus a "(class)" or server qualifier; none for a global function.
function usage_prefix(name)
{
	var base = String(name).replace(/ \(.*\)$/, '');

	return base === 'global' ? '' : base + '.';
}

function render_object(ob, out)
{
	var j, p, m, since, nro, all_ro, mixed, names, has_type, has_desc, has_ver, parts, lines, props, meths, pal, mal, prefix;

	out.push('<section>' + legacy_anchors(ob.name, '') + '<h2 id="' + anchor_id(ob.name) + '">' + esc(object_label(ob))
	    + (ob.ver ? ' <span class="since">(since ' + version_text(ob.ver) + ')</span>' : '') + '</h2>');
	if (ob.desc)
		out.push(md_block(ob.desc));
	if (ob.ctor)
		out.push(md_block(ob.ctor).replace('<ul>', '<ul class="params">'));
	props = visible(ob.properties, pal = {});
	meths = visible(ob.methods, mal = {});
	if (props.length) {
		nro = 0;
		for (j = 0; j < props.length; j++)
			if (props[j].readonly)
				nro++;
		all_ro = nro === props.length;
		mixed = nro > 0 && !all_ro;
		has_type = has_desc = has_ver = false;
		for (j = 0; j < props.length; j++) {
			p = props[j];
			if (p.type)
				has_type = true;
			if (blank(p.desc) === false)
				has_desc = true;
			if (version_text(p.ver) !== '')
				has_ver = true;
		}
		out.push(legacy_anchors(ob.name, '_properties') + '<h3 id="' + anchor_id(ob.name) + '-properties">Properties' + (all_ro ? ' (all read-only)' : '') + '</h3><table><tr><th>Name</th>'
		    + (has_type ? '<th>Type</th>' : '') + (mixed ? '<th class="ro">R/O</th>' : '') + (has_ver ? '<th>Since</th>' : '') + (has_desc ? '<th>Description</th>' : '') + '</tr>');
		for (j = 0; j < props.length; j++) {
			p = props[j];
			out.push('<tr><td><tt>' + esc(p.name) + '</tt>' + also(pal[p.name], '') + '</td>' + (has_type ? '<td>' + esc(p.type || '') + '</td>' : '')
			    + (mixed ? '<td class="ro">' + (p.readonly ? '&bull;' : '') + '</td>' : '')
			    + (has_ver ? '<td>' + version_text(p.ver) + '</td>' : '') + (has_desc ? '<td>' + md(p.desc) + '</td>' : '') + '</tr>');
		}
		out.push('</table>');
	}
	if (meths.length) {
		has_type = has_desc = has_ver = false;
		for (j = 0; j < meths.length; j++) {
			m = meths[j];
			if (m.returns)
				has_type = true;
			if (blank(m.desc) === false)
				has_desc = true;
			if (version_text(m.ver) !== '')
				has_ver = true;
		}
		out.push(legacy_anchors(ob.name, '_methods') + '<h3 id="' + anchor_id(ob.name) + '-methods">Methods</h3><table><tr><th>Name</th>' + (has_type ? '<th>Returns</th>' : '') + '<th>Usage</th>'
		    + (has_ver ? '<th>Since</th>' : '') + (has_desc ? '<th>Description</th>' : '') + '</tr>');
		prefix = usage_prefix(ob.name);
		for (j = 0; j < meths.length; j++) {
			m = meths[j];
			out.push('<tr><td><tt>' + esc(m.name) + '</tt>' + also(mal[m.name], '()') + '</td>' + (has_type ? '<td>' + esc(m.returns || '') + '</td>' : '')
			    + '<td><tt>' + esc(prefix) + esc(m.name) + '(' + usage_html(m) + ')</tt></td>'
			    + (has_ver ? '<td>' + version_text(m.ver) + '</td>' : '') + (has_desc ? '<td>' + md(m.desc) + '</td>' : '') + '</tr>');
		}
		out.push('</table>');
	}
	if (ob.constants.length) {
		var groups = ob.constant_groups instanceof Array ? ob.constant_groups : [], grouped = {}, rest = [], g, tt = function (n) { return '<tt>' + esc(n) + '</tt>'; };

		if (groups.length === 0) {
			names = [];
			for (j = 0; j < ob.constants.length; j++)
				names.push(tt(ob.constants[j].name));
			out.push('<h3 id="' + anchor_id(ob.name) + '-constants">Constants</h3><p class="consts">' + names.join(', ') + '</p>');
		} else {
			out.push('<h3 id="' + anchor_id(ob.name) + '-constants">Constants</h3>');
			for (g = 0; g < groups.length; g++) {
				names = [];
				for (j = 0; j < groups[g].names.length; j++) {
					grouped[groups[g].names[j]] = true;
					names.push(tt(groups[g].names[j]));
				}
				out.push('<h4>' + esc(groups[g].title) + '</h4>' + md_block(groups[g].desc) + '<p class="consts">' + names.join(', ') + '</p>');
			}
			for (j = 0; j < ob.constants.length; j++)
				if (!grouped[ob.constants[j].name])
					rest.push(tt(ob.constants[j].name));
			if (rest.length)
				out.push('<h4>Other constants</h4><p class="consts">' + rest.join(', ') + '</p>');
		}
	}
	out.push('</section>');
}

// The registered object that a dotted name belongs under: its longest proper
// prefix, cut at a dot, that is itself an object; undefined when there is none.
function parent_name(name, known)
{
	var cut = name.lastIndexOf(".");
	while (cut > 0) {
		if (known[name.substring(0, cut)])
			return name.substring(0, cut);
		cut = name.lastIndexOf(".", cut - 1);
	}
	return undefined;
}

// The sections an object's page has, as [suffix, label] pairs; their ids are
// the object's id plus "-" and the suffix.
function member_sections(ob)
{
	var secs = [];

	if (visible(ob.properties, {}).length)
		secs.push(['properties', 'Properties']);
	if (visible(ob.methods, {}).length)
		secs.push(['methods', 'Methods']);
	if (ob.constants.length)
		secs.push(['constants', 'Constants']);
	return secs;
}

function nav_entry(name, children, by_name, out)
{
	var kids = children[name], secs = member_sections(by_name[name]), i, id = anchor_id(name);

	if (kids !== undefined || secs.length)
		out.push('<li class="collapsed"><button type="button" class="tg" aria-expanded="false" aria-label="Toggle ' + esc(name) + '"></button><a href="#'
		    + id + '">' + esc(object_label(by_name[name])) + '</a>');
	else
		out.push('<li><a href="#' + id + '">' + esc(object_label(by_name[name])) + '</a>');
	if (kids !== undefined || secs.length) {
		out.push('<ul>');
		for (i = 0; i < secs.length; i++)
			out.push('<li class="sec"><a href="#' + id + '-' + secs[i][0] + '">' + secs[i][1] + '</a></li>');
		for (i = 0; kids !== undefined && i < kids.length; i++)
			nav_entry(kids[i], children, by_name, out);
		out.push('</ul>');
	}
	out.push('</li>');
}

// One sidebar list: dotted names are nested under their registered parent, and
// the entries keep the order of <objects>.
function render_nav_list(objects, id, out)
{
	var known = {}, children = {}, tops = [], i, p;

	for (i = 0; i < objects.length; i++)
		known[objects[i].name] = objects[i];
	for (i = 0; i < objects.length; i++) {
		p = parent_name(objects[i].name, known);
		if (p === undefined)
			tops.push(objects[i].name);
		else {
			if (children[p] === undefined)
				children[p] = [];
			children[p].push(objects[i].name);
		}
	}
	out.push('<ul id="' + id + '">');
	for (i = 0; i < tops.length; i++)
		nav_entry(tops[i], children, known, out);
	out.push('</ul>');
}

// Sidebar: the registry's logical order, or alphabetical; the reader picks.
function render_nav(objects, out)
{
	out.push('<nav id="sidebar"><input id="filter" type="search" placeholder="Filter" autocomplete="off">'
	    + '<p class="order">Order: <select id="order"><option value="logical">Logical</option><option value="alpha">A-Z</option></select></p>'
	    + '<p class="expand"><button type="button" id="expand-all">Expand all</button> <button type="button" id="collapse-all">Collapse all</button></p>');
	render_nav_list(objects, 'nav-logical', out);
	render_nav_list(sorted_objects(objects), 'nav-alpha', out);
	out.push('</nav>');
}

// Entries with children start collapsed; [+]/[-] opens and closes one, and the
// entry named in the URL is opened.
var COLLAPSE_SCRIPT = '(function () {'
    + 'var bar = document.getElementById("sidebar");'
    + 'function set_li(li, open) { li.className = open ? "" : "collapsed"; li.firstChild.setAttribute("aria-expanded", open ? "true" : "false"); }'
    + 'function all(open) {'
    + 'var lis = bar.getElementsByTagName("li"), j;'
    + 'for (j = 0; j < lis.length; j++) if (lis[j].firstChild.className === "tg") set_li(lis[j], open);'
    + '}'
    + 'bar.addEventListener("click", function (e) {'
    + 'var t = e.target;'
    + 'if (t.id === "expand-all") all(true);'
    + 'else if (t.id === "collapse-all") all(false);'
    + 'else if (t.className === "tg") set_li(t.parentNode, t.parentNode.className === "collapsed");'
    + '});'
    + 'function reveal() {'
    + 'var links = bar.getElementsByTagName("a"), j, node;'
    + 'for (j = 0; j < links.length; j++) {'
    + 'if (!location.hash || links[j].getAttribute("href") !== location.hash) continue;'
    + 'for (node = links[j].parentNode; node && node !== bar; node = node.parentNode)'
    + 'if (node.tagName === "LI" && node.className === "collapsed") set_li(node, true);'
    + '}}'
    + 'reveal(); window.addEventListener("hashchange", reveal);'
    + '})();';

// Shows the chosen sidebar list and remembers the choice in the browser.
var ORDER_SCRIPT = '(function () {'
    + 'var sel = document.getElementById("order"), lists = { logical: document.getElementById("nav-logical"), alpha: document.getElementById("nav-alpha") }, key = "jsobjs-order", cur = "logical";'
    + 'try { cur = window.localStorage.getItem(key) || cur; } catch (e) {}'
    + 'if (!lists[cur]) cur = "logical";'
    + 'function show(v) { for (var k in lists) lists[k].style.display = k === v ? "" : "none"; }'
    + 'sel.value = cur; show(cur);'
    + 'sel.addEventListener("change", function () { show(sel.value); try { window.localStorage.setItem(key, sel.value); } catch (e) {} });'
    + '})();';

// Hides the sidebar entries and the object sections that do not contain the
// text typed in the filter box.  The index is the page itself.
var FILTER_SCRIPT = '(function () {'
    + 'var box = document.getElementById("filter"), links = document.querySelectorAll("#sidebar a");'
    + 'box.addEventListener("input", function () {'
    + 'var q = box.value.toLowerCase(), secs = document.getElementsByTagName("section"), i, j, hit, id, node, h;'
    + 'document.getElementById("sidebar").className = q ? "filtering" : "";'
    + 'for (j = 0; j < links.length; j++) links[j].parentNode.style.display = q ? "none" : "";'
    + 'for (i = 0; i < secs.length; i++) {'
    + 'id = secs[i].getElementsByTagName("h2")[0].id;'
    + 'hit = !q || secs[i].textContent.toLowerCase().indexOf(q) >= 0;'
    + 'secs[i].style.display = hit ? "" : "none";'
    + 'if (!hit || !q) continue;'
    + 'for (j = 0; j < links.length; j++) {'
    + 'h = links[j].getAttribute("href");'
    + 'if (h !== "#" + id && h !== "#" + id + "-properties" && h !== "#" + id + "-methods" && h !== "#" + id + "-constants") continue;'
    + 'for (node = links[j].parentNode; node && node.id !== "sidebar"; node = node.parentNode)'
    + 'if (node.tagName === "LI") node.style.display = "";'
    + '}}});'
    + '})();';

// An object with no description, no construction text and no members has
// nothing to show (e.g. the registry's placeholder for a class object).
function has_content(ob)
{
	return Boolean(ob.desc) || Boolean(ob.ctor) || visible(ob.properties, {}).length > 0 || visible(ob.methods, {}).length > 0 || ob.constants.length > 0;
}

function render(doc)
{
	var out = [], objects = [], i;

	for (i = 0; i < doc.objects.length; i++)
		if (has_content(doc.objects[i]))
			objects.push(doc.objects[i]);

	anchor_ids = {};
	out.push('<!DOCTYPE html>\n<html lang="en"><head><meta charset="utf-8">'
	    + '<title>Synchronet JavaScript Object Model Reference</title>'
	    + '<style>body{font:14px sans-serif;margin:1em}table{border-collapse:collapse;width:100%}'
	    + 'td,th{border:1px solid #ccc;padding:3px 6px;vertical-align:top;text-align:left}'
	    + 'h2{border-top:2px solid #888;margin-top:2em}.since,.ro{color:#777;font-size:90%}th.ro,td.ro{text-align:center}th.ro{white-space:nowrap}.also{color:#777;font-size:90%}ul.params{margin-left:1.5em}ul.params li{margin:2px 0}'
	    + '#sidebar{position:fixed;top:0;left:0;bottom:0;width:15em;overflow:auto;padding:.5em;background:#f4f4f4;font-size:90%}'
	    + '#sidebar .order{margin:.5em 0}#sidebar li{list-style:none;position:relative;padding-left:1.3em}#sidebar .tg{position:absolute;left:0;top:.15em;width:1.3em;height:1.3em;border:0;background:none;cursor:pointer;padding:0}#sidebar .tg::before{content:"";position:absolute;left:.35em;top:.3em;border-left:.45em solid #555;border-top:.3em solid transparent;border-bottom:.3em solid transparent}#sidebar li:not(.collapsed)>.tg::before{transform:rotate(90deg)}#sidebar .tg:hover::before{border-left-color:#000}#sidebar .expand button{border:0;background:none;color:#00e;text-decoration:underline;cursor:pointer;padding:0;font:inherit}#sidebar li.collapsed>ul{display:none}#sidebar.filtering li.collapsed>ul{display:block}#sidebar ul{list-style:none;padding-left:.4em;margin:0}#sidebar>ul{padding-left:0}#filter{width:100%;box-sizing:border-box}'
	    + 'main{margin-left:16em}</style></head><body>');
	render_nav(objects, out);
	out.push('<main><h1>Synchronet JavaScript Object Model Reference</h1>');
	out.push('<p>Generated for <b>Synchronet v' + esc(doc.sbbs_version) + '</b>'
	    + (doc.git_hash ? ', ' + esc(doc.git_branch || '') + '/' + esc(doc.git_hash) + (doc.git_date ? ' (' + esc(doc.git_date) + ')' : '') : '') + '</p>');
	out.push('<ul class="legend"><li>Property and method version numbers (when available) in the Since columns indicate the Synchronet version when the item was added or modified.'
	    + '<li>Optional method arguments are specified in <tt>[brackets]</tt> in the usage.'
	    + "<li>Method arguments are positional, unless the method's description says that they are matched by type: to give an optional argument, give the ones before it too (e.g. with their default values)."
	    + '<li>Method argument <i>types</i> (e.g. bool, string, number, object) are specified in <tt><i>italics</i></tt> in the usage: <tt><i>number|string</i></tt> is either type, <tt><i>any</i></tt> is any type.'
	    + "<li>Methods documented as returning 'void' will always return <tt>undefined</tt>."
	    + "<li>Methods documented as returning 'undefined' may return one of multiple value types.</ul>");
	for (i = 0; i < objects.length; i++)
		render_object(objects[i], out);
	out.push('</main><script>' + FILTER_SCRIPT + ORDER_SCRIPT + COLLAPSE_SCRIPT + '</script></body></html>');
	return out.join("\n");
}

// Usage: jsexec jsobjs_html.js <registry.json> <out.html>
// The registry JSON is written by "jsdocdump -o".  Returns the exit status:
// 0 on success, 1 (with a message) on any input it does not accept.
function main(args)
{
	var f, text, doc, out;

	if (args.length < 2) {
		print("usage: jsexec jsobjs_html.js <registry.json> <out.html>");
		return 1;
	}
	f = new File(args[0]);
	if (!f.open("r")) {
		print("jsobjs_html: cannot open " + args[0]);
		return 1;
	}
	text = f.read(f.length);
	f.close();
	try {
		doc = JSON.parse(text);
	} catch (e) {
		print("jsobjs_html: " + args[0] + " is not valid JSON: " + e);
		return 1;
	}
	if (doc === null || typeof doc !== "object" || doc.format !== 2) {
		print("jsobjs_html: " + args[0] + " is not registry format 2");
		return 1;
	}
	if (doc.markup !== "markdown") {
		print("jsobjs_html: unsupported description markup '" + doc.markup + "' (expected markdown)");
		return 1;
	}
	if (!(doc.objects instanceof Array)) {
		print("jsobjs_html: " + args[0] + " has no objects array");
		return 1;
	}
	out = new File(args[1]);
	if (!out.open("wb")) {
		print("jsobjs_html: cannot create " + args[1]);
		return 1;
	}
	out.write(render(doc));
	out.close();
	print("jsobjs_html: wrote " + args[1] + " (" + doc.objects.length + " objects)");
	return 0;
}

if (typeof JSOBJS_HTML_NO_MAIN === "undefined")
	exit(main(argv));
