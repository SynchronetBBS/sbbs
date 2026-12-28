// jsobjs_md_test.js -- tests for exec/jsobjs_md.js, the generator that turns the
// jsdocdump JSON into the single-file Markdown reference (docs/jsobjs.md).
// Run: jsexec -n exec/tests/jsdocs/jsobjs_md_test.js
//
// SpiderMonkey 1.8.5: no let/const, no arrow functions, no Object.keys().

var checks = 0, failures = 0;

function check(cond, what)
{
	checks++;
	if (!cond) {
		failures++;
		print("FAIL: " + what);
	}
}

var JSOBJS_HTML_NO_MAIN = true;
load(js.exec_dir + "../../load/jsdocs_markdown.js");
load(js.exec_dir + "../../jsobjs_html.js");
var JSOBJS_MD_NO_MAIN = true;
load(js.exec_dir + "../../jsobjs_md.js");

function arg(name, type, optional, deflt, placeholder, rest)
{
	var a = { name: name, type: type, optional: optional, rest: Boolean(rest) };
	if (deflt !== undefined) {
		a.default = deflt;
		a.placeholder = Boolean(placeholder);
	}
	return a;
}

var doc = {
	format: 2, markup: "markdown", generator: "jsdocdump", sbbs_version: "3.22a", git_branch: "master", git_hash: "ac42c4ab83", git_date: "Dec 09 2026 00:04",
	objects: [
		{ name: "global", desc: "The global object.\n\nSecond paragraph.", ver: 0, ctor: null, properties: [], methods: [
			{ name: "load", nargs: 1, returns: "object", args: "[bool background,] string filename", signatures: [[arg("background", "bool", true), arg("filename", "string", false)]], desc: "Loads a `module`.", ver: 31700 },
			{ name: "old_load", nargs: 1, returns: "object", args: "", signatures: [[]], desc: null, ver: 0, alias_of: "load" }],
		  constants: [{ name: "LOG_ERR" }, { name: "LOG_INFO" }],
		  constant_groups: [{ title: "Log levels", desc: "Most severe first", names: ["LOG_ERR"] }] },
		{ name: "User", desc: "A user.\n\n- one\n- two", ver: 31100, ctor: "To create: `new User(n)`\n\n- *n* = number",
		  properties: [
			{ name: "alias", readonly: false, enumerable: true, ver: 31100, type: "string", desc: "User's alias" },
			{ name: "num", readonly: true, enumerable: true, ver: 0, type: "number", desc: "Line one\nline two" },
			{ name: "bare", readonly: false, enumerable: true, ver: 0, desc: null },
			{ name: "nick", readonly: false, enumerable: true, ver: 0, desc: null, alias_of: "alias" }],
		  methods: [{ name: "see", nargs: 0, returns: "", args: "", signatures: [[]], desc: "See [global](#global) and [User](#User) and [props](#global-properties).", ver: 0 }], constants: [] },
		{ name: "Hollow (class)", desc: null, ver: 0, ctor: null, properties: [], methods: [], constants: [] },
		{ name: "Plain Object", desc: "Only constants", ver: 0, ctor: null, properties: [], methods: [], constants: [{ name: "P_A" }, { name: "P_B" }] }
	]
};
var md_text = render_md(doc);

