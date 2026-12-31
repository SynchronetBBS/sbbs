// Lightbar @-codes: @BAR:cmd@ ... @BAR@, the @[text]cmd@ shorthand,
// @BARATTR@, @BARDEFAULT@, @HINT:cmd@ and @HINTHERE@. These only record menu
// items, their hints and where hints go, for a script to navigate (see
// load/menubar.js), so the test displays a line of items and checks what
// console.bars, console.bar_attr, console.bar_hot_attr, console.bar_default,
// console.hints and console.hint_field report.
// Each line it displays is erased again.

require("sbbsdefs.js", "P_SAVEATR");
require("cga_defs.js", "BG_RED");

var failures = [];

function check(what, got, expect)
{
	if (got !== expect)
		failures.push(format("%s = '%s', expected '%s'", what, got, expect));
}

function check_bar(n, expect)
{
	var bar = console.bars[n];
	var prop;

	if (bar === undefined) {
		failures.push("console.bars[" + n + "] is missing");
		return;
	}
	for (prop in expect)
		check("console.bars[" + n + "]." + prop, bar[prop], expect[prop]);
}

// Display 'text' at the start of the line below the test runner's, run 'checks'
// with the 1-based row it was displayed on, then erase the line for the next
var started = false;

function display(text, checks)
{
	console.clear_hotspots();	// forgets the lightbar items and colors too
	if (!started) {
		console.crlf();
		started = true;
	}
	var row = console.current_row + 1;
	console.putmsg(text);
	try {
		checks(row);
	} finally {
		console.print("\r");
		console.cleartoeol();
	}
}

// The begin/end pair: position, width and the source text between the codes
display("ab@BAR:M@ Multi-player @BAR@ @BAR:Q@Quit@BAR@", function(row) {
	check("console.bars.length", console.bars.length, 2);
	check_bar(0, { cmd: "M", x: 3, y: row, width: 14, attr: LIGHTGRAY, text: " Multi-player " });
	check_bar(1, { cmd: "Q", x: 18, y: row, width: 4, text: "Quit" });
	check("console.bar_attr", console.bar_attr, 0);
	check("console.bar_hot_attr", console.bar_hot_attr, 0);
});

// Ctrl-A codes inside the pair are kept in the text but take no width, and
// the item's attribute is the one in effect where it begins
display("\x01h\x01y@BAR:H@\x01cH\x01yelp@BAR@", function(row) {
	check_bar(0, { cmd: "H", x: 1, width: 4, attr: YELLOW, text: "\x01cH\x01yelp" });
});

// A command may be more than one character, and may use C-escapes
display("@BAR:DL@Download@BAR@@BAR:\\r@Enter@BAR@", function(row) {
	check_bar(0, { cmd: "DL", x: 1, width: 8 });
	check_bar(1, { cmd: "\r", x: 9, width: 5 });
});

// Rows of a multi-row item share a command; each is reported separately
display("@BAR:A@one@BAR@@BAR:A@two@BAR@", function(row) {
	check("console.bars.length", console.bars.length, 2);
	check_bar(0, { cmd: "A", text: "one" });
	check_bar(1, { cmd: "A", text: "two" });
});

// The single-code shorthand displays underscores as spaces
display("@[_Single_player_]S@@[Quit]Q@", function(row) {
	check("console.bars.length", console.bars.length, 2);
	check_bar(0, { cmd: "S", x: 1, y: row, width: 15, attr: LIGHTGRAY, text: " Single player " });
	check_bar(1, { cmd: "Q", x: 16, width: 4, text: "Quit" });
	check("console.current_column", console.current_column, 19);
});

// A shorthand code with no command is not a lightbar item
display("@[text]@", function(row) {
	check("console.bars.length", console.bars.length, 0);
});

