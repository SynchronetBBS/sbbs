// Move your customizations of ctrl/text.dat to ctrl/text.ini

// usage: jsexec textdat2ini.js [-w] [-v] [-s <file>] [-r <revision>] [path/to/text.dat]
//
// Displays a text.ini line for each string in your text.dat that isn't a stock
// string of any Synchronet version (see load/text_history.js), so it doesn't
// matter which version your text.dat came from.
//
//   -w             write the lines to the text.ini file that's in the same
//                  directory as your text.dat (any existing file is first
//                  copied to text.ini.bak). Without -w, no file is changed.
//   -v             list the strings that have the stock value of an older
//                  version. These aren't considered customizations.
//   -s <file>      consider the strings in this text.dat to be stock too
//   -r <revision>  the same, but for the text.dat of a git revision
//
// A string that's the wrong one to use now, e.g. because its % specifiers have
// changed, is commented-out or only displayed. Your text.dat is never changed:
// after using -w, replace it with the stock file.

"use strict";

const MAX_VALUE_LEN = 1023;	// of a string read from text.ini
const MAX_LINE_LEN = 2046;	// of a line in text.ini

// Parse the lines of a text.dat the same way that the servers do (readtext.c):
// a string's position determines which one it is, and a '#' line holds the
// place of a string that has its default value (null here).
function parse_textdat(lines)
{
	var list = [];

	for(var i = 0; i < lines.length; i++) {
		var line = lines[i];
		var end = line.lastIndexOf('"');
		if(line.charAt(0) == '#' || end < 0) {
			list.push({ value: null, line: i + 1 });
			continue;
		}
		var item = { line: i + 1 };
		var value = line.slice(1, end);
		var tail = line.slice(end + 1);
		var id = tail.match(/^\\?\s*\d+\s+(\w+)/);
		if(id)
			item.id = id[1];
		while(tail.charAt(0) == '\\' && i + 1 < lines.length) {
			line = lines[++i];
			var start = line.indexOf('"');
			if(start < 0)
				continue;
			line = line.slice(start + 1);
			end = line.lastIndexOf('"');
			if(end < 0)
				end = line.length;
			value += line.slice(0, end);
			tail = line.slice(end + 1);
		}
		item.value = unescape_value(value);
		list.push(item);
	}
	return list;
}

function unescape_value(str)
{
	const ctrl = { r: '\r', n: '\n', t: '\t', b: '\b', a: '\x07', f: '\f', v: '\x0b' };

	return str.replace(/\\(?:(\d{1,3})|x([0-9a-fA-F]{1,2})|([\s\S]))/g, function(all, dec, hex, ch) {
		if(dec)
			return String.fromCharCode(parseInt(dec, 10) & 0xff);
		if(hex)
			return String.fromCharCode(parseInt(hex, 16));
		return ctrl[ch] || ch;
	});
}

// The value as a string literal for an "ID: value" line, in text.dat's style
function escape_value(str)
{
	const esc = { '\r': '\\r', '\n': '\\n', '\t': '\\t', '\b': '\\b', '\x07': '\\a'
		, '\f': '\\f', '\x0b': '\\v', '\\': '\\\\', '"': '\\"' };
	var result = "";

	for(var i = 0; i < str.length; i++) {
		var ch = str.charAt(i);
		if(esc[ch])
			result += esc[ch];
		else if(ch == '\x01' && !/\d/.test(str.charAt(i + 1)))
			result += "\\1";
		else if(ch < ' ' || ch > '~')
			result += format("\\x%02x", ascii(ch));
		else
			result += ch;
	}
	return result;
}

