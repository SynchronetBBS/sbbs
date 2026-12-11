// Sets the Confirm Prompt and Deny Prompt loadable modules of Synchronet
// v3.22 and later (confirm and deny in the [module] section of
// ctrl/main.ini) for a system upgraded from v3.21 or older, so that its
// yes/no prompts look as they did. Called by update.js:
//
// require("confirm_prompt_upgrade.js", "upgrade_confirm_prompts");
// var result = upgrade_confirm_prompts(system.ctrl_dir [, dry_run]);
//
// Before v3.22, the YesNoQuestion and NoYesQuestion text strings chose the
// prompt displayed by yesno() and noyes(): the stock strings ran yesnobar
// and noyesbar (@EXEC:yesnobar@). Now the modules are run first and the
// strings, plain prompts in the stock text.dat, are only displayed when no
// module is set (or the user meets none of its access requirements). For
// each module that main.ini has no key for:
//
// - with no override of its text string in text.ini (by name or number),
//   it is set to the script the stock string ran (yesnobar or noyesbar)
// - an override that is only a script, @EXEC:<cmd>@, becomes the module's
//   command line (<cmd>)
// - any other override (e.g. a plain prompt) leaves the module blank (no
//   module), so that the override is displayed as before
//
// Nothing is done for a module that main.ini already has a key for, even a
// blank one (so running this twice changes nothing, and a value saved by
// SCFG is never replaced). A missing main.ini is an error and nothing is
// created.
//
// Returns an object: { status, changes }, where status is "none",
// "converted" (changes is an array of { key, text_id, cmd, override }:
// what was set, or would be when dry_run is true, and whether it came from
// a text.ini override) or "error" (with a message property).

"use strict";

var CONFIRM_PROMPT_MODULES = [
	{ key: "confirm", text_id: "YesNoQuestion", text_num: 559, stock_cmd: "yesnobar" },
	{ key: "deny", text_id: "NoYesQuestion", text_num: 562, stock_cmd: "noyesbar" }
];

// The text.ini override of a text string (by its name or its number), or
// undefined for none
function confirm_prompt_override(text_ini, mod)
{
	var value = text_ini.iniGetValue(null, mod.text_id);
	if (value === undefined)
		value = text_ini.iniGetValue(null, String(mod.text_num));
	return value;
}

// The module command line for a text string override
function confirm_prompt_cmd(value)
{
	var match = String(value).match(/^\s*@EXEC:([^@]+)@\s*$/i);
	return match ? match[1] : "";
}

// Whether an ini file section has a key, even one with a blank value
// (which iniGetValue() does not distinguish from a missing key)
function confirm_prompt_has_key(file, section, key)
{
	var keys = file.iniGetKeys(section) || [];
	for (var i = 0; i < keys.length; i++) {
		if (keys[i].toLowerCase() == key.toLowerCase())
			return true;
	}
	return false;
}

function upgrade_confirm_prompts(ctrl_dir, dry_run)
{
	var result = { status: "none", changes: [] };
	var text_path = ctrl_dir + "text.ini";
	var main_path = ctrl_dir + "main.ini";

	if (!file_exists(main_path)) {
		result.status = "error";
		result.message = main_path + " does not exist";
		return result;
	}
	var main_ini = new File(main_path);
	if (!main_ini.open(dry_run ? "r" : "r+")) {
		result.status = "error";
		result.message = "Error " + main_ini.error + " opening " + main_path;
		return result;
	}
	// Format added keys and sections as SCFG writes main.ini
	main_ini.ini_key_prefix = "\t";
	main_ini.ini_section_separator = "";
	var todo = [];
	for (var i = 0; i < CONFIRM_PROMPT_MODULES.length; i++) {
		if (!confirm_prompt_has_key(main_ini, "module", CONFIRM_PROMPT_MODULES[i].key))
			todo.push(CONFIRM_PROMPT_MODULES[i]);
	}
	if (!todo.length) {
		main_ini.close();
		return result;
	}

	var text_ini = null;
	if (file_exists(text_path)) {
		text_ini = new File(text_path);
		if (!text_ini.open("r")) {
			result.status = "error";
			result.message = "Error " + text_ini.error + " opening " + text_path;
			main_ini.close();
			return result;
		}
	}
	for (var i = 0; i < todo.length; i++) {
		var mod = todo[i];
		var value = text_ini ? confirm_prompt_override(text_ini, mod) : undefined;
		var change = { key: mod.key, text_id: mod.text_id, override: value !== undefined };
		change.cmd = change.override ? confirm_prompt_cmd(value) : mod.stock_cmd;
		result.changes.push(change);
	}
	if (text_ini)
		text_ini.close();

	result.status = "converted";
	for (var i = 0; !dry_run && i < result.changes.length; i++) {
		var c = result.changes[i];
		if (!main_ini.iniSetValue("module", c.key, c.cmd)
			|| !main_ini.iniSetValue("module", c.key + ".ars", "")) {
			result.status = "error";
			result.message = "Error " + main_ini.error + " writing " + main_path;
			break;
		}
	}
	main_ini.close();
	return result;
}

this;