// @BARATTR:attr@, and its optional second (command key) attribute
display("@BARATTR:WH1@", function(row) {
	check("console.bar_attr", console.bar_attr, WHITE | BG_RED);
	check("console.bar_hot_attr", console.bar_hot_attr, 0);
	check("console.current_column", console.current_column, 0);
});
display("@BARATTR:WH1:R@", function(row) {
	check("console.bar_attr", console.bar_attr, WHITE | BG_RED);
	check("console.bar_hot_attr", console.bar_hot_attr, RED);
});
display("@BARATTR:WH1@@BARATTR::G@", function(row) {
	check("console.bar_attr", console.bar_attr, WHITE | BG_RED);
	check("console.bar_hot_attr", console.bar_hot_attr, GREEN);
});

// A bare @BARATTR@ takes the attribute in effect where it is placed
display("\x01h\x01y\x014@BARATTR@\x01n", function(row) {
	check("console.bar_attr", console.bar_attr, YELLOW | BG_BLUE);
});

// @BARDEFAULT:cmd@ names the item to select first; it displays nothing
display("@BAR:M@Menu@BAR@", function(row) {
	check("console.bar_default", console.bar_default, "");
});
display("@BARDEFAULT:Q@@BAR:M@Menu@BAR@@BAR:Q@Quit@BAR@", function(row) {
	check("console.bar_default", console.bar_default, "Q");
	check_bar(0, { cmd: "M", x: 1 });
	check("console.current_column", console.current_column, 8);
});
display("@BARDEFAULT:\\r@", function(row) {
	check("console.bar_default", console.bar_default, "\r");
});

// Clearing the hot-spots (as clearing the screen does) forgets all of it
display("@BARATTR:WH1:R@@BARDEFAULT:M@@BAR:M@Menu@BAR@", function(row) {
	check("console.bars.length", console.bars.length, 1);
	console.clear_hotspots();
	check("console.bars.length", console.bars.length, 0);
	check("console.bar_default", console.bar_default, "");
	check("console.bar_attr", console.bar_attr, 0);
	check("console.bar_hot_attr", console.bar_hot_attr, 0);
});

// @HINT:cmd@text registers the hint of the item with that command: the text
// (to the end of the line, trailing white-space trimmed, @-codes kept for
// expanding when drawn) displays nothing, and its line takes no row
display("@HINT:R@Read new messages: in all @SUBS@  \r\n@BAR:R@Read@BAR@", function(row) {
	check("console.hints.R", console.hints.R, "Read new messages: in all @SUBS@");
	check_bar(0, { cmd: "R", y: row, hint: "Read new messages: in all @SUBS@" });
});
display("@HINT:Q@one\n@HINT:Q@two\n@BAR:Q@Quit@BAR@", function(row) {
	check("last registration wins", console.bars[0].hint, "two");
	check_bar(0, { y: row });
});
display("@HINT:\\r@Enter key\r\n", function(row) {
	check("C-escaped command", console.hints["\r"], "Enter key");
	check("console.current_column", console.current_column, 0);
});
display("@BAR:N@None@BAR@", function(row) {
	check("no hint", console.bars[0].hint, undefined);
});
// Hidden text (here a false @IF@ block) registers nothing
display("@IF:DUMB@@HINT:S@secret\r\n@ENDIF@", function(row) {
	check("hidden hint", console.hints.S, undefined);
});
// A script registers into the same store; clear_hotspots() forgets it
display("", function(row) {
	check("console.add_hint()", console.add_hint("X", "from JS"), true);
	check("console.hints.X", console.hints.X, "from JS");
	console.clear_hotspots();
	check("cleared", console.hints.X, undefined);
});

