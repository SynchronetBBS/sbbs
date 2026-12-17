// User (default) settings/configuration menu
// for Synchronet v3.21+

"use strict";

console.clear();
require("sbbsdefs.js", 'SS_USERON');
require("userdefs.js", 'USER_SPIN');
require("nodedefs.js", 'NODE_DFLT');
require("gettext.js", 'gettext');
require("cga_defs.js", 'LIGHTCYAN');
var prompts = bbs.mods.prompts || load(bbs.mods.prompts = {}, "user_info_prompts.js");
var termdesc = bbs.mods.termdesc || load(bbs.mods.termdesc = {}, "termdesc.js");
var lang = bbs.mods.lang || load(bbs.mods.lang = {}, "lang.js");
var options = load("modopts.js", "user_settings", {});
// show_batch_flagging and show_auto_file_scan (default: false) add those
// settings, which the File List Config menu (filescancfg.js) also has;
// show_clear_screen, show_new_scan_prompt and show_your_scan_prompt (default:
// false) likewise for the Message Scan Config menu's (msgscancfg.js)

prompts.operation = "";

function on_or_off(on)
{
	return bbs.text(on ? bbs.text.On : bbs.text.Off);
}

// Each item's hint: for an on/off setting, the yes/no question that changing
// it asks (so the one string, and its translation, serves both), with the
// setting's flag, and a short form for a screen the hint won't fit. Built anew
// for each display of the menu, so the text.dat strings follow a change of
// language.
function item_info()
{
	return {
		A: { hint: gettext("Archive type for QWK packets and batch downloads"), short: gettext("Archive type for QWK and downloads") },
		B: { hint: gettext("Prompt for file operations while listing directories"), flag: USER_BATCHFLAG, short: gettext("Prompt for file actions in listings") },
		C: { hint: gettext("Clear the screen between messages"), flag: USER_CLRSCRN },
		D: { hint: gettext("Start each call in quiet mode"), flag: USER_QUIET },
		E: { hint: bbs.text(bbs.text.UseExternalEditorQ) },
		F: { hint: gettext("Scan for new files after a new message scan"), flag: USER_ANFSCAN, short: gettext("New file scan after new msg scan") },
		H: { hint: gettext("Use hot keys (act on a key without Enter)"), flag: USER_COLDKEYS, inverted: true, short: gettext("Act on a key without Enter") },
		K: { hint: gettext("Choose your command shell (menu set)") },
		L: { hint: gettext("Choose your language") },
		M: { hint: bbs.text(bbs.text.ForwardMailQ), short: gettext("Forward e-mail to a network address") },
		N: { hint: gettext("Ask at logon whether to scan all groups for new messages"), flag: USER_ASK_NSCAN, short: gettext("Ask at logon: scan for new msgs?") },
		P: { hint: gettext("Pause after each screenful"), flag: USER_PAUSE },
		R: { hint: gettext("Remember your current message and file area between calls"), flag: USER_CURSUB, short: gettext("Remember your areas between calls") },
		S: { hint: gettext("Animation: text and colors that move, fade or pulse"), short: gettext("Animation: moving and fading text") },
		T: { hint: gettext("Your terminal type, size and character set"), short: gettext("Terminal type, size and charset") },
		W: { hint: gettext("Change your password and personal information"), short: gettext("Password and personal information") },
		X: { hint: gettext("Use expert mode (menus are not displayed automatically)"), flag: USER_EXPERT, short: gettext("Expert: no automatic menus") },
		Y: { hint: gettext("Ask at logon whether to scan all groups for unread messages to you"), flag: USER_ASK_SSCAN, short: gettext("Ask at logon: scan for msgs to you?") },
		Z: { hint: gettext("Choose your default file transfer protocol"), short: gettext("Default protocol for downloads") }
	};
}
var info;

// An item's hint for the menu: its short form if the hint won't fit the screen
function hint(item)
{
	if (item.short && item.hint.length >= console.screen_columns)
		return item.short;
	return item.hint;
}

