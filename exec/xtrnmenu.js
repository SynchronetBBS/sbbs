/**
 * Xtrn Menu Mod
 * Custom External Program Menus
 * by Michael Long mlong  innerrealmbbs.us
 *
 * This is the loadable module that displays the custom external menus
 * in terminal server (telnet/rlogin/ssh)
 *
 * To jump to a specific menu, pass the ID as an argument
 *
 * To set options, add to modopts.ini [xtrnmenu]
 *
 * See instructions at http://wiki.synchro.net/module:xtrnmenu
 */

"use strict";

require("sbbsdefs.js", "K_NONE");

require("xtrnmenulib.js", "MENU_LOADED");

require("key_defs.js", "KEY_HOVER");
require("lightbar_sound.js", "lightbar_sound");
require("select_item.js", "select_item_print");

var ansiterm = load({}, 'ansiterm_lib.js');

var xsec = -1;

//// Main
var ExternalMenus = new ExternalMenus();
var menuconfig = ExternalMenus.menuconfig;

var i,j;

var gamesrv = false;

// A label from the options: the menu's own ([xtrnmenu:<menu>]) or that of all
// menus ([xtrnmenu]), else the default
function label(options, name, dflt)
{
	if (options[name] !== undefined)
		return options[name];
	return options.custom[name] !== undefined ? options.custom[name] : dflt;
}

// The text of an item padded with spaces (or less its trailing spaces) to
// 'width' columns, or null if it is wider than that
function fit_text(text, width)
{
	var len = strip_ctrl_a(text).length;

	for (; len > width; len--) {
		var shorter = text.replace(/ ((?:\x01[^ ])*)$/, "$1");
		if (shorter === text)
			return null;
		text = shorter;
	}
	if (len < width)
		text += "\x01n" + format("%*s", width - len, "");
	return text;
}

// A menu's items, displayed in one or two columns with one of them highlighted
//
// item_text(item, multicolumn, inverse) returns an item as displayed
// (highlighted when 'inverse' is true)
//
// Moving the highlight repaints only the two items it moves between, where the
// terminal can do that and it's known where on the screen they are. Otherwise
// getitem() returns undefined, for the caller to display the menu again.
function ItemList(options, items, selected, item_text)
{
	this.options = options;
	this.items = items;
	this.selected = Math.max(0, Math.min(selected, items.length - 1));
	this.item_text = item_text;
	this.multicolumn = false;
	this.per_col = items.length;	// number of items in the first column
	this.width = 0;		// of the first of two columns
	this.pos = [];		// screen position (0-based) of each item
	// Without the screen cleared first, where the items are isn't known
	this.movable = Boolean(options.clear_screen)
		&& (console.can_move !== undefined ? console.can_move
			: (console.term_supports(USER_ANSI) || console.term_supports(USER_PETSCII)));
}

// An item as displayed, all of the first of two columns being the same width
ItemList.prototype.text = function(index, inverse)
{
	var text = this.item_text(this.items[index], this.multicolumn, inverse);

	if (!this.multicolumn || index >= this.per_col)
		return text;
	var fitted = fit_text(text, this.width);
	if (fitted === null) {
		this.movable = false;	// would overwrite the second column
		return text;
	}
	return fitted;
};

ItemList.prototype.print_item = function(index, inverse)
{
	var text = this.text(index, inverse);
	var bar = inverse ? text.match(/\x01[0-7]/) : null;	// where the background color starts

	// (truncated, as each item must stay on one line)
	select_item_print(text, bar ? bar[0] : "", P_NONE, this.options.glint);
};

// Displays the titles (following any header) and the items
ItemList.prototype.show = function()
{
	var options = this.options;
	var count = this.items.length;
	var i, r;

	// determine lines left. we can't know the size of the footer so
	// let the sysop use singlecolumn_margin to specify that. Below
	// calcution will always leave room for titles and underline even
	// if they aren't rendered
	var linesleft = console.screen_rows - console.line_counter - options.singlecolumn_margin
		- 2 - 2; // -2 for header_fmt/crlf and -2 for crlf and footer
	if (options.titles.trimRight() != '') linesleft = linesleft - 1;
	if (options.underline.trimRight() != '') linesleft = linesleft - 2;

	this.multicolumn = count > linesleft;
	if (this.multicolumn) {
		this.per_col = Math.ceil(count / 2);
		for (i = 0; i < this.per_col; i++)
			this.width = Math.max(this.width
				, strip_ctrl_a(this.item_text(this.items[i], true, false)).length);
	}

	if (this.header !== undefined)
		write(this.header);
	if (options.titles.trimRight() != '')
		write(options.titles);
	if (this.multicolumn) {
		write(options.multicolumn_separator);
		if (options.titles.trimRight() != '')
			write(options.titles);
	}
	if (options.underline.trimRight() != '') {
		console.crlf();
		write(options.underline);
	}
	if (this.multicolumn) {
		write(options.multicolumn_separator);
		if (options.underline.trimRight() != '')
			write(options.underline);
	}
	console.crlf();

	for (r = 0; r < this.per_col && !console.aborted; r++) {
		var row = console.current_row;
		for (i = r; i < count; i += this.per_col) {
			if (i != r)
				write(options.multicolumn_separator);
			var input = this.items[i].input.toString();
			// Enter ends an input that others start with (e.g. 1 and 10)
			console.add_hotspot(input + (this.has_longer(input) ? '\r' : ''));
			this.pos[i] = { row: row, col: console.current_column };
			this.print_item(i, i == this.selected);
		}
		console.crlf();
		if (console.current_row <= row)	// scrolled
			this.movable = false;
	}
	if (console.aborted)
		this.movable = false;
};

// Displays what's below the items: the footer, an optional note and the prompt
ItemList.prototype.show_prompt = function(menuid, note)
{
	var bottom = console.screen_rows - 1;
	var row = console.current_row;

	console.line_counter = 1;	// (0 wouldn't count blank lines)
	if (gamesrv) {
		if (!bbs.menu("xtrn_gamesrv_tail_" + menuid, P_NOERROR)) {
			bbs.menu("xtrn_gamesrv_tail", P_NOERROR);
		}
	}
	if (!bbs.menu("xtrnmenu_tail_" + menuid, P_NOERROR) && !bbs.menu("xtrnmenu_tail", P_NOERROR)) {
		bbs.menu("xtrn_tail", P_NOERROR);
	}
	if (note !== undefined) {
		console.crlf();
		writeln(note);
	}
	bbs.node_sync();
	console.mnemonics(this.options.which);

	// The items moved up if that scrolled the screen
	if (console.current_row >= bottom) {
		var lines = console.line_counter - 1;
		var scrolled = row + lines - bottom;
		// (the line counter was reset, or stopped at a screenful)
		if (scrolled < 0 || lines >= bottom - 1)
			this.movable = false;
		for (var i = 0; i < this.pos.length; i++) {
			this.pos[i].row -= scrolled;
			if (this.pos[i].row < 0)
				this.movable = false;
		}
	}
};

// Moves the highlight, returning false if the menu must be displayed again
ItemList.prototype.select = function(index, sound)
{
	var old = this.selected;

	if (index == old)
		return true;
	this.selected = index;
	lightbar_sound(sound);
	if (!this.movable || !this.pos[old] || !this.pos[index])
		return false;
	var attr = console.attributes;
	console.pushxy();
	this.repaint(old, false);
	this.repaint(index, true);
	console.popxy();
	console.attributes = attr;
	return this.movable;
};

ItemList.prototype.repaint = function(index, inverse)
{
	console.gotoxy(this.pos[index].col + 1, this.pos[index].row + 1);
	this.print_item(index, inverse);
	console.print("\x01n");
	if (index + this.per_col >= this.items.length)	// nothing to the right
		console.cleartoeol();
};

