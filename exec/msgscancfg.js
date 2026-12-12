// Message Scan Configuration menu

require("sbbsdefs.js", "USER_EXPERT");
require("gettext.js", "gettext");

"use strict";

var menufile = "maincfg";
var bar = new (load({}, "menubar.js").MenuBar)();

// Displays the menu; true if it has lightbar (@BAR) items
function show_menu()
{
	bbs.menu(menufile);
	return bar.refresh() > 0;
}

var menu_shown = false;	// the menu is still on the screen (an expert user's '?')

while(bbs.online && !js.terminated) {
	var lightbar = menu_shown;
	menu_shown = false;
	if(!(user.settings & USER_EXPERT))
		lightbar = show_menu();
	bbs.nodesync();
	console.print("\r\n\x01y\x01h" + gettext("Message") + " " + gettext("Config") + ": \x01n");
	var cmdkeys = "?QNPISRW\r";
	var key;
	if(lightbar) {	// arrow keys, Tab and Enter select an item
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
		default:	// Quit
			exit();
	}
	if(user.settings & USER_EXPERT)	// novice users return to the menu
		break;
}
