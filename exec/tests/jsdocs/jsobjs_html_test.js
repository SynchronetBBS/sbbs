// jsobjs_html_test.js -- tests for exec/jsobjs_html.js, the generator that
// turns the jsdocdump JSON into the object model reference page.
// Run: jsexec -n exec/tests/jsdocs/jsobjs_html_test.js [<path-to-jsdocdump> [<old-page.html>]]
//
// With the path to a BUILD_JSDOCS jsdocdump, the parity test also runs: it
// generates the page from the real registry and compares its objects and
// members with the legacy-format page given as the second argument (the
// pre-generator docs/jsobjs.html, or nix.synchro.net/jsobjs.html); without
// both arguments that part is skipped.
//
// SpiderMonkey 1.8.5: no let/const, no arrow functions, no Object.keys().

var checks = 0;
var failures = 0;

function check(cond, what)
{
	checks++;
	if (!cond) {
		failures++;
		print("FAIL: " + what);
	}
}

function count(text, needle)
{
	return text.split(needle).length - 1;
}

var JSOBJS_HTML_NO_MAIN = true;
load(js.exec_dir + "../../load/jsdocs_markdown.js");
load(js.exec_dir + "../../jsobjs_html.js");

function fixture()
{
	return {
		format: 2, markup: "markdown", generator: "jsdocdump", sbbs_version: "3.22a", git_branch: "master", git_hash: "ac42c4ab83", git_date: "Dec 09 2026 00:04",
		objects: [
			{ name: "User", desc: "A `user` account", ver: 31100, ctor: null,
			  properties: [
				{ name: "alias", readonly: false, enumerable: true, ver: 31100, desc: "User's alias" },
				{ name: "nodesc", readonly: true, enumerable: true, ver: 0, desc: null },
				{ name: "ro_text", readonly: true, enumerable: true, ver: 0, type: "string", desc: "Fixed value" },
				{ name: "rw_text", readonly: false, enumerable: true, ver: 0, type: "number", desc: "Odd flag, *emphasized* and **strong** with a [link](#User)" }],
			  methods: [
				{ name: "sigs", nargs: 3, returns: "", ver: 0, desc: "x", args: "ignored text",
				  signatures: [[{ name: "a", type: "bool", optional: true, default: "false", placeholder: false, rest: false }, { name: "b", type: "string|number", optional: false, rest: false }, { name: "c", type: "", optional: true, default: "current", placeholder: true, rest: false }, { name: "d", type: "", optional: true, rest: true }], [{ name: "o", type: "object", optional: false, rest: false }]] },
				{ name: "a<b", nargs: 1, returns: "bool", args: "number x&y", signatures: [[{ name: "x&y", type: "number", optional: false, rest: false }]], desc: "`ok` and 1 < 2 & 3", ver: 0 },
				{ name: "later", nargs: 0, returns: "void", args: "", desc: "newer", ver: 31101 }],
			  constants: [{ name: "LOG_ERR" }, { name: "LOG_INFO" }],
			  constant_groups: [{ title: "Log levels", desc: "Severity values, most severe first", names: ["LOG_ERR"] }] },
			{ name: "User.stats", desc: "Statistics", ver: 31100, ctor: null,
			  properties: [{ name: "logons", readonly: true, enumerable: true, ver: 31100, type: "number", desc: "Logons" }],
			  methods: [], constants: [] },
			{ name: "Bare", kind: "class", desc: "Nothing to show but names and types", ver: 0, ctor: "To create a new Bare object: `var b = new Bare()`",
			  properties: [
				{ name: "bare_a", readonly: false, enumerable: true, ver: 0, type: "number", desc: null },
				{ name: "bare_b", readonly: false, enumerable: true, ver: 0, type: "string", desc: "" }],
			  methods: [{ name: "bare_m", nargs: 0, returns: "", args: "", desc: null, ver: 0 }], constants: [] },
			{ name: "Plain", kind: "array", desc: "Descriptions only", ver: 0, ctor: "To create a new Plain object: `var p = new Plain(a)`\n\n- *a* (optional) = the first\n- *b* (optional) = the second",
			  properties: [{ name: "plain_a", readonly: false, enumerable: true, ver: 0, desc: "First" },
				{ name: "plain_old", readonly: false, enumerable: true, ver: 0, desc: null, alias_of: "plain_a" }],
			  methods: [{ name: "plain_m", nargs: 0, returns: "", args: "", desc: "Does it", ver: 0 },
				{ name: "plain_m_old", nargs: 0, returns: "alias", args: null, desc: null, ver: 0, alias_of: "plain_m" }], constants: [] },
			{ name: "Widget (class)", desc: "A class with a method", ver: 0, ctor: null, properties: [],
			  methods: [{ name: "spin", nargs: 1, returns: "number", args: "[number turns=1]", signatures: [[{ name: "turns", type: "number", optional: true, default: "1", placeholder: false, rest: false }]], desc: "Spin it", ver: 31100 }], constants: [] },
			{ name: "Hollow (class)", desc: null, ver: 0, ctor: null, properties: [], methods: [], constants: [] },
			{ name: "Empty", desc: "Header only", ver: 0, ctor: null, properties: [], methods: [], constants: [] },
			{ name: "Orphan.child", desc: "Parent not registered", ver: 0, ctor: null, properties: [], methods: [], constants: [{ name: "PLAIN_A" }, { name: "PLAIN_B" }] },
			{ name: "global", desc: "Global functions", ver: 0, ctor: null,
			  properties: [], methods: [{ name: "exit", nargs: 0, returns: "void", args: "", desc: "Exit", ver: 31100 }],
			  constants: [] }
		]
	};
}