// Asks a yes/no question about an on/off setting: the default answer is the
// current setting (Yes if it is on, No if it is off), so Enter keeps it
function ask_setting(key)
{
	var flag = info[key].flag;
	var question = info[key].hint;
	var inverted = info[key].inverted;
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

	// Animation (off: the "no spinning cursor at pause prompts" setting), with
	// a spinning cursor at every prompt, or only at pause prompts
	const curspin = fit((thisuser.settings & USER_NOPAUSESPIN) ? bbs.text(bbs.text.Off)
		: (thisuser.settings & USER_SPIN) ? bbs.text(bbs.text.On) + ", " + gettext("Spinning Cursor")
		: bbs.text(bbs.text.On), room);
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
	console.print(format(bbs.text(bbs.text.UserDefaultsHdr),thisuser.alias,thisuser.number), P_WORDWRAP);
	console.line_counter = 0;	// (the menu is meant to fit one screen)
	if (bbs.text(bbs.text.UserDefaultsTerminal).length) {
		keys += 'T';
		bar.item('T', format(bbs.text(bbs.text.UserDefaultsTerminal)
			,fit(termdesc.type(/* verbosity: */console.screen_columns < 80 ? 1 : 2, (bbs.sys_status & SS_USERON)
				&& (thisuser.number == user.number && !user_is_guest) ? undefined : thisuser), room)), hint(info.T));
	}
	if (bbs.text(bbs.text.UserDefaultsCommandSet).length
		&& main_cfg.shell.length > 1) {
		keys += 'K';
		bar.item('K', format(bbs.text(bbs.text.UserDefaultsCommandSet), fit(cmdshell, room)), hint(info.K));
	}
	if (bbs.text(bbs.text.UserDefaultsLanguage).length && lang.count() > 1) {
		keys += 'L';
		bar.item('L', format(bbs.text(bbs.text.UserDefaultsLanguage)
			,bbs.text(bbs.text.Language), fit(bbs.text(bbs.text.LANG), room)), hint(info.L));
	}
	if (bbs.text(bbs.text.UserDefaultsXeditor).length
		&& Object.getOwnPropertyNames(xtrn_area.editor).length > 0) {
		keys += 'E';
		bar.item('E', format(bbs.text(bbs.text.UserDefaultsXeditor)
			,fit((thisuser.editor && xtrn_area.editor[thisuser.editor])
				? xtrn_area.editor[thisuser.editor].name : bbs.text(bbs.text.None), room)), hint(info.E));
	}
	if (bbs.text(bbs.text.UserDefaultsArcType).length) {
		keys += 'A';
		bar.item('A', format(bbs.text(bbs.text.UserDefaultsArcType)
			,thisuser.temp_file_ext), hint(info.A));
	}
	if (bbs.text(bbs.text.UserDefaultsMenuMode).length) {
		keys += 'X';
		bar.item('X', format(bbs.text(bbs.text.UserDefaultsMenuMode)
			,on_or_off(thisuser.settings & USER_EXPERT)), hint(info.X));
	}
	if (bbs.text(bbs.text.UserDefaultsPause).length) {
		keys += 'P';
		bar.item('P', format(bbs.text(bbs.text.UserDefaultsPause)
			,on_or_off(thisuser.settings & USER_PAUSE)), hint(info.P));
	}
	if (bbs.text(bbs.text.UserDefaultsHotKey).length) {
		keys += 'H';
		bar.item('H', format(bbs.text(bbs.text.UserDefaultsHotKey)
			,on_or_off(!(thisuser.settings & USER_COLDKEYS))), hint(info.H));
	}
	if (animation && bbs.text(bbs.text.UserDefaultsCursor).length) {
		keys += 'S';
		bar.item('S', format(bbs.text(bbs.text.UserDefaultsCursor)
			,curspin), hint(info.S));
	}
	if (options.show_clear_screen && bbs.text(bbs.text.UserDefaultsCLS).length) {
		keys += 'C';
		bar.item('C', format(bbs.text(bbs.text.UserDefaultsCLS)
			,on_or_off(thisuser.settings & USER_CLRSCRN)), hint(info.C));
	}
	if (options.show_new_scan_prompt && bbs.text(bbs.text.UserDefaultsAskNScan).length) {
		keys += 'N';
		bar.item('N', format(bbs.text(bbs.text.UserDefaultsAskNScan)
			,on_or_off(thisuser.settings & USER_ASK_NSCAN)), hint(info.N));
	}
	if (options.show_your_scan_prompt && bbs.text(bbs.text.UserDefaultsAskSScan).length) {
		keys += 'Y';
		bar.item('Y', format(bbs.text(bbs.text.UserDefaultsAskSScan)
			,on_or_off(thisuser.settings & USER_ASK_SSCAN)), hint(info.Y));
	}
	if (options.show_auto_file_scan && bbs.text(bbs.text.UserDefaultsANFS).length) {
		keys += 'F';
		bar.item('F', format(bbs.text(bbs.text.UserDefaultsANFS)
			,on_or_off(thisuser.settings & USER_ANFSCAN)), hint(info.F));
	}
	if (bbs.text(bbs.text.UserDefaultsRemember).length) {
		keys += 'R';
		bar.item('R', format(bbs.text(bbs.text.UserDefaultsRemember)
			,on_or_off(thisuser.settings & USER_CURSUB)), hint(info.R));
	}
	if (options.show_batch_flagging && bbs.text(bbs.text.UserDefaultsBatFlag).length) {
		keys += 'B';
		bar.item('B', format(bbs.text(bbs.text.UserDefaultsBatFlag)
			,on_or_off(thisuser.settings & USER_BATCHFLAG)), hint(info.B));
	}
	if (bbs.text(bbs.text.UserDefaultsNetMail).length
		&& (system.settings & SYS_FWDTONET)) {
		keys += 'M';
		bar.item('M', format(bbs.text(bbs.text.UserDefaultsNetMail)
			,on_or_off(thisuser.settings & USER_NETMAIL)
			,fit(thisuser.netmail, room - on_or_off(thisuser.settings & USER_NETMAIL).length - 3)), hint(info.M));
	}
	if (bbs.text(bbs.text.UserDefaultsQuiet).length
		&& (thisuser.security.exemptions & UEXEMPT_QUIET_NODE)) {
		keys += 'D';
		bar.item('D', format(bbs.text(bbs.text.UserDefaultsQuiet)
			,on_or_off(thisuser.settings & USER_QUIET)), hint(info.D));
	}
	if (bbs.text(bbs.text.UserDefaultsProtocol).length) {
		keys += 'Z';
		bar.item('Z', format(bbs.text(bbs.text.UserDefaultsProtocol)
			,fit(protname, room - (autohang ? autohang.length + 1 : 0)) + (autohang ? ' ' : '')
			,autohang), hint(info.Z));
	}
	if (bbs.text(bbs.text.UserDefaultsPassword).length && !(user_is_guest)) {
		keys += 'W';
		bar.item('W', bbs.text(bbs.text.UserDefaultsPassword), hint(info.W));
	}
	bar.show();
	if (bar.hint_row && console.screen_columns < 80) {	// a blank row between the items and the hint
		console.newline();
		bar.hint_row = console.current_row + 1;
	}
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
bar.hint_align = "center";
bar.hint_attr = LIGHTCYAN;
var quit_key = 'Q';
var mnemonic_prompt = false;
var cfglib = load({}, "cfglib.js");
var file_cfg = file_area.protocol_list ? { protocol: file_area.protocol_list, compressor: file_area.compressor_list } : cfglib.read("file.ini");
var main_cfg = cfglib.read("main.ini");
// The sysop's Terminal Animations setting (formerly spinning_pause_prompt)
var animation = (main_cfg.animation !== undefined) ? main_cfg.animation
	: (main_cfg.spinning_pause_prompt !== false);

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
	info = item_info();
	var keys = display_menu(thisuser);

	// The arrow keys and Tab move a highlight bar, Enter chooses the
	// highlighted item (and quits when none is highlighted)
	var key = mnemonic_prompt ? bar.getkeys(keys) : bar.getkey(keys);
	console.cmd_keys = "";
	console.print(key == '\r' ? "" : key);
	console.newline();
	if (key != quit_key && key != '\r')
		console.newline();	// a blank line before the item's prompts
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
			ask_setting('B');
			break;
		case 'C':
			ask_setting('C');
			break;
		case 'D':
			ask_setting('D');
			break;
		case 'E':
			if ((!thisuser.editor && console.noyes(info.E.hint, P_WORDWRAP))
				|| (thisuser.editor && !console.yesno(info.E.hint, P_WORDWRAP))) {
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
			ask_setting('F');
			break;
		case 'H':
			ask_setting('H');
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
			ask_setting('N');
			break;
		case 'P':
			ask_setting('P');
			break;
		case 'R':
			ask_setting('R');
			break;
		case 'S':	// Animation: off, on, or on with a spinning cursor at every prompt
		{
			var animated = !(thisuser.settings & USER_NOPAUSESPIN);
			var question = info.S.hint;
			var answer = animated ? console.yesno(question, P_WORDWRAP) : !console.noyes(question, P_WORDWRAP);
			if (console.aborted)
				break;
			if (!answer) {
				thisuser.settings |= USER_NOPAUSESPIN;
				thisuser.settings &= ~USER_SPIN;
				break;
			}
			thisuser.settings &= ~USER_NOPAUSESPIN;
			question = gettext("Spinning cursor at every prompt");
			answer = (thisuser.settings & USER_SPIN) ? console.yesno(question, P_WORDWRAP)
				: !console.noyes(question, P_WORDWRAP);
			if (console.aborted)
				break;
			if (answer)
				thisuser.settings |= USER_SPIN;
			else
				thisuser.settings &= ~USER_SPIN;
			break;
		}
		case 'T':
			js.exec("user_terminal.js", { user: thisuser });
			break;
		case 'W':
			js.exec("user_personal.js", { user: thisuser });
			break;
		case 'X':
			ask_setting('X');
			break;
		case 'Y':
			ask_setting('Y');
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

