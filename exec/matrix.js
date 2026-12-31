// Login matrix for Synchronet: a login module (SCFG->System->Loadable
// Modules->Login) with a lightbar menu, in place of login.js's Login: prompt
// (a rewrite of the Baja module of the same name)

// Everything the caller sees is set by the [matrix] section of
// ctrl/modopts.ini, where each option is described. The options of login.js's
// [login] section (e.g. email_passwords) apply here too, unless they're also
// set in [matrix].

// The menu is a display file, text/menu/matrix.* (the "menu" option), with
// @BAR:<key>@ items (see text/menu/matrixexample.msg), or if there isn't one,
// is drawn from the options.

// @format.tab-size 4

"use strict";

load("sbbsdefs.js");
require("attr_option.js", "attr_option");
if(typeof handle_failed_login != "function")
	load("login_lib.js");

var MenuBar = load({}, "menubar.js").MenuBar;

// The stock items. A sysop's own items need at least a <name>_menu,
// <name>_exec or <name>_eval option, and have the key and text they're given.
var stock_items = {
	login: { key: "E", text: "Existing User Account", hint: "Log on with your user name and password", action: login },
	newuser: { key: "N", text: "New User Account", hint: "Create an account on this BBS", action: newuser },
	guest: { key: "G", text: "Guest User Account", hint: "Look around without an account", action: guest },
	who: { key: "W", text: "Who's Online", hint: "See who is online right now", action: who },
	sysinfo: { key: "S", text: "System Information", hint: "About this BBS", action: sysinfo },
	hangup: { key: "D", text: "Disconnect", hint: "Hang up", action: hangup },
};

function load_options()
{
	var result = {
		menu: "matrix",
		items: "login, newuser, guest, hangup",
		default_item: "login",
		login_prompts: 10,
		guest: true,
		guest_name: "Guest",
		title: "@BBS@",
		header: "\r\n\r\n",
		footer: "",
		box: "DOUBLE",
		border_attr: "HY4",
		title_attr: "HY4",
		item_attr: "HW4",
		key_attr: "HC4",
		bar_attr: "B7",
		hint_attr: "HB",
		hints: true,
		login_prompt: "\x01n\x01h\x01cLogin: \x01w",
		password_prompt: "\x01n\x01c\x01hPassword: \x01w",
		command_prompt: "\x01n\x01h\x01cYour choice: \x01w",
		form: true,
		form_menu: "matrixlogin",
		form_login: "Login:",
		form_password: "Password:",
		form_hint: "Leave blank to return to the menu",
		form_field_attr: "HW0",
		form_error_attr: "HR",
		goodbye: "",
		// (with delays, to be read before the terminal closes)
		too_many_attempts: "\r\n\x01n\x01h\x01rToo many login attempts, disconnecting@ELLIPSIS@\x01n\r\n\x01.\x01.",
	};
	var login_opts = load("modopts.js", "login") || { email_passwords: true };
	var matrix_opts = load("modopts.js", "matrix") || {};
	var i;

	for(i in login_opts) {
		if(i != "login_prompt")	// (worded for login.js, with its "New" and "Guest")
			result[i] = login_opts[i];
	}
	for(i in matrix_opts)
		result[i] = matrix_opts[i];
	// Callers' scripts that wait for a prompt then send a name: any key that's
	// typed starts the name
	if(result.hotkeys === undefined)
		result.hotkeys = !result.legacy_prompts;
	return result;
}

var options = load_options();
var bar;
var items = [];	// those on the menu, see available_items()
var typed_name = "";	// the key that began a name typed at the menu
var retry = null;	// the name and error message to show in the login form again

function clear_screen()
{
	// (nothing that would be cleared is unread: don't pause first)
	if(options.clear !== false)
		console.clear(LIGHTGRAY, false);
	else
		console.clear_hotspots();	// (forgets the last menu's items too)
	console.line_counter = 0;
}

