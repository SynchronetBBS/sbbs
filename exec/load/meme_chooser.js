// Meme selection/chooser library
// @format.tab-size 4, @format.use-tabs true

// Supported options
//   color (default: 0)
//   border (default: 0)
//   random (default: false)
//   max_length (default: 500)
//   width (default: 39)
//   justify (default: center)

"use strict";
require("key_defs.js", "KEY_LEFT");
require("sbbsdefs.js", "K_LIGHTBAR");

var lib = load({}, "meme_lib.js");

function choose(border)
{
	console.cmd_keys = "ABCJ" + console.next_key + console.prev_key;
	console.mnemonics(format("~Border, ~Color, ~Justify, ~@Quit@, [~Accept]: "));
	var quit = console.quit_key;
	var ch = console.getkeys("ABCJ"
		+ KEY_LEFT + KEY_RIGHT + KEY_UP + KEY_DOWN + KEY_HOME + KEY_END + "\r"
		+ console.next_key + console.prev_key + quit, lib.BORDER_COUNT, K_UPPER | K_LIGHTBAR);
	console.cmd_keys = "";
	if (typeof ch == "number")
		return ch - 1;
	if (quit && ch === quit)
		return false;
	switch (ch) {
		case 'A':
		case '\r':
			return true;
		case 'C':
		case 'J':
		case 'B':
			return ch;
		case KEY_UP:
		case KEY_DOWN:
		case KEY_HOME:
		case KEY_END:
			return ch;
		case KEY_LEFT:
		case console.prev_key:
			return console.prev_key;
		default:
			return console.next_key;
	}
}

function main(text, options)
{
	var attr = [
		"\x01H\x01W\x011",
		"\x01H\x01W\x012",
		"\x01H\x01W\x013",
		"\x01H\x01W\x014",
		"\x01H\x01W\x015",
		"\x01H\x01W\x016",
		"\x01N\x01K\x017",
	];
	if (!options) options = {};
	var justify = options.justify || 0;
	var border = options.border || 0;
	var color = options.color || 0;
	if (options.random) {
		border = random(lib.BORDER_COUNT);
		color = random(attr.length);
	}
	var msg;
	while (!js.terminated) {
		msg = lib.generate(options.width || 39, attr[color % attr.length], border  % lib.BORDER_COUNT, text, justify % lib.JUSTIFY_COUNT);
		console.clear();
		console.attributes = WHITE | HIGH;
		console.print(format("Meme \x01N\x01C(border \x01H%u \x01N\x01Cof \x01H%u\x01N\x01C, color \x01H%u\x01N\x01C of \x01H%u\x01N\x01C):"
			, (border % lib.BORDER_COUNT) + 1, lib.BORDER_COUNT
			, (color % attr.length) + 1, attr.length));
		console.newline(2);
		print(msg);
		var ch = choose(border);
		if (ch === false)
			return false;
		if (ch === true)
			return msg;
		if (typeof ch == "number")
			border = ch;
		else if (ch === KEY_HOME)
			color = 0;
		else if (ch === KEY_END)
			color = attr.length - 1;
		else if (ch === KEY_UP && color > 0)
			--color;
		else if (ch === 'C' || ch === KEY_DOWN)
			++color;
		else if (ch === 'J')
			++justify;
		else if (ch === 'B')
			++border;
		else if (ch == console.next_key && border < lib.BORDER_COUNT - 1)
			++border;
		else if (ch == console.prev_key && border > 0)
			--border;
		else
			console.beep();
	}
	return null;
}

main.apply(null, argv);