// Whether any item's input starts with, and is longer than, 'str'
ItemList.prototype.has_longer = function(str)
{
	str = str.toLowerCase();
	return this.items.some(function(item) {
		var input = item.input.toString().toLowerCase();
		return input.length > str.length && input.substr(0, str.length) == str;
	});
};

ItemList.prototype.find = function(str)
{
	for (var i = 0; i < this.items.length; i++) {
		if (this.items[i].input.toString().toLowerCase() == str.toLowerCase())
			return i;
	}
	return -1;
};

// Reads the rest of an item's input, given its first key. Enter is only needed
// after an input that others start with. Returns the item's index or -1.
ItemList.prototype.read_input = function(str)
{
	var echoed = 0;
	var index = -1;

	while (bbs.online && !js.terminated) {
		if (!this.has_longer(str)) {
			index = this.find(str);
			break;
		}
		write(str.charAt(str.length - 1));
		echoed++;
		var key;
		do {
			key = console.getkey().toLowerCase();
		} while (key == KEY_HOVER && bbs.online);
		if (key == '\r') {
			index = this.find(str);
			break;
		}
		if (key < ' ' || key == '\x7f')	// Ctrl-C, Backspace, Esc, etc.
			break;
		str += key;
	}
	if (index < 0) {
		while (echoed-- > 0)
			console.backspace();
	}
	return index;
};

// Waits for the user to choose an item, moving the highlight meanwhile
// Returns the item, 'q' or Esc to quit, KEY_LEFT to go back (from the first
// item) or one of 'keys'; undefined if the menu must be displayed again
ItemList.prototype.getitem = function(keys)
{
	var hover = typeof console.get_hover == "function" && this.pos.length
		&& console.mouse_mode && !(console.mouse_mode & MOUSE_MODE_ANY);

	if (hover)
		console.mouse_mode |= MOUSE_MODE_ANY;
	try {
		return this.getitem_loop(keys || "");
	} finally {
		if (hover && (console.mouse_mode & MOUSE_MODE_ANY))
			console.mouse_mode &= ~MOUSE_MODE_ANY;
	}
};

ItemList.prototype.getitem_loop = function(keys)
{
	var last = this.items.length - 1;

	while (bbs.online && !js.terminated) {
		var row = console.current_row;
		var key = console.getkey().toLowerCase();
		var next = this.selected;

		// Something else was displayed meanwhile (e.g. a node message)
		if (console.line_counter || console.current_row != row)
			this.movable = false;
		if (console.aborted)
			return undefined;
		if (!key)
			continue;
		if (key == 'q' || key == '\x1B')
			return key;
		if (key == '\r') {
			lightbar_sound("choose");
			return this.items[this.selected];
		}
		if (key == KEY_LEFT && this.selected == 0)
			return key;
		if (key == KEY_HOVER && typeof console.get_hover == "function") {
			var index = this.find(console.get_hover().replace('\r', ''));
			if (index >= 0 && !this.select(index, "hover"))
				return undefined;
			continue;
		}
		if ([KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_HOME, KEY_END].indexOf(key) >= 0) {
			if (!this.pos.length)	// a menu file, with nothing highlighted
				continue;
			if (key == KEY_UP)
				next = next > 0 ? next - 1 : last;
			else if (key == KEY_DOWN)
				next = next < last ? next + 1 : 0;
			else if (key == KEY_HOME)
				next = 0;
			else if (key == KEY_END)
				next = last;
			else if (next >= this.per_col)	// to the other column
				next -= this.per_col;
			else if (next + this.per_col <= last)
				next += this.per_col;
			if (!this.select(next, "move"))
				return undefined;
			continue;
		}
		if (keys.indexOf(key) >= 0)
			return key;
		next = this.read_input(key);
		if (next >= 0) {
			lightbar_sound("hotkey");
			this.selected = next;	// for when the menu is displayed again
			return this.items[next];
		}
		if (console.aborted)
			return undefined;
	}
	return undefined;
};

if ((argv[0] == 'command') && (typeof argv[1] !== "undefined")) {
	docommand(argv[1], (typeof argv[2] !== "undefined" ? argv[2] : ""), (typeof argv[3] !== "undefined" ? argv[3] : ""));
} else if (argv[0] === 'gamesrv') {
	gamesrv = true;
	external_menu_custom();
} else if ((argv[0] === 'pre') && (typeof argv[1] !== "undefined")) {
	dopre(argv[1]);
} else if ((argv[0] === 'post') && (typeof argv[1] !== "undefined")) {
	dopost(argv[1]);
} else {
	for (i in argv) {
		for (j in xtrn_area.sec_list) {
			if (argv[i].toLowerCase() == xtrn_area.sec_list[j].code.toLowerCase())
				xsec = j;
		}
	}
	
	if (xsec > -1) {
		// if its the id of a standard section menu
		if (ExternalMenus.options.use_xtrn_sec) {
			// stock menu
			js.exec("xtrn_sec.js", {}, xtrn_area.sec_list[xsec].code);
		} else {
			external_menu_custom(xtrn_area.sec_list[xsec].code, /* section: */true);
		}
	} else if (typeof argv[0] !== "undefined") {
		// if its not a section menu, assume it is a custom menu
		external_menu_custom(argv[0]);
	} else {
		// main custom menu
		external_menu_custom();
	}
}

// Runs pre-door stat tracking
function dopre(progCode)
{
	require("nodedefs.js", "NODE_XTRN");
	if (bbs.node_action != NODE_XTRN) {
		log(LOG_DEBUG, "xtrnmenu pre: Skipping " + progCode + " because its not during a normal door run");
		// don't want to track door stats for login events
		return;
	}
	
	var options = ExternalMenus.getOptions('custommenu', 'main');
	
	if (!options.json_enabled) {
		log(LOG_DEBUG, "xtrnmenu pre: Skipping " + progCode + " because JSON is not enabled");
		return;
	}
	
	if (typeof options.blacklist_tracking_xtrncodes !== "undefined") {
		var blacklist_xtrncodes = options.blacklist_tracking_xtrncodes.split(',');
		for (var b=0; b < blacklist_xtrncodes.length; b++) {
			if (blacklist_xtrncodes[b].toLowerCase() == progCode.toLowerCase()) {
				log(LOG_DEBUG, "xtrnmenu pre: Skipping " + progCode + " because in blacklist_tracking_xtrncodes");
				return;
			}
		}
	}
	
	// get section of this program and block tracking if its in blacklist config
	var secCode;
	for (var j in xtrn_area.sec_list) {
		for (var k in xtrn_area.sec_list[j].prog_list) {
			if (xtrn_area.sec_list[j].prog_list[k].code.toLowerCase() == progCode.toLowerCase()) {
				secCode = xtrn_area.sec_list[j].code;
			}
		}
	}
	if (typeof options.blacklist_tracking_xtrnsec !== "undefined") {
		var blacklist_seccodes = options.blacklist_tracking_xtrnsec.split(',');
		for (var b=0; b < blacklist_seccodes.length; b++) {
			if (blacklist_seccodes[b].toLowerCase() == secCode) {
				log(LOG_DEBUG, "xtrnmenu pre: Skipping " + progCode + " because in blacklist_tracking_xtrnsec " + secCode);
				return;
			}
		}
	}
	
	try {
		require("json-client.js", "JSONClient");
		var jsonClient = new JSONClient(options.json_host, options.json_port);
		jsonClient.callback = ExternalMenus.processUpdate;
	} catch (e) {
		log(LOG_ERR, "xtrnmenu pre: Could not initialize JSON database so door tracking is now disabled: " + e);
		return;
	}
	
	// global times a door is run
	var globalLaunchNum = jsonClient.read("xtrnmenu", "launchnum", 1);
	
	if (typeof globalLaunchNum === "undefined") {
		globalLaunchNum = {};
	}
	
	if (typeof globalLaunchNum[progCode] !== "undefined") {
		globalLaunchNum[progCode]++;
	} else {
		globalLaunchNum[progCode] = 1;
	}
	log(LOG_DEBUG, "xtrnmenu pre: globalLaunchNum " + progCode + " = " + globalLaunchNum[progCode]);
	
	jsonClient.write("xtrnmenu", "launchnum", globalLaunchNum, 2);
	// user's times a door is run
	var userLaunchNum = jsonClient.read("xtrnmenu", "launchnum_user_" + user.alias, 1);
	if (!userLaunchNum) {
		userLaunchNum = {};
	}
	
	if (typeof userLaunchNum[progCode] !== "undefined") {
		userLaunchNum[progCode]++;
	} else {
		userLaunchNum[progCode] = 1;
	}
	log(LOG_DEBUG, "xtrnmenu pre: userLaunchNum " + progCode + " = " + userLaunchNum[progCode]);
	jsonClient.write("xtrnmenu", "launchnum_user_" + user.alias,userLaunchNum, 2);
	
	// global launch start time (most recent)
	var globalLaunchStart = jsonClient.read("xtrnmenu", "launchstart", 1);
	if (!globalLaunchStart) {
		globalLaunchStart = {};
	}
	
	globalLaunchStart[progCode] = time();
	log(LOG_DEBUG, "xtrnmenu pre: globalLaunchStart " + progCode + " = " + globalLaunchStart[progCode] );
	jsonClient.write("xtrnmenu", "launchstart", globalLaunchStart, 2);
	
	// user launch start time (most recent)
	var userLaunchStart = jsonClient.read("xtrnmenu", "launchstart_user_" + user.alias, 1);
	if (!userLaunchStart) {
		userLaunchStart = {};
	}
	
	userLaunchStart[progCode] = time();
	log(LOG_DEBUG, "xtrnmenu pre: userLaunchStart " + progCode + " = " + userLaunchStart[progCode] );
	jsonClient.write("xtrnmenu", "launchstart_user_" + user.alias, userLaunchStart, 2);
	
	jsonClient.cycle();
}


