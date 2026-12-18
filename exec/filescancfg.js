// File Scan Configuration menu

// Each command is on unless turned off in modopts.ini [filescancfg]
// (e.g. "protocol = false", with no comment after the value):
// new_scan_time   P  Change the new-scan date/time
// batch_flagging  B  Prompt for file actions in listings
// extended_desc   E  Show long descriptions in listings
// auto_file_scan  A  New file scan after new msg scan
// protocol        Z  Default protocol for downloads

"use strict";

require("sbbsdefs.js", "USER_EXPERT");
require("gettext.js", "gettext");
var prompts = bbs.mods.prompts || load(bbs.mods.prompts = {}, "user_info_prompts.js");
var options = load("modopts.js", "filescancfg");
if (!options)
	options = {};

var menufile = "xfercfg";
var bar = new (load({}, "menubar.js").MenuBar)();

// The command keys, less those turned off in modopts.ini
var commands = {
	P: "new_scan_time",
	B: "batch_flagging",
	E: "extended_desc",
	A: "auto_file_scan",
	Z: "protocol"
};
var cmdkeys = "?Q\r";
for (var cmd in commands) {
	if (options[commands[cmd]] !== false)
		cmdkeys += cmd;
}

// Displays the menu; true if it has lightbar (@BAR) items
function show_menu()
{
	bbs.menu(menufile);
	// The hints (after the menu, which clears any from before it)
	var hints = {
		P: gettext("Change the new-scan date/time"),
		Z: gettext("Default protocol for downloads"),
		B: gettext("Prompt for file actions in listings"),
		E: gettext("Show long descriptions in listings"),
		A: gettext("New file scan after new msg scan"),
	};
	if (typeof console.add_hint == "function") {
		for (var key in hints) {
			if (cmdkeys.indexOf(key) >= 0)
				console.add_hint(key, hints[key]);
		}
	}
	return bar.refresh() > 0;
}

var menu_shown = false;	// the menu is still on the screen (an expert user's '?')

while(bbs.online && !js.terminated) {
	var lightbar = menu_shown;
	menu_shown = false;
	if(!(user.settings & USER_EXPERT))
		lightbar = show_menu();
	bbs.nodesync();
	console.print(options.prompt || ("\r\n\x01y\x01h" + gettext("File List Config") + ": \x01n"), P_ATCODES);
	var key;
	if(lightbar) {	// arrow keys, Tab and Enter select an item
		bar.restrict(cmdkeys);	// (not those turned off)
		key = bar.getkey(cmdkeys);
		if(key !== '\r')
			console.print(key);
		console.newline();
		console.line_counter = 0;	// (nothing displayed so far is unread)
	} else
		key = console.getkeys(cmdkeys, 0, K_UPPER);
	bbs.log_key(key);

	switch(key) {
		case '?':
			if(user.settings & USER_EXPERT)
				menu_shown = show_menu();
			continue;
		case 'P':
			var val = bbs.get_newscantime(bbs.new_file_time);
			if(val !== null)
				bbs.new_file_time = val;
			break;
		case 'B':
			user.settings ^= USER_BATCHFLAG;
			if (user.settings & USER_EXPERT) {
				console.print("\r\n" + gettext("Batch flagging in file listings is now") + ": \x01h", P_WORDWRAP);
				console.print(bbs.text((user.settings & USER_BATCHFLAG) ? bbs.text.On : bbs.text.Off));
				console.newline();
			}
			break;
		case 'E':
			user.settings ^= USER_EXTDESC;
			if (user.settings & USER_EXPERT) {
				console.print("\r\n" + gettext("Extended file description display is now") + ": \x01h", P_WORDWRAP);
				console.print(bbs.text((user.settings & USER_EXTDESC) ? bbs.text.On : bbs.text.Off));
				console.newline();
			}
			break;
		case 'A':
			user.settings ^= USER_ANFSCAN;
			if (user.settings & USER_EXPERT) {
				console.print("\r\n" + gettext("Automatic new file scan is now") + ": \x01h", P_WORDWRAP);
				console.print(bbs.text((user.settings & USER_ANFSCAN) ? bbs.text.On : bbs.text.Off));
				console.newline();
			}
			break;
		case 'Z':
			prompts.get_protocol(user, options);
			break;
		default:
			exit();
			
	}
	if(user.settings & USER_EXPERT)
		break;
}
