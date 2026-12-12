// E-mail Section - Loadable Module

require("sbbsdefs.js", "WM_NONE");
require("userdefs.js", "USER_EXPERT");
var shell = load({}, "shell_lib.js");
var userprops = bbs.mods.userprops || load(bbs.mods.userprops = {}, "userprops.js");
var options = load("modopts.js", "email_sec", {});
var ini_section = "netmail sent";
var bar = new (load({}, "menubar.js").MenuBar)();

// Displays the menu; true if it has lightbar (@BAR) items
function show_menu()
{
	bbs.menu("e-mail");
	return bar.refresh() > 0;
}

var menu_shown = false;	// the menu is still on the screen (an expert user's '?')
while(bbs.online) {
	var lightbar = menu_shown;
	menu_shown = false;
	if(!(user.settings & USER_EXPERT))
		lightbar = show_menu();
	bbs.nodesync();
	console.newline();
	console.print(options.prompt || "\x01_\x01y\x01hE-mail: \x01n");
	var wm_mode = WM_NONE;
	var cmdkeys = "LSARUFNKQ?\r";
	var key;
	if(lightbar) {	// arrow keys, Tab and Enter select an item
		key = bar.getkey(cmdkeys);
		if(key !== '\r')
			console.print(key);
		console.newline();
		console.line_counter = 0;	// (nothing displayed so far is unread)
	} else
		key = console.getkeys(cmdkeys, 0, K_UPPER);
	switch(key) {
		case 'L':	// List/read your mail
			bbs.exec("?msglist.js mail -preview");
			break;
		case 'R':	// Read your mail
		case 'U':	// Read your un-read mail
		case 'K':	// Read/Kill sent mail
			const MAIL_LM_MODE = LM_REVERSE;
			var lm_mode = user.mail_settings & MAIL_LM_MODE;
			if(key == 'U')
				lm_mode |= LM_UNREAD;
			var new_lm_mode = bbs.read_mail(key == 'K' ? MAIL_SENT : MAIL_YOUR, user.number, lm_mode) & MAIL_LM_MODE;
			if(new_lm_mode != (lm_mode & MAIL_LM_MODE)) {
				if(new_lm_mode & MAIL_LM_MODE)
					user.mail_settings |= MAIL_LM_MODE;
				else
					user.mail_settings &= ~MAIL_LM_MODE;
			}
			break;
		case 'F':	// Send Feedback
			shell.send_feedback();
			break;
		case 'A':	// Send file attachment
			wm_mode = WM_FILE;
		case 'S':	// Send Mail
			shell.send_email(null, wm_mode);
			break;
		case 'N':	// Send NetMail
			shell.send_netmail(null, wm_mode);
			break;
		default:
			exit(0);
		case '?':	// Display menu
			if(user.settings & USER_EXPERT)
				menu_shown = show_menu();
			break;
	}
}