// version_text
check(version_text(31100) === "v3.11", "version_text(31100) is v3.11");
check(version_text(31101) === "v3.11b", "version_text(31101) is v3.11b (revision 1 is the letter b)");
check(version_text(31702) === "v3.17c", "version_text(31702) is v3.17c");
check(version_text(30905) === "v3.09f", "version_text(30905) is v3.09f");
check(version_text(0) === "", "version_text(0) is empty");
check(version_text(undefined) === "", "version_text(undefined) is empty");

var page = render(fixture());

// one section per object, unique anchors
check(count(page, "<h2 id=") === 8, "one h2 per object");
check(page.indexOf('<h2 id="Bare">Bare class') >= 0 && page.indexOf('<h2 id="Plain">Plain array') >= 0 && page.indexOf('<h2 id="Empty">Empty object') >= 0, "a heading names the object's kind");
check(page.indexOf('<h2 id="Widget__class_">Widget class object') >= 0, "a (class) object is the class object");
check(page.indexOf('<a href="#Bare">Bare class</a>') >= 0 && page.indexOf('<a href="#global">global object</a>') >= 0, "the sidebar names the kind too");
check(page.indexOf("Hollow") < 0, "an object with no description and nothing to list is left off the page and out of the index");
check(anchor_id("User.stats") !== anchor_id("User"), "dotted name has its own anchor");
var ids = {}, m, re = /<h2 id="([^"]*)"/g, dup = false;
while ((m = re.exec(page)) !== null) {
	if (ids[m[1]])
		dup = true;
	ids[m[1]] = true;
}
check(!dup, "every object anchor is unique");
check(anchor_id("a b") === "a_b", "anchor_id replaces characters outside [A-Za-z0-9_.-]");

// null / zero values render as nothing
check(page.indexOf("null") < 0, "no 'null' text in the page");
check(page.indexOf("v0") < 0, "no 'v0' text in the page");

// escaping: names and args are escaped, descriptions pass through
check(page.indexOf("a&lt;b") >= 0, "method name is escaped");
check(page.indexOf("(<i>number</i> x&amp;y)") >= 0, "a method usage is rendered from its signature, escaped, with the type in italics");
check(page.indexOf("<tt>ok</tt> and 1 &lt; 2 &amp; 3") >= 0, "a description is rendered from Markdown and its prose is escaped");
check(page.indexOf("a<b") < 0, "no unescaped method name");
check(page.indexOf("<td><tt>sigs</tt></td><td></td><td><tt>User.sigs(") >= 0, "a method row has a name-only cell followed by the usage cell");
check(page.indexOf("<tt>Widget.spin([<i>number</i> turns=1])</tt>") >= 0, "a class method's usage is prefixed with the class name, without \" (class)\"");
check(page.indexOf("<tt>exit()</tt>") >= 0 && page.indexOf("global.exit") < 0, "a global function's usage has no object prefix");
check(page.indexOf("<tt>User.sigs([<i>bool</i> a=false] <i>string|number</i> b [,c=<i>current</i>] [,d...] or <i>object</i> o)</tt>") >= 0, "a usage with optionals, a union, a placeholder default, a rest argument and an overload");
check(page.indexOf("ignored text") < 0, "the usage comes from the signatures, not the args text");

// a header-only object has no tables of its own
var empty = page.substring(page.indexOf('<h2 id="Empty"'));
var next = empty.indexOf("<h2", 5);
if (next >= 0)
	empty = empty.substring(0, next);
check(empty.indexOf("<table") < 0, "header-only object renders no table");
check(empty.indexOf("Header only") >= 0, "header-only object renders its description");