// One letter per argument that printf() would use: a copy of format_codes() in
// textgen.c
function format_codes(str)
{
	var codes = "";

	str.replace(/%(?:%|([\-+ #0-9.*]*)([hlLqjzt]*)([diouxXceEfFgGaAspn]))/g, function(all, flags, size, type) {
		if(!type)
			return;
		codes += flags.replace(/[^*]/g, "").replace(/\*/g, "d");
		if(/[diouxXc]/.test(type))
			codes += /q|j|ll/.test(size) ? "D" : "d";
		else
			codes += /[spn]/.test(type) ? type : "f";
	});
	return codes;
}

function read_lines(path)
{
	var file = new File(path);
	if(!file.open("r"))
		throw new Error("Error " + file.error + " opening " + file.name);
	var lines = file.readAll(4096);
	file.close();
	return lines;
}

function stock_from_git(path, rev)
{
	if(!/^[\w.\/@~^\-]+$/.test(rev) || rev.charAt(0) == '-')
		throw new Error("Invalid git revision: " + rev);
	var dir = path.slice(0, path.length - file_getname(path).length) || "./";
	var lines = system.popen('git -C "' + dir + '" show "' + rev + ':./' + file_getname(path) + '"');
	if(!lines || !lines.length)
		throw new Error("Can't get " + file_getname(path) + " from git");
	return lines.map(function(line) { return line.replace(/[\r\n]+$/, ""); });
}

// Index text_history by string number. 'current' is the string that the number
// is for now, if it's still used.
function index_history(history)
{
	var index = {};

	history.forEach(function(row) {
		var entry = index[row[0]] || (index[row[0]] = { rows: [] });
		var item = { id: row[1], crcs: row[2].split(" "), codes: row[3] };
		entry.rows.push(item);
		if(item.codes !== undefined && !/^Unused\d*$/.test(item.id))
			entry.current = item;
	});
	return index;
}

function same_id(a, b)
{
	return a.toLowerCase() == b.toLowerCase();
}

// Returns { changes: [{id, value, text, problem}], review: [], old: [] }
// stock: lists of more strings to consider stock
// numbers: the number of each current ID, and of the former IDs still accepted
function compare(mine, index, stock, numbers)
{
	var result = { changes: [], review: [], old: [] };

	mine.forEach(function(item, i) {
		if(item.value === null)
			return;
		var entry = index[i + 1] || { rows: [] };
		var current = entry.current;
		var rows = entry.rows.filter(function(row) { return !item.id || same_id(row.id, item.id); });
		var crc = format("%08x", crc32_calc(item.value));
		if(rows.some(function(row) { return row.crcs.indexOf(crc) >= 0; })) {
			if(current && rows.indexOf(current) >= 0 && current.crcs[current.crcs.length - 1] != crc)
				result.old.push(current.id);
			return;
		}
		if(stock.some(function(list) { return list[i] && list[i].value === item.value; }))
			return;

		var literal = '"' + escape_value(item.value) + '"';
		function review(reason) {
			result.review.push(format("Line %u, %s, %s: ", item.line, item.id || ("string " + (i + 1)), reason)
				+ literal);
		}
		if(!rows.length)
			return review("isn't a known string");
		if(!current)
			return review("is no longer used");
		if(!item.id && rows.some(function(row) { return !same_id(row.id, current.id); }))
			return review("has no ID, and may not be " + current.id);
		if(item.id && !same_id(item.id, current.id) && numbers[item.id] !== i + 1)
			return review("was replaced by " + current.id);

		var change = { id: current.id, value: item.value, text: current.id + ": " + literal };
		if(item.value.length > MAX_VALUE_LEN || change.text.length > MAX_LINE_LEN)
			return review("is too long for text.ini");
		// It's safe to use fewer arguments than there are
		var codes = format_codes(item.value);
		if(current.codes.slice(0, codes.length) != codes)
			change.problem = format("Its %% specifiers don't match the stock string's (%s)"
				, current.codes ? current.codes.split("").map(function(c) { return "%" + c.toLowerCase(); }).join(" ") : "none");
		result.changes.push(change);
	});
	return result;
}

// The lines of text.ini for a change
function ini_lines(change)
{
	if(change.problem)
		return ["; " + change.problem + ":", ";" + change.text];
	return [change.text];
}

// Add the changes to the lines of a text.ini, before its first [section].
// A string that's already there is left alone, as it's the one in use.
function merge(ini, changes)
{
	var end = 0;
	var have = {};

	while(end < ini.length && !/^\s*\[/.test(ini[end])) {
		var key = ini[end].match(/^\s*(;?)\s*(\w+)\s*[:=]/);
		if(key)
			have[key[1] + key[2].toLowerCase()] = true;
		end++;
	}
	var added = changes.filter(function(change) {
		var id = change.id.toLowerCase();
		return !have[id] && !(change.problem && have[";" + id]);
	});
	var lines = [];
	added.forEach(function(change) { lines = lines.concat(ini_lines(change)); });
	if(lines.length && end < ini.length)
		lines.push("");
	return { added: added, lines: ini.slice(0, end).concat(lines, ini.slice(end)) };
}

function write_ini(path, lines, added)
{
	if(file_exists(path) && !file_copy(path, path + ".bak"))
		throw new Error("Error copying " + path + " to " + path + ".bak");
	var file = new File(path);
	if(!file.open("w"))
		throw new Error("Error " + file.error + " opening " + file.name);
	var written = file.writeAll(lines);
	file.close();
	if(!written)
		throw new Error("Error writing " + path);
	// Read it back, as the servers would
	if(!file.open("r"))
		throw new Error("Error " + file.error + " opening " + file.name);
	var bad = added.filter(function(change) {
		return !change.problem && file.iniGetValue(null, change.id, "") !== change.value;
	});
	file.close();
	if(bad.length)
		throw new Error("These strings don't read back correctly from " + path + ": "
			+ bad.map(function(change) { return change.id; }).join(", "));
}

function main(args)
{
	const usage = "usage: textdat2ini.js [-w] [-v] [-s <file>] [-r <revision>] [path/to/text.dat]";
	var path = system.ctrl_dir + "text.dat";
	var stock_path;
	var rev;
	var write = false;
	var verbose = false;

	for(var i = 0; i < args.length; i++) {
		if(args[i] == "-w")
			write = true;
		else if(args[i] == "-v")
			verbose = true;
		else if(args[i] == "-r" && i + 1 < args.length)
			rev = args[++i];
		else if(args[i] == "-s" && i + 1 < args.length)
			stock_path = args[++i];
		else if(args[i].charAt(0) == '-') {
			writeln(usage);
			return 1;
		} else
			path = args[i];
	}

	var ini_path = path.slice(0, path.length - file_getname(path).length) + "text.ini";
	var stock = [];
	if(stock_path)
		stock.push(parse_textdat(read_lines(stock_path)));
	if(rev)
		stock.push(parse_textdat(stock_from_git(path, rev)));
	var result = compare(parse_textdat(read_lines(path))
		, index_history(load({}, "text_history.js").text_history), stock, load({}, "text.js"));
	var ini = file_exists(ini_path) ? read_lines(ini_path) : [];
	var merged = merge(ini, result.changes);

	merged.added.forEach(function(change) { writeln(ini_lines(change).join("\n")); });
	if(result.review.length) {
		writeln("; Not converted:");
		result.review.forEach(function(line) { writeln(";   " + line); });
	}
	if(result.old.length)
		writeln(format("; %u strings have the stock value of an older version, and will get the current one%s"
			, result.old.length, verbose ? ": " + result.old.join(", ") : " (-v lists them)"));
	if(merged.added.length < result.changes.length)
		writeln(format("; %u strings are already in %s, and were left alone"
			, result.changes.length - merged.added.length, ini_path));
	if(result.changes.length && ini.some(function(line) { return /^\s*\[substr\]/i.test(line); }))
		writeln("; Check the result: the [substr] replacements in " + ini_path
			+ " apply to the strings in text.dat, but not to those in text.ini");
	if(!result.changes.length) {
		writeln("; No customized strings to convert");
		return 0;
	}
	var problems = merged.added.filter(function(change) { return change.problem; }).length;
	var count = merged.added.length + " strings" + (problems ? " (" + problems + " commented-out)" : "");
	if(!write) {
		writeln("; " + count + " to add to " + ini_path + ": use -w to write them");
		return 0;
	}
	if(merged.added.length)
		write_ini(ini_path, merged.lines, merged.added);
	writeln("; " + count + " added to " + ini_path);
	writeln("; You can now replace " + path + " with the stock file");
	return 0;
}

exit(main(argv));
