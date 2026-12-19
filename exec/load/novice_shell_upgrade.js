// Adds the Synchronet (Novice) command shell of Synchronet v3.22 and later
// ([shell:NOVICE] of ctrl/main.ini, run by exec/novice.js) to an upgraded
// system that lacks it. Called by update.js:
//
// require("novice_shell_upgrade.js", "upgrade_novice_shell");
// var result = upgrade_novice_shell(system.ctrl_dir [, dry_run]);
//
// Users keep the shell they have: none is moved to the new one. A system
// that already has a NOVICE shell (code in any case) is left as it is. So
// that the shell list doesn't show two "Synchronet (Novice)" entries, a
// SIMPLE shell still named that (its v3.21 stock name) is renamed
// "Synchronet (Simple)". A missing main.ini is an error and nothing is
// created.
//
// Returns an object: { status, renamed }, where status is "none", "added"
// (or would be when dry_run is true) or "error" (with a message property),
// and renamed is true when the SIMPLE shell is (or would be) renamed.

"use strict";

var NOVICE_SHELL_NAME = "Synchronet (Novice)";
var NOVICE_SHELL_SIMPLE_NAME = "Synchronet (Simple)";

function upgrade_novice_shell(ctrl_dir, dry_run)
{
	var result = { status: "none", renamed: false };
	var path = ctrl_dir + "main.ini";

	if (!file_exists(path)) {
		result.status = "error";
		result.message = path + " does not exist";
		return result;
	}
	var ini = new File(path);
	if (!ini.open(dry_run ? "r" : "r+")) {
		result.status = "error";
		result.message = "Error " + ini.error + " opening " + path;
		return result;
	}
	// Format added keys and sections as SCFG writes main.ini
	ini.ini_key_prefix = "\t";
	ini.ini_section_separator = "";
	var sections = ini.iniGetSections("shell:") || [];
	var novice = null;
	var simple = null;
	for (var i = 0; i < sections.length; i++) {
		var code = sections[i].substr(6).toUpperCase();
		if (code == "NOVICE")
			novice = sections[i];
		else if (code == "SIMPLE")
			simple = sections[i];
	}
	if (novice === null) {
		result.status = "added";
		if (simple !== null && ini.iniGetValue(simple, "name") == NOVICE_SHELL_NAME)
			result.renamed = true;
		if (!dry_run
			&& ((result.renamed && !ini.iniSetValue(simple, "name", NOVICE_SHELL_SIMPLE_NAME))
				|| !ini.iniSetValue("shell:NOVICE", "name", NOVICE_SHELL_NAME)
				|| !ini.iniSetValue("shell:NOVICE", "ars", "")
				|| !ini.iniSetValue("shell:NOVICE", "settings", 0))) {
			result.status = "error";
			result.message = "Error " + ini.error + " writing " + path;
		}
	}
	ini.close();
	return result;
}

this;