// read-only: a column only when a table mixes read-only and writable properties;
// a table where every property is read-only says so in its heading
var stats_sect = page.substring(page.indexOf('<h2 id="User.stats"'));
var user_sect = page.substring(page.indexOf('<h2 id="User"'));
user_sect = user_sect.substring(0, user_sect.indexOf('<h2 id="User.stats"'));
check(user_sect.indexOf('<th class="ro">R/O</th>') >= 0, "a table with both kinds of property has an R/O column");
check(stats_sect.indexOf('<th class="ro">R/O</th>') < 0, "a table of only read-only properties has no R/O column");
check(stats_sect.indexOf("Properties (all read-only)") >= 0, "its heading says all read-only");
check(user_sect.indexOf("Properties (all read-only)") < 0, "a mixed table's heading does not");
check(page.indexOf("read-only</span>") < 0, "no 'read-only' tag beside property names");
check(page.indexOf("Fixed value</td>") >= 0, "the READ ONLY suffix is dropped from a read-only property's description");
check(page.indexOf("Odd flag, <i>emphasized</i> and <b>strong</b> with a <a href=\"#User\">link</a>") >= 0, "inline Markdown in a property description is rendered");
check(user_sect.indexOf("<th>Name</th><th>Type</th><th class=\"ro\">R/O</th><th>Since</th><th>Description</th>") >= 0, "a mixed table's header is Name, Type, R/O, Since, Description");
check(stats_sect.indexOf("<th>Name</th><th>Type</th><th>Since</th><th>Description</th>") >= 0, "an all-read-only table's header is Name, Type, Since, Description");
check(user_sect.indexOf("<tt>ro_text</tt></td><td>string</td>") >= 0, "a typed property shows its type in the second cell");
check(user_sect.indexOf("<tt>rw_text</tt></td><td>number</td>") >= 0, "a second typed property shows its type");
check(user_sect.indexOf("<tt>nodesc</tt></td><td></td>") >= 0, "an untyped property has an empty type cell");
check(page.indexOf("<th>Returns</th><th>Type</th>") < 0 && page.indexOf("<th>Method</th><th>Type</th>") < 0, "method tables have no Type column");
check(count(user_sect, "&bull;") === 2, "one bullet per read-only property in a mixed table (nodesc, ro_text)");
check(count(page, "&bull;") === 2, "no bullets in the all-read-only table");

// an object heading says when the object appeared
check(/<h2 id="[^"]*">[^<]*<span class="since">\(since v3\.\d+[a-z]?\)<\/span><\/h2>/.test(page), "object heading reads (since vX.YY)");