check(/^# Synchronet JavaScript Object Model Reference\n/.test(md_text), "starts with the title");
check(md_text.indexOf("Generated for **Synchronet v3.22a**, master/ac42c4ab83 (Dec 09 2026 00:04)") >= 0, "the generated-for line");
check(md_text.indexOf("- Property and method version numbers") >= 0 && md_text.indexOf("- Optional method arguments are specified in `[brackets]`") >= 0 && md_text.indexOf("- Method arguments are positional") >= 0 && md_text.indexOf("*types*") >= 0 && md_text.indexOf("'void'") >= 0 && md_text.indexOf("'undefined'") >= 0, "the legend");
check(md_text.indexOf("- Property and method") < md_text.indexOf("## global"), "the legend precedes the objects");
check(md_text.indexOf("## global\n\nThe global object.\n\nSecond paragraph.\n") >= 0, "an object heading and its description");
check(md_text.indexOf("## User\n\nSince v3.11.\n\nA user.\n") >= 0, "a versioned object: heading, since line, description");
check(md_text.indexOf("Hollow") < 0, "a hollow object is omitted");
check(md_text.indexOf("### Properties") > md_text.indexOf("## User"), "a Properties heading");
check(md_text.indexOf("- `alias` (string, v3.11, also `nick`): User's alias") >= 0, "a property bullet has name, type and version");
check(md_text.indexOf("- `num` (number, read-only): Line one\n  line two") >= 0, "a read-only property, continuation lines indented");
check(md_text.indexOf("- `bare`\n") >= 0, "a property with nothing to say is a bare bullet");
check(md_text.indexOf("also `nick`") >= 0, "an alias is named on its target");
check(md_text.indexOf("- `nick`") < 0, "an alias has no bullet of its own");
check(md_text.indexOf("#### `load([bool background,] string filename)`\n") >= 0, "a method heading with its usage");
check(md_text.indexOf("Returns `object`. Since v3.17. Also `old_load()`.\n") >= 0, "a method's returns and version line");
check(md_text.indexOf("Also `old_load()`.") >= 0, "a method alias is named");
check(md_text.indexOf("Loads a `module`.\n") >= 0, "a method description is the stored Markdown");
check(md_text.indexOf("To create: `new User(n)`\n\n- *n* = number\n") >= 0, "construction text is kept");
check(md_text.indexOf("- one\n- two") >= 0, "a list in a description is kept");
check(md_text.indexOf("(#global)") >= 0 && md_text.indexOf("(#user)") >= 0, "links to objects use heading slugs");
check(md_text.indexOf("(#global)") >= 0 && md_text.indexOf("#global-properties") < 0, "links to a section fall back to the object heading");
check(md_text.indexOf("#### Log levels\n\nMost severe first\n\n`LOG_ERR`\n") >= 0, "a constant group");
check(md_text.indexOf("#### Other constants\n\n`LOG_INFO`\n") >= 0, "ungrouped constants");
check(md_text.indexOf("### Constants\n\n`P_A`, `P_B`\n") >= 0, "constants of an object without groups");
check(md_text.indexOf("## Plain Object") >= 0, "an object with only constants is kept");
var body_text = md_text.substring(md_text.indexOf("## global"));
check(body_text.indexOf("null") < 0 && body_text.indexOf("undefined") < 0, "no null or undefined text");
check(md_text.lastIndexOf("\n") === md_text.length - 1 && md_text.charAt(md_text.length - 2) !== "\n", "ends with exactly one newline");

// a pipe table without a header row gets an empty one, as Markdown viewers need
var tdoc = { format: 2, markup: "markdown", sbbs_version: "3.22a", objects: [{ name: "T", desc: "Intro:\n\n| `a` | one |\n| `b` | two \\| three |\n\nAfter.\n\n| h1 | h2 |\n|---|---|\n| x | y |", ver: 0, ctor: null, properties: [], methods: [], constants: [] }] };
var tmd = render_md(tdoc);
check(tmd.indexOf("Intro:\n\n|   |   |\n|---|---|\n| `a` | one |\n| `b` | two \\| three |\n\nAfter.") >= 0, "a headerless table gets an empty header and separator");
check(tmd.indexOf("| h1 | h2 |\n|---|---|\n| x | y |") >= 0, "a table with a header is left alone");
check(tmd.split("|---|---|").length === 3, "a table with a header gets no second separator");

// main
var tmp = system.temp_dir + format("jsobjs_md_test_%u_", system.timer | 0);
function write_file(name, text)
{
	var f = new File(name);
	f.open("w");
	f.write(text);
	f.close();
}
write_file(tmp + "ok.json", JSON.stringify(doc));
write_file(tmp + "f1.json", JSON.stringify({ format: 1, markup: "markdown", objects: [] }));
write_file(tmp + "bad.json", "{ nope");
check(md_main([tmp + "ok.json", tmp + "ok.md"]) === 0, "main returns 0 for a valid registry");
var f = new File(tmp + "ok.md");
check(f.open("r") && f.read(f.length) === md_text, "main writes the rendering");
f.close();
check(md_main([tmp + "f1.json", tmp + "f1.md"]) === 1, "main rejects format 1");
check(md_main([tmp + "bad.json", tmp + "bad.md"]) === 1, "main rejects invalid JSON");
check(md_main([tmp + "ok.json"]) === 1, "main needs two arguments");
check(md_main([tmp + "missing.json", tmp + "m.md"]) === 1, "main rejects a missing file");
var names = ["ok.json", "f1.json", "bad.json", "ok.md", "f1.md", "bad.md", "m.md"], k;
for (k = 0; k < names.length; k++)
	file_remove(tmp + names[k]);

print("checks run: " + checks + ", failures: " + failures);
if (failures > 0)
	throw new Error(failures + " check(s) failed");