// The items this caller may choose, in the order they're listed
function available_items()
{
	var list = [];
	var names = String(options.items).split(",");

	for(var i = 0; i < names.length; i++) {
		var name = names[i].trim();
		var stock = stock_items.hasOwnProperty(name) ? stock_items[name] : {};
		var opt = function(which) {
			return options[name + "_" + which] === undefined ? stock[which] : options[name + "_" + which];
		};

		if(!name)
			continue;
		if(name == "newuser" && (system.settings & SYS_CLOSED))
			continue;
		if(name == "guest" && (!options.guest || !system.matchuser(options.guest_name)))
			continue;
		if(!bbs.compare_ars(opt("requirements")))
			continue;
		var item = {
			name: name,
			key: String(opt("key") === undefined ? name : opt("key")).charAt(0).toUpperCase(),
			text: String(opt("text") === undefined ? name : opt("text")),
			hint: opt("hint"),
			menu: opt("menu"),
			exec: opt("exec"),
			eval: opt("eval"),
			pause: opt("pause"),
			action: stock.action,
		};
		if(!item.action && !item.menu && !item.exec && !item.eval) {
			log(LOG_WARNING, "matrix: item '" + name + "' has nothing to do");
			continue;
		}
		if(find_item(list, item.key)) {
			log(LOG_WARNING, "matrix: item '" + name + "' has the same key as another: " + item.key);
			continue;
		}
		list.push(item);
	}
	return list;
}

function find_item(items, key)
{
	for(var i = 0; i < items.length; i++) {
		if(items[i].key == key || items[i].name == key)
			return items[i];
	}
	return null;
}

// An item's text, with its command key in the key color
function item_text(item)
{
	if(!options.hotkeys)
		return item.text;
	if(!bar.usable())
		return "[" + attr_option(options.key_attr) + item.key + attr_option(options.item_attr) + "] " + item.text;
	if(/[\x01@]/.test(item.text))	// has colors (or @-codes) of its own
		return item.text;
	var pos = item.text.toUpperCase().indexOf(item.key);
	if(pos < 0)
		return item.text;
	return item.text.substr(0, pos)
		+ attr_option(options.key_attr) + item.text.charAt(pos)
		+ attr_option(options.item_attr) + item.text.substr(pos + 1);
}

// The columns that text with Ctrl-A and @-codes takes
function text_width(text)
{
	return console.strlen(strip_ctrl_a(bbs.expand_atcodes(text, /* measure: */true)));
}

// The title, cut to fit the box's top border on a narrow terminal: an @-code
// (e.g. a long BBS name) that doesn't fit there isn't displayed at all
function box_title()
{
	var room = console.screen_columns - 9;	// (corners, ends, spaces, a line each side)

	if(text_width(options.title) <= room)
		return options.title;
	return strip_ctrl_a(bbs.expand_atcodes(options.title)).substr(0, room);
}

// The menu, as the display file it could be
function menu_text()
{
	var text = "";
	var lines = [];
	var width = 0;
	var i;

	for(i = 0; i < items.length; i++) {
		if(options.hints && items[i].hint)
			text += "@HINT:" + items[i].key + "@" + items[i].hint + "\r\n";
		lines[i] = item_text(items[i]);
		width = Math.max(width, text_width(lines[i]));
	}
	text += "@BARATTR:" + options.bar_attr + "@";
	text += attr_option(options.border_attr) + "@BOX:" + options.box + "@\r\n";
	if(options.title)
		text += "@BOX:HEAD:CENTER@" + attr_option(options.title_attr) + box_title() + "\r\n";
	for(i = 0; i < items.length; i++) {
		text += attr_option(options.item_attr) + "@BAR:" + items[i].key + "@ " + lines[i]
			+ format("%*s", width - text_width(lines[i]) + 1, "")
			+ "@BAR@\r\n";
	}
	text += "@BOX:OFF@\r\n\x01n";
	if(options.hints && bar.usable())
		text += attr_option(options.hint_attr) + "@HINTHERE|C" + (console.screen_columns - 1) + "@\x01n\r\n";
	return text;
}

function show_menu()
{
	clear_screen();
	console.putmsg(options.header);
	// (a wildcard, e.g. "matrix*", is one of the matching files at random)
	if(!options.menu
		|| (!/[*?]/.test(options.menu) && !bbs.menu_exists(options.menu))
		|| !bbs.menu(options.menu, P_NOERROR, options))
		console.putmsg(menu_text());
	console.putmsg(options.footer);
	if(!bar.usable())
		console.putmsg(options.command_prompt);
}

// Returns the item the caller chose, or null if disconnected
function choose_item()
{
	var keys = "";
	var item = null;

	typed_name = "";
	for(var i = 0; i < items.length; i++)
		keys += items[i].key;
	bar.refresh();
	bar.restrict(keys);	// (a display file may have items that aren't available)
	while(!item && bbs.online && !js.terminated) {
		var key = bar.getkey(undefined, K_NONE);
		if(typed_name) {
			item = find_item(items, "login");
			typed_name = item ? typed_name : "";
		} else if(key == "\r")	// no lightbar
			item = find_item(items, options.default_item);
		else
			item = find_item(items, key.toUpperCase());
	}
	if(item && !bar.usable()) {	// end the command prompt's line
		if(!typed_name)
			console.print(item.key);
		console.newline();
	}
	console.aborted = false;
	console.line_counter = 0;
	return item;
}

