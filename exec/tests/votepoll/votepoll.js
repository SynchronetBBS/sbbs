// votepoll.js: the answers it exits with, and that marking an answer repaints
// it in place, using a simulated terminal

require("sbbsdefs.js", "K_NONE");
require("key_defs.js", "KEY_DOWN");
require("smbdefs.js", "SMB_POLL_ANSWER");

var failures = [];

function check(desc, got, expect)
{
	got = JSON.stringify(got);
	expect = JSON.stringify(expect);
	if (got !== expect)
		failures.push(format("%s = %s, expected %s", desc, got, expect));
}

// opts: keys (a string, or a number for one typed), answers, max, rows, cols,
//       can_move, subject
function run(opts)
{
	var ROWS = opts.rows || 24, COLS = opts.cols || 80;
	var r = { clears: 0, exit: undefined, screens: [], modes: [], over: 0 };
	var keys = opts.keys.slice();
	var grid = [], x = 0, y = 0, saved;

	function blank_row() { var a = []; for (var i = 0; i < COLS; i++) a.push(' '); return a; }
	function clear() { grid = []; for (var i = 0; i < ROWS; i++) grid.push(blank_row()); x = y = 0; }
	function newline()
	{
		if (++y >= ROWS) {
			grid.shift();
			grid.push(blank_row());
			y = ROWS - 1;
			r.over++;
		}
	}
	function out(str, mode)
	{
		str = String(str);
		if (str.indexOf("@HACK@") >= 0)
			r.modes.push(Boolean(mode & P_NOATCODES));
		for (var i = 0; i < str.length; i++) {
			var ch = str.charAt(i);
			if (ch == '\x01') i++;
			else if (ch == '\r') x = 0;
			else if (ch == '\n') newline();
			else {
				if ((mode & P_TRUNCATE) && x >= COLS - 1) continue;
				grid[y][x] = ch;
				if (++x >= COLS) { x = 0; newline(); }
			}
		}
	}
	function screen()
	{
		return grid.map(function (row) { return row.join('').replace(/ +$/, ''); });
	}
	var text = function (id) { return id == 1 ? "\x01n\x01l\x01uBallot for \x01U%s\r\n\r\n" : ""; };
	text.BallotHdr = 1;
	var scope = {
		argv: ["TEST", "7", String(opts.max)],
		exit: function (n) { r.exit = n; throw { exited: true }; },
		log: function () {},
		MsgBase: function () {
			return {
				open: function () { return true; },
				close: function () {},
				get_msg_header: function (by_offset, number) {
					if (number !== 7)
						return null;
					var fields = [{ type: SMB_COMMENT, data: "a comment" }];
					opts.answers.forEach(function (a) { fields.push({ type: SMB_POLL_ANSWER, data: a }); });
					return { subject: opts.subject || "Question?", field_list: fields };
				}
			};
		},
		user: {},
		system: {},
		bbs: { online: true, text: text, expand_atcodes: function (s) { return s.replace(/@(\w+)@/g, "$1"); } },
		console: {
			screen_rows: ROWS, screen_columns: COLS, attributes: 7, aborted: false, quit_key: 'Q',
			line_counter: 0, mouse_mode: 0,
			get current_row() { return y; }, get current_column() { return x; },
			strlen: function (s) { return s.replace(/\x01./g, '').length; },
			clear: function () { clear(); r.clears++; },
			print: out,
			newline: function () { out("\r\n"); },
			mnemonics: function (s) { out(s.replace(/~/g, '').replace(/@(\w+)@/g, "$1")); },
			add_hotspot: function () {},
			clear_hotspots: function () {},
			gotoxy: function (cx, cy) {
				if (opts.can_move === false) return false;
				x = cx - 1; y = cy - 1; return true;
			},
			pushxy: function () { saved = [x, y]; },
			popxy: function () { x = saved[0]; y = saved[1]; },
			cleartoeol: function () { for (var i = x; i < COLS; i++) grid[y][i] = ' '; },
			cleartoeos: function () {
				this.cleartoeol();
				for (var i = y + 1; i < ROWS; i++) grid[i] = blank_row();
			},
			getkeys: function (valid, max) {
				r.screens.push(screen());
				if (!keys.length) { scope.bbs.online = false; return undefined; }
				var key = keys.shift();
				if (typeof key == 'number') {
					out(key);
					return key;
				}
				if (key == '\r') return "";
				if (valid.indexOf(key) < 0)
					throw new Error("key not accepted: " + escape(key));
				return key;
			}
		}
	};
	scope.load = function (a, b) {
		if (a === "modopts.js")
			return opts.options || {};
		return load.apply(js.global, [scope].concat(Array.prototype.slice.call(arguments)));
	};
	scope.require = function (file) {
		if (file == "select_item.js")
			file = js.exec_dir + "../../load/" + file;
		return scope.load(file);
	};
	clear();
	try {
		load(scope, js.exec_dir + "../../votepoll.js");
	} catch (e) {
		if (!e.exited)
			throw e;
	}
	r.last = r.screens[r.screens.length - 1];
	r.prompts = r.screens.map(function (s) {
		var lines = s.filter(function (l) { return l !== ""; });
		return lines[lines.length - 1];
	});
	return r;
}

