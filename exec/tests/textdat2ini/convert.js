// textdat2ini.js: converting a customized text.dat to text.ini

"use strict";

const script = js.exec_dir + "../../textdat2ini.js";
const dir = backslash(system.temp_dir + "textdat2ini_test");
var failures = [];

function check(desc, got, expect)
{
	if(got !== expect)
		failures.push(format("%s = %s, expected %s", desc, JSON.stringify(got), JSON.stringify(expect)));
}

function write_file(path, lines)
{
	var f = new File(path);
	if(!f.open("w"))
		throw new Error("Error " + f.error + " creating " + path);
	f.writeAll(lines);
	f.close();
}

function read_text(path)
{
	var f = new File(path);
	if(!f.open("r"))
		return null;
	var text = f.readAll(4096).join("\n");
	f.close();
	return text;
}

// A text.dat with only these lines (by string number): a '#' line has the
// string's default value
function write_textdat(path, strings)
{
	var lines = [];
	for(var i = 1; i <= 495; i++)
		lines = lines.concat(strings[i] || "#");
	write_file(path, lines);
}

function convert(args)
{
	var output = [];
	var scope = { writeln: function(str) { output.push(str); } };
	var argv = [script, scope].concat(args, [dir + "text.dat"]);
	check("exit code", js.exec.apply(js, argv), 0);
	return output.join("\n");
}

mkpath(dir);
write_textdat(dir + "text.dat", {
	// Stock: v3.21's value
	33: '"\\1n\\1h\\r\\nSaving @ELLIPSIS@"   033 Saving',
	// Customized
	10: '"\\1_\\1?\\1c\\1h\\"E-mail\\": \\x014\\xda C:\\\\ #1 = ; \\1w "   010 Email',
	// More arguments than the stock string has, and fewer
	3: '"To %s %s"   003 MsgTo',
	6: '"From"   006 MsgFrom',
	// No longer used
	29: '"Lines?"   029 WithLineNumbersQ',
	// A former ID of PM, and multiple lines
	406: ['"p."\\   406 NScanPmQ', '    "m."'],
	// Not this string's ID
	471: '"x"   471 NoSuchString',
	495: '""   495 On'
});
write_file(dir + "text.ini", ["; mine", "On = Yep", "", "[substr]", "Group: Area"]);
file_remove(dir + "text.ini.bak");

var email = 'Email: "\\1_\\1?\\1c\\1h\\"E-mail\\": \\x014\\xda C:\\\\ #1 = ; \\1w "';
var before = read_text(dir + "text.ini");
var output = convert([]);
check("text.ini after a preview", read_text(dir + "text.ini"), before);
check("Email shown", output.indexOf(email) >= 0, true);
check("unused string shown", output.indexOf('Line 29, WithLineNumbersQ, is no longer used: "Lines?"') >= 0, true);
check("unknown string shown", /Line \d+, NoSuchString, isn't a known string: "x"/.test(output), true);
check("old stock string counted", output.indexOf("1 strings have the stock value of an older version") >= 0, true);
check("old stock string listed", convert(["-v"]).indexOf(": Saving") >= 0, true);

convert(["-w"]);
var expect = ["; mine", "On = Yep", ""
	, "; Its % specifiers don't match the stock string's (%s):", ';MsgTo: "To %s %s"'
	, 'MsgFrom: "From"', email, 'PM: "p.m."', "", "[substr]", "Group: Area"].join("\n");
check("text.ini", read_text(dir + "text.ini"), expect);
check("text.ini.bak", read_text(dir + "text.ini.bak"), before);
convert(["-w"]);
check("text.ini after a second run", read_text(dir + "text.ini"), expect);

// Strings of another stock file
file_remove(dir + "text.ini");
write_textdat(dir + "stock.dat", { 6: '"From"   006 MsgFrom' });
output = convert(["-s", dir + "stock.dat"]);
check("-s", output.indexOf("MsgFrom:") < 0 && output.indexOf(email) >= 0, true);

directory(dir + "*").forEach(function(path) { file_remove(path); });
rmdir(dir);

if(failures.length)
	throw new Error(failures.join("\n"));