// page header
check(page.indexOf("<title>Synchronet JavaScript Object Model Reference</title>") >= 0, "the page title");
check(page.indexOf("<h1>Synchronet JavaScript Object Model Reference</h1>") >= 0, "the page heading");
var legend = page.substring(page.indexOf('<ul class="legend">'), page.indexOf("</ul>", page.indexOf('<ul class="legend">')));
check(legend.indexOf("version numbers") >= 0 && legend.indexOf("[brackets]") >= 0 && legend.indexOf("arguments are positional") >= 0 && legend.indexOf("<i>italics</i>") >= 0 && legend.indexOf("'void'") >= 0 && legend.indexOf("'undefined'") >= 0, "the legend explains versions, optional and positional arguments, types and void/undefined");
check(page.indexOf('<p>Generated for') < page.indexOf('<ul class="legend">') && page.indexOf('<ul class="legend">') < page.indexOf('<h2 id="'), "the legend follows the header and precedes the objects");
check(page.indexOf("<p>Generated for <b>Synchronet v3.22a</b>, master/ac42c4ab83 (Dec 09 2026 00:04)</p>") >= 0, "the header names the version, branch, commit and date");
check(page.indexOf("jsdocdump") < 0, "the header does not name the generator");
var nogit = fixture();
delete nogit.git_branch; delete nogit.git_hash; delete nogit.git_date;
check(render(nogit).indexOf("<p>Generated for <b>Synchronet v3.22a</b></p>") >= 0, "without git information the header is just the version");
// the R/O heading is centered like its cells
check(page.indexOf("th.ro,td.ro{text-align:center}") >= 0, "the R/O heading and cells are centered by the same rule");
check(page.indexOf("th.ro{white-space:nowrap}") >= 0, "the R/O heading does not wrap in its narrow column");
function section_of(html, name)
{
	var i = html.indexOf('<h2 id="' + name + '"');
	return i < 0 ? "" : html.substring(i, html.indexOf("</section>", i));
}
// anchors of the retired page (#bbs_object, #Socket_class, #bbs_object_methods ...) still work
var us = page.substring(page.indexOf('<section><a name="User_object">'), page.indexOf("</section>", page.indexOf('<section><a name="User_object">')));
check(us.indexOf('<a name="User_object"></a><a name="User_class"></a><a name="User_array"></a>') >= 0, "an object has the retired object and class anchors");
check(us.indexOf('<a name="User_object_properties"></a><a name="User_class_properties"></a><a name="User_array_properties"></a>') >= 0, "its properties table has the retired anchors");
check(us.indexOf('<a name="User_object_methods"></a><a name="User_class_methods"></a><a name="User_array_methods"></a>') >= 0, "its methods table has the retired anchors");
check(render({ format: 2, markup: "markdown", sbbs_version: "3.22a", objects: [{ name: "Foo (class)", desc: "d", ver: 0, ctor: null, properties: [], methods: [], constants: [] }] }).indexOf('<a name="Foo_class_object"></a>') >= 0, "an object named 'X (class)' keeps the retired X_class_object anchor");
// class construction text: the example line, then one bullet per parameter
var plain_sect = section_of(page, "Plain");
check(plain_sect.indexOf("<p>To create a new Plain object: <tt>var p = new Plain(a)</tt></p>") >= 0, "the construction example is its own paragraph");
check(plain_sect.indexOf('<ul class="params"><li><i>a</i> (optional) = the first</li><li><i>b</i> (optional) = the second</li></ul>') >= 0, "construction parameters are a bulleted list without the leading where");
check(section_of(page, "Bare").indexOf("<p>To create a new Bare object: <tt>var b = new Bare()</tt></p>") >= 0 && section_of(page, "Bare").indexOf('class="params"') < 0, "a construction line with no parameters has no list");
// aliases are not rows of their own; the target's row names them
var al = section_of(page, "Plain");
check(al.indexOf("<td><tt>plain_old</tt>") < 0 && al.indexOf("<td><tt>plain_m_old(") < 0, "alias members have no rows of their own");
check(al.indexOf('<tt>plain_a</tt><br><span class="also">also <tt>plain_old</tt></span>') >= 0, "a property row names its alias");
check(al.indexOf('<tt>plain_m</tt><br><span class="also">also <tt>plain_m_old()</tt></span>') >= 0, "a method row names its alias");
// a column whose cells are all blank is left out
var bare_sect = section_of(page, "Bare");
var plain_sect = page.substring(page.indexOf('<h2 id="Plain"'));
plain_sect = plain_sect.substring(0, plain_sect.indexOf("</section>"));
check(bare_sect.indexOf("<tr><th>Name</th><th>Type</th></tr>") >= 0, "a property table with no descriptions or versions has only Name and Type");
check(bare_sect.indexOf("<th>Description</th>") < 0 && bare_sect.indexOf("<th>Since</th>") < 0, "its blank Description and Since columns are gone");
check(bare_sect.indexOf("<tr><th>Name</th><th>Usage</th></tr>") >= 0, "a method table with no returns, descriptions or versions has only the Name and Usage columns");
check(bare_sect.indexOf("<tr><td><tt>bare_a</tt></td><td>number</td></tr>") >= 0, "a row has only the cells of the remaining columns");
check(plain_sect.indexOf("<tr><th>Name</th><th>Description</th></tr>") >= 0, "a property table with no types or versions has only Name and Description");
check(plain_sect.indexOf("<tr><th>Name</th><th>Usage</th><th>Description</th></tr>") >= 0, "a method table with only descriptions has Name, Usage and Description");
check(user_sect.indexOf("<th>Type</th>") >= 0 && user_sect.indexOf("<th>Since</th>") >= 0, "a table with values in every column keeps them all");
// since column and constants
check(page.indexOf("v3.11b") >= 0, "method version v3.11b is shown");
check(page.indexOf("v3.11.1") < 0, "no invented patch number");
check(page.indexOf("LOG_ERR") >= 0, "constants are listed");
check(page.indexOf('<h4>Log levels</h4><p>Severity values, most severe first</p><p class="consts"><tt>LOG_ERR</tt></p>') >= 0, "a constant group has a heading, a description and its names");
check(page.indexOf('<h4>Other constants</h4><p class="consts"><tt>LOG_INFO</tt></p>') >= 0, "constants outside every group follow under Other constants");
check(page.indexOf('<h3 id="Orphan.child-constants">Constants</h3><p class="consts"><tt>PLAIN_A</tt>, <tt>PLAIN_B</tt></p>') >= 0, "an object without groups lists its constants by name, separated by commas");
check(page.indexOf("LOG_ERR</tt>=") < 0 && page.indexOf("=3") < 0 && page.indexOf("=6") < 0, "constants' values are not shown");

// the page body follows the order of the JSON (the registry's logical order)
check(page.indexOf('<h2 id="User"') < page.indexOf('<h2 id="Bare"') && page.indexOf('<h2 id="Bare"') < page.indexOf('<h2 id="global"'),
    "objects are listed in the order of the JSON");

