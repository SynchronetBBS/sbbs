// Unit test for exec/load/door_binary.js -- no network (the download is a stub).
//
//     jsexec <sbbs>/xtrn/tests/door_binary_test.js
//
// Windows only: there is no download elsewhere.

load("door_binary.js");

var fail = 0;
function ok(cond, msg) { if (!cond) { fail++; print("FAIL: " + msg); } else print("ok: " + msg); }

var root = backslash(backslash(system.temp_dir) + "door_binary_test");
var a = root + "a/", b = root + "b/";
var update = false, served = null, asked = [], unverified = 0;

function put(path, text)
{
	var f = new File(path);
	if (!f.open("wb"))
		throw new Error("cannot write " + path);
	f.write(text);
	f.close();
}

function get(path)
{
	var f = new File(path), text;
	if (!f.open("rb"))
		return null;
	text = f.read();
	f.close();
	return text;
}

// members: { name: text, ... }
function make_zip(name, members)
{
	var paths = [], i;

	for (i in members) {
		put(root + i, members[i]);
		paths.push(root + i);
	}
	file_remove(root + name);
	new Archive(root + name).create("zip", false, paths);
	paths.forEach(function (path) { file_remove(path); });
	return root + name;
}

xtrn_mirror_flag = function (opt) { return opt == "-update" && update; };
xtrn_mirror_try = function (url, path, verify, tls_trust) {
	var good = false;

	asked.push(url);
	if (tls_trust !== "system" || url.indexOf("https://") != 0)
		unverified++;
	if (!served || !file_copy(served, path))
		return 0;
	try { good = verify(path); } catch (e) { }
	if (!good)
		file_remove(path);
	return good ? file_size(path) : 0;
};

if (door_platform(system.platform) != "win32") {
	print("skipped: not Windows");
	exit(0);
}

mkpath(a);
mkpath(b);
var good = make_zip("good.zip", { "tdoor.exe": "MZ new", "readme.txt": "x" });
var html = make_zip("html.zip", { "tdoor.exe": "<html>" });
var other = make_zip("other.zip", { "readme.txt": "MZ" });
var full = make_zip("full.zip", { "tdoor.exe": "MZ full", "t.dat": "data", "readme.txt": "x" });
put(root + "junk.zip", "<html>404</html>");

ok(door_binary_get("tdoor", a) === 1, "nothing to download: fails");
ok(asked.length == DOOR_BINARY_URLS.length, "every URL is tried");
ok(!file_exists(a + "tdoor.exe"), "nothing installed on failure");

[ html, other, root + "junk.zip" ].forEach(function (zip) {
	served = zip;
	ok(door_binary_get("tdoor", a) === 1 && !file_exists(a + "tdoor.exe"),
	   "rejected: " + file_getname(zip));
});

served = good;
asked = [];
ok(door_binary_get("tdoor", a) === 0 && get(a + "tdoor.exe") === "MZ new", "downloaded");
ok(asked.length == 1, "stops at the first URL that works");
ok(!file_isdir(backslash(system.temp_dir) + "door_binary_tdoor"), "temporary directory removed");

asked = [];
ok(door_binary_get("tdoor", a) === 0 && !asked.length, "present: no download");
ok(door_binary_get("tdoor", b) === 0 && get(b + "tdoor.exe") === "MZ new" && !asked.length,
   "copied from another door");

put(b + "tdoor.exe", "MZ old");
update = true;
served = null;
ok(door_binary_get("tdoor", b) === 1 && get(b + "tdoor.exe") === "MZ old",
   "failed update leaves the existing executable");
served = good;
ok(door_binary_get("tdoor", b) === 0 && get(b + "tdoor.exe") === "MZ new", "updated");

// A door that needs a data file from the zip too
update = false;
served = good;
file_remove(b + "tdoor.exe");
ok(door_binary_get("tdoor", b, undefined, [ "t.dat" ]) === 1 && !file_exists(b + "t.dat"),
   "data file not in the zip: fails");
served = full;
asked = [];
ok(door_binary_get("tdoor", b, undefined, [ "t.dat" ]) === 0 && get(b + "t.dat") === "data"
   && get(b + "tdoor.exe") === "MZ new" && asked.length == 1,
   "executable copied from another door, data file downloaded");
ok(!file_exists(b + "readme.txt"), "nothing else is extracted");
asked = [];
ok(door_binary_get("tdoor", b, undefined, [ "t.dat" ]) === 0 && !asked.length,
   "both present: no download");
put(b + "t.dat", "old");
update = true;
ok(door_binary_get("tdoor", b, undefined, [ "t.dat" ]) === 0 && get(b + "t.dat") === "data"
   && get(b + "tdoor.exe") === "MZ full", "both updated");

ok(!unverified, "every download requires a valid server certificate");

[ a + "tdoor.exe", b + "tdoor.exe", b + "t.dat", good, html, other, full, root + "junk.zip" ].forEach(file_remove);
rmdir(a);
rmdir(b);
rmdir(root);

print(fail ? ("\n" + fail + " FAILURES") : "\nALL PASS");
exit(fail ? 1 : 0);