// Runs post-door stat tracking
function dopost(progCode)
{
	require("nodedefs.js", "NODE_XTRN");
	if (bbs.node_action != NODE_XTRN) {
		log(LOG_DEBUG, "xtrnmenu post: Skipping " + progCode + " because its not during a normal door run");
		// don't want to track door stats for login events
		return;
	}
	
	var options = ExternalMenus.getOptions('custommenu', 'main');
	
	if (!options.json_enabled) {
		log(LOG_DEBUG, "xtrnmenu post: Skipping " + progCode + " because JSON is not enabled");
		return;
	}
	
	if (typeof options.blacklist_tracking_xtrncodes !== "undefined") {
		var blacklist_xtrncodes = options.blacklist_tracking_xtrncodes.split(',');
		for (var b=0; b < blacklist_xtrncodes.length; b++) {
			if (blacklist_xtrncodes[b].toLowerCase() == progCode.toLowerCase()) {
				log(LOG_DEBUG, "xtrnmenu post: Skipping " + progCode + " because in blacklist_tracking_xtrncodes");
				return;
			}
		}
	}
	
	// get section of this program and block tracking if its in blacklist config
	var secCode;
	for (var j in xtrn_area.sec_list) {
		for (var k in xtrn_area.sec_list[j].prog_list) {
			if (xtrn_area.sec_list[j].prog_list[k].code.toLowerCase() == progCode.toLowerCase()) {
				secCode = xtrn_area.sec_list[j].code;
			}
		}
	}
	if (typeof options.blacklist_tracking_xtrnsec !== "undefined") {
		var blacklist_seccodes = options.blacklist_tracking_xtrnsec.split(',');
		for (var b=0; b < blacklist_seccodes.length; b++) {
			if (blacklist_seccodes[b].toLowerCase() == secCode) {
				log(LOG_DEBUG, "xtrnmenu post: Skipping " + progCode + " because in blacklist_tracking_xtrnsec " + secCode);
				return;
			}
		}
	}
	
	try {
		require("json-client.js", "JSONClient");
		var jsonClient = new JSONClient(options.json_host, options.json_port);
		jsonClient.callback = ExternalMenus.processUpdate;
	} catch (e) {
		log(LOG_ERR, "xtrnmenu pre: Could not initialize JSON database so door tracking is now disabled: " + e);
		return;
	}
	
	// user time ran
	var newTimeRan;
	var userLaunchStart = jsonClient.read("xtrnmenu", "launchstart_user_" + user.alias, 1);
	if (userLaunchStart) {
		
		if (typeof userLaunchStart[progCode] !== "undefined") {
			var lasttime = userLaunchStart[progCode];
			var now = time();
			var runtime = now - lasttime;
			
			var userTimeRan = jsonClient.read("xtrnmenu", "timeran_user_" + user.alias, 1);
			if (!userTimeRan) {
				// first time
				userTimeRan = {};
			}
			
			if (typeof userTimeRan[progCode] === "undefined") {
				userTimeRan[progCode] = runtime;
			} else {
				userTimeRan[progCode] = userTimeRan[progCode] + runtime;
			}
			jsonClient.write("xtrnmenu", "timeran_user_" + user.alias, userTimeRan, 2);
			
			// global time ran
			var globalTimeRan = jsonClient.read("xtrnmenu", "timeran", 1);
			if (typeof globalTimeRan === "undefined") {
				globalTimeRan = {};
			}
			
			if (typeof globalTimeRan[progCode] === "undefined") {
				globalTimeRan[progCode] = runtime;
			} else {
				globalTimeRan[progCode] = globalTimeRan[progCode] + runtime;
			}
			jsonClient.write("xtrnmenu", "timeran", globalTimeRan, 2);
			
			jsonClient.cycle();
		}
	}
}

// Runs custom commands, for gamesrv
function docommand(command, commandparam1, commandparam2)
{
	var options = ExternalMenus.getOptions('custommenu', 'main');
	
	switch (command) {
		case 'checkmail':
			var lmsg = user.stats.unread_mail_waiting;
			if (lmsg > 0) {
				console.crlf();
				if (console.yesno(user.stats.unread_mail_waiting + " message(s) waiting. Read now")) {
					bbs.read_mail();
				}
			} else {
				console.putmsg('\r\n\x01gNo New Messages');
			}
			mswait(1500);
			console.clear();
			break;
		case 'feedback':
			var subject = options.custom.feedback_subject !== undefined
				? options.custom.feedback_subject: "Game Server Feedback\r\n";
			bbs.email(1, WM_EMAIL, "", subject);
			console.putmsg(options.custom.feedback_msg !== undefined ?
				options.custom.feedback_msg : 'Thank you for your Feedback, @SYSOP@ will get back to you ASAP!\r\n\r\n');
			break;
		case 'prefs':
			bbs.user_config();
			break;
		case 'sysop':
			require("str_cmds.js", "str_cmds");
			console.putmsg("\r\n\x01gCommand: ");
			var commandstr;
			commandstr = console.getstr();
			str_cmds(commandstr);
			break;
		case 'textsec':
			bbs.text_sec();
			break;
		case 'filearea':
			if(file_exists(system.text_dir+"menu/tmessage.*"))
				bbs.menu("tmessage");
			filearea(commandparam1, commandparam2);
			break;
		case 'chat':
			bbs.chat_sec();
			break;
		default:
			doerror("Unknown command " + command);
			break;
	}
}

