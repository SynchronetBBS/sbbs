// file_islink() and file_realpath(): symbolic links are detected without being
// followed, and resolved to their canonical target.
//
// There is no JS call to create a symbolic link, so the fixture is built with
// the shell's 'ln -s', or on Windows with 'mklink /J' (a directory junction,
// which unlike a symbolic link needs no privilege); the link checks are
// skipped where neither can create a link.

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
	// rmdir() of a junction removes the junction, not its target
	rmdir(dir + "/junc");
	rmdir(dir + "/jdangling");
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

if (system.platform == "Win32") {
	var wdir = dir.replace(/\//g, "\\");
	system.exec('mklink /J "' + wdir + '\\junc" "' + wdir + '\\real" >NUL 2>&1');
	if (file_islink(dir + "/junc")) {
		system.exec('mklink /J "' + wdir + '\\jdangling" "' + wdir + '\\gone" >NUL 2>&1');
		check("islink(junction)", file_islink(dir + "/junc"), true);
		check("islink(junction/)", file_islink(dir + "/junc/"), true);
		check("islink(dangling junction)", file_islink(dir + "/jdangling"), true);
		check("islink(path through junction)", file_islink(dir + "/junc/f.txt"), false);
		check("realpath(junction)", file_realpath(dir + "/junc"), file_realpath(dir + "/real"));
		check("realpath(through junction)", file_realpath(dir + "/junc/f.txt"), real);
		check("realpath(dangling junction)", file_realpath(dir + "/jdangling"), null);
	}
} else {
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
}

cleanup();