// sidebar
var nav = page.substring(page.indexOf('<nav id="sidebar">'), page.indexOf("</nav>")).replace(/\n/g, "");
check(nav.indexOf('<nav id="sidebar">') === 0, "page has a sidebar");
check(count(nav, '<a href="#') - count(nav, 'class="sec"') === 16, "sidebar links every object once in each of its two orders");
var nav_logical = nav.substring(nav.indexOf('<ul id="nav-logical">'), nav.indexOf('<ul id="nav-alpha">'));
var nav_alpha = nav.substring(nav.indexOf('<ul id="nav-alpha">'));
check(nav.indexOf('<ul id="nav-logical">') > 0 && nav.indexOf('<ul id="nav-logical">') < nav.indexOf('<ul id="nav-alpha">'), "the sidebar has a logical list followed by an alphabetical one");
check(count(nav_logical, '<a href="#') - count(nav_logical, 'class="sec"') === 8 && count(nav_alpha, '<a href="#') - count(nav_alpha, 'class="sec"') === 8, "each sidebar list links every object once");
check(nav_logical.indexOf('href="#User"') < nav_logical.indexOf('href="#Bare"') && nav_logical.indexOf('href="#Bare"') < nav_logical.indexOf('href="#global"'),
    "the logical list follows the order of the JSON");
var alpha_order = [ "global", "Bare", "Empty", "Orphan.child", "Plain", "User" ], alpha_pos = -1, alpha_ok = true;
for (var ao = 0; ao < alpha_order.length; ao++) {
	var apos = nav_alpha.indexOf('<a href="#' + alpha_order[ao] + '">');
	if (apos <= alpha_pos)
		alpha_ok = false;
	alpha_pos = apos;
}
check(alpha_ok, "the alphabetical list is global first, then by name");
check(nav.indexOf('<select id="order">') > 0 && nav.indexOf('value="logical"') > 0 && nav.indexOf('value="alpha"') > 0, "the sidebar has an order selector");
check(nav.indexOf('<select id="order">') < nav.indexOf('<ul id="nav-logical">'), "the order selector precedes the lists");
check(nav.indexOf('href="#' + anchor_id("User.stats") + '"') > nav.indexOf('<a href="#User">'), "User.stats follows User in the sidebar");
var user_li = nav.substring(nav.indexOf('<a href="#User">'));
user_li = user_li.substring(0, user_li.indexOf("</ul></li>") + 10);
check(user_li.indexOf('href="#User.stats"') > 0, "User.stats is nested inside the User entry");
check(nav.indexOf('</li><li class="collapsed"><button type="button" class="tg" aria-expanded="false" aria-label="Toggle Orphan.child"></button><a href="#Orphan.child">') > 0
    && nav_logical.indexOf('<li class="sec"><a href="#User-properties">') < nav_logical.indexOf('<a href="#User.stats">'),
    "a dotted name without a registered parent is a top-level entry");
// every sidebar entry has the same gutter, so names line up with or without a toggle
check(page.indexOf("#sidebar li{list-style:none;position:relative;padding-left:1.3em}") >= 0, "entries with and without a toggle share one gutter");
check(page.indexOf('<button type="button" id="expand-all">') > 0 && page.indexOf('<button type="button" id="collapse-all">') > 0
    && page.indexOf("expand-all") < page.indexOf('<ul id="nav-logical">'), "expand-all and collapse-all buttons precede the lists");
// the index starts collapsed: only entries with children get a toggle
check(nav_logical.indexOf('<li class="collapsed"><button type="button" class="tg" aria-expanded="false" aria-label="Toggle User"></button><a href="#User">') >= 0,
    "an entry with children starts collapsed with a toggle button");
check(nav.indexOf("[+]") < 0 && nav.indexOf("[-]") < 0, "the toggle is drawn by the stylesheet, not by text");
check(nav_logical.indexOf('<li><a href="#Empty">') >= 0 && nav_logical.indexOf('<li><a href="#Bare">') < 0, "an entry with no children and nothing to list has no toggle");
// properties, methods and constants are index entries of their own, ahead of child objects
var user_nav = nav_logical.substring(nav_logical.indexOf('<a href="#User">'), nav_logical.indexOf('<a href="#MsgBase">') > 0 ? nav_logical.indexOf('<a href="#MsgBase">') : nav_logical.indexOf('<a href="#Bare">'));
check(user_nav.indexOf('<li class="sec"><a href="#User-properties">Properties</a></li>') > 0
    && user_nav.indexOf('<li class="sec"><a href="#User-methods">Methods</a></li>') > user_nav.indexOf('#User-properties')
    && user_nav.indexOf('<li class="sec"><a href="#User-constants">Constants</a></li>') > user_nav.indexOf('#User-methods')
    && user_nav.indexOf('<a href="#User.stats">') > user_nav.indexOf('#User-constants'), "an object lists its Properties, Methods and Constants entries before its child objects");
