// User (default) settings/configuration menu
// for Synchronet v3.21+

"use strict";

console.clear();
require("sbbsdefs.js", 'SS_USERON');
require("userdefs.js", 'USER_SPIN');
require("nodedefs.js", 'NODE_DFLT');
require("gettext.js", 'gettext');
var prompts = bbs.mods.prompts || load(bbs.mods.prompts = {}, "user_info_prompts.js");
var termdesc = bbs.mods.termdesc || load(bbs.mods.termdesc = {}, "termdesc.js");
var lang = bbs.mods.lang || load(bbs.mods.lang = {}, "lang.js");
var options = load("modopts.js", "user_settings", {});

prompts.operation = "";

function on_or_off(on)
{
	return bbs.text(on ? bbs.text.On : bbs.text.Off);
}

// Asks a yes/no question about an on/off setting: the default answer is the
// current setting (Yes if it is on, No if it is off), so Enter keeps it
function ask_setting(flag, question, inverted)
{
	var on = !!(thisuser.settings & flag) !== !!inverted;
	var answer = on ? console.yesno(question, P_WORDWRAP) : !console.noyes(question, P_WORDWRAP);
	if (console.aborted)
		return;
	if (answer !== !!inverted)
		thisuser.settings |= flag;
	else
		thisuser.settings &= ~flag;
}

// Cuts a value to 'room' columns (a "~" marks the cut), dropping any
// attribute codes, so that an item stays on one line of a narrow terminal
function fit(value, room)
{
	value = String(value).replace(/\x01./g, "");
	if (room >= 4 && value.length > room)
		value = value.substr(0, room - 1) + "~";
	return value;
}