function create_bar()
{
	var item = find_item(items, options.default_item);
	var menubar = new MenuBar(item ? item.key : undefined);
	var handle = menubar.handle;

	if(options.lightbar === false)
		menubar.enabled = false;
	// A key that isn't a command starts a name: go to the login prompt with it
	// (a name may start with '*' or '!', see bbs.login())
	menubar.handle = function(key) {
		if(/^[A-Za-z0-9*!\x80-\xff]$/.test(key)
			&& !console.key_clicked
			&& !(options.hotkeys && find_item(items, key.toUpperCase()))) {
			typed_name = key;
			return key;
		}
		return handle.call(this, key);
	};
	return menubar;
}

function run_item(item)
{
	clear_screen();
	if(item.menu)
		bbs.menu(item.menu, P_NONE, options);
	if(item.exec)
		bbs.exec(item.exec);
	if(item.eval)
		js.global.eval(item.eval);
	var attempts = item.action ? item.action() : undefined;
	if(bbs.sys_status & SS_USERON)	// e.g. logged on by a sysop's own item
		exit();
	console.aborted = false;
	if(!bbs.online)
		return attempts;
	if(attempts === undefined) {
		if(item.pause !== false)	// the menu will replace what was displayed
			console.pause();
		return 0;
	}
	return attempts;
}

function logged_in()
{
	bbs.logon();
	exit();
}

// The actions: each returns the number of login attempts used, or undefined
// when there's something displayed to read before the menu replaces it

function login()
{
	var str;
	var supplied_name = bbs.pending_login ? bbs.pending_login.alias : bbs.rlogin_name;

	if(form_usable())
		return form_login(supplied_name);
	console.putmsg((options.legacy_prompts ? "NN: \x01[" : "") + options.login_prompt);
	if(supplied_name && !typed_name)
		print(str = supplied_name);
	else {
		if(typed_name)
			console.ungetkeys(typed_name, /* insert: */true);
		str = console.getstr(LEN_ALIAS, K_UPRLWR | K_TAB | K_ANSI_CPR);
	}
	str = truncsp(str);
	if(!str)
		return 1;
	if(str.toUpperCase() == "NEW")
		return newuser();
	if(bbs.login(str, password_prompt()))
		logged_in();
	switch(handle_failed_login(str, options)) {
		case "newuser":
			logged_in();
			break;
		case "blocked":
			bbs.hangup();
			return 0;
		case "retry":
			console.pause();
			return 1;
	}
	console.pause();
	return 2;
}

// The login form: a box with a field for the login ID and one for the password.
// Callers' scripts that wait for the prompts (legacy_prompts) need those.
function form_usable()
{
	return options.form !== false && !options.legacy_prompts && !!console.can_move;
}

// The form, as the display file (the "form_menu" option) it could be: its
// fields are the spaces of a @BAR:login@ and a @BAR:password@ item
function form_text()
{
	var names = ["login", "password"];
	var label_width = Math.max(text_width(options.form_login), text_width(options.form_password));
	// (less the box's sides and padding, the space after the label and the last column)
	var width = Math.max(1, Math.min(LEN_PASS, console.screen_columns - label_width - 8));
	var text = attr_option(options.border_attr) + "@BOX:" + options.box + ":2@\r\n";

	if(options.title)
		text += "@BOX:HEAD:CENTER@" + attr_option(options.title_attr) + box_title() + "\r\n";
	text += "\r\n";
	for(var i = 0; i < names.length; i++) {
		var label = options["form_" + names[i]];
		text += attr_option(options.item_attr) + label
			+ format("%*s", label_width - text_width(label) + 1, "")
			+ attr_option(options.form_field_attr) + "@BAR:" + names[i] + "@"
			+ format("%*s", width, "") + "@BAR@" + attr_option(options.item_attr) + "\r\n";
	}
	return text + "\r\n@BOX:OFF@\r\n\x01n";
}