var three = ["Red", "Green", "Blue"];

// One answer
var r = run({ answers: three, max: 1, keys: [KEY_DOWN, KEY_DOWN, '\r'] });
check("one: arrows and Enter", r.exit, 2);
check("one: clears", r.clears, 1);
check("one: screen", r.last.slice(0, 7)
	, ["Ballot for Question?", "", "   1: Red", "-> 2: Green", "   3: Blue", "", "Which answer, Quit or [Vote]:"]);
check("one: a number only highlights", run({ answers: three, max: 1, keys: [3] }).exit, 0);
check("one: number and Enter", run({ answers: three, max: 1, keys: [1, 3, '\r'] }).exit, 4);
r = run({ answers: three, max: 1, keys: ['\r', 'Q'] });
check("one: Enter alone doesn't vote", r.exit, 0);
check("one: prompts", r.prompts, ["Which answer or Quit:", "Choose an answer first or Quit:"]);

// More than one
r = run({ answers: three, max: 2, keys: [KEY_DOWN, ' ', 3, 2, KEY_UP, 1, 2, '\r'] });
check("many: votes", r.exit, 6);
check("many: clears", r.clears, 1);
check("many: prompts", r.prompts, [
	"Mark up to 2 (0 marked), Quit or [Cast]:",
	"Mark up to 2 (0 marked), Quit or [Cast]:",
	"Mark up to 2 (1 marked), Quit or [Cast]:",
	"Mark up to 2 (2 marked), Quit or [Cast]:",
	"Limit is 2: unmark one first, Quit or [Cast]:",
	"Mark up to 2 (2 marked), Quit or [Cast]:",
	"Mark up to 2 (1 marked), Quit or [Cast]:",
	"Mark up to 2 (2 marked), Quit or [Cast]:"]);
check("many: screen", r.last.slice(2, 5), ["   1: [ ] Red", "-> 2: [x] Green", "   3: [x] Blue"]);
r = run({ answers: three, max: 3, keys: [KEY_DOWN, '\r', ' ', '\r'] });
check("many: nothing marked", r.prompts[2], "Mark an answer first, Quit or [Cast]:");
check("many: then marked", r.exit, 1);
check("many: quit", run({ answers: three, max: 2, keys: [1, 'Q'] }).exit, 0);
check("many: Space with nothing highlighted", run({ answers: three, max: 2, keys: [' ', 'Q'] }).exit, 0);
var sixteen = [];
for (var i = 0; i < 16; i++)
	sixteen.push("Answer " + (i + 1));
check("the last of 16", run({ answers: sixteen, max: 16, keys: [16, 1, '\r'] }).exit, 0x8001);
check("disconnected", run({ answers: three, max: 2, keys: [1] }).exit, 0);

// A list longer than the screen scrolls
r = run({ answers: sixteen, max: 2, rows: 12, keys: [1, KEY_END, ' ', '\r'] });
check("paged", r.exit, 0x8001);
check("paged: nothing scrolled off", r.over, 0);

// Long answers are wrapped, and still repainted in place
var wide = ["Short", "An answer that is much too long to fit on just one line", "Last"];
r = run({ answers: wide, max: 2, cols: 40, keys: [2, 3, '\r'] });
check("wrapped", r.exit, 6);
check("wrapped: clears", r.clears, 1);
check("wrapped: screen", r.last.slice(2, 6)
	, ["   1: [ ] Short", "   2: [x] An answer that is much too", "          long to fit on just one line", "-> 3: [x] Last"]);

// Without cursor positioning, or with wrapped answers that don't fit
r = run({ answers: three, max: 2, can_move: false, keys: [2, 3, '\r'] });
check("can't move the cursor", r.exit, 6);
check("can't move the cursor: screen", r.last.slice(2, 5), ["   1: [ ] Red", "   2: [x] Green", "-> 3: [x] Blue"]);
r = run({ answers: wide, max: 1, cols: 40, rows: 8, keys: [2, '\r'] });
check("too long for the screen", r.exit, 2);

// @-codes in a poll (e.g. from another system) are displayed, not expanded
r = run({ answers: ["@HACK@", "b"], subject: "@HACK@?", max: 1, keys: ['Q'] });
check("@-codes", r.modes, [true, true]);

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