function display_menu(thisuser)
{
	// Columns left for a value after "[X] Label           : "
	var room = console.screen_columns - 1 - 22;
	var keys = '\r';

	const curspin = fit((thisuser.settings & USER_SPIN) ? bbs.text(bbs.text.On)
		: (thisuser.settings & USER_NOPAUSESPIN) ? bbs.text(bbs.text.Off) : gettext("Pause Prompt") + " " + bbs.text(bbs.text.Only), room);
	var cmdshell;
	for (var i = 0; i < main_cfg.shell.length; i++) {
		if (main_cfg.shell[i].code === thisuser.command_shell.toUpperCase()) {
			cmdshell = main_cfg.shell[i].name;
			break;
		}
	}
	var protname = bbs.text(bbs.text.None);
	var autohang = '';
	for (var i = 0; i < file_cfg.protocol.length; i++) {
		if (String(file_cfg.protocol[i].key) === String(thisuser.download_protocol)
			&& thisuser.compare_ars(file_cfg.protocol[i].ars)) {
			protname = file_cfg.protocol[i].name;
			if (thisuser.settings & USER_AUTOHANG && console.screen_columns >= 80)
				autohang = gettext("(Auto-Hangup)");
			break;
		}
	}
	console.clear();
	console.aborted = false;
	console.print(format(bbs.text(bbs.text.UserDefaultsHdr),thisuser.alias,thisuser.number));
	console.line_counter = 0;	// (the menu is meant to fit one screen)
	if (bbs.text(bbs.text.UserDefaultsTerminal).length) {
		keys += 'T';
		bar.item('T', format(bbs.text(bbs.text.UserDefaultsTerminal)
			,fit(termdesc.type(/* verbosity: */console.screen_columns < 80 ? 1 : 2, (bbs.sys_status & SS_USERON)
				&& (thisuser.number == user.number && !user_is_guest) ? undefined : thisuser), room)));
	}
	if (bbs.text(bbs.text.UserDefaultsCommandSet).length
		&& main_cfg.shell.length > 1) {
		keys += 'K';
		bar.item('K', format(bbs.text(bbs.text.UserDefaultsCommandSet), fit(cmdshell, room)));
	}
	if (bbs.text(bbs.text.UserDefaultsLanguage).length && lang.count() > 1) {
		keys += 'L';
		bar.item('L', format(bbs.text(bbs.text.UserDefaultsLanguage)
			,bbs.text(bbs.text.Language), fit(bbs.text(bbs.text.LANG), room)));
	}
	if (bbs.text(bbs.text.UserDefaultsXeditor).length
		&& Object.getOwnPropertyNames(xtrn_area.editor).length > 0) {
		keys += 'E';
		bar.item('E', format(bbs.text(bbs.text.UserDefaultsXeditor)
			,fit((thisuser.editor && xtrn_area.editor[thisuser.editor])
				? xtrn_area.editor[thisuser.editor].name : bbs.text(bbs.text.None), room)));
	}
	if (bbs.text(bbs.text.UserDefaultsArcType).length) {
		keys += 'A';
		bar.item('A', format(bbs.text(bbs.text.UserDefaultsArcType)
			,thisuser.temp_file_ext));
	}
	if (bbs.text(bbs.text.UserDefaultsMenuMode).length) {
		keys += 'X';
		bar.item('X', format(bbs.text(bbs.text.UserDefaultsMenuMode)
			,on_or_off(thisuser.settings & USER_EXPERT)));
	}
	if (bbs.text(bbs.text.UserDefaultsPause).length) {
		keys += 'P';
		bar.item('P', format(bbs.text(bbs.text.UserDefaultsPause)
			,on_or_off(thisuser.settings & USER_PAUSE)));
	}
	if (bbs.text(bbs.text.UserDefaultsHotKey).length) {
		keys += 'H';
		bar.item('H', format(bbs.text(bbs.text.UserDefaultsHotKey)
			,on_or_off(!(thisuser.settings & USER_COLDKEYS))));
	}
	if (bbs.text(bbs.text.UserDefaultsCursor).length) {
		keys += 'S';
		bar.item('S', format(bbs.text(bbs.text.UserDefaultsCursor)
			,curspin));
	}
	if (bbs.text(bbs.text.UserDefaultsCLS).length) {
		keys += 'C';
		bar.item('C', format(bbs.text(bbs.text.UserDefaultsCLS)
			,on_or_off(thisuser.settings & USER_CLRSCRN)));
	}
	if (bbs.text(bbs.text.UserDefaultsAskNScan).length) {
		keys += 'N';
		bar.item('N', format(bbs.text(bbs.text.UserDefaultsAskNScan)
			,on_or_off(thisuser.settings & USER_ASK_NSCAN)));
	}
	if (bbs.text(bbs.text.UserDefaultsAskSScan).length) {
		keys += 'Y';
		bar.item('Y', format(bbs.text(bbs.text.UserDefaultsAskSScan)
			,on_or_off(thisuser.settings & USER_ASK_SSCAN)));
	}
	if (bbs.text(bbs.text.UserDefaultsANFS).length) {
		keys += 'F';
		bar.item('F', format(bbs.text(bbs.text.UserDefaultsANFS)
			,on_or_off(thisuser.settings & USER_ANFSCAN)));
	}
	if (bbs.text(bbs.text.UserDefaultsRemember).length) {
		keys += 'R';
		bar.item('R', format(bbs.text(bbs.text.UserDefaultsRemember)
			,on_or_off(thisuser.settings & USER_CURSUB)));
	}
	if (bbs.text(bbs.text.UserDefaultsBatFlag).length) {
		keys += 'B';
		bar.item('B', format(bbs.text(bbs.text.UserDefaultsBatFlag)
			,on_or_off(thisuser.settings & USER_BATCHFLAG)));
	}
	if (bbs.text(bbs.text.UserDefaultsNetMail).length
		&& (system.settings & SYS_FWDTONET)) {
		keys += 'M';
		bar.item('M', format(bbs.text(bbs.text.UserDefaultsNetMail)
			,on_or_off(thisuser.settings & USER_NETMAIL)
			,fit(thisuser.netmail, room - on_or_off(thisuser.settings & USER_NETMAIL).length - 3)));
	}
	if (bbs.text(bbs.text.UserDefaultsQuiet).length
		&& (thisuser.security.exemptions & UEXEMPT_QUIET_NODE)) {
		keys += 'D';
		bar.item('D', format(bbs.text(bbs.text.UserDefaultsQuiet)
			,on_or_off(thisuser.settings & USER_QUIET)));
	}
	if (bbs.text(bbs.text.UserDefaultsProtocol).length) {
		keys += 'Z';
		bar.item('Z', format(bbs.text(bbs.text.UserDefaultsProtocol)
			,fit(protname, room - (autohang ? autohang.length + 1 : 0)) + (autohang ? ' ' : '')
			,autohang));
	}
	if (bbs.text(bbs.text.UserDefaultsPassword).length && !(user_is_guest)) {
		keys += 'W';
		bar.item('W', bbs.text(bbs.text.UserDefaultsPassword));
	}
	bar.show();
	var prompt = options.prompt || bbs.text(bbs.text.UserDefaultsWhich);
	// A prompt with command words (~) is a lightbar too, and its Quit key is
	// the one that doesn't collide with an item's
	mnemonic_prompt = (prompt.indexOf('~') >= 0);
	if (mnemonic_prompt) {
		console.cmd_keys = keys.replace('\r', '');
		quit_key = console.quit_key;
		console.mnemonics(prompt);
	} else {
		quit_key = 'Q';
		console.print(prompt, P_ATCODES);
		console.add_hotspot(quit_key);
	}
	keys += quit_key;

	return keys;
}

// The first item is highlighted at first, unless modopts.ini has highlight = false
// (then Enter quits until the user moves the bar)
var bar = new (load({}, "menubar.js").MenuBar)(options.highlight === false ? false : undefined);
var quit_key = 'Q';
var mnemonic_prompt = false;
var cfglib = load({}, "cfglib.js");
var file_cfg = file_area.protocol_list ? { protocol: file_area.protocol_list, compressor: file_area.compressor_list } : cfglib.read("file.ini");
var main_cfg = cfglib.read("main.ini");

