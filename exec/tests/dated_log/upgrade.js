// dated_log_upgrade.js: the stock Dated Log Files patterns (main.ini) added
// for an upgraded system

load(js.exec_dir + "../../load/dated_log_upgrade.js");

var failures = [];

function check(desc, got, expect)
{
	var g = JSON.stringify(got);
	var e = JSON.stringify(expect);
	if (g !== e)
		failures.push(format("%s = %s, expected %s", desc, g, e));
}

function write_file(path, text)
{
	var f = new File(path);
	if (!f.open("w"))
		throw new Error("Error " + f.error + " creating " + path);
	f.write(text);
	f.close();
}

function read_text(path)
{
	var f = new File(path);
	if (!f.open("r"))
		return null;
	var text = f.read();
	f.close();
	return text;
}

function section(dir, name)
{
	var f = new File(dir + "main.ini");
	if (!f.open("r"))
		return null;
	var obj = f.iniGetObject(name);
	f.close();
	return obj;
}

var count = 0;
function scratch(main_ini, test)
{
	var dir = backslash(system.temp_dir + "dated_log_test." + (++count));
	mkpath(dir);
	if (main_ini !== null)
		write_file(dir + "main.ini", main_ini);
	try {
		test(dir);
	} finally {
		file_remove(dir + "main.ini");
		rmdir(dir);
	}
}

var ALL = ["logs/http-*.log", "logs/??????.log", "logs/??????.lol", "logs/TS??????.log", "logs/WS??????.log", "logs/MS??????.log", "logs/FS??????.log", "*.????????T??????.log"];

scratch("[dir]\n\tlogs=../data/\n", function (dir) {
	var before = read_text(dir + "main.ini");
	var result = upgrade_dated_logs(dir, /* dry_run: */ true);
	check("dry run", result.added, ALL);
	check("dry run changes nothing", read_text(dir + "main.ini"), before);

	result = upgrade_dated_logs(dir);
	check("upgrade: status", result.status, "added");
	check("upgrade: added", result.added, ALL);
	// A blank value (format=) reads as missing
	check("http section", section(dir, "dated_log:logs/http-*.log"), { archive: 0, format: "gz", remove: 0 });
	check("lol section", section(dir, "dated_log:logs/??????.lol"), { archive: 0, remove: 0 });
	check("other section kept", section(dir, "dir"), { logs: "../data/" });

	var after = read_text(dir + "main.ini");
	check("second upgrade", upgrade_dated_logs(dir).status, "none");
	check("second upgrade changes nothing", read_text(dir + "main.ini"), after);
});

// An existing pattern (in another case) is left as it is
scratch("[dated_log:LOGS/HTTP-*.LOG]\n\tarchive=3\n\tformat=zip\n\tremove=30\n", function (dir) {
	var result = upgrade_dated_logs(dir);
	check("existing: added", result.added, ALL.slice(1));
	check("existing: kept", section(dir, "dated_log:LOGS/HTTP-*.LOG"), { archive: 3, format: "zip", remove: 30 });
});

scratch(null, function (dir) {
	check("no main.ini: status", upgrade_dated_logs(dir).status, "error");
	check("no main.ini: not created", file_exists(dir + "main.ini"), false);
});

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
