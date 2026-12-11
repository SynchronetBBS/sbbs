// select_item_wrap() and select_item_count_lines(): where a word-wrapped
// mnemonic prompt ends, by the same rule the Terminal Server wraps it with
// (a word that won't fit before the last column starts the next line, if it
// fits on one)

load(js.exec_dir + "../../load/select_item.js");

var failures = [];

function check(what, got, expect)
{
	got = JSON.stringify(got);
	expect = JSON.stringify(expect);
	if (got !== expect)
		failures.push(format("%s = %s, expected %s", what, got, expect));
}

function x(n)
{
	return format("%*s", n, "").replace(/ /g, "x");
}

check("short line", select_item_wrap("abc", 40, 0), { rows: 0, col: 3 });
check("word ending in the last column wraps"
	, select_item_wrap(x(35) + " abcd", 40, 0), { rows: 1, col: 4 });
check("word ending before the last column stays"
	, select_item_wrap(x(34) + " abcd", 40, 0), { rows: 0, col: 39 });
check("mnemonic markers take no columns"
	, select_item_wrap(x(34) + " ~Quit", 40, 0), { rows: 0, col: 39 });
check("strict mnemonic markers take no columns"
	, select_item_wrap(x(34) + " `Quit", 40, 0), { rows: 0, col: 39 });
check("Ctrl-A codes take no columns"
	, select_item_wrap("\x01h" + x(34) + " \x01c~Quit\x01n", 40, 0), { rows: 0, col: 39 });
check("word wider than the line is split by the terminal"
	, select_item_wrap(x(45), 40, 0), { rows: 1, col: 5 });
check("starting column counts", select_item_wrap("abcd", 40, 37), { rows: 1, col: 4 });
check("no wrap at column 0", select_item_wrap("abcd", 40, 0), { rows: 0, col: 4 });
check("carriage return starts the line again"
	, select_item_wrap(x(30) + "\r" + x(30), 40, 0), { rows: 0, col: 30 });

check("line feeds only, without cols", select_item_count_lines("\r\n" + x(50)), 1);
check("line feeds and wraps", select_item_count_lines("\r\n" + x(30) + " " + x(30), 40), 2);
check("prompt that fits", select_item_count_lines("\r\nWhich or Quit: ", 40), 1);

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
