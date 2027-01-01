// bbs.expand_atcodes() with measure=true: @-codes that act (output, input,
// terminal or session state) expand to nothing and do nothing, while @-codes
// that only produce text expand as usual. Also checks that P_WORDWRAP measures
// a word by the text its @-codes print.
// Uses the current user's note as a known input; restored before returning.
// Each line it displays is erased again.

require("sbbsdefs.js", "P_WORDWRAP");

var failures = [];

function check(what, got, expect)
{
	if (got !== expect)
		failures.push(format("%s = '%s', expected '%s'", what, got, expect));
}

var runner_column = console.current_column;
console.crlf();
console.print("abc");

// Codes that act, with arguments that would show if they did. A pending key
// would be consumed by any code reading input, and the cursor would move for
// any code that prints or positions it.
var acting = [
	"SHOW:SYSOP", "HOT", "HOT:hungry", "HOT:off", "MOUSE:OFF", "CLEAR_HOT", "MNE:HY", "RAINBOW",
	"RAINBOW:OFF", "PETGRFX", "SOUND:nosuchfile", "MUSIC:nosuchfile",
	"CACHE_AUDIO:nosuchfile", "MUSICVOL:0", "MUSICOFF", "MUSICOFF:1", "SOUNDOFF", "PLAY:MBC",
	"CLS", "CLEAR", "CLEAR_NOPAUSE", "GETDIM", "GETKEY", "CONTINUE", "WAIT:20",
	"PAUSE", "MORE", "ENTER", "WAIT", "RESETPAUSE", "NOPAUSE", "POFF", "PON", "AUTOMORE",
	"FILL:-", "POS:70", "DELAY:20", "BPS:0", "NODE1", "WHO", "SETSTR:measured",
	"EXEC:nosuchmodule", "MOD:nosuchmodule", "EXEC_XTRN:NOSUCHXTRN",
	"MENU:nosuchmenu", "CONDMENU:nosuchmenu", "TYPE:nosuchfile", "INCLUDE:nosuchfile",
	"PUSHXY", "POPXY", "HOME", "CLRLINE", "CLR2EOL", "CLREOL", "CLR2EOS",
	"UP:1", "DOWN:1", "LEFT:1", "RIGHT:1", "GOTOXY:1,1",
];

var row = console.current_row;
var col = console.current_column;
var str = bbs.atcode("STR");
var login_mouse = console.login_mouse;
for (var i = 0; i < acting.length; i++) {
	var code = acting[i];
	var sys_status = bbs.sys_status;
	var con_status = console.status;
	var start = Date.now();
	console.ungetstr("Z");
	check("@" + code + "@", bbs.expand_atcodes("@" + code + "@", true), "");
	check("@" + code + "@ pending key", console.inkey(K_NONE, 0), "Z");
	check("@" + code + "@ cursor", console.current_row + "," + console.current_column, row + "," + col);
	check("@" + code + "@ bbs.sys_status", bbs.sys_status, sys_status);
	check("@" + code + "@ console.status", console.status, con_status);
	check("@" + code + "@ took less than 1s", Date.now() - start < 1000, true);
	if (failures.length) // An acting code may have left the screen or input in any state
		break;
}
check("console.login_mouse after MOUSE:OFF", console.login_mouse, login_mouse);
check("@STR@ after SETSTR", bbs.atcode("STR"), str);
console.print("\r");
console.cleartoeol();

// Codes that produce text expand as usual
var yes = bbs.atcode("YESCHAR");
var no = bbs.atcode("NOCHAR");
check("(@YESCHAR@/@NOCHAR@)", bbs.expand_atcodes("(@YESCHAR@/@NOCHAR@)", true), "(" + yes + "/" + no + ")");
check("@HOT@x@HOT:off@", bbs.expand_atcodes("@HOT@x@HOT:off@", true), "x");
check("@ALIAS->@", bbs.expand_atcodes("@ALIAS->@", true), user.alias);
check("@ALIAS@ without measure", bbs.expand_atcodes("@ALIAS@"), user.alias);
// measure is the last argument, after a message header
check("@CLS@ with null header", bbs.expand_atcodes("@CLS@", null, true), "");

// P_WORDWRAP measures a word by what its @-codes print: a short expansion of
// long code text stays on the line, a long expansion of short code text wraps
var cols = console.screen_columns;
var saved_note = user.note;
try {
	var note = "abcdefghijklmnopqrst";
	user.note = note;

	console.print(format("%*s (@YESCHAR@/@NOCHAR@)", cols - 9, "x"), P_ATCODES | P_WORDWRAP);
	check("column after (Y/N) at the right edge", console.current_column, cols - 3);
	console.print("\r");
	console.cleartoeol();

	console.print(format("%*s (@NOTE@)", cols - 12, "x"), P_ATCODES | P_WORDWRAP);
	check("column after a wrapped (@NOTE@)", console.current_column, note.length + 2);
	console.print("\r");
	console.cleartoeol();
	console.up();
	console.cleartoeol();

	console.print(format("%*s @NOTE@", cols - 12, "x"), P_ATCODES | P_WORDWRAP);
	check("column after a wrapped @NOTE@", console.current_column, note.length);
	console.print("\r");
	console.cleartoeol();
	console.up();
	console.cleartoeol();
} finally {
	user.note = saved_note;
}

// Back to the end of the test runner's line
console.up();
console.right(runner_column);

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
