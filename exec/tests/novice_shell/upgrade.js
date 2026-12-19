// novice_shell_upgrade.js: the Synchronet (Novice) command shell (main.ini)
// added for an upgraded system

load(js.exec_dir + "../../load/novice_shell_upgrade.js");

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
	var dir = backslash(system.temp_dir + "novice_shell_test." + (++count));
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

var V321_SHELLS = "[shell:DEFAULT]\n\tname=Synchronet (Classic)\n\tars=\n\tsettings=0\n"
	+ "[shell:SIMPLE]\n\tname=Synchronet (Novice)\n\tars=COLS 80\n\tsettings=0\n";

// A v3.21 main.ini: NOVICE added, SIMPLE renamed
scratch(V321_SHELLS, function (dir) {
	var before = read_text(dir + "main.ini");
	var result = upgrade_novice_shell(dir, /* dry_run: */ true);
	check("dry run", result, { status: "added", renamed: true });
	check("dry run changes nothing", read_text(dir + "main.ini"), before);

	result = upgrade_novice_shell(dir);
	check("upgrade", result, { status: "added", renamed: true });
	// A blank value (ars=) reads as missing
	check("novice section", section(dir, "shell:NOVICE"), { name: "Synchronet (Novice)", settings: 0 });
	check("simple renamed", section(dir, "shell:SIMPLE"), { name: "Synchronet (Simple)", ars: "COLS 80", settings: 0 });
	check("default kept", section(dir, "shell:DEFAULT"), { name: "Synchronet (Classic)", settings: 0 });

	var after = read_text(dir + "main.ini");
	check("second upgrade", upgrade_novice_shell(dir).status, "none");
	check("second upgrade changes nothing", read_text(dir + "main.ini"), after);
});

// A SIMPLE shell the sysop renamed keeps its name
scratch("[shell:SIMPLE]\n\tname=Beginner\n\tars=\n\tsettings=0\n", function (dir) {
	check("custom name", upgrade_novice_shell(dir), { status: "added", renamed: false });
	check("custom name kept", section(dir, "shell:SIMPLE").name, "Beginner");
});

// No SIMPLE shell at all
scratch("[shell:DEFAULT]\n\tname=Synchronet (Classic)\n", function (dir) {
	check("no simple", upgrade_novice_shell(dir), { status: "added", renamed: false });
});

// An existing NOVICE shell (in another case) is left as it is
scratch(V321_SHELLS + "[shell:novice]\n\tname=Mine\n\tars=SYSOP\n\tsettings=0\n", function (dir) {
	var before = read_text(dir + "main.ini");
	check("existing", upgrade_novice_shell(dir), { status: "none", renamed: false });
	check("existing changes nothing", read_text(dir + "main.ini"), before);
});

scratch(null, function (dir) {
	check("no main.ini: status", upgrade_novice_shell(dir).status, "error");
	check("no main.ini: not created", file_exists(dir + "main.ini"), false);
});

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
