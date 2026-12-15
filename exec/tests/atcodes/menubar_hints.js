// Lightbar hints in load/menubar.js, for items a script displays with item()
// and show(): item()'s hint argument registers the hint, and at the first
// wait for a key the row after the items becomes the hint field when the
// script's prompt began with a line break (leaving that row blank). The
// selected item's hint is drawn there as the selection moves.
// What it displays is erased again.

require("sbbsdefs.js", "P_NONE");

var failures = [];

function check(what, got, expect)
{
	if (got !== expect)
		failures.push(format("%s = '%s', expected '%s'", what, got, expect));
}

var MenuBar = load({}, "menubar.js").MenuBar;
var drawn = [];
var show_hint = console.show_hint;

// Records the commands whose hints are drawn
console.show_hint = function(cmd, field) {
	drawn.push(cmd);
	return show_hint.apply(console, arguments);
};

function menu(prompt)
{
	var bar = new MenuBar();

	bar.enabled = true;	// whatever modopts.ini says
	console.clear_hotspots();
	bar.item("A", "Alpha", "first");
	bar.item("B", "Beta");
	bar.item("C", "Gamma", "third");
	var top = console.current_row + 1;
	bar.show();
	check("hint_row", bar.hint_row, top + 3);
	check("nothing displayed on the hint row", console.current_column, 0);
	console.print(prompt);
	console.ungetstr("B");
	check("getkey()", bar.getkey("ABC"), "B");
	return { bar: bar, top: top };
}

function erase(top)
{
	console.gotoxy(1, top);
	console.cleartoeos();
}

try {
	// Room below for the items, the hint row and the prompt, without scrolling
	for (var i = 0; i < 6; i++)
		console.crlf();
	console.gotoxy(1, console.current_row + 1 - 5);

	check("console.show_hint replaced", console.show_hint !== show_hint, true);

	var m = menu("\r\nWhich: ");
	check("console.hints.A", console.hints.A, "first");
	check("console.hints.B", console.hints.B, undefined);
	check("hint_field.y", m.bar.hint_field && m.bar.hint_field.y, m.top + 3);
	check("hint_field.x", m.bar.hint_field && m.bar.hint_field.x, 1);
	drawn = [];
	m.bar.select(2);
	m.bar.select(0);
	// each move blanks the field, then draws the new item's hint
	check("hints drawn", drawn.join(","), ",C,,A");
	erase(m.top);

	// A prompt on the row after the items (no leading line break): no hints
	m = menu("Which: ");
	check("no hint_field", m.bar.hint_field, undefined);
	erase(m.top);
}
finally {
	console.show_hint = show_hint;
}

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