// Present a basic download area
// Taken from classic shell
function filearea(filelib, filedir) {
	var options = ExternalMenus.getOptions('custommenu', 'main');

	var key;
	
	if (!filelib || !filedir) {
		writeln("Error: No file area or dir selected");
		return;
	}
	
	bbs.curlib = filelib;
	bbs.curdir = filedir;
	
	file_transfers:
		while (1) {
			console.clear();
			
			if (!bbs.menu("xtrnmenu_xfer", P_NOERROR)) {
				console.crlf();
				writeln("\x01c\x01h[B]\x01n\x01c Batch");
				writeln("\x01c\x01h[D]\x01n\x01c Download");
				writeln("\x01c\x01h[F]\x01n\x01c Find Text in Descriptions");
				writeln("\x01c\x01h[V]\x01n\x01c View Files");
				writeln("\x01c\x01h[L]\x01n\x01c List Files");
				writeln("\x01c\x01h[S]\x01n\x01c Search Filename");
				writeln("\x01c\x01h[Q]\x01n\x01c Quit");
			}
			
			console.crlf();
			
			// Update node status
			bbs.node_action = NODE_XFER;
			bbs.node_sync();
			
			// Display main Prompt
			console.print(typeof options.custom.xfer_prompt !== "undefined" ? 
				options.custom.xfer_prompt : "\x01n\x01c\xfe \x01b\x01hFile \x01n\x01c\xfe \x01h");
			if (bbs.compare_ars("exempt T"))
				console.putmsg("@TUSED@", P_SAVEATR);
			else
				console.putmsg("@TLEFT@", P_SAVEATR);
			console.putmsg(typeof options.custom.xfer_prompt2 !== "undefined" ?
				options.custom.xfer_prompt2 : " \x01n\x01c@DIR@: \x01n");
			
			// Get key (with / extended commands allowed)
			var str = console.getkey().toLowerCase();
			
			// Commands
			switch (str) {
				case ';':
					require("str_cmds.js", "str_cmds");
					console.putmsg(typeof options.custom.command_prompt !== "undefined" ?
						options.custom.command_prompt : "\r\n\x01gCommand: ");
					var commandstr = console.getstr();
					str_cmds(commandstr);
					break;
					
				case '!':
					if (bbs.compare_ars("SYSOP")) {
						bbs.menu("sysxfer");
					}
					break;
					
				case 'b':
					bbs.batch_menu();
					break;
				
				case 'd':
					console.print(typeof options.custom.download_prompt !== "undefined" ?
						options.custom.download_prompt : "\r\n\x01c\x01hDownload File(s)\r\n");
					
					if (bbs.batch_dnload_total > 0) {
						if (console.yesno(bbs.text(DownloadBatchQ))) {
							bbs.batch_download();
							break;
						}
					}
					str = bbs.get_filespec();
					if ((str == null) || (file_area.lib_list.length == 0))
						break;
					if (user.security.restrictions & UREST_DOWNLOAD) {
						console.putmsg(bbs.text(R_Download), P_SAVEATR);
						break;
					}
					if (!bbs.list_file_info(file_area.lib_list[bbs.curlib].dir_list[bbs.curdir].number, str, FI_DOWNLOAD)) {
						var s = 0;
						console.putmsg(bbs.text(SearchingAllDirs), P_SAVEATR);
						for (i = 0; i < file_area.lib_list[bbs.curlib].dir_list.length; i++) {
							if (i != bbs.curdir &&
								(s = bbs.list_file_info(file_area.lib_list[bbs.curlib].dir_list[i].number, str, FI_DOWNLOAD)) != 0) {
								if (s == -1 || str.indexOf('?') != -1 || str.indexOf('*') != -1) {
									continue file_transfers;
								}
							}
						}
						console.putmsg(bbs.text(SearchingAllLibs), P_SAVEATR);
						for (i = 0; i < file_area.lib_list.length; i++) {
							if (i == bbs.curlib)
								continue;
							for (j = 0; j < file_area.lib_list[i].dir_list.length; j++) {
								if ((s = bbs.list_file_info(file_area.lib_list[i].dir_list[j].number, str, FI_DOWNLOAD)) != 0) {
									if (s == -1 || str.indexOf('?') != -1 || str.indexOf('*') != -1) {
										continue file_transfers;
									}
								}
							}
						}
					}
					break;
					
				case 'f':
					console.putmsg(typeof options.custom.finddesc_prompt !== "undefined" ?
						options.custom.finddesc_prompt : "\r\n\x01c\x01hFind Text in File Descriptions (no wildcards)\r\n", P_WORDWRAP);
					bbs.scan_dirs(FL_FINDDESC, false);
					break;
					
				case 'i':
					file_info();
					break;
					
				case 'l':
					i = bbs.list_files();
					if (i == -1)
						break;
					if (i == 0)
						console.putmsg(bbs.text(EmptyDir), P_SAVEATR);
					else
						console.putmsg(format(bbs.text(NFilesListed), i), P_SAVEATR);
					break;
					
				case 'r':
					console.print(typeof options.custom.remove_prompt !== "undefined" ?
						options.custom.remove_prompt : "\r\n\x01c\x01hRemove/Edit File(s)\r\n");
					str = bbs.get_filespec();
					if (str == null)
						break;
					if (!bbs.list_file_info(file_area.lib_list[bbs.curlib].dir_list[bbs.curdir].number, str, FI_REMOVE)) {
						var s = 0;
						console.putmsg(bbs.text(SearchingAllDirs), P_SAVEATR);
						for (i = 0; i < file_area.lib_list[bbs.curlib].dir_list.length; i++) {
							if (i != bbs.curdir &&
								(s = bbs.list_file_info(file_area.lib_list[bbs.curlib].dir_list[i].number, str, FI_REMOVE)) != 0) {
								if (s == -1 || str.indexOf('?') != -1 || str.indexOf('*') != -1) {
									continue file_transfers;
								}
							}
						}
						console.putmsg(bbs.text(SearchingAllLibs), P_SAVEATR);
						for (i = 0; i < file_area.lib_list.length; i++) {
							if (i == bbs.curlib)
								continue;
							for (j = 0; j < file_area.lib_list[i].dir_list.length; j++) {
								if ((s = bbs.list_file_info(file_area.lib_list[i].dir_list[j].number, str, FI_REMOVE)) != 0) {
									if (s == -1 || str.indexOf('?') != -1 || str.indexOf('*') != -1) {
										continue file_transfers;
									}
								}
							}
						}
					}
					break;
					
				case 'q':
				case "\x1B":
				case KEY_LEFT:
					return;
				
				case 's':
					console.print(typeof options.custom.searchfname_prompt !== "undefined" ?
						options.custom.searchfname_prompt : "\r\n\x01c\x01hSearch for Filename(s)\r\n");
					bbs.scan_dirs(FL_NO_HDR);
					break;
					
				case 't':
					bbs.temp_xfer();
					break;
					
				case 'v':
					console.print(typeof options.custom.view_prompt !== "undefined" ?
						options.custom.view_prompt : "\r\n\x01c\x01hView File(s)\r\n");
					str = bbs.get_filespec();
					if (str == null)
						continue file_transfers;
					if (!bbs.list_files(file_area.lib_list[bbs.curlib].dir_list[bbs.curdir].number, str, FL_VIEW)) {
						console.putmsg(bbs.text(SearchingAllDirs), P_SAVEATR);
						for (i = 0; i < file_area.lib_list[bbs.curlib].dir_list.length; i++) {
							if (i == bbs.curdir)
								continue;
							if (bbs.list_files(file_area.lib_list[bbs.curlib].dir_list[i].number, str, FL_VIEW))
								break;
						}
						if (i < file_area.lib_list[bbs.curlib].dir_list.length)
							continue file_transfers;
						console.putmsg(bbs.text(SearchingAllLibs), P_SAVEATR);
						for (i = 0; i < file_area.lib_list.length; i++) {
							if (i == bbs.curlib)
								continue;
							for (j = 0; j < file_area.lib_list[i].dir_list.length; j++) {
								if (bbs.list_files(file_area.lib_list[i].dir_list[j].number, str, FL_VIEW))
									continue file_transfers;
							}
						}
					}
					break;
				
				default:
					break;
			}
			console.crlf();
		}
}

