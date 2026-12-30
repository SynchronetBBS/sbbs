// xtrnmenu.js: moving the highlight repaints only the items it moves between
// (leaving the screen as a full redisplay would), and the labels have defaults
// without any [xtrnmenu] options, using a simulated terminal

require("sbbsdefs.js", "K_NONE");
require("key_defs.js", "KEY_HOVER");

var failures = [];

function check(desc, got, expect)
{
	got = JSON.stringify(got);
	expect = JSON.stringify(expect);
	if (got !== expect)
		failures.push(format("%s = %s, expected %s", desc, got, expect));
}

// opts: keys, count (of programs), rows, options ([xtrnmenu]), tail (lines), args
function run(opts)
{
	var ROWS = opts.rows || 24, COLS = 80;
	var r = { glints: [], clears: 0, ran: [], screens: [], bars: [], hotspots: [], prompts: 0 };
	var keys = opts.keys.slice();
	var grid = [], bg = 0, x = 0, y = 0, lncntr = 0, saved;

	function blank() { return { ch: ' ', bg: 0 }; }
	function blank_row() { var a = []; for (var i = 0; i < COLS; i++) a.push(blank()); return a; }
	function clear() { grid = []; for (var i = 0; i < ROWS; i++) grid.push(blank_row()); x = y = lncntr = 0; }
	function newline()
	{
		if (++y >= ROWS) {
			grid.shift();
			grid.push(blank_row());
			y = ROWS - 1;
		}
		if (lncntr || x)
			lncntr++;
	}
	function out(str, mode)
	{
		str = String(str);
		for (var i = 0; i < str.length; i++) {
			var ch = str.charAt(i);
			if (ch == '\x01') {
				ch = str.charAt(++i).toLowerCase();
				if (ch == 'n') bg = 0;
				else if (ch >= '0' && ch <= '7') bg = Number(ch);
			} else if (ch == '\r') { r.last = x; x = 0; }
			else if (ch == '\n') { var was = x; x = r.last; newline(); x = was; }
			else if (ch == '\b') x = Math.max(0, x - 1);
			else {
				if ((mode & P_TRUNCATE) && x >= COLS - 1) continue;
				grid[y][x] = { ch: ch, bg: bg };
				if (++x >= COLS) { newline(); x = 0; }
			}
		}
	}
	function screen()
	{
		return grid.map(function (row) {
			return row.map(function (c) { return c.ch; }).join('').replace(/ +$/, '');
		});
	}
	function bar()	// the highlighted text
	{
		return grid.map(function (row) {
			return row.map(function (c) { return c.bg ? c.ch : ''; }).join('');
		}).join('').replace(/ +$/, '');
	}

	var progs = [], prog = {};
	for (var i = 0; i < opts.count; i++) {
		progs.push({ code: "PROG" + i, name: "Program " + i + (i == 1 ? " with a name that is longer than the others" : "")
			, ars: "", cost: 0, can_access: true });
		prog["prog" + i] = progs[i];
	}
	var scope = {
		argv: opts.args || [],
		xtrn_area: { sec_list: [{ code: opts.sec_code || "games", name: "Games", ars: "", can_access: true, prog_list: progs }], prog: prog },
		user: { security: { restrictions: 0 }, compare_ars: function () { return true; }, alias: "x" },
		bbs: {
			online: true, sys_status: 0, node_num: 1, node_action: 0,
			menu: function (name) {
				if (name != "xtrnmenu_tail" || !opts.tail) return false;
				for (var i = 0; i < opts.tail; i++) out("tail " + i + "\r\n");
				return true;
			},
			node_sync: function () {},
			exec_xtrn: function (code) { r.ran.push(code); },
			logoff: function () { scope.bbs.online = false; }
		},
		system: {
			node_list: [{}], ctrl_dir: opts.ctrl_dir || "/nonexistent/",
			text: function (id) {
				return {
					hdr: "%s External Programs:\r\n\r\n", titles: "Num | Name", underline: "----+-----",
					which: "\r\nWhich or ~Quit: "
				}[id] || "";
			}
		},
		XtrnProgLstHdr: "hdr", XtrnProgLstTitles: "titles", XtrnProgLstUnderline: "underline", WhichXtrnProg: "which",
		R_ExternalPrograms: "", NoXtrnPrograms: "",
		write: out,
		printf: function () { out(format.apply(null, arguments)); },
		writeln: function (s) { out(s + "\r\n"); },
		console: {
			screen_rows: ROWS, screen_columns: COLS, can_move: opts.can_move !== false, attributes: 7, aborted: false,
			get current_row() { return y; }, get current_column() { return x; },
			get line_counter() { return lncntr; }, set line_counter(n) { lncntr = n; },
			clear: function () { clear(); r.clears++; },
			getstr: function () { return "program"; },
			up: function () { y--; },
			clearline: function () { grid[y] = blank_row(); x = 0; },
			crlf: function () { out("\r\n"); },
			print: out,
			mnemonics: function (s) { out(s.replace(/~/g, '')); r.prompts++; },
			add_hotspot: function (s) { r.hotspots.push(s); },
			glint_attr: 15,
			glint_start: function () { return true; },
			glint_end: function (a, b, color) { r.glints.push(color === undefined ? "default" : color); },
			gotoxy: function (cx, cy) { x = cx - 1; y = cy - 1; lncntr = 0; return true; },
			pushxy: function () { saved = [x, y]; },
			popxy: function () { x = saved[0]; y = saved[1]; lncntr = 0; },
			cleartoeol: function () { for (var i = x; i < COLS; i++) grid[y][i] = blank(); },
			backspace: function () { out("\b \b"); },
			getkey: function () {
				lncntr = 0;
				r.screens.push(screen());
				r.bars.push(bar());
				if (!keys.length) { scope.bbs.online = false; return ""; }
				return keys.shift();
			}
		}
	};
	scope.load = function (a, b) {
		if (a === "modopts.js")
			return (b === "xtrnmenu" ? opts.options : b === "xtrn_sec" ? opts.xtrn_sec
				: b === "xtrnmenu:games" ? opts.menu_options : null) || null;
		if (a === "text.js")
			return undefined;
		if (typeof a == "object")
			return load.apply(js.global, arguments);
		if (a === "xtrnmenulib.js")
			a = js.exec_dir + "../../load/" + a;
		return load.apply(js.global, [scope].concat(Array.prototype.slice.call(arguments)));
	};
	scope.require = function (file) { return scope.load(file); };
	clear();
	load(scope, js.exec_dir + "../../xtrnmenu.js");
	return r;
}

