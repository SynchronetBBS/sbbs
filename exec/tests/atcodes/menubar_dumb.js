// load/menubar.js on a terminal that can't move the cursor: each item is
// displayed just once (an item redrawn to highlight it would be displayed again
// wherever the cursor is), nothing is highlighted and the hot-keys still work.
// The test session's terminal can move the cursor, so console.term_supports()
// is replaced to say that it can't.
// What it displays is erased again.

require("sbbsdefs.js", "P_NONE");

var failures = [];

function check(what, got, expect)
{
	if (got !== expect)
		failures.push(format("%s = '%s', expected '%s'", what, got, expect));
}

var term_supports = console.term_supports;
var gotoxy = console.gotoxy;
var moves = 0;
var dumb = true;

console.term_supports = function(flags) {
	if (dumb)
		return flags === undefined ? 0 : false;
	return term_supports.apply(console, arguments);
};
console.gotoxy = function() {
	moves++;
	return gotoxy.apply(console, arguments);
};

function menu(bar)
{
	console.clear_hotspots();
	bar.item("A", "[A] Alpha", "first");
	bar.item("B", "[B] Beta");
	return bar.show();
}

try {
	// Room below for the items, without scrolling
	for (var i = 0; i < 6; i++)
		console.crlf();
	gotoxy.call(console, 1, console.current_row + 1 - 5);
	var top = console.current_row + 1;

	var bar = new (load({}, "menubar.js").MenuBar)();
	bar.enabled = true;	// whatever modopts.ini says

	// Items displayed by a script
	check("show()", menu(bar), 0);
	check("rows displayed", console.current_row + 1, top + 2);
	console.ungetstr("B");
	check("getkey()", bar.getkey("AB\r"), "B");
	console.ungetstr("\r");
	check("getkey() of Enter", bar.getkey("AB\r"), "\r");
	console.ungetstr("B");
	check("getkeys()", bar.getkeys("AB"), "B");

	// Items of a display file
	console.clear_hotspots();
	console.putmsg("@BARATTR:WH1:R@@BAR:M@Menu@BAR@");
	check("refresh()", bar.refresh(), 0);
	console.ungetstr("M");
	check("getkey() of a display file", bar.getkey("M"), "M");
	check("column", console.current_column, 4);
	check("cursor moves", moves, 0);

	// The same MenuBar, once the terminal can move the cursor
	dumb = false;
	console.print("\r");
	console.cleartoeol();
	check("show() on a capable terminal", menu(bar), 2);
	check("highlighted item", bar.lit, 0);
}
finally {
	console.term_supports = term_supports;
	console.gotoxy = gotoxy;
}

console.gotoxy(1, top);
console.cleartoeos();

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