// Runs an external program
function run_program(options, code)
{
	if (typeof xtrn_area.prog[code] !== "undefined") {
		bbs.exec_xtrn(code);
	} else {
		doerror(options.custom_menu_program_not_found_msg.replace('%PROGRAMID%', code));
	}
}

// Renders the menu
// 'section' is true when menuid is the code of an external program section: one
// with the code "MAIN" is not the main menu, so its menu ID is "section_main"
// (e.g. for its options and display files)
function external_menu_custom(menuid, section)
{
	var menuobj, selected_index = 0, menuitemsfiltered = [];
	
	if (menuid == undefined) {
		menuid = 'main';
	}
	
	var section_code;
	if (section && menuid.toLowerCase() == 'main') {
		section_code = menuid;
		menuid = 'section_main';
	}
	
	var options = ExternalMenus.getOptions('custommenu', menuid);
	
	menuobj = ExternalMenus.getMenu(menuid);
	if (!menuobj && section_code !== undefined) {
		menuobj = ExternalMenus.getSectionMenu(section_code);
	}
	
	// Allow overriding the format on a per-item basis
	// great for featuring a specific game
	function item_text(item, multicolumn, inverse) {
		var fmt = (multicolumn ? 'multicolumn_fmt' : 'singlecolumn_fmt') + (inverse ? '_inverse' : '');
		var cost = '';
		if (item.type == 'quit') {
			fmt = options['return_' + fmt];
		} else {
			var item_fmt = options[item.target.toLowerCase() + '-' + fmt];
			fmt = item_fmt !== undefined ? item_fmt : options[fmt];
			if (item.type == 'xtrnprog') {
				cost = xtrn_area.prog[item.target.toLowerCase()].cost;
			}
		}
		return format(fmt, item.input.toString().toUpperCase(), item.title, cost);
	}
	
	while (bbs.online) {
		console.aborted = false;
		
		if (typeof menuobj === "undefined") {
			menuobj = ExternalMenus.getSectionMenu(menuid);
			if (typeof menuobj === "undefined") {
				doerror(options.custom_menu_not_found_msg.replace('%MENUID%', menuid));
				break;
			}
		}
		
		if (options.clear_screen) {
			console.clear(LIGHTGRAY, false);
		}
		
		if (user.security.restrictions&UREST_XTRN) {
			write(options.restricted_user_msg);
			break;
		}
		
		if (!xtrn_area.sec_list.length) {
			write(options.no_programs_msg);
			break;
		}
		
		// empty menu
		if (!menuobj.items.length && (menuid != "main")) {
			write(options.no_programs_msg);
			break;
		}
		
		system.node_list[bbs.node_num-1].aux = 0; /* aux is 0, only if at menu */
		bbs.node_action = NODE_XTRN;
		bbs.node_sync();
		
		menuitemsfiltered = ExternalMenus.getSortedItems(menuobj);
		
		// The quit item is intended to aid in the lightbar navigation
		if (gamesrv && (menuid == 'main')) {
			menuitemsfiltered.push({
				input: 'Q',
				title: label(options, 'logoff_msg', options.custom_logoff_msg),
				target: '',
				type: 'quit',
			});
		} else if (menuid == 'main') {
			menuitemsfiltered.push({
				input: 'Q',
				title: label(options, 'quit_msg', options.custom_quit_msg),
				target: '',
				type: 'quit',
			});
		} else {
			menuitemsfiltered.unshift({
				input: 'Q',
				title: label(options, 'return_msg', options.custom_return_msg),
				target: '',
				type: 'quit',
			});
		}
		
		// Turn off pausing while displaying the menu. If it pauses, the kb nav 
		// will not be able to work properly
		bbs.sys_status|=SS_PAUSEOFF;
		
		if (!bbs.menu("xtrnmenu_head_" + menuid, P_NOERROR) && !bbs.menu("xtrnmenu_head", P_NOERROR)) {
			bbs.menu("xtrn_head", P_NOERROR);
		}
		
		var list = new ItemList(options, menuitemsfiltered, selected_index, item_text);
		
		// if file exists text/menu/xtrnmenu_(menuid).[rip|ans|mon|msg|asc], 
		// then display that, otherwise dynamiic
		if (!bbs.menu("xtrnmenu_" + menuid, P_NOERROR)) {
			// if no custom menu file in text/menu, create a dynamic one
			list.header = format(options.header_fmt, menuobj.title);
			list.show();
			list.show_prompt(menuid);
		}
		
		// turn back on pausing
		bbs.sys_status&=~SS_PAUSEOFF;
		
		var keyin = list.getitem();
		selected_index = list.selected;
		
		if (keyin === undefined) {
			continue;
		}
		if (gamesrv && (menuid == 'main')) {
			if (keyin == 'q') {
				// doing it this way rather than calling bbs.logoff()
				// so that the prompt defaults to Yes
				console.crlf();
				if (console.yesno("Do you wish to logoff")) {
					bbs.logoff(false);
				}
			} else if ((keyin == KEY_LEFT) || (keyin.type == 'quit')) {
				bbs.logoff();
			}
			// ESC doesn't do anything on the main menu
		} else if ((typeof keyin === "string") || (keyin.type == 'quit')) {
			console.clear();
			return;
		}
		
		if (typeof keyin === "object") {
			var menutarget = keyin.target ? keyin.target.toLowerCase() : null;
			
			switch (keyin.type) {
				// custom menu, defined in xtrnmenu.json
				case 'custommenu':
					external_menu_custom(menutarget);
					break;
				// external program section
				case 'xtrnmenu':
					if (options.use_xtrn_sec) {
						js.exec("xtrn_sec.js", {}, menutarget);
					} else {
						external_menu_custom(menutarget, /* section: */true);
					}
					break;
				// external program
				case 'xtrnprog':
					run_program(options, menutarget);
					break;
				case 'command':
					bbs.exec(menutarget);
					break;
				case 'recentall':
				case 'recentuser':
				case 'mostlaunchedall':
				case 'mostlauncheduser':
				case 'longestrunall':
				case 'longestrunuser':
					special_menu(keyin.type, keyin.title, menutarget);
					break;
				case 'search':
					search_menu(keyin.title, menutarget);
					break;
				case 'favorites':
					favorites_menu(keyin.title, menutarget);
					break;
			} //switch
		} // if an item was chosen
	} // main bbs.online loop
}


