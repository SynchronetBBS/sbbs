// Adds the stock Dated Log Files patterns of Synchronet v3.22 and later
// ([dated_log:<pattern>] sections of ctrl/main.ini) that an upgraded system
// lacks, so that they appear in SCFG (System->Log Files). Called by
// update.js:
//
// require("dated_log_upgrade.js", "upgrade_dated_logs");
// var result = upgrade_dated_logs(system.ctrl_dir [, dry_run]);
//
// The patterns are added with 0 days (never archive, never remove), so
// nothing changes until the sysop sets the ages. A pattern main.ini already
// has (in any case) is left as it is. A missing main.ini is an error and
// nothing is created.
//
// Returns an object: { status, added }, where status is "none", "added"
// (added is an array of the patterns added, or that would be when dry_run
// is true) or "error" (with a message property).

"use strict";

var DATED_LOG_STOCK_PATTERNS = [
	{ pattern: "logs/http-*.log", format: "gz" },	// Web Server access logs
	{ pattern: "logs/??????.log", format: "" },		// Terminal Server activity (MMDDYY.log)
	{ pattern: "logs/??????.lol", format: "" },		// Logoff lists (MMDDYY.lol)
	{ pattern: "logs/TS??????.log", format: "gz" },	// Control Panel (sbbsctrl) logs
	{ pattern: "logs/WS??????.log", format: "gz" },
	{ pattern: "logs/MS??????.log", format: "gz" },
	{ pattern: "logs/FS??????.log", format: "gz" },
	{ pattern: "*.????????T??????.log", format: "gz" }	// Timestamp Rotated Files (e.g. error.20261204T191020.log)
];

function upgrade_dated_logs(ctrl_dir, dry_run)
{
	var result = { status: "none", added: [] };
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
	var existing = (ini.iniGetSections("dated_log:") || []).map(function (s) {
		return s.toLowerCase();
	});
	for (var i = 0; i < DATED_LOG_STOCK_PATTERNS.length; i++) {
		var stock = DATED_LOG_STOCK_PATTERNS[i];
		var section = "dated_log:" + stock.pattern;
		if (existing.indexOf(section.toLowerCase()) >= 0)
			continue;
		result.added.push(stock.pattern);
		result.status = "added";
		if (dry_run)
			continue;
		if (!ini.iniSetValue(section, "archive", 0)
			|| !ini.iniSetValue(section, "format", stock.format)
			|| !ini.iniSetValue(section, "remove", 0)) {
			result.status = "error";
			result.message = "Error " + ini.error + " writing " + path;
			break;
		}
	}
	ini.close();
	return result;
}

this;
