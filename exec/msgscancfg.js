// Message Scan Configuration menu

// Each command is on unless turned off in modopts.ini [msgscancfg]
// (e.g. "save = false", with no comment after the value):
// new_scan          N  Choose areas for new-message scans
// your_scan         S  Choose areas for to-you scans
// pointers          P  Set where new scans start
// reinit_pointers   I  Undo pointer changes made this call
// reload            R  Discard unsaved scan changes
// save              W  Save scan settings now
// clear_screen      C  Clear the screen between messages
// new_scan_prompt   A  Ask at logon for a new-message scan
// your_scan_prompt  Y  Ask at logon for a to-you scan

require("sbbsdefs.js", "USER_EXPERT");
require("gettext.js", "gettext");

"use strict";

var options = load("modopts.js", "msgscancfg", {});
var menufile = "maincfg";
var bar = new (load({}, "menubar.js").MenuBar)();

// The command keys, less those turned off in modopts.ini
var commands = {
	N: "new_scan",
	S: "your_scan",
	P: "pointers",
	I: "reinit_pointers",
	R: "reload",
	W: "save",
	C: "clear_screen",
	A: "new_scan_prompt",
	Y: "your_scan_prompt"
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
		N: gettext("Choose areas for new-message scans"),
		S: gettext("Choose areas for to-you scans"),
		P: gettext("Set where new scans start, by area"),
		I: gettext("Undo pointer changes made this call"),
		R: gettext("Discard unsaved scan changes"),
		W: gettext("Save scan settings now"),
		C: gettext("Clear the screen between messages"),
		A: gettext("Ask at logon: scan for new msgs?"),
		Y: gettext("Ask at logon: scan for msgs to you?"),
	};
	if (typeof console.add_hint == "function") {
		for (var key in hints) {
			if (cmdkeys.indexOf(key) >= 0)
				console.add_hint(key, hints[key]);
		}
	}
	return bar.refresh() > 0;
}

// Flips a user setting (and says so to an expert user, who sees no menu)
function toggle(flag, what)
{
	user.settings ^= flag;
	if (user.settings & USER_EXPERT) {
		console.print("\r\n" + what + ": \x01h", P_WORDWRAP);
		console.print(bbs.text((user.settings & flag) ? bbs.text.On : bbs.text.Off));
		console.newline();
	}
}

var menu_shown = false;	// the menu is still on the screen (an expert user's '?')

while(bbs.online && !js.terminated) {
	var lightbar = menu_shown;
	menu_shown = false;
	if(!(user.settings & USER_EXPERT))
		lightbar = show_menu();
	bbs.nodesync();
	console.print("\r\n\x01y\x01h" + gettext("Message Scan Config") + ": \x01n");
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
		case 'N':
			bbs.cfg_msg_scan(SCAN_CFG_NEW);
			break;
		case 'S':
			bbs.cfg_msg_scan(SCAN_CFG_TOYOU);
			break;
		case 'P':
			bbs.cfg_msg_ptrs();
			break;
		case 'I':
			bbs.reinit_msg_ptrs();
			break;
		case 'R':
			bbs.reload_msg_scan();
			console.print("\r\n" + gettext("Message scan configuration and pointers re-loaded.") + "\r\n", P_WORDWRAP);
			break;
		case 'W':
			bbs.save_msg_scan();
			console.print("\r\n" + gettext("Message scan configuration and pointers saved.") +  "\r\n", P_WORDWRAP);
			break;
		case 'C':
			toggle(USER_CLRSCRN, gettext("Clear screen between messages is now"));
			break;
		case 'A':
			toggle(USER_ASK_NSCAN, gettext("Ask for a new message scan at logon is now"));
			break;
		case 'Y':
			toggle(USER_ASK_SSCAN, gettext("Ask for a your-message scan at logon is now"));
			break;
		default:	// Quit
			exit();
	}
	if(user.settings & USER_EXPERT)	// novice users return to the menu
		break;
}