// Display the form, returns where its fields are and the row below it, or
// null if it doesn't have both fields
function show_form(text)
{
	var form = { top: console.current_row + 1 };

	console.clear_hotspots();	// (forgets the menu's items)
	console.putmsg(options.header);
	if(text === undefined)
		bbs.menu(options.form_menu, P_NOERROR, options);
	else
		console.putmsg(text);
	if(console.current_column > 0)
		console.newline();
	var fields = console.bars;
	for(var i = 0; i < fields.length; i++)
		form[fields[i].cmd] = { x: fields[i].x, y: fields[i].y, width: fields[i].width, attr: fields[i].attr };
	form.below = console.current_row + 1;
	console.clear_hotspots();	// the fields aren't for clicking
	console.line_counter = 0;
	return form.login && form.password ? form : null;
}

function goto_field(field)
{
	console.gotoxy(field.x, field.y);
	console.attributes = field.attr;
}

// Go to the row below the form, erasing what was displayed there
function goto_below(form)
{
	console.print("\x01n");
	console.gotoxy(1, form.below);
	console.print("\x01J");
}

// Will bbs.login() need a password for this login ID? (if not known to, it
// asks for one itself)
function needs_password(name)
{
	name = name.replace(/^[*!]/, "");	// (QWK or fast logon)
	if(bbs.pending_login && bbs.pending_login.alias.toUpperCase() == name.toUpperCase())
		return false;	// already authenticated
	var number = system.find_login_id(name);
	var found = number > 0 ? new User(number) : null;
	if(!found || (found.settings & (USER_DELETED | USER_INACTIVE)))
		return !!(system.login_settings & LOGIN_PWPROMPT);
	return found.is_sysop || !!found.security.password;
}

// Returns the password entered in its field, or null to go back to the login
// ID: up-arrow, or left-arrow from the start of the field
function get_password(field)
{
	var str = "";

	while(bbs.online && !js.terminated) {
		goto_field(field);
		console.status |= CON_PASSWORD;
		// (without K_AUTODEL, K_EDIT clears the rest of the line)
		str = console.getstr(str, LEN_PASS * 2, K_UPPER | K_LOWPRIO | K_TAB | K_EDIT | K_LEFTEXIT
			| (str ? K_USEOFFSET : K_AUTODEL));
		console.status &= ~CON_PASSWORD;
		if(console.status & (CON_UPARROW | CON_LEFTARROW))
			return null;
		// Backspace at the start of the field, etc. end the input too
		if(!(console.status & (CON_BACKSPACE | CON_DELETELINE | CON_REDRAW)))
			break;
	}
	return str;
}

// bbs.login(), with the cursor on the line after the password field, or in
// it for the entry of a password to be simulated. Returns true or the error
// message, which it would display at the cursor.
function login_in_form(name, form, password)
{
	var unknown = bbs.text("UnknownUser");
	var invalid = bbs.text("InvalidLogon");

	// Not asked for a password: don't wait (for the failed login delay) in its
	// field, as if it was
	if(password === undefined && !bbs.pending_login)
		goto_below(form);
	var row = console.current_row;

	bbs.replace_text("UnknownUser", "");
	bbs.replace_text("InvalidLogon", "");
	// (asked of a sysop, on the line after the password: go below the form)
	bbs.replace_text("SystemPassword", "\x01n"
		+ new Array(Math.max(0, form.below - row - 1) + 1).join("\r\n") + "\x01J" + bbs.text("SystemPassword"));
	try {
		if(bbs.login(name, "", password))
			return true;
	} finally {
		bbs.revert_text("UnknownUser");
		bbs.revert_text("InvalidLogon");
		bbs.revert_text("SystemPassword");
	}
	// The cursor hasn't moved if a password wasn't asked for
	return (password === undefined && console.current_row == row ? unknown : invalid).trim();
}

// Editing a field may have cleared the rest of its line
function redraw_form(form, text)
{
	console.print("\x01n");
	console.gotoxy(1, form.top);
	return show_form(text) || form;
}

// Returns the login ID entered in its field, or null to quit the form:
// Backspace in an empty field
function get_login_id(field, str)
{
	var edit = K_EDIT | K_AUTODEL;

	while(bbs.online && !js.terminated) {
		var blank = !str;
		goto_field(field);
		str = console.getstr(str, LEN_ALIAS
			, K_UPRLWR | K_TAB | K_ANSI_CPR | K_NOCRLF | K_LEFTEXIT | K_MSG | (blank ? 0 : edit));
		// K_MSG: down-arrow is the same as Enter, but control characters are allowed
		str = str.replace(/[\x00-\x1f]/g, "");
		if(!(console.status & (CON_UPARROW | CON_LEFTARROW | CON_BACKSPACE | CON_DELETELINE | CON_REDRAW)))
			return truncsp(str);
		if(blank && !str && (console.status & CON_BACKSPACE))
			return null;
		edit = K_EDIT | K_USEOFFSET;	// nowhere to go: continue where the cursor was
	}
	return "";
}

