// file_islink() and file_realpath(): symbolic links are detected without being
// followed, and resolved to their canonical target.
//
// There is no JS call to create a symbolic link, so the fixture is built with
// the shell's 'ln -s'; the link checks are skipped where that is unavailable
// (e.g. Windows).

function check(what, got, want)
{
	if (got !== want)
		throw new Error(what + " = '" + got + "', expected '" + want + "'");
}

var dir = backslash(system.temp_dir) + "file_islink_test";

// Links first: file_remove() of a link removes the link, not its target.
function cleanup()
{
	["flink", "dlink", "dangling", "real/f.txt"].forEach(function (n) { file_remove(dir + "/" + n); });
	rmdir(dir + "/real/sub");
	rmdir(dir + "/real");
	rmdir(dir);
}

cleanup();	// leftovers from an earlier failed run
mkpath(dir + "/real/sub");
var f = new File(dir + "/real/f.txt");
if (!f.open("w"))
	throw new Error("cannot create " + f.name);
f.writeln("x");
f.close();

check("islink(regular file)", file_islink(dir + "/real/f.txt"), false);
check("islink(directory)", file_islink(dir + "/real"), false);
check("islink(missing)", file_islink(dir + "/nope"), false);
check("islink('')", file_islink(""), false);
check("realpath(missing)", file_realpath(dir + "/nope"), null);
check("realpath('')", file_realpath(""), null);

var real = file_realpath(dir + "/real/f.txt");
if (real === null)
	throw new Error("realpath(regular file) = null");
check("realpath(a/../a/./f)", file_realpath(dir + "/real/../real/./f.txt"), real);

system.exec("ln -s " + dir + "/real/f.txt " + dir + "/flink 2>/dev/null");
if (file_islink(dir + "/flink")) {
	system.exec("ln -s real " + dir + "/dlink");
	system.exec("ln -s /nonexistent " + dir + "/dangling");
	check("islink(file link)", file_islink(dir + "/flink"), true);
	check("islink(dir link)", file_islink(dir + "/dlink"), true);
	check("islink(dangling)", file_islink(dir + "/dangling"), true);
	check("islink(path through dir link)", file_islink(dir + "/dlink/f.txt"), false);
	check("realpath(file link)", file_realpath(dir + "/flink"), real);
	check("realpath(through dir link)", file_realpath(dir + "/dlink/f.txt"), real);
	check("realpath(dangling)", file_realpath(dir + "/dangling"), null);
}

cleanup();
