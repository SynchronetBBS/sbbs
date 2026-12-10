// jsobjs_drift_test.js -- the committed docs/jsobjs.json and docs/jsobjs.html
// must be what the tools produce today.
//
//   docs/jsobjs.html must equal exec/jsobjs_html.js's rendering of
//   docs/jsobjs.json (always checked).
//   docs/jsobjs.md must equal exec/jsobjs_md.js's rendering of docs/jsobjs.json (always checked).
//   docs/jsobjs.json must equal (apart from its git_* commit fields) a fresh dump from a BUILD_JSDOCS build of
//   jsdocdump (checked when the jsdocdump path is argument 1).
//
// Run: jsexec -n exec/tests/jsdocs/jsobjs_drift_test.js [<jsdocdump> [<jsobjs.json> [<jsobjs.html> [<jsobjs.md>]]]]
// To refresh after a change to the C++ spec tables or the generator:
//   jsdocdump -i 1 -o docs/jsobjs.json
//   jsexec jsobjs_html.js docs/jsobjs.json docs/jsobjs.html
//   jsexec jsobjs_md.js docs/jsobjs.json docs/jsobjs.md

var JSOBJS_HTML_NO_MAIN = true;
load(js.exec_dir + "../../load/jsdocs_markdown.js");
load(js.exec_dir + "../../jsobjs_html.js");
var JSOBJS_MD_NO_MAIN = true;
load(js.exec_dir + "../../jsobjs_md.js");

var docs_dir = js.exec_dir + "../../../docs/";
var tool = argv[0];
var json_path = argv[1] !== undefined ? argv[1] : docs_dir + "jsobjs.json";
var md_path = argv[3] !== undefined ? argv[3] : docs_dir + "jsobjs.md";
var html_path = argv[2] !== undefined ? argv[2] : docs_dir + "jsobjs.html";
var failures = 0, checks = 0;

function check(ok, what)
{
	checks++;
	if (!ok) {
		failures++;
		print("FAIL: " + what);
	}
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

// The dump records the commit it was generated from; that changes with every
// commit, so it is not part of the comparison.
function without_git(s)
{
	return s.replace(/^\s*"git_(branch|hash|date)":.*\n/gm, "");
}

// Index of the first difference, or -1; with context for the message.
function first_difference(a, b)
{
	var i, n = Math.min(a.length, b.length);

	for (i = 0; i < n; i++)
		if (a.charCodeAt(i) !== b.charCodeAt(i))
			return i;
	return a.length === b.length ? -1 : n;
}

function context(s, i)
{
	return JSON.stringify(s.substring(Math.max(0, i - 40), i + 60));
}

// An install tree (the CI test tree, a sysop's install) has no docs/ directory:
// the committed docs only exist in a source checkout. With no paths given,
// there is nothing to compare.
if (argv[1] === undefined && !file_isdir(docs_dir)) {
	print("SKIP drift: no docs/ directory beside this exec/ (not a source checkout)");
	exit(0);
}

var committed_json = read_file(json_path), committed_html = read_file(html_path);

check(committed_json !== undefined, json_path + " exists");
check(committed_html !== undefined, html_path + " exists");

if (committed_json !== undefined && committed_html !== undefined) {
	var rendered = render(JSON.parse(committed_json));
	var d = first_difference(rendered, committed_html);
	check(d < 0, "jsobjs.html is the rendering of jsobjs.json (first difference at offset " + d
	    + "; regenerate with jsexec jsobjs_html.js)"
	    + (d < 0 ? "" : "\n  rendered:  " + context(rendered, d) + "\n  committed: " + context(committed_html, d)));
}

var committed_md = read_file(md_path);

check(committed_md !== undefined, md_path + " exists");
if (committed_json !== undefined && committed_md !== undefined) {
	var rendered_md = render_md(JSON.parse(committed_json));
	var dm = first_difference(rendered_md, committed_md);
	check(dm < 0, "jsobjs.md is the rendering of jsobjs.json (first difference at offset " + dm
	    + "; regenerate with jsexec jsobjs_md.js)"
	    + (dm < 0 ? "" : "\n  rendered:  " + context(rendered_md, dm) + "\n  committed: " + context(committed_md, dm)));
}

if (tool === undefined) {
	print("SKIP json drift: pass the jsdocdump path (BUILD_JSDOCS build)");
} else if (committed_json !== undefined) {
	var fresh_path = system.temp_path + format("jsobjs_drift_%u.json", time());
	check(system.exec('"' + tool + '" -i 1 -o "' + fresh_path + '"') === 0, "jsdocdump runs");
	var fresh = read_file(fresh_path);
	file_remove(fresh_path);
	check(fresh !== undefined, "jsdocdump wrote its output");
	if (fresh !== undefined) {
		var e = first_difference(without_git(fresh), without_git(committed_json));
		check(e < 0, "jsobjs.json is what jsdocdump produces (first difference at offset " + e
		    + "; regenerate with jsdocdump -i 1 -o docs/jsobjs.json)"
		    + (e < 0 ? "" : "\n  fresh:     " + context(without_git(fresh), e) + "\n  committed: " + context(without_git(committed_json), e)));
	}
}

print("checks run: " + checks + ", failures: " + failures);
if (failures > 0)
	throw new Error(failures + " check(s) failed");