// @HINTHERE@ marks where hints are drawn. With a width it displays that many
// spaces, so text after it (e.g. a box border) stays in its column
display("ab@HINTHERE|L20@cd", function(row) {
	var f = console.hint_field;
	check("hint_field.x", f && f.x, 3);
	check("hint_field.y", f && f.y, row);
	check("hint_field.width", f && f.width, 20);
	check("hint_field.align", f && f.align, "left");
	check("displays its width", console.current_column, 24);
});
display("|@HINTHERE|L10@|", function(row) {
	check("hint_field.x", console.hint_field.x, 2);
	check("border column", console.current_column, 12);
});
// With no width it displays nothing and runs to the column before the margin
display("ab@HINTHERE@", function(row) {
	check("displays nothing", console.current_column, 2);
	check("default width", console.hint_field.width, console.screen_columns - 3);
});
display("\x01h\x01c@HINTHERE@", function(row) {
	check("hint_field.attr", console.hint_field.attr, LIGHTCYAN);
});
display("@HINTHERE|C30@", function(row) {
	check("center", console.hint_field.align, "center");
});
display("@BAR:M@Menu@BAR@", function(row) {
	check("no field", console.hint_field, undefined);
	check("show_hint() with no field", console.show_hint("M"), false);
});
// show_hint() draws in the field and leaves the cursor where it was
display("@HINTHERE|L5@xy", function(row) {
	console.add_hint("T", "\x01rab\x01gcdefgh");
	check("show_hint()", console.show_hint("T"), true);
	check("cursor column kept", console.current_column, 7);
	check("cursor row kept", console.current_row + 1, row);
	check("blanking", console.show_hint("none"), true);
	check("explicit field", console.show_hint("T", { x: 10, y: row, width: 3, align: "right" }), true);
	check("cursor column kept", console.current_column, 7);
});

// The lightbar codes take no width of their own when a line is measured: a @BOX@
// is as wide with them as without. (Where the text starts in the centered box tells
// its width: the item's own code is there to report it.)
function box_column(line)
{
	console.clear_hotspots();
	console.putmsg("@BOX@\r\n" + line + "\r\n@BOX:OFF@");
	var x = console.bars.length ? console.bars[0].x : undefined;
	for (var i = 0; i < 4; i++) {
		console.up();
		console.clearline();
	}
	return x;
}

console.crlf();
var narrow = box_column("@BAR:M@Menu@BAR@");
var wide = box_column("@BAR:M@Menu@BAR@" + format("%20s", ""));
// centered: the item starts a border and a space in from the left of a box of 4 + 4 columns
check("box: @BAR@", narrow, Math.floor((console.screen_columns - 8) / 2) + 3);
check("20 more columns move a box's text 10 to the left", narrow - wide, 10);
check("box: long command", box_column("@BAR:LONGCOMMAND@Menu@BAR@"), narrow);
check("box: @BARATTR@", box_column("@BARATTR@@BARATTR:WH1:R@@BAR:M@Menu@BAR@"), narrow);
check("box: @BARDEFAULT@", box_column("@BARDEFAULT:M@@BAR:M@Menu@BAR@"), narrow);
check("box: @HINTHERE@", box_column("@BAR:M@Menu@BAR@@HINTHERE@"), narrow);
check("box: @HINTHERE|L20@", box_column("@BAR:M@Menu@BAR@@HINTHERE|L20@"), wide);
check("box: shorthand", box_column("@[Menu]M@"), narrow);
check("box: long shorthand", box_column("@[Menu_with_a_label_over_31_columns]M@")
	, box_column("@BAR:M@Menu with a label over 31 columns@BAR@"));

// Text with '@'s that aren't a code's is counted, but a hint's isn't
check("box: e-mail addresses", box_column("@BAR:M@Menu@BAR@ joe@a.com or sue@b.com")
	, box_column("@BAR:M@Menu@BAR@ joe#a.com or sue#b.com"));
check("box: unknown code", box_column("@BAR:M@Menu@BAR@ @NOSUCHCODE@")
	, box_column("@BAR:M@Menu@BAR@ #NOSUCHCODE#"));
check("box: @HINT@", box_column("@HINT:M@A hint wider than the item\r\n@BAR:M@Menu@BAR@"), narrow);

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
