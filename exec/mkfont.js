// Build a CTerm/SyncTERM font file (8 pixels wide, 256 glyphs, e.g. .f16)
// from glyphs drawn in a text file, or dump a font's glyphs to that format
//
// usage: jsexec mkfont.js <glyphs.txt> [<output font>]
//        jsexec mkfont.js -dump <font> [<code>[-<code>] ...]
//
// The text file:
//   ; comment
//   base <font>         the font to draw over (default: 25.f16), which sets
//                       the glyph height (font file size / 256)
//   output <font>       the font to create (default: the text file's name
//                       with an .f<height> extension)
//   copy <font> <code>[-<code>] ...
//                       copy glyphs from another font of the same height
//   <code> <name>       a glyph: a hex code and any name, followed by one
//                       line per pixel row of 8 '.' (background) or '#'
//                       (foreground) characters
// Codes not drawn or copied keep the base font's glyph. A font named with
// no directory is in ctrl/fonts; the output and other paths are relative to
// the text file's directory.
//
// -dump writes glyphs (default: all 256) of a font to standard output in
// that format, as a starting point for redrawing them.

"use strict";

var COLS = 8;
var GLYPH_COUNT = 256;

function fail(msg) {
	writeln("mkfont: " + msg);
	exit(1);
}

function fontPath(name, dir) {
	if (file_getname(name) == name)
		return system.ctrl_dir + "fonts/" + name;
	if (/^([A-Za-z]:)?[\/\\]/.test(name))
		return name;
	return dir + name;
}

// Returns { rows: glyph height, glyph: [] of byte arrays }
function readFont(path) {
	var f = new File(path);
	if (!f.open("rb"))
		fail("error " + f.error + " opening " + path);
	var data = f.read();
	f.close();
	var rows = data.length / GLYPH_COUNT;
	if (data.length < GLYPH_COUNT || rows != Math.floor(rows))
		fail(path + " is " + data.length + " bytes, not a font of " + GLYPH_COUNT + " glyphs");
	var font = { rows: rows, glyph: [] };
	for (var i = 0; i < GLYPH_COUNT; ++i) {
		font.glyph[i] = [];
		for (var r = 0; r < rows; ++r)
			font.glyph[i][r] = data.charCodeAt(i * rows + r);
	}
	return font;
}

// Parses "<code>[-<code>]" into [first, last], or undefined
function parseRange(str) {
	var m = str.match(/^([0-9A-Fa-f]{1,2})(?:-([0-9A-Fa-f]{1,2}))?$/);
	if (!m)
		return undefined;
	var first = parseInt(m[1], 16);
	var last = m[2] ? parseInt(m[2], 16) : first;
	return first <= last ? [first, last] : undefined;
}

function dump(path, ranges) {
	var font = readFont(path);
	var codes = [];
	if (!ranges.length)
		ranges = ["00-FF"];
	for (var i in ranges) {
		var range = parseRange(ranges[i]);
		if (!range)
			fail("bad code range: " + ranges[i]);
		for (var c = range[0]; c <= range[1]; ++c)
			codes.push(c);
	}
	writeln("; Glyphs of " + file_getname(path) + ", 8x" + font.rows);
	writeln("base " + file_getname(path));
	for (var i in codes) {
		var c = codes[i];
		writeln("");
		writeln(format("%02X", c) + (c > 0x20 && c < 0x7F ? " '" + ascii(c) + "'" : " glyph"));
		for (var r = 0; r < font.rows; ++r) {
			var line = "";
			for (var b = 0; b < COLS; ++b)
				line += (font.glyph[c][r] & (0x80 >> b)) ? "#" : ".";
			writeln(line);
		}
	}
}

function build(src_path, out_path) {
	var src_dir = fullpath(src_path).replace(/[^\/\\]*$/, "");
	var f = new File(src_path);
	if (!f.open("r"))
		fail("error " + f.error + " opening " + src_path);
	var lines = f.readAll();
	f.close();

	var font;
	var base_path;
	var defined = {};
	var count = 0;
	var code = -1;
	var row = 0;
	var name;
	for (var n = 0; n < lines.length; ++n) {
		var line = lines[n].replace(/\s+$/, "");
		var where = src_path + " line " + (n + 1);
		if (code >= 0) {
			if (line.length != COLS || /[^.#]/.test(line))
				fail(where + ": " + name + " row " + row + " must be " + COLS + " of '.' or '#': " + line);
			var bits = 0;
			for (var c = 0; c < COLS; ++c) {
				if (line.charAt(c) == "#")
					bits |= 0x80 >> c;
			}
			font.glyph[code][row] = bits;
			if (++row == font.rows) {
				code = -1;
				++count;
			}
			continue;
		}
		if (line == "" || line.charAt(0) == ";")
			continue;
		var m = line.match(/^(base|output)\s+(.+)$/);
		if (m) {
			if (m[1] == "output") {
				if (!out_path)
					out_path = src_dir + m[2];
				continue;
			}
			if (font)
				fail(where + ": base must come before any glyph or copy");
			base_path = fontPath(m[2], src_dir);
			font = readFont(base_path);
			continue;
		}
		if (!font) {
			base_path = fontPath("25.f16", src_dir);
			font = readFont(base_path);
		}
		m = line.match(/^copy\s+(\S+)\s+(.+)$/);
		if (m) {
			var other = readFont(fontPath(m[1], src_dir));
			if (other.rows != font.rows)
				fail(where + ": " + m[1] + " is 8x" + other.rows + ", not 8x" + font.rows);
			var ranges = m[2].split(/\s+/);
			for (var r in ranges) {
				var range = parseRange(ranges[r]);
				if (!range)
					fail(where + ": bad code range: " + ranges[r]);
				for (var c = range[0]; c <= range[1]; ++c)
					font.glyph[c] = other.glyph[c].slice();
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
	}
	if (code >= 0)
		fail(src_path + ": " + name + " has " + row + " rows, not " + font.rows);
	if (!font)
		fail(src_path + ": no glyphs");
	if (!out_path)
		out_path = src_path.replace(/\.[^.\/\\]*$/, "") + ".f" + font.rows;

	var data = "";
	for (var i = 0; i < GLYPH_COUNT; ++i)
		for (var r = 0; r < font.rows; ++r)
			data += String.fromCharCode(font.glyph[i][r]);
	f = new File(out_path);
	if (!f.open("wb"))
		fail("error " + f.error + " creating " + out_path);
	f.write(data);
	f.close();
	writeln(format("mkfont: %u glyphs from %s over %s -> %s", count, src_path, base_path, out_path));
}

if (argv[0] == "-dump") {
	if (!argv[1])
		fail("usage: jsexec mkfont.js -dump <font> [<code>[-<code>] ...]");
	dump(fontPath(argv[1], ""), argv.slice(2));
} else {
	if (!argv[0])
		fail("usage: jsexec mkfont.js <glyphs.txt> [<output font>] | -dump <font> [<code>[-<code>] ...]");
	build(argv[0], argv[1]);
}
