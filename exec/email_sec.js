// E-mail Section - Loadable Module

// Each command is on unless turned off in modopts.ini [email_sec]
// (e.g. "send_netmail = false", with no comment after the value):
// list             L  List/read your mail
// read             R  Read your mail
// read_unread      U  Read your un-read mail
// read_sent        K  Read/kill sent mail
// send             S  Send mail
// send_netmail     N  Send NetMail
// send_attachment  A  Send a file attachment
// feedback         F  Send feedback to the sysop

require("sbbsdefs.js", "WM_NONE");
require("userdefs.js", "USER_EXPERT");
require("menu_cmds.js", "menu_cmd_keys");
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

var cmdkeys = menu_cmd_keys("Q?\r", {
	L: "list",
	R: "read",
	U: "read_unread",
	K: "read_sent",
	S: "send",
	N: "send_netmail",
	A: "send_attachment",
	F: "feedback"
}, options);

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