function has(screen, text)
{
	return screen.some(function (row) { return row.indexOf(text) >= 0; });
}

// The main menu, without any options
var r = run({ count: 3, keys: [KEY_DOWN, 'q'] });
check("main menu has a Quit item", has(r.screens[0], "Q \xb3 Quit"), true);
check("nothing is 'undefined'", has(r.screens[0], "undefined"), false);
check("main menu highlight", r.bars, ["Games", "Quit"]);
check("clears: display and quit", r.clears, 2);

// A section, in one column
r = run({ count: 3, args: ["games"], keys: [KEY_DOWN, KEY_DOWN, KEY_UP, KEY_UP, KEY_UP, KEY_HOME, KEY_END, '\r', 'q'] });
var long_name = "Program 1 with a name that is longer than the others";
check("section highlight", r.bars.slice(0, 8), ["Return to Previous Menu", "Program 0", long_name, "Program 0"
	, "Return to Previous Menu", "Program 2", "Return to Previous Menu", "Program 2"]);
for (var i = 1; i < 8; i++)
	check("text unchanged by move " + i, r.screens[i], r.screens[0]);
check("Enter runs the highlighted program", r.ran, ["prog2"]);
check("redisplayed once, after the program", r.prompts, 2);

// A section with the code "MAIN" is not the main menu (whose ID is "main")
r = run({ count: 3, sec_code: "MAIN", keys: ['1', KEY_DOWN, '\r', 'q', 'q'] });
check("MAIN section highlight", r.bars, ["Games", "Return to Previous Menu", "Program 0", "Program 0", "Games"]);
check("MAIN section runs a program", r.ran, ["prog0"]);
r = run({ count: 3, sec_code: "MAIN", args: ["main"], keys: ['q'] });
check("MAIN section as an argument", r.bars, ["Return to Previous Menu"]);