check(nav_logical.indexOf('#Empty-') < 0 && nav_logical.indexOf('#Bare-properties') > 0 && nav_logical.indexOf('#Bare-methods') > 0 && nav_logical.indexOf('#Bare-constants') < 0,
    "an object lists only the sections it has");
check(page.indexOf('<h3 id="User-properties">Properties') >= 0 && page.indexOf('<h3 id="User-methods">Methods</h3>') >= 0 && page.indexOf('<h3 id="User-constants">Constants</h3>') >= 0,
    "each section heading carries the id its index entry links to");
check(page.indexOf("li.collapsed>ul{display:none}") >= 0 && page.indexOf("#sidebar.filtering li.collapsed>ul{display:block}") >= 0, "collapsed children are hidden, except while filtering");
check(page.indexOf('"tg"') > 0 && page.indexOf("location.hash") > 0 && page.indexOf("aria-expanded") > 0, "the script toggles an entry and opens the one in the URL");
check(page.indexOf('<input id="filter"') > 0, "page has a filter box");

// self-contained
check(page.indexOf("http://") < 0 && page.indexOf("https://") < 0, "page has no external URL");
check(page.indexOf("<link") < 0 && page.indexOf("<script src") < 0, "page loads no external resource");
var script = page.substring(page.indexOf("<script>"), page.indexOf("</script>"));
check(script.indexOf('node.tagName === "LI") node.style.display = ""') > 0, "a filter hit also shows its ancestor sidebar entries");
check(script.length > 0, "page has an inline script");
check(script.indexOf("localStorage") > 0 && script.indexOf("nav-logical") > 0 && script.indexOf("nav-alpha") > 0, "the script switches the lists and remembers the choice");
check(script.indexOf("User") < 0 && script.indexOf("global") < 0 && script.indexOf("Empty") < 0, "the script holds no object names");

// main()
var tmp = system.temp_dir + "jsobjs_html_test_" + system.timer.toFixed(0).replace(/\./g, "") + "_";
function write_file(name, text)
{
	var f = new File(name);
	f.open("w");
	f.write(text);
	f.close();
}
function read_file(name)
{
	var f = new File(name), s;
	if (!f.open("r"))
		return undefined;
	s = f.read(f.length);
	f.close();
	return s;
}
write_file(tmp + "ok.json", JSON.stringify(fixture()));
write_file(tmp + "format2.json", JSON.stringify({ format: 1, markup: "markdown", objects: [] }));
write_file(tmp + "markup.json", JSON.stringify({ format: 2, markup: "html-legacy", objects: [] }));
write_file(tmp + "bad.json", "{ not json");
check(main([tmp + "ok.json", tmp + "ok.html"]) === 0, "main returns 0 for a valid registry");
var written = read_file(tmp + "ok.html");
check(written !== undefined && written.indexOf("<!DOCTYPE html>") === 0, "main writes a page that begins with the doctype");
check(main([tmp + "format2.json", tmp + "f2.html"]) === 1, "main rejects format 1");
check(read_file(tmp + "f2.html") === undefined, "no output file for format 1");
check(main([tmp + "markup.json", tmp + "mk.html"]) === 1, "main rejects markup other than markdown");
check(main([tmp + "bad.json", tmp + "bad.html"]) === 1, "main rejects unparsable JSON");
check(read_file(tmp + "bad.html") === undefined, "no output file for unparsable JSON");
check(main([tmp + "missing.json", tmp + "m.html"]) === 1, "main rejects a missing input file");
check(main([tmp + "ok.json"]) === 1, "main rejects a missing output argument");
var names = ["ok.json", "format2.json", "markup.json", "bad.json", "ok.html"], k;
for (k = 0; k < names.length; k++)
	file_remove(tmp + names[k]);


// ---- parity with a legacy-format page ----

// Objects the old page has that the registry does not (yet); a name also
// exempts the objects nested under it ("a" covers "a.b").
var KNOWN_MISSING_OBJECTS = {};
// The old page had an empty "class object" heading for these; the registry
// keeps the placeholder and the generator leaves an object with nothing to
// show off the page (their static members are objects of their own).
(function () {
	var n = [ "MsgBase", "FileBase", "CryptContext", "CryptKeyset", "CryptCert" ], i;
	for (i = 0; i < n.length; i++)
		KNOWN_MISSING_OBJECTS[n[i] + " (class)"] = "empty class-object heading";
})();

// Members of registered objects that the old page lists and the registry does
// not; keyed "object:kind:member".
var KNOWN_MISSING_MEMBERS = {};

function known_missing(object, kind, members, reason)
{
	var i;
	for (i = 0; i < members.length; i++)
		KNOWN_MISSING_MEMBERS[object + ":" + kind + ":" + members[i]] = reason;
}