// Renders the special menu (recent, most launched, etc.)
function special_menu(menutype, title, itemcount) {
	if (itemcount === undefined) {
		itemcount = 0;
	}
	
	var selected_index = 0, menuitemsfiltered = [];
	
	var menuid = menutype;
	
	var options = ExternalMenus.getOptions('custommenu', menuid);
	
	function item_text(item, multicolumn, inverse) {
		var fmt = item.type == 'quit'
			? (multicolumn ? 'return_multicolumn_special_fmt' : 'return_singlecolumn_special_fmt')
			: (multicolumn ? 'multicolumn_fmt_special' : 'singlecolumn_fmt_special');
		return format(options[fmt + (inverse ? '_inverse' : '')], item.input, item.title,
			item.type == 'quit' ? '' : item.stats);
	}
	
	while (bbs.online) {
		console.aborted = false;
		
		if (options.clear_screen) {
			console.clear(LIGHTGRAY);
		}
		
		if (user.security.restrictions&UREST_XTRN) {
			write(options.restricted_user_msg);
			break;
		}
		
		var menuobj = ExternalMenus.getSpecial(menutype, title, itemcount);
		if (!bbs.menu("xtrnmenu_head_" + menuid, P_NOERROR) && !bbs.menu("xtrnmenu_head", P_NOERROR)) {
			bbs.menu("xtrn_head", P_NOERROR);
		}
		
		if (!menuobj || !menuobj.items.length) {
			write(options.no_programs_msg);
			break;
		}
		
		menuitemsfiltered = menuobj.items;
		
		// The quit item is intended to aid in the lightbar navigation
		menuitemsfiltered.unshift({
			input: 'Q',
			title: label(options, 'return_msg', options.custom_return_msg),
			target: '',
			type: 'quit',
		});
		
		var list = new ItemList(options, menuitemsfiltered, selected_index, item_text);
		bbs.sys_status|=SS_PAUSEOFF;
		list.header = format(options.header_fmt, title);
		list.show();
		list.show_prompt(menuid);
		bbs.sys_status&=~SS_PAUSEOFF;
		
		var keyin = list.getitem();
		selected_index = list.selected;
		
		if (keyin === undefined) {
			continue;
		}
		if ((keyin == 'q') || (keyin == "\x1B") || (keyin == KEY_LEFT) || (keyin.type == 'quit')) {
			console.clear();
			return;
		}
		
		// everything in this menu is an xtrnprog
		
		// reset selected index, because the menus are dynamic and
		// the order may change between executions
		selected_index = 0;
		
		run_program(options, keyin.target.toLowerCase());
	} // main bbs.online loop
}


// Renders the search menu
function search_menu(title, itemcount) {
	if (itemcount === undefined) {
		itemcount = 0;
	}
	
	var i, selected_index = 0, menuitemsfiltered = [];
	
	var menuid = 'search';
	
	var options = ExternalMenus.getOptions('custommenu', menuid);
	
	function item_text(item, multicolumn, inverse) {
		var fmt = (item.type == 'quit' ? 'return_' : '')
			+ (multicolumn ? 'multicolumn_fmt' : 'singlecolumn_fmt') + (inverse ? '_inverse' : '');
		return format(options[fmt], item.input, item.title, '');
	}
	
	while (bbs.online) {
		console.aborted = false;
		
		if (options.clear_screen) {
			console.clear(LIGHTGRAY);
		}
		
		if (user.security.restrictions&UREST_XTRN) {
			write(options.restricted_user_msg);
			break;
		}
		
		if (!bbs.menu("xtrnmenu_head_" + menuid, P_NOERROR) && !bbs.menu("xtrnmenu_head", P_NOERROR)) {
			bbs.menu("xtrn_head", P_NOERROR);
		}
		
		if (searchterm) {
			printf(typeof options.custom.searchresultsheader !== "undefined"
				? options.custom.searchresultsheader : "\x01n\x01cSearch Results for \x01h%s", searchterm);
		} else {
			write(typeof options.custom.entersearchterm !== "undefined" ?
				options.custom.entersearchterm : "\x01y\x01hEnter search term: ");
			var searchterm = console.getstr(searchterm, 40,
				K_LINE | K_EDIT | K_NOEXASC | K_TRIM);			
			if (!searchterm) {
				return;
			} else {
				console.up();
				console.clearline();
				printf(typeof options.custom.searchresultsheader !== "undefined"
					? options.custom.searchresultsheader : "\x01n\x01cSearch Results for \x01h%s", searchterm);
			}
		}
		
		searchterm = searchterm.toLowerCase();
		menuitemsfiltered = [];
		
		var input = 1;
		
		for (i in menuconfig.menus) {
			if ((itemcount > 0) && (menuitemsfiltered.length >= itemcount)) {
				break
			}
			if (menuconfig.menus[i].title.toLowerCase().indexOf(searchterm) !== -1) {
				if (user.compare_ars(menuconfig.menus[i].title.access_string)) {
					menuitemsfiltered.push({
						input: input++,
						id: menuconfig.menus[i].id,
						title: menuconfig.menus[i].title,
						target: menuconfig.menus[i].id,
						type: 'custommenu'
					});	
				}
			}
		}
		
		for (i in xtrn_area.sec_list) {
			if ((itemcount > 0) && (menuitemsfiltered.length >= itemcount)) {
				break
			}
			if (xtrn_area.sec_list[i].name.toLowerCase().indexOf(searchterm) !== -1) {
				if (xtrn_area.sec_list[i].can_access) {
					menuitemsfiltered.push({
						input: input++,
						id: xtrn_area.sec_list[i].code,
						title: xtrn_area.sec_list[i].name,
						target: xtrn_area.sec_list[i].code,
						type: 'xtrnmenu'
					});
				}
			}
		}
		
		for (i in xtrn_area.sec_list) {
			for (var k in xtrn_area.sec_list[i].prog_list) {
				if ((itemcount > 0) && (menuitemsfiltered.length >= itemcount)) {
					break
				}
				if (xtrn_area.sec_list[i].prog_list[k].name.toLowerCase().indexOf(searchterm) !== -1) {
					if (xtrn_area.sec_list[i].prog_list[k].can_access) {
						menuitemsfiltered.push({
							input: input++,
							id: xtrn_area.sec_list[i].prog_list[k].code,
							title: xtrn_area.sec_list[i].prog_list[k].name,
							target: xtrn_area.sec_list[i].prog_list[k].code,
							type: 'xtrnprog'
						});
					}
				}
			}
		}
		
		if (!menuitemsfiltered.length) {
			write(options.no_programs_msg);
			break;
		} else {
			console.crlf();
		}
		
		// The quit item is intended to aid in the lightbar navigation
		menuitemsfiltered.unshift({
			input: 'Q',
			title: label(options, 'return_msg', options.custom_return_msg),
			target: '',
			type: 'quit',
		});
		
		var list = new ItemList(options, menuitemsfiltered, selected_index, item_text);
		bbs.sys_status|=SS_PAUSEOFF;
		list.show();
		list.show_prompt(menuid, options.custom.searchagainmsg !== undefined
			? options.custom.searchagainmsg : "\x01n\x01mPress S to Search Again.");
		bbs.sys_status&=~SS_PAUSEOFF;
		
		var keyin = list.getitem("s");
		selected_index = list.selected;
		
		if (keyin === undefined) {
			continue;
		}
		if ((keyin == 'q') || (keyin == "\x1B") || (keyin == KEY_LEFT) || (keyin.type == 'quit')) {
			console.clear();
			return;
		}
		
		if (keyin == 's') {
			console.crlf();
			console.crlf();
			write(typeof options.custom.entersearchterm !== "undefined" ?
				options.custom.entersearchterm : "Enter search term: ");
			var searchterm = console.getstr(searchterm, 40,
					K_LINE | K_EDIT | K_NOEXASC | K_TRIM);
			selected_index = 0;
			continue;
		}
		
		var menutarget = keyin.target.toLowerCase();
		switch (keyin.type) {
			// custom menu, defined in xtrnmenu.json
			case 'custommenu':
				external_menu_custom(menutarget);
				break;
			// external program section
			case 'xtrnmenu':
				if (options.use_xtrn_sec) {
					js.exec("xtrn_sec.js", {}, menutarget);
				} else {
					external_menu_custom(menutarget, /* section: */true);
				}
				break;
			// external program
			case 'xtrnprog':
				run_program(options, menutarget);
				break;
		}
	} // main bbs.online loop
}

