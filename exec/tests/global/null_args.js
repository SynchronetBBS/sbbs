// An optional argument passed as undefined or null is treated as omitted
// (uses the documented default), and a required one is rejected (#1614).
// In SpiderMonkey 1.8.5, argc counts an explicit undefined or null, so
// f(x, undefined) once differed from f(x). Scratch files below
// system.temp_dir.

var failures = [];

function check(desc, got, expect)
{
	if (got !== expect)
		failures.push(desc + " = " + JSON.stringify(got) + ", expected " + JSON.stringify(expect));
}

function throws(desc, func)
{
	try {
		func();
	} catch (e) {
		return;
	}
	failures.push(desc + " didn't throw");
}

function write_text(name, text)
{
	var f = new File(name);
	if (!f.open("wb"))
		throw new Error("Error " + f.error + " creating " + f.name);
	f.write(text);
	f.close();
}

// random(max): null always returned 0
[null, undefined].forEach(function(max) {
	var nonzero = false;
	for (var i = 0; i < 200; i++) {
		var r = random(max);
		if (r < 0 || r >= 100) {
			failures.push("random(" + max + ") = " + r + ", out of the default range");
			break;
		}
		if (r != 0)
			nonzero = true;
	}
	if (!nonzero)
		failures.push("random(" + max + ") returned only 0");
});

// quote_msg(text, width, prefix): a null width returned undefined, and an
// undefined/null prefix became "undefined"/"null"
var text = "hello world";
check("quote_msg(text, null)", quote_msg(text, null), quote_msg(text));
check("quote_msg(text, undefined)", quote_msg(text, undefined), quote_msg(text));
check("quote_msg(text, 79, null)", quote_msg(text, 79, null), quote_msg(text, 79));
check("quote_msg(text, 79, undefined)", quote_msg(text, 79, undefined), quote_msg(text, 79));
check("quote_msg(text, 79) prefix", quote_msg(text, 79).indexOf(" > "), 0);

// wildmatch(str, spec): a null spec matched against the pattern "null";
// an omitted spec is "*"
check("wildmatch('abc', null)", wildmatch("abc", null), true);
check("wildmatch('abc', undefined)", wildmatch("abc", undefined), true);
check("wildmatch('abc', 'null')", wildmatch("abc", "null"), false);
// an omitted spec still lets the path argument follow it
check("wildmatch('a/b', undefined, true)", wildmatch("a/b", undefined, true), wildmatch("a/b", "*", true));
check("wildmatch('a/b', undefined, false)", wildmatch("a/b", undefined, false), wildmatch("a/b", "*", false));

// strftime(fmt, time): a passed but undefined or null time is invalid
// (null gave 1970; undefined already gave "-Invalid time-")
var year = strftime("%Y");
check("strftime('%Y', time())", strftime("%Y", time()), year);
check("strftime('%Y', null)", strftime("%Y", null), "-Invalid time-");
check("strftime('%Y', undefined)", strftime("%Y", undefined), "-Invalid time-");
check("strftime('%Y', NaN)", strftime("%Y", NaN), "-Invalid time-");

var base = system.temp_dir + format("null_args_%u_%u", time(), random(1000000));
var path = base + ".txt";
var dir = backslash(base + ".dir");
mkpath(system.temp_dir);
try {
	write_text(path, "data");

	// file_chmod(path, mode): mode is required; null used to set mode 0000
	throws("file_chmod(path, null)", function() { file_chmod(path, null); });
	throws("file_chmod(path, undefined)", function() { file_chmod(path, undefined); });

	// file_utime(path, atime, mtime): undefined/null mean now (null gave 1970,
	// undefined threw)
	var now = time();
	// Setting an explicit date can fail for reasons unrelated to this test
	// (e.g. a CIFS mount with forceuid, when not the mount's owner), so the
	// explicit-date cases run only if setting one works at all.
	var explicit_ok = file_utime(path, 1000000000, 1000000000);
	check("file_utime(path, null, null)", file_utime(path, null, null), true);
	if (file_date(path) < now - 60)
		failures.push("file_utime(path, null, null) set the date to " + file_date(path));
	if (explicit_ok) {
		check("file_utime(path, undefined, 1000000000)", file_utime(path, undefined, 1000000000), true);
		check("file_date() after file_utime(path, undefined, 1000000000)", file_date(path), 1000000000);
		check("file_utime(path, 1000000000, null)", file_utime(path, 1000000000, null), true);
		if (file_date(path) < now - 60)
			failures.push("file_utime(path, 1000000000, null) set the date to " + file_date(path));
	}

	// file_backup(path, level): null gave level 0 (no backup, but true)
	var backup0 = base + ".0.txt";
	check("file_backup(path, null)", file_backup(path, null), true);
	check("file_backup(path, null) made " + backup0, file_exists(backup0), true);
	file_remove(backup0);
	check("file_backup(path, undefined)", file_backup(path, undefined), true);
	check("file_backup(path, undefined) made " + backup0, file_exists(backup0), true);
	file_remove(backup0);

	// directory(pattern, flags): null dropped GLOB_MARK, so directories
	// lost their trailing slash
	mkpath(dir + "sub");
	[null, undefined].forEach(function(flags) {
		var list = directory(dir + "*", flags);
		check("directory(dir + '*', " + flags + ").length", list.length, 1);
		if (list.length > 0)
			check("directory(dir + '*', " + flags + ")[0] trailing slash", /[\/\\]$/.test(list[0]), true);
	});
}
finally {
	file_remove(path);
	file_remove(base + ".0.txt");
	rmdir(dir + "sub");
	rmdir(dir);
}

if (failures.length > 0)
	throw new Error("undefined/null argument failures:\n  " + failures.join("\n  "));