// These need doc-only registry entries (#1485 proposal step 1): the run-time
// code creates them with JS_DefineProperty or adds them from a host table.
known_missing("SQLiteTable.columns", "properties", ["foreign_keys"], "stray row after the end of the table on the previous page");

function missing_object_exempt(name)
{
	var k;
	for (k in KNOWN_MISSING_OBJECTS)
		if (name === k || name.indexOf(k + ".") === 0 || name.indexOf(k + " ") === 0)
			return true;
	return false;
}

// "MsgBase_class_object" -> "MsgBase (class)", "X_object" / "X_array" / "X_class" -> "X"
function object_name(anchor)
{
	if (/_class_object$/.test(anchor))
		return anchor.replace(/_class_object$/, "") + " (class)";
	return anchor.replace(/_(object|array|class)$/, "");
}

// The old page: <h2><a name=X_object|X_array|X_class|X_class_object> starts an
// object; <a name=..._methods> / <a name=..._properties> start a table whose
// rows are <tr valign=top> (or a bare <tr>)<td><b>name</b>.
function parse_old(text)
{
	var lines = text.split("\n"), objs = {}, order = [], cur, kind, i, m, name;

	for (i = 0; i < lines.length; i++) {
		if ((m = /^<h2><a name=([^>]*)>/.exec(lines[i])) !== null) {
			cur = object_name(m[1]);
			kind = undefined;
			if (objs[cur] === undefined) {
				objs[cur] = { methods: [], properties: [], types: {} };
				order.push(cur);
			}
		} else if ((m = /^<a name=([^>]*)_(methods|properties)>/.exec(lines[i])) !== null) {
			// the table's own anchor names its object (a table can follow the
			// heading of a different object, e.g. bbs.mods before bbs's properties)
			if (cur === undefined || object_name(m[1]).replace(/ \(class\)$/, "") !== cur.replace(/ \(class\)$/, ""))
				cur = object_name(m[1]);
			kind = m[2];
			if (objs[cur] === undefined) {
				objs[cur] = { methods: [], properties: [], types: {} };
				order.push(cur);
			}
		}
		else if (cur !== undefined && kind !== undefined && (m = /^<tr(?: valign=top)?><td><b>([^<]+)<\/b>(?:<td>([^<]*))?/.exec(lines[i])) !== null) {
			objs[cur][kind].push(m[1]);
			if (kind === "properties" && m[2] !== undefined)
				objs[cur].types[m[1]] = m[2];
		}
	}
	return { objs: objs, order: order };
}