// Return the favorites menu
function favorites_menu(title, itemcount) {
	if (itemcount === undefined) {
		itemcount = 0;
	}
	
	var selected_index = 0, menuitemsfiltered = [];
	
	var menuid = 'favorites';
	
	var options = ExternalMenus.getOptions('custommenu', menuid);
	
	function item_text(item, multicolumn, inverse) {
		var fmt = (item.type == 'quit' ? 'return_' : '')
			+ (multicolumn ? 'multicolumn_fmt' : 'singlecolumn_fmt') + (inverse ? '_inverse' : '');
		return format(options[fmt], item.input, item.title, '');
	}
	
	while (bbs.online) {
		console.aborted = false;
		
		if (options.clear_screen) {
			console.clear(LIGHTGRAY);
		}
		
		if (user.security.restrictions&UREST_XTRN) {
			write(options.restricted_user_msg);
			break;
		}
		
		var menuobj = ExternalMenus.getFavorites(title, itemcount);
		if (!bbs.menu("xtrnmenu_head_" + menuid, P_NOERROR) && !bbs.menu("xtrnmenu_head", P_NOERROR)) {
			bbs.menu("xtrn_head", P_NOERROR);
		}
		
		menuitemsfiltered = typeof menuobj.items !== "undefined" ? menuobj.items : [];
		
		// The quit item is intended to aid in the lightbar navigation
		menuitemsfiltered.unshift({
			input: 'Q',
			title: label(options, 'return_msg', options.custom_return_msg),
			target: '',
			type: 'quit'
		});
		
		menuitemsfiltered.push({
			input: '+',
			title: label(options, 'favorite_add_item', 'Add Item'),
			target: '',
			type: 'add'
		});
		
		menuitemsfiltered.push({
			input: '-',
			title: label(options, 'favorite_remove_item', 'Remove Item'),
			target: '',
			type: 'remove'
		});
		
		var list = new ItemList(options, menuitemsfiltered, selected_index, item_text);
		bbs.sys_status|=SS_PAUSEOFF;
		list.header = format(options.header_fmt, title);
		list.show();
		list.show_prompt(menuid);
		bbs.sys_status&=~SS_PAUSEOFF;
		
		var keyin = list.getitem("=_\b\x7f");
		selected_index = list.selected;
		
		if (keyin === undefined) {
			continue;
		}
		if ((keyin == 'q') || (keyin == "\x1B") || (keyin == KEY_LEFT) || (keyin.type == 'quit')) {
			console.clear();
			return;
		}
		
		if ((keyin == '=') || (keyin.type == 'add')) {
			add_favorite();
		} else if ((keyin == '_') || (keyin.type == 'remove')) {
			remove_favorite();
		} else if ((keyin == "\x08") || (keyin == "\x7f")) {
			// delete
			if (menuitemsfiltered[selected_index].type == 'xtrnprog') {
				console.crlf();
				if (!console.noyes("Do you wish to remove " +
					menuitemsfiltered[selected_index].title)) {
					remove_favorite(menuitemsfiltered[selected_index].target.toLowerCase());
				}
			}
		} else {
			// reset selected index, because the menus are dynamic and
			// the order may change between executions
			selected_index = 0;
			
			run_program(options, keyin.target.toLowerCase());
		}
	} // main bbs.online loop
}

// Add an entry to the favorites menu
function add_favorite()
{
	require("frame.js", "Frame");
	require("tree.js", "Tree");
	require("scrollbar.js", "ScrollBar");
	require('typeahead.js', 'Typeahead');
	load(js.global, 'cga_defs.js');
	
	var options = ExternalMenus.getOptions('custommenu', 'favorites');
	
	if (!options.json_enabled) {
		log(LOG_DEBUG, "xtrnmenulib: Skipping favorites because JSON is not enabled");
		return false;
	}
	
	try {
		require("json-client.js", "JSONClient");
		var jsonClient = new JSONClient(options.json_host, options.json_port);
		jsonClient.callback = ExternalMenus.processUpdate;
	} catch (e) {
		log(LOG_ERR, "xtrnmenu add_favorites: Could not initialize JSON database so favorites is now disabled: " + e);
		return false;
	}
	
	var sortedItems = [];
	var jsonData = jsonClient.read("xtrnmenu", "favorites_" + user.alias, 1);
	
	if (!jsonData) {
		jsonData = [];
	}
	
	var frame = new Frame(1, 1, console.screen_columns, console.screen_rows, WHITE);
	var treeframe = new Frame(frame.x, frame.y+4, frame.width, frame.height-5, WHITE);
	var tree = new Tree(treeframe);
	var s = new ScrollBar(tree);
	frame.open();
	treeframe.open();
	
	frame.putmsg(options.custom.add_favorites_msg !== undefined 
		? options.custom.add_favorites_msg : "\x01c\x01hAdd Favorite");
	frame.gotoxy(1, 3);
	frame.putmsg(options.custom.favorites_inst !== undefined
		? options.custom.favorites_inst : '\x01n\x01w\x01h\x012 [Up/Down/Home/End] to Navigate, [Enter] to Select, [Q] to Quit, [S] to Search ');
	
	var xtrnwidth = 0;
	var sortedItems = [];
	for (var m in xtrn_area.prog) {
		if (xtrn_area.prog[m].can_access) {
			var found = false;
			jsonData.some(function (jsonxtrn) {
				if (jsonxtrn == xtrn_area.prog[m].code) {
					found = true;
					return true;
				}
			});
			if (!found) {
				sortedItems.push({ code: xtrn_area.prog[m].code, name: xtrn_area.prog[m].name })
				if (xtrn_area.prog[m].name.length > xtrnwidth) {
					xtrnwidth = xtrn_area.prog[m].name.length;
				}
			}
		}
	}
	
	sortedItems.sort(function(a, b) {
			if(a.name.toLowerCase()>b.name.toLowerCase()) return 1;
			if(a.name.toLowerCase()<b.name.toLowerCase()) return -1;
			return 0;
		});
	
	for (m in sortedItems) {
		const item = tree.addItem(sortedItems[m].name, sortedItems[m].code);
		item.code = sortedItems[m].code;
	}
	
	treeframe.width = xtrnwidth + 2;

	// lightbar non-current item
	tree.colors.fg = options.custom.favorite_add_fg 
		? js.global[options.custom.favorite_add_fg] : LIGHTGRAY;
	tree.colors.bg = options.custom.favorite_add_bg 
		? js.global[options.custom.favorite_add_bg] : BG_BLACK;
	// lightbar current item
	tree.colors.lfg = options.custom.favorite_add_lfg 
		? js.global[options.custom.favorite_add_lfg] : WHITE;
	tree.colors.lbg = options.custom.favorite_add_lbg
		? js.global[options.custom.favorite_add_lbg] : BG_MAGENTA;
	// tree heading
	tree.colors.cfg = options.custom.favorite_add_cfg 
		? js.global[options.custom.favorite_add_cfg] : WHITE;
	tree.colors.cbg = options.custom.favorite_add_cbg 
		? js.global[options.custom.favorite_add_cbg] : BG_BLACK;
	// other tree color settings not applicable to this implementation
	tree.open();
	
	console.clear(BG_BLACK|LIGHTGRAY);
	
	frame.draw();
	treeframe.draw();
	
	var selection;
	var key;
	var xtrn;
	while(bbs.online) {
		key = console.getkey(K_NOSPIN);
		if (key == "\x0d") {
			// hit enter, item is selected
			xtrn = tree.currentItem;
			break;
		} else if ((key.toLowerCase() == 'q') || (key == "\x1B")) {
			return;
		} else if (key.toLowerCase() == 's') {
			xtrn = add_favorite_search(frame, treeframe, options);
			break;
		} else {
			selection = tree.getcmd({key: key, mouse: false});
			xtrn = tree.currentItem;
			
			if (key == KEY_UP || key == KEY_DOWN || key == KEY_HOME || key == KEY_END) {
				if ((key == KEY_UP) && (tree.line == 1)) {
					// pressed up on first item, go to end
					tree.end();
					tree.refresh(); // fixes itself with it going to next to last item
				} else if ((key == KEY_DOWN) && (tree.line == sortedItems.length)) {
					// pressed down on last item, go to start
					tree.home();
					tree.refresh(); // fixes issue with it going to 2nd item
				}
				xtrn = tree.currentItem;
			}
		}
		frame.cycle();
		treeframe.cycle();
		s.cycle();
	}

	if ((typeof xtrn !== "undefined") && (typeof xtrn.code !== "undefined")) {
		jsonData.push(xtrn.code);
		jsonClient.write("xtrnmenu", "favorites_" + user.alias, jsonData, 2);
	}
}

