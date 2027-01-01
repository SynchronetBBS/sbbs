// @BLOCK:RIGHT@: a block of text, or a box, at the right of its margins.
// Clears the screen.

require("sbbsdefs.js", "P_NONE");

var failures = [];
var cols = console.screen_columns;
var item = "@BAR:x@1234@BAR@";

// The column of the item
function column(text)
{
	console.clear(LIGHTGRAY, false);
	console.putmsg(text);
	return console.bars.length ? console.bars[0].x : undefined;
}

function check(what, got, expect)
{
	if (got !== expect)
		failures.push(format("%s = %s, expected %s", what, got, expect));
}

var box = "@BOX@\r\n" + item + "\r\n@BOX:OFF@";
var box_right = column("@BLOCK:RIGHT@" + box);
check("text", column("@BLOCK:RIGHT@" + item + "\r\n"), cols - 4);
check("text with a margin", column("@MARGIN:0,5@@BLOCK:RIGHT@" + item + "\r\n"), cols - 5 - 3);
check("text with a width", column("@WIDTH:20@@BLOCK:RIGHT@" + item + "\r\n"), cols - 4);
check("a shorter line of a block", column("@BLOCK:RIGHT@" + item + "\r\n123456\r\n"), cols - 6);
check("box with a margin", column("@MARGIN:0,5@@BLOCK:RIGHT@" + box), box_right - 4);
check("box at the left", column("@BLOCK:RIGHT@@BLOCK:LEFT@" + box) < 6, true);
check("box at the right", box_right > cols - 8, true);
console.clear(LIGHTGRAY, false);

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