// The generated page: <h2 id=NAME> starts a section; the first <tt> of each
// table row is the member name (a method's has "(args)" after the name).
function parse_new(text, doc)
{
	var objs = {}, i, j, ob, id_to_name = {}, sections, sec, name, rows, r, m, kind;

	for (i = 0; i < doc.objects.length; i++)
		id_to_name[anchor_id(doc.objects[i].name)] = doc.objects[i].name;
	sections = text.split("<section>");
	for (i = 1; i < sections.length; i++) {
		sec = sections[i];
		m = /^(?:<a name="[^"]*"><\/a>)*<h2 id="([^"]*)"/.exec(sec);
		if (m === null)
			continue;
		name = id_to_name[m[1]];
		objs[name] = { methods: [], properties: [] };
		rows = sec.split("<tr>");
		kind = undefined;
		for (j = 1; j < rows.length; j++) {
			r = rows[j];
			if (r.indexOf("<th>Usage</th>") >= 0)
				kind = "methods";
			else if (r.indexOf("<th>Name</th>") === 0)
				kind = "properties";
			else if ((m = /^<td><tt>([^<(]*)/.exec(r)) !== null && kind !== undefined)
				objs[name][kind].push(m[1].replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&amp;/g, "&").replace(/&quot;/g, '"'));
		}
	}
	return objs;
}

// Properties whose type the registry has and the old page states differently
// (the old page typed them from live values); the registry is right.
var KNOWN_TYPE_DIFFS = {
	"global.user": "the old page says User; the registry's types are the basic seven",
	"js.load_path_list": "an array",
	"system.fido_addr_list": "an array",
	"system.inet_domain_list": "an array",
	"server.interface_ip_addr_list": "an array",
	"system.name_servers": "the old page typed it from a live value; an array",
	"File.ini_key_prefix": "the old page typed it from a live value; a string or null",
	"File.ini_section_separator": "the old page typed it from a live value; a string or null",
	"File.ini_value_separator": "the old page typed it from a live value; a string or null",
	"File.ini_bit_separator": "the old page typed it from a live value; a string or null",
	"File.ini_literal_separator": "the old page typed it from a live value; a string or null",
	"SQLiteStatement.column_names": "the old page typed it from a live value; an array",
	"SQLiteStatement.declared_types": "the old page typed it from a live value; an array",
	"SQLiteStatement.parameter_names": "the old page typed it from a live value; an array",
	"SQLiteRow.$column_names": "the old page typed it from a live value; an array",
	"bbs.file_dir_number": "the page sampled it with no current file (an empty string); the getter returns a number when a file is current",
	"bbs.file_attr": "the page sampled it with no current file (an empty string); the getter returns a number when a file is current",
	"bbs.file_date": "the page sampled it with no current file (an empty string); the getter returns a number when a file is current",
	"bbs.file_size": "the page sampled it with no current file (an empty string); the getter returns a number when a file is current",
	"bbs.file_credits": "the page sampled it with no current file (an empty string); the getter returns a number when a file is current",
	"bbs.file_upload_date": "the page sampled it with no current file (an empty string); the getter returns a number when a file is current",
	"bbs.file_download_date": "the page sampled it with no current file (an empty string); the getter returns a number when a file is current",
	"bbs.file_download_count": "the page sampled it with no current file (an empty string); the getter returns a number when a file is current",
	"SQLiteValue.blob": "the page sampled an INTEGER cell; a BLOB cell is an ArrayBuffer",
	"console.color_list": "an array",
	"console.uselect_items": "an array",
	"console.bars": "an array",
	"Socket.option_list": "an array",
	"SQLiteTable.columns.pk": "the old page's pk row is a stray row from SQLiteTable (see KNOWN_MISSING)"
};

function parity(tool, old_page)
{
	var old_path = old_page, json_path = tmp + "registry.json", text, doc, old, fresh, i, n, k, kinds, j, member, gaps = [], extra = [];

	if (tool === undefined) {
		print("SKIP parity: no jsdocdump path given");
		return;
	}
	if (old_path === undefined) {
		print("SKIP parity: pass the legacy-format page to compare against (docs/jsobjs.html is now generated)");
		return;
	}
	text = read_file(old_path);
	if (text === undefined) {
		print("SKIP parity: " + old_path + " not found");
		return;
	}
	check(system.exec('"' + tool + '" -o "' + json_path + '"') === 0, "jsdocdump runs");
	doc = JSON.parse(read_file(json_path));
	file_remove(json_path);
	old = parse_old(text);
	fresh = parse_new(render(doc), doc);
	check(old.order.length > 50, "the old page parsed (" + old.order.length + " objects)");

	for (i = 0; i < old.order.length; i++) {
		n = old.order[i];
		if (fresh[n] === undefined) {
			if (!missing_object_exempt(n))
				gaps.push("object " + n);
			continue;
		}
		kinds = ["methods", "properties"];
		for (k = 0; k < 2; k++)
			for (j = 0; j < old.objs[n][kinds[k]].length; j++) {
				member = old.objs[n][kinds[k]][j];
				if (fresh[n][kinds[k]].indexOf(member) < 0 && KNOWN_MISSING_MEMBERS[n + ":" + kinds[k] + ":" + member] === undefined)
					gaps.push(n + " " + kinds[k] + " " + member);
			}
	}
	// property types: where the old page has a plain type, the registry agrees
	var tdiffs = [], reg = {}, ty;
	for (i = 0; i < doc.objects.length; i++)
		for (j = 0; j < doc.objects[i].properties.length; j++)
			reg[doc.objects[i].name + "." + doc.objects[i].properties[j].name] = doc.objects[i].properties[j].type;
	for (n in old.objs)
		for (member in old.objs[n].types) {
			ty = old.objs[n].types[member];
			if (["string", "number", "boolean", "object", "array"].indexOf(ty) < 0 || reg[n + "." + member] === undefined)
				continue;
			if (reg[n + "." + member] !== ty && KNOWN_TYPE_DIFFS[n + "." + member] === undefined)
				tdiffs.push(n + "." + member + ": registry " + reg[n + "." + member] + ", page " + ty);
		}
	for (i = 0; i < tdiffs.length; i++)
		print("TYPE differs: " + tdiffs[i]);
	check(tdiffs.length === 0, "property types agree with the old page (" + tdiffs.length + " differ)");
	for (n in fresh)
		if (old.objs[n] === undefined)
			extra.push(n);
	for (i = 0; i < gaps.length; i++)
		print("MISSING from the generated page: " + gaps[i]);
	check(gaps.length === 0, "the generated page has every object and member of the old page (" + gaps.length + " missing)");
	print("only in the generated page: " + extra.join(", "));
}

parity(argv[0], argv[1]);

var parses = true;
try {
	new Function(FILTER_SCRIPT);
} catch (e) {
	parses = false;
}
check(parses, "the inline script is syntactically valid");

print("checks run: " + checks + ", failures: " + failures);
if (failures > 0)
	throw new Error(failures + " check(s) failed");