// Type ahead search for add favorite
function add_favorite_search(frame, treeframe, options) {
	require("frame.js", "Frame");
	require("tree.js", "Tree");
	require('typeahead.js', 'Typeahead');
	load(js.global, 'cga_defs.js');
	
	var sframe = new Frame(
		1,
		1,
		console.screen_columns,
		console.screen_rows,
		LIGHTGRAY,
		frame
	);
	sframe.open();
	
	const typeahead = new Typeahead({
		x : 1,
		y : 1,
		bg : options.custom.favorite_add_search_fg 
			? js.global[options.custom.favorite_add_search_fg] : LIGHTGRAY,
		fg: options.custom.favorite_add_search_bg 
			? js.global[options.custom.favorite_add_search_bg] : BG_BLACK,
		sfg: options.custom.favorite_add_search_sfg 
			? js.global[options.custom.favorite_add_search_sfg] : LIGHTGRAY,
		sbg: options.custom.favorite_add_search_sbg 
			? js.global[options.custom.favorite_add_search_sbg] : BG_BLACK,
		hsfg: options.custom.favorite_add_search_hsfg 
			? js.global[options.custom.favorite_add_search_hsfg] : WHITE,
		hsbg: options.custom.favorite_add_search_hsbg 
			? js.global[options.custom.favorite_add_search_hsbg] : BG_MAGENTA,
		prompt: options.custom.favorite_add_search_prompt 
			? options.custom.favorite_add_search_prompt : "\x01c\x01hSearch (ESC to Cancel): \x01n",
		len: treeframe.width,
		frame: sframe,
		datasources: [
			function (searchterm) {
				const ret = [];
				
				for (i in xtrn_area.sec_list) {
					for (var k in xtrn_area.sec_list[i].prog_list) {
						if (xtrn_area.sec_list[i].prog_list[k].name.toLowerCase().indexOf(searchterm.toLowerCase()) !== -1) {
							if (xtrn_area.sec_list[i].prog_list[k].can_access) {
								ret.push({
									'code': xtrn_area.sec_list[i].prog_list[k].code,
									'text': xtrn_area.sec_list[i].prog_list[k].name,
								});
							}
						}
					}
				}
				return ret;
			}
		]
	});
	
	var user_input = undefined;
	while (typeof user_input !== 'object') {
		var key = console.inkey(K_NONE, 5);
		if (key == "\x1B") {
			typeahead.close();
			sframe.close();
			return false;
		}
		
		user_input = typeahead.inkey(key);
		typeahead.cycle();
		if (sframe.cycle()) typeahead.updateCursor();
	}
	
	typeahead.close();
	sframe.close();
	return user_input;
}

// Remove an entry from the favorites menu
function remove_favorite(xtrncode)
{
	var options = ExternalMenus.getOptions('custommenu', 'favorites');
	
	if (!options.json_enabled) {
		log(LOG_DEBUG, "xtrnmenulib: Skipping favorites because JSON is not enabled");
		return false;
	}
	
	try {
		require("json-client.js", "JSONClient");
		var jsonClient = new JSONClient(options.json_host, options.json_port);
		jsonClient.callback = ExternalMenus.processUpdate;
	} catch (e) {
		log(LOG_ERR, "xtrnmenu remove_favorites: Could not initialize JSON database so favorites is now disabled: " + e);
		return false;
	}
	
	var sortedItems = [];
	var jsonData = jsonClient.read("xtrnmenu", "favorites_" + user.alias, 1);
	
	if (!jsonData) {
		jsonData = [];
	}
	
	if ((typeof xtrncode === "undefined") || (!xtrncode)) {
		require("frame.js", "Frame");
		require("tree.js", "Tree");
		require("scrollbar.js", "ScrollBar");
		
		var frame = new Frame(1, 1, console.screen_columns, 4, WHITE);
		var treeframe = new Frame(1, 5, console.screen_columns, console.screen_rows - 5, WHITE);
		var tree = new Tree(treeframe);
		var s = new ScrollBar(tree);
		frame.open();
		treeframe.open();
		
		frame.putmsg(options.custom.remove_favorites_msg !== undefined
			? options.custom.remove_favorites_msg : "\x01c\x01hRemove Favorite");
		frame.gotoxy(1, 3);
		frame.putmsg(options.custom.favorites_inst_rem !== undefined
			? options.custom.favorites_inst_rem : '\x01n\x01w\x01h\x012 [Up/Down/Home/End] to Navigate, [Enter] to Select, [Q] to Quit ');
		
		var xtrnwidth = 0;
		var sortedItems = [];
		for (var m in xtrn_area.prog) {
			if (xtrn_area.prog[m].can_access) {
				var found = false;
				jsonData.some(function (jsonxtrn) {
					if (jsonxtrn == xtrn_area.prog[m].code) {
						found = true;
						return true;
					}
				});
				if (found) {
					sortedItems.push({code: xtrn_area.prog[m].code, name: xtrn_area.prog[m].name})
					if (xtrn_area.prog[m].name.length > xtrnwidth) {
						xtrnwidth = xtrn_area.prog[m].name.length;
					}
				}
			}
		}
		
		sortedItems.sort(function (a, b) {
			if (a.name.toLowerCase() > b.name.toLowerCase()) return 1;
			if (a.name.toLowerCase() < b.name.toLowerCase()) return -1;
			return 0;
		});
		
		for (m in sortedItems) {
			const item = tree.addItem(sortedItems[m].name, sortedItems[m].code);
			item.code = sortedItems[m].code;
		}
		
		treeframe.width = xtrnwidth + 2;
		
		tree.colors.fg = LIGHTGRAY;
		tree.colors.bg = BG_BLACK;
		tree.colors.lfg = WHITE;
		tree.colors.lbg = BG_MAGENTA;
		tree.colors.kfg = YELLOW;
		
		tree.open();
		
		console.clear(BG_BLACK | LIGHTGRAY);
		
		frame.draw();
		treeframe.draw();
		
		var selection;
		var key;
		var xtrn;
		while (bbs.online) {
			key = console.getkey();
			if (key == "\x0d") {
				// hit enter, item is selected
				break;
			}
			if ((key.toLowerCase() == 'q') || (key == "\x1B")) return;
			
			selection = tree.getcmd({key: key, mouse: false});
			
			if (key == KEY_UP || key == KEY_DOWN || key == KEY_HOME || key == KEY_END) {
				if ((key == KEY_UP) && (tree.line == 1)) {
					// pressed up on first item, go to end
					tree.end();
					tree.refresh(); // fixes itself with it going to next to last item
				} else if ((key == KEY_DOWN) && (tree.line == sortedItems.length)) {
					// pressed down on last item, go to start
					tree.home();
					tree.refresh(); // fixes issue with it going to 2nd item
				}
				xtrn = tree.currentItem;
				xtrncode = xtrn.code;
			}
			treeframe.cycle();
			s.cycle();
		}
	}
	
	var newJsonData = [];
	jsonData.forEach(function (jsonxtrn) {
		if (jsonxtrn != xtrncode) {
			newJsonData.push(jsonxtrn);
		}
	});
	
	jsonClient.write("xtrnmenu", "favorites_" + user.alias, newJsonData, 2);
}

// Display error message to console and save to log
function doerror(msg)
{
	console.crlf();
	log(LOG_ERR, msg);
	console.putmsg('\x01+\x01h\x01r' +msg + ". The sysop has been notified." + '\x01-\r\n');
}

