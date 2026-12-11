// confirm_prompt_upgrade.js: the Confirm/Deny Prompt modules (main.ini) set
// for an upgraded system, from any text.ini override of YesNoQuestion or
// NoYesQuestion

load(js.exec_dir + "../../load/confirm_prompt_upgrade.js");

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

// A module's command line in main.ini: undefined when the key is missing,
// "" when it's blank (which iniGetValue() doesn't distinguish)
function module_key(dir, key)
{
	var f = new File(dir + "main.ini");
	if (!f.open("r"))
		return null;
	var value;
	var keys = f.iniGetKeys("module") || [];
	if (keys.indexOf(key) >= 0)
		value = f.iniGetValue("module", key, "");
	f.close();
	return value;
}

var count = 0;
// A scratch ctrl dir with the given text.ini (null for none) and main.ini
// (null for none) contents
function scratch(text_ini, main_ini, test)
{
	var dir = backslash(system.temp_dir + "confirm_prompt_test." + (++count));
	mkpath(dir);
	if (text_ini !== null)
		write_file(dir + "text.ini", text_ini);
	if (main_ini !== null)
		write_file(dir + "main.ini", main_ini);
	try {
		test(dir);
	} finally {
		file_remove(dir + "text.ini");
		file_remove(dir + "main.ini");
		rmdir(dir);
	}
}

var MAIN_INI = "[module]\n\tlogon=logon\n";

// No text.ini: the scripts the stock strings ran
scratch(null, MAIN_INI, function (dir) {
	var result = upgrade_confirm_prompts(dir, /* dry_run: */ true);
	check("stock: dry run", result.changes, [
		{ key: "confirm", text_id: "YesNoQuestion", override: false, cmd: "yesnobar" },
		{ key: "deny", text_id: "NoYesQuestion", override: false, cmd: "noyesbar" }
	]);
	check("stock: dry run changes nothing", read_text(dir + "main.ini"), MAIN_INI);

	check("stock: update", upgrade_confirm_prompts(dir).status, "converted");
	check("stock: confirm", module_key(dir, "confirm"), "yesnobar");
	check("stock: deny", module_key(dir, "deny"), "noyesbar");
	check("stock: confirm.ars", module_key(dir, "confirm.ars"), "");
	check("stock: other module kept", module_key(dir, "logon"), "logon");

	var after = read_text(dir + "main.ini");
	check("stock: second update", upgrade_confirm_prompts(dir).status, "none");
	check("stock: second update changes nothing", read_text(dir + "main.ini"), after);
});

// A text.ini without these strings: the same
scratch("Pause=\"[Hit a key]\"\n", MAIN_INI, function (dir) {
	upgrade_confirm_prompts(dir);
	check("other overrides: confirm", module_key(dir, "confirm"), "yesnobar");
	check("other overrides: deny", module_key(dir, "deny"), "noyesbar");
});

// A script override becomes the module's command line; a plain prompt
// leaves the module blank (none), so the prompt is displayed
scratch("YesNoQuestion=@EXEC:mybar -x@\nNoYesQuestion=\"%s? (y/N) \"\n", MAIN_INI, function (dir) {
	var result = upgrade_confirm_prompts(dir);
	check("overrides", result.changes, [
		{ key: "confirm", text_id: "YesNoQuestion", override: true, cmd: "mybar -x" },
		{ key: "deny", text_id: "NoYesQuestion", override: true, cmd: "" }
	]);
	check("overrides: confirm", module_key(dir, "confirm"), "mybar -x");
	check("overrides: deny (blank)", module_key(dir, "deny"), "");

	var after = read_text(dir + "main.ini");
	check("overrides: blank key kept by a second update", upgrade_confirm_prompts(dir).status, "none");
	check("overrides: second update changes nothing", read_text(dir + "main.ini"), after);
});

// An override by number, and a key main.ini already has (kept)
scratch("562=@EXEC:mine@\n", "[module]\n\tconfirm=theirs\n", function (dir) {
	var result = upgrade_confirm_prompts(dir);
	check("by number", result.changes, [{ key: "deny", text_id: "NoYesQuestion", override: true, cmd: "mine" }]);
	check("existing key kept", module_key(dir, "confirm"), "theirs");
	check("by number: deny", module_key(dir, "deny"), "mine");
});

// A script with other text around it is displayed as before (no module)
scratch("YesNoQuestion=\"\\r\\n@EXEC:yesnobar@\"\n", MAIN_INI, function (dir) {
	upgrade_confirm_prompts(dir);
	check("script with text: no module", module_key(dir, "confirm"), "");
});

// A missing main.ini is an error and nothing is created
scratch("YesNoQuestion=@EXEC:mybar@\n", null, function (dir) {
	check("no main.ini: status", upgrade_confirm_prompts(dir).status, "error");
	check("no main.ini: not created", file_exists(dir + "main.ini"), false);
});

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