var thisuser = new User(argv[0] || user.number);
var user_is_guest = (thisuser.security.restrictions & UREST_EDIT_DEFAULTS);

while (bbs.online && !js.terminated) {
	bbs.node_action = NODE_DFLT;
	bbs.nodesync();
	console.aborted = false;
	if (user.number === thisuser.number) {
		bbs.load_user_text();
		console.term_updated();
	}
	var keys = display_menu(thisuser);

	// The arrow keys and Tab move a highlight bar, Enter chooses the
	// highlighted item (and quits when none is highlighted)
	var key = mnemonic_prompt ? bar.getkeys(keys) : bar.getkey(keys);
	console.cmd_keys = "";
	console.print(key == '\r' ? "" : key);
	console.newline();
	console.line_counter = 0;	// (nothing displayed so far is unread)
	switch(key) {
		case 'A':
			var defaultext = 0;
			var archivetypes = Archive.supported_formats || [ "zip", "7z", "tgz" ];
			for (var code in file_cfg.compressor) {
				if (thisuser.compare_ars(file_cfg.compressor[code].ars)
					&& archivetypes.indexOf(file_cfg.compressor[code].extension) === -1)
					archivetypes.push(file_cfg.compressor[code].extension);
			}

			for (var i = 0; i < archivetypes.length; i++) {
				console.uselect(i
					, bbs.text(bbs.text.ArchiveTypeHeading)
					, archivetypes[i]);
				if (archivetypes[i] === thisuser.temp_file_ext)
					defaultext = i;
			}
			if ((i = console.uselect(defaultext)) >= 0)
				thisuser.temp_file_ext = archivetypes[i];
			break;
		case 'B':
			ask_setting(USER_BATCHFLAG, gettext("Offer to flag listed files for batch download"));
			break;
		case 'C':
			ask_setting(USER_CLRSCRN, gettext("Clear the screen between messages"));
			break;
		case 'D':
			ask_setting(USER_QUIET, gettext("Start each call in quiet mode"));
			break;
		case 'E':
			if ((!thisuser.editor && console.noyes(bbs.text(bbs.text.UseExternalEditorQ), P_WORDWRAP))
				|| (thisuser.editor && !console.yesno(bbs.text(bbs.text.UseExternalEditorQ), P_WORDWRAP))) {
				if (console.aborted)
					break;
				thisuser.editor = '';
			}
			else {
				if (thisuser.editor == '')
					thisuser.editor = system.newuser_editor;
				if (!bbs.select_editor(thisuser)) {
					console.print(gettext("Sorry, no external editors are available to you", "no_external_editors"))
					console.newline();
				}
			}
			if (thisuser.number === user.number && user_is_guest)
				user.editor = thisuser.editor;
			break;
		case 'F':
			ask_setting(USER_ANFSCAN, gettext("Scan for new files after a new message scan"));
			break;
		case 'H':
			ask_setting(USER_COLDKEYS, gettext("Use hot keys (act on a key without Enter)"), /* inverted: */true);
			break;
		case 'K':
			bbs.select_shell(thisuser);
			if (thisuser.number === user.number && user_is_guest)
				user.command_shell = thisuser.command_shell;
			break;
		case 'L': /* Language */
			lang.select(thisuser.number === user.number ? user : thisuser);
			break;
		case 'M':
			prompts.get_netmail_forwarding(thisuser);
			break;
		case 'N':
			ask_setting(USER_ASK_NSCAN, gettext("Ask at logon whether to scan all groups for new messages"));
			break;
		case 'P':
			ask_setting(USER_PAUSE, gettext("Pause after each screenful"));
			break;
		case 'R':
			ask_setting(USER_CURSUB, gettext("Remember your current sub-board between calls"));
			break;
		case 'S':
			ask_setting(USER_SPIN, gettext("Use a spinning cursor while waiting for a key"));
			if (!console.aborted && !(thisuser.settings & USER_SPIN)) {
				if (console.yesno(bbs.text(bbs.text.SpinningCursorOnPauseQ), P_WORDWRAP))
					thisuser.settings &= ~USER_NOPAUSESPIN;
				else if (!console.aborted)
					thisuser.settings |= USER_NOPAUSESPIN;
			}
			break;
		case 'T':
			js.exec("user_terminal.js", { user: thisuser });
			break;
		case 'W':
			js.exec("user_personal.js", { user: thisuser });
			break;
		case 'X':
			ask_setting(USER_EXPERT, gettext("Use expert mode (menus are not displayed)"));
			break;
		case 'Y':
			ask_setting(USER_ASK_SSCAN, gettext("Ask at logon whether to scan all groups for unread messages to you"));
			break;
		case 'Z':
			prompts.get_protocol(thisuser, options);
			break;
		case quit_key:
		case '\r':
			console.clear_hotspots();
			exit();
	}
}

