// Simple Synchronet Command Shell - for beginner/first-time users
// replaces simple.src/.bin

// @format.tab-size 4

"use strict";

require("sbbsdefs.js", "K_UPPER");
require("nodedefs.js", "NODE_MAIN");
load("termsetup.js");

var shell = load({}, "shell_lib.js");

function run_script(name)
{
	var script = system.mods_dir + name;
	if (!file_exists(script))
		script = system.exec_dir + name;
	js.exec(script, {});
}

// One MenuBar per screen, so a returning user finds the last item highlighted
var bars = {};
var MenuBar = load({}, "menubar.js").MenuBar;

// Display a menu and return the command key the user chose: one key, acted
// on at once (the arrow keys, Tab and Enter move and run the lightbar). A
// ';' reads a string command (see str_cmds.js) and returns "".
function get_command(menu)
{
	var keys = "";
	var key;

	for (key in menu.command)
		keys += key;
	if (menu.quit)
		keys += menu.quit;
	bbs.node_action = NODE_MAIN;
	console.clear();
	bbs.nodesync();
	bbs.menu("simple/" + menu.file);
	if (!bars[menu.file])
		bars[menu.file] = new MenuBar();
	if (bars[menu.file].refresh() > 0)
		key = bars[menu.file].getkey(keys + ";");
	else {	// no lightbar (turned off, or a terminal without cursor control)
		console.print("\x01n\x01h\x01bYour choice: \x01n");
		do {
			key = console.getkey(K_UPPER);
		} while (bbs.online && keys.indexOf(key) < 0 && key != ';');
	}
	if (!bbs.online)
		return "";
	if (key == ';') {
		console.print(";");
		var cmd = console.getstr(100, K_LINEWRAP);
		console.aborted = false;
		console.newline();
		console.line_counter = 0;
		if (cmd) {
			bbs.log_str(cmd);
			load({}, "str_cmds.js", cmd);
		}
		return "";
	}
	// The menu can't be used once a command is chosen: start it on a clear
	// screen (without a pause, as nothing past the menu is unread)
	console.clear(false);
	bbs.log_key(key);
	return key;
}

function send_email()
{
	console.putmsg("\x01/\x01b\x01hSend E-mail to (User name or number): \x01n", P_WORDWRAP);
	var name = console.getstr(40, K_UPRLWR | K_TRIM);
	if (!name)
		return;
	if (name.toUpperCase() == "SYSOP")
		name = "1";
	shell.send_email(name, console.noyes("\r\nAttach a file") ? WM_NONE : WM_FILE);
}

function post_message()
{
	if (shell.select_msg_area())
		bbs.post_msg();
}

function read_area()
{
	if (shell.select_msg_area())
		bbs.scan_msgs();
}

function new_msg_scan()
{
	console.print("\x01l\x01b\x01hScanning for new messages...\r\n");
	bbs.scan_subs(SCAN_NEW, /* all: */true);
}

function text_msg_scan()
{
	console.print("\x01l\x01b\x01hSearching for text in messages...\r\n");
	bbs.scan_subs(SCAN_FIND, /* all: */true);
}

function your_msg_scan()
{
	console.print("\x01l\x01b\x01hScanning for your messages...\r\n");
	bbs.scan_subs(SCAN_TOYOU, /* all: */true);
}

function list_area()
{
	if (shell.select_file_area())
		shell.list_files();
}

function new_file_scan()
{
	if (!console.yesno("\x01b\x01hUse \x01c" + bbs.atcode("NEWFILETIME") + "\x01b for new file scan date/time", P_WORDWRAP)) {
		var t = bbs.get_newscantime(bbs.new_file_time);
		if (typeof t != "number")	// not changed
			return;
		bbs.new_file_time = t;
	}
	bbs.scan_dirs(FL_ULTIME, /* all: */true);
}

function download()
{
	if (bbs.batch_dnload_total && console.yesno(bbs.text(bbs.text.DownloadBatchQ))) {
		bbs.batch_download();
		return;
	}
	console.putmsg("\x01/Enter the filename or wildcard to download\r\n", P_WORDWRAP);
	var spec = bbs.get_filespec();
	if (spec)
		shell.view_file_info(FI_DOWNLOAD, spec);
}

function upload()
{
	if (shell.select_file_area())
		shell.upload_file();
}

function logoff()
{
	shell.logoff(/* fast: */false);
}

function sub_menu(menu)
{
	while (bbs.online && !js.terminated) {
		var key = get_command(menu);
		if (key == menu.quit) {
			// Next time, highlight the screen's default, not its quit item
			delete bars[menu.file];
			break;
		}
		if (key && menu.command[key])
			menu.command[key]();
	}
}

var send_menu = {
	file: "sendmsg",
	quit: "Q",
	command: {
		E: send_email,
		P: post_message,
		N: function () { shell.send_netmail(); },
		A: function () { bbs.auto_msg(); },
	},
};

var read_menu = {
	file: "readmsg",
	quit: "Q",
	command: {
		E: function () { bbs.read_mail(); },
		F: function () { bbs.read_mail(MAIL_SENT); },
		A: read_area,
		B: function () { bbs.text_sec(); },
		N: new_msg_scan,
		Y: your_msg_scan,
		S: text_msg_scan,
		C: function () { run_script("msgscancfg.js"); },
	},
};

var file_menu = {
	file: "filelist",
	quit: "Q",
	command: {
		A: list_area,
		N: new_file_scan,
		P: function () {	// the menu's new-scan date/time, not shown as a key
			var t = bbs.get_newscantime(bbs.new_file_time);
			if (typeof t == "number")
				bbs.new_file_time = t;
		},
		F: function () {
			console.putmsg("\x01/\x01c\x01hFind Text in File Descriptions (no wildcards)\r\n", P_WORDWRAP);
			bbs.scan_dirs(FL_FINDDESC, /* all: */true);
		},
		S: function () {
			console.print("\x01/\x01c\x01hSearch for Filename(s)\r\n");
			bbs.scan_dirs(FL_NO_HDR, /* all: */true);
		},
		C: function () { run_script("filescancfg.js"); },
	},
};

var main_menu = {
	file: "main",
	command: {
		C: function () { bbs.chat_sec(); },
		Q: function () { bbs.qwk_sec(); },
		S: function () { sub_menu(send_menu); },
		R: function () { sub_menu(read_menu); },
		F: function () { sub_menu(file_menu); },
		O: function () { bbs.xtrn_sec(); },
		A: function () { bbs.user_config(); exit(); },
		P: function () { bbs.private_message(); console.line_counter = 0; },
		L: function () { console.clear(); bbs.whos_online(); },
		D: download,
		U: upload,
		G: logoff,
	},
};

// A Yes/No prompt for the pause before more output on a full screen
// (every pause, on builds without ContinuePrompt), restored on exit
var pause_text = system.text.ContinuePrompt || system.text.Pause;
bbs.replace_text(pause_text, "\x01n\x01h\x01b{\x01w@ContinueQ@? @Yes@/@No@\x01b} ");
js.on_exit("bbs.revert_text(" + pause_text + ")");

while (bbs.online && !js.terminated) {
	var cmd = get_command(main_menu);
	if (cmd && main_menu.command[cmd])
		main_menu.command[cmd]();
}
