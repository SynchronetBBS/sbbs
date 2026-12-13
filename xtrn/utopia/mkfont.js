// Build utopia.f16: the glyphs in utopia_font.txt drawn over a base 8x16 font
// ("copy" lines in utopia_font.txt first copy glyphs from other fonts)
//
// usage: jsexec ../xtrn/utopia/mkfont.js [base.f16]
// (default base font: ctrl/fonts/25.f16)

"use strict";

const ROWS = 16;
const COLS = 8;
const GLYPH_COUNT = 256;

var src_path = js.exec_dir + "utopia_font.txt";
var out_path = js.exec_dir + "utopia.f16";
var base_path = argv[0] || (system.ctrl_dir + "fonts/25.f16");

function fail(msg) {
	writeln("mkfont: " + msg);
	exit(1);
}

function readFont(path) {
	var f = new File(path);
	if (!f.open("rb"))
		fail("error " + f.error + " opening " + path);
	var data = f.read();
	f.close();
	if (data.length != ROWS * GLYPH_COUNT)
		fail(path + " is " + data.length + " bytes, not an 8x" + ROWS + " font");
	var font = [];
	for (var i = 0; i < data.length; ++i)
		font.push(data.charCodeAt(i));
	return font;
}

var font = readFont(base_path);

var f = new File(src_path);
if (!f.open("r"))
	fail("error " + f.error + " opening " + src_path);
var lines = f.readAll();
f.close();

var defined = {};
var count = 0;
var code = -1;
var row = 0;
var name;
for (var n = 0; n < lines.length; ++n) {
	var line = lines[n].replace(/\s+$/, "");
	var where = src_path + " line " + (n + 1);
	if (code < 0) {
		if (line == "" || line.charAt(0) == ";")
			continue;
		// copy <font file in ctrl/fonts> <hex code>[-<hex code>] ...
		var m = line.match(/^copy\s+(\S+)\s+(.+)$/);
		if (m) {
			var other = readFont(system.ctrl_dir + "fonts/" + m[1]);
			var ranges = m[2].split(/\s+/);
			for (var r in ranges) {
				var range = ranges[r].match(/^([0-9A-Fa-f]{2})(?:-([0-9A-Fa-f]{2}))?$/);
				if (!range)
					fail(where + ": bad code range: " + ranges[r]);
				var first = parseInt(range[1], 16);
				var last = range[2] ? parseInt(range[2], 16) : first;
				for (var i = first * ROWS; i < (last + 1) * ROWS; ++i)
					font[i] = other[i];
			}
			continue;
		}
		m = line.match(/^([0-9A-Fa-f]{2})\s+(.*)$/);
		if (!m)
			fail(where + ": expected '<hex code> <name>', got: " + line);
		code = parseInt(m[1], 16);
		name = m[2];
		if (defined[code])
			fail(where + ": code " + m[1] + " already defined (" + defined[code] + ")");
		defined[code] = name;
		row = 0;
		continue;
	}
	if (line.length != COLS || /[^.#]/.test(line))
		fail(where + ": " + name + " row " + row + " must be " + COLS + " of '.' or '#': " + line);
	var bits = 0;
	for (var c = 0; c < COLS; ++c) {
		if (line.charAt(c) == "#")
			bits |= 0x80 >> c;
	}
	font[code * ROWS + row] = bits;
	if (++row == ROWS) {
		code = -1;
		++count;
	}
}
if (code >= 0)
	fail(src_path + ": " + name + " has " + row + " rows, not " + ROWS);

var data = "";
for (var i = 0; i < font.length; ++i)
	data += String.fromCharCode(font[i]);
f = new File(out_path);
if (!f.open("wb"))
	fail("error " + f.error + " creating " + out_path);
f.write(data);
f.close();
writeln(format("mkfont: %u glyphs from %s over %s -> %s", count, src_path, base_path, out_path));
