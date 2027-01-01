// P_NOSCROLL and @NOSCROLL@: what's displayed stops at the bottom right of the
// screen, without scrolling or pausing. Clears the screen.

require("sbbsdefs.js", "P_NOSCROLL");

var failures = [];
var rows = console.screen_rows;
var cols = console.screen_columns;
var item = "@BAR:x@X@BAR@";	// in console.bars, if it was displayed

function check(what, got, expect)
{
	got = JSON.stringify(got);
	expect = JSON.stringify(expect);
	if (got !== expect)
		failures.push(format("%s = %s, expected %s", what, got, expect));
}

function repeat(str, count)
{
	return new Array(count + 1).join(str);
}

// Where the cursor is left and whether the item was displayed
function result(display)
{
	console.clear(LIGHTGRAY, false);
	display();
	var r = [console.current_row, console.current_column, console.bars.length];
	console.line_counter = 0;
	return r;
}

function shown(text, mode)
{
	return result(function () { console.putmsg(text, mode); });
}

var status = bbs.sys_status;
var tall = repeat("line\r\n", rows + 5) + item;
var stopped = [rows - 1, 4, 0];
check("too many lines", shown(tall, P_NOSCROLL), stopped);
check("@NOSCROLL@", shown("@NOSCROLL@" + tall), stopped);
check("within a true @IF@", shown("@IF:LEVEL0@@NOSCROLL@@ENDIF@" + tall), stopped);
check("within a false @IF@", shown("@IF:!LEVEL0@@NOSCROLL@@ENDIF@" + tall, P_NOPAUSE)[2], 1);
check("without it", shown(tall, P_NOPAUSE)[2], 1);
check("bare line feeds", shown(repeat("line\n", rows + 5) + item, P_NOSCROLL), stopped);
check("@CRLF@", shown(repeat("line@CRLF@", rows + 5) + item, P_NOSCROLL), stopped);
check("Ctrl-A /", shown(repeat("line\x01/", rows + 5) + item, P_NOSCROLL), stopped);
check("Ctrl-A ]", shown(repeat("line\x01[\x01]", rows + 5) + item, P_NOSCROLL), [rows - 1, 0, 0]);
check("no line breaks", shown(repeat("x", cols * (rows + 2)) + item, P_NOSCROLL), [rows - 1, cols - 1, 0]);
check("word-wrapped", shown(repeat("word ", cols * rows / 4) + item, P_NOSCROLL | P_WORDWRAP)[2], 0);
check("as tall as the screen", shown(repeat("line\r\n", rows - 1) + item, P_NOSCROLL), [rows - 1, 1, 1]);
check("color after the corner", shown(repeat("x", cols * rows - 1) + "\x1b[0m\x01n", P_NOSCROLL), [rows - 1, cols - 1, 0]);
check("in a box", shown("@BOX@\r\n" + tall + "@BOX:OFF@", P_NOSCROLL)[0], rows - 1);
check("item below the box", shown("@BOX@\r\n" + repeat("line\r\n", rows) + "@BOX:OFF@" + item, P_NOSCROLL)[2], 0);
// What's on the last row, with the item after it: not displayed, if that row's
// line break (which would scroll) wasn't
check("box's bottom border", shown(repeat("line\r\n", rows - 3) + "@BOX@\r\nx\r\n@BOX:OFF@" + item, P_NOSCROLL)[2], 0);
check("box's top border", shown(repeat("line\r\n", rows - 1) + "@BOX@\r\n" + item + "\r\n@BOX:OFF@", P_NOSCROLL), [rows - 1, 0, 0]);
check("@CENTER@", shown(repeat("line\r\n", rows - 1) + "@CENTER@x\r\n" + item, P_NOSCROLL)[2], 0);
check("auto-pause setting after", bbs.sys_status, status);

var file = new File(system.temp_dir + "noscroll.msg");
if (!file.open("wb"))
	throw new Error("opening " + file.name);
file.write(tall);
file.close();
try {
	[P_NOCRLF, P_NOCRLF | P_OPENCLOSE, P_NOCRLF | P_SEEK].forEach(function (mode) {
		check("printfile, mode " + mode
			, result(function () { console.printfile(file.name, mode | P_NOSCROLL); }), stopped);
	});
	["INCLUDE", "TYPE"].forEach(function (code) {
		check(code, shown("@" + code + ":" + file.name + "@" + item, P_NOSCROLL), stopped);
	});
} finally {
	file_remove(file.name);
	console.clear(LIGHTGRAY, false);
}

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