function form_login(supplied_name)
{
	var again = retry;
	var text;
	var form;
	var str;

	retry = null;
	if(options.form_menu && bbs.menu_exists(options.form_menu)) {
		form = show_form();
		if(!form) {
			log(LOG_WARNING, "matrix: " + options.form_menu + " needs a @BAR:login@ and a @BAR:password@ field");
			clear_screen();
		}
	}
	if(!form)
		form = show_form(text = form_text());
	if(!form) {	// (e.g. too narrow a screen)
		options.form = false;
		clear_screen();
		return login();
	}
	if(again)
		console.center(attr_option(options.form_error_attr) + again.message + "\x01n");
	else if(options.form_hint)
		console.center(attr_option(options.hint_attr) + options.form_hint + "\x01n");

	var password;
	str = again ? again.name : "";
	if(supplied_name && !typed_name)
		str = supplied_name;
	else {
		if(typed_name)
			console.ungetkeys(typed_name, /* insert: */true);
		str = get_login_id(form.login, str);
	}
	while(true) {
		if(str === null)
			return 0;
		if(!str)
			return 1;
		if(str.toUpperCase() == "NEW") {
			clear_screen();
			return newuser();
		}
		form = redraw_form(form, text);
		goto_field(form.login);
		console.print(str);
		goto_field(form.password);
		if(!needs_password(str))
			break;
		password = get_password(form.password);
		if(password !== null)
			break;
		form = redraw_form(form, text);
		str = get_login_id(form.login, str);
	}
	if(!bbs.online)
		return 0;
	var result = login_in_form(str, form, password);
	goto_below(form);
	if(result === true)
		logged_in();
	if(!bbs.online)
		return 0;
	console.center(attr_option(options.form_error_attr) + result + "\x01n");
	switch(handle_failed_login(str, options)) {
		case "newuser":
			logged_in();
			break;
		case "blocked":
			bbs.hangup();
			return 0;
		case "retry":
			console.pause();
			return 1;
	}
	retry = { name: str, message: result };
	return 2;
}

function password_prompt()
{
	return (options.legacy_prompts ? "PW: \x01[" : "") + options.password_prompt;
}

function newuser()
{
	if(options.newuser_guest_prompt
		&& options.guest && system.matchuser(options.guest_name)
		&& console.yesno(options.newuser_guest_prompt))
		return guest();
	// The name sent by the client is the new account's default: not if it's taken
	if(bbs.rlogin_name && system.find_login_id(bbs.rlogin_name))
		bbs.rlogin_name = "";
	if(register_newuser())
		logged_in();
	return 1;
}

function guest()
{
	if(bbs.login(options.guest_name, password_prompt()))
		logged_in();
	if(bbs.online)
		console.pause();
	return 2;
}

function who()
{
	bbs.whos_online();
}

function sysinfo()
{
	bbs.sys_info();
}

function hangup()
{
	console.putmsg(options.goodbye);
	bbs.hangup();
	return 0;
}

function main()
{
	if(bbs.sys_status & SS_USERON)	// Only required for "Re-login" capability
		bbs.logout();
	if(!bbs.online)
		return;

	if(options.mouse === false)
		console.login_mouse = false;
	items = available_items();
	bar = create_bar();
	// No lightbar to move and no command keys: no way to choose from the menu
	if(!bar.usable() && !options.hotkeys) {
		var script = system.mods_dir + "login.js";
		js.exec(file_exists(script) ? script : system.exec_dir + "login.js", {});
		return;
	}

	limit_last_node_inactivity();
	if(options.pause)	// let the caller read the answer screen
		console.pause();

	var attempts = 0;
	while(bbs.online && !js.terminated && attempts < options.login_prompts) {
		system.node_list[bbs.node_num - 1].status = NODE_LOGON;
		// The "node sync" is required for sysop interruption/chat/etc.
		bbs.nodesync();
		if(options.legacy_prompts)
			console.print("NN: \x01[");
		if(retry)	// back to the login form, not the menu
			typed_name = "";
		else {
			items = available_items();
			show_menu();
			var item = choose_item();
		}
		if(item)
			attempts += run_item(item);
	}
	// Login failure
	if(bbs.online && !js.terminated)
		console.putmsg(options.too_many_attempts);
	if(bbs.online)
		bbs.hangup();
}

main();