// The glint option: of the menu, else [xtrnmenu], else [xtrn_sec]
function glints(xtrn_sec, options, menu_options)
{
	return run({ count: 3, args: ["games"], keys: ['q'], xtrn_sec: xtrn_sec, options: options
		, menu_options: menu_options }).glints;
}
check("glint by default", glints(), ["default"]);
check("[xtrnmenu] glint = false", glints(undefined, { glint: false }), []);
check("[xtrnmenu] glint color", glints(undefined, { glint: "YH" }), ["YH"]);
check("[xtrn_sec] glint = false", glints({ glint: false }), []);
check("[xtrnmenu] overrides [xtrn_sec]", glints({ glint: false }, { glint: "YH" }), ["YH"]);
check("[xtrnmenu:games] overrides [xtrnmenu]", glints(undefined, { glint: "YH" }, { glint: false }), []);

// Two columns, with inputs of one and two digits
r = run({ count: 30, args: ["games"], keys: [KEY_DOWN, KEY_RIGHT, KEY_LEFT, '1', '\r', '1', '2', '3', '1', 'x', '9', 'q'] });
check("two column highlight", r.bars.slice(0, 4), ["Return to Previous Menu", "Program 0", "Program 16", "Program 0"]);
check("two columns: text unchanged", r.screens[3], r.screens[0]);
check("typed inputs", r.ran, ["prog0", "prog11", "prog8"]);
check("Enter only added to ambiguous hot-spots", [r.hotspots.indexOf("1\r") >= 0, r.hotspots.indexOf("9") >= 0], [true, true]);
check("invalid input is erased", r.screens[r.screens.length - 2], r.screens[0]);

// The stock options, whose highlighted format is wider
r = run({ count: 30, args: ["games"], keys: [KEY_DOWN, KEY_UP, 'q'], options: {
	multicolumn_fmt: "\x01h\x01c%3s \xb3 \x01n\x01c%-32.32s \x01h",
	multicolumn_fmt_inverse: "\x01h\x01c%3s \xb3 \x01n\x016\x01w%-32.32s \x01h \x01n\x01h" } });
check("wider highlight: one display", r.prompts, 1);
check("wider highlight: text unchanged", [r.screens[1], r.screens[2]], [r.screens[0], r.screens[0]]);

// A footer that scrolls the screen: every menu size around the screen's
for (var count = 1; count < 40; count++) {
	for (var tail = 1; tail < 14; tail += 4) {
		r = run({ count: count, tail: tail, args: ["games"], keys: [KEY_DOWN, KEY_UP, 'q'] });
		var name = count + " items, " + tail + " line footer: ";
		check(name + "text unchanged", [r.screens[1], r.screens[2]], [r.screens[0], r.screens[0]]);
		check(name + "highlight restored", r.bars[2], r.bars[0]);
	}
}

// The search, favorites and special menus of a custom menu
var dir = system.temp_dir + "xtrnmenu_test_" + Date.now() + "_";
var cfg = new File(dir + "xtrnmenu.cfg");
if (!cfg.open("w"))
	throw new Error("Can't create " + cfg.name);
cfg.write(JSON.stringify({ menus: [{ id: "main", title: "Main", items: [
	{ input: "S", title: "Search", type: "search", target: "" },
	{ input: "F", title: "Favorites", type: "favorites", target: "" },
	{ input: "R", title: "Recent", type: "recentall", target: "" }] }] }));
cfg.close();
try {
	r = run({ count: 3, ctrl_dir: dir, keys: ['s', KEY_DOWN, KEY_DOWN, '\r', 'q', 'q'] });
	check("search highlight", r.bars.slice(0, 4), ["Search", "Return to Previous Menu", "Program 0", long_name]);
	check("search: text unchanged", r.screens[3], r.screens[1]);
	check("search: program run", r.ran, ["prog1"]);
	r = run({ count: 3, ctrl_dir: dir, keys: ['f', KEY_DOWN, KEY_DOWN, 'q', 'q'] });
	check("favorites highlight", r.bars.slice(0, 5), ["Search", "Return to Previous Menu", "Add Item", "Remove Item", "Favorites"]);
	r = run({ count: 3, ctrl_dir: dir, keys: ['r', 'q'] });
	check("special menu without JSON", r.bars, ["Search", "Recent"]);
} finally {
	file_remove(cfg.name);
}

// A terminal that can't move the cursor: the menu is redisplayed
r = run({ count: 3, args: ["games"], can_move: false, keys: [KEY_DOWN, 'q'] });
check("no cursor movement: redisplayed", [r.prompts, r.bars[1]], [2, "Program 0"]);

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.slice(0, 12).join("\r\n"));
