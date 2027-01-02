// Login matrix for Synchronet: a login module (SCFG->System->Loadable
// Modules->Login) with a lightbar menu, in place of login.js's Login: prompt
// (a rewrite of the Baja module of the same name)

// Everything the caller sees is set by ctrl/modopts/matrix.ini, where each
// option is described (or if there's no such file, the [matrix] section of
// ctrl/modopts.ini). The options of login.js's [login] section in modopts.ini
// (e.g. email_passwords) apply here too, unless they're also set for matrix.

// The menu is a display file, text/menu/matrix.* (the "menu" option), with
// @BAR:<key>@ items (see text/menu/matrixexample.msg), or if there isn't one,
// is drawn from the options.

// @format.tab-size 4

"use strict";

load("sbbsdefs.js");
require("key_defs.js", "KEY_UP");
require("userdefs.js", "USER_RIP");
require("attr_option.js", "attr_option");
require("cga_defs.js", "from_attr_code");
if(typeof handle_failed_login != "function")
	load("login_lib.js");

var MenuBar = load({}, "menubar.js").MenuBar;
var ansiterm = load({}, "ansiterm_lib.js");
var rip_lib = console.term_supports(USER_RIP) ? load({}, "rip_lib.js") : null;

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
		background: "",
		background_font_height: 16,
		row: 0,
		margin: "",
		align: "center",
		cols80: false,
		box: "DOUBLE",
		padding: "",
		form_padding: "",
		form_width: "",
		border_attr: "HY4",
		title_attr: "HY4",
		item_attr: "HW4",
		item_align: "left",
		key_attr: "HC4",
		bar_attr: "B7",
		hint_attr: "HB",
		hints: true,
		hint_row: 0,
		hide_cursor: true,
		buttons: false,
		button_style: "sunken",
		button_attr: "K7",
		button_key_attr: "R",
		panel_attr: "K7",
		panel_error_attr: "HW1",
		palette: "",
		fade_in: 0,
		fade_out: 0,
		music: "",
		music_volume: 100,
		music_fade: 1000,
		idle_sound: "",
		login_prompt: "\x01n\x01h\x01cLogin: \x01w",
		password_prompt: "\x01n\x01c\x01hPassword: \x01w",
		command_prompt: "\x01n\x01h\x01cYour choice: \x01w",
		form: true,
		form_menu: "matrixlogin",
		form_login: "Login:",
		form_password: "Password:",
		form_fast: "Fast logon",
		form_fast_hint: "Check or use '!alias' to logon fast",
		form_hint: "Leave blank to return to the menu",
		form_ok: "Log on",
		form_cancel: "Cancel",
		form_field_attr: "HW0",
		form_error_attr: "HR",
		form_error_row: 0,
		// (with delays, to be read before the terminal closes)
		goodbye: "\x01/\x01n\x01h\x01cThanks for calling \x01w@BBS@\x01c!\x01n\r\n\x01.",
		inactive: "\x01/\x01n\x01h\x01cYou've been inactive too long, disconnecting@ELLIPSIS@\x01n\r\n\x01.",
		too_many_attempts: "\x01/\x01n\x01h\x01rToo many login attempts, disconnecting@ELLIPSIS@\x01n\r\n\x01.\x01.",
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
	// (see logon.js)
	if((load("modopts.js", "logon") || {}).fast_logon !== true)
		result.form_fast = "";
	// Callers' scripts that wait for a prompt then send a name: any key that's
	// typed starts the name
	if(result.hotkeys === undefined)
		result.hotkeys = !result.legacy_prompts;
	// The same style each time a box is drawn, where @BOX:RANDOM@ chooses again
	if(result.box == "RANDOM" && console.box_styles)
		result.box = console.box_styles[random(console.box_styles.length)];
	return result;
}

var options = load_options();
var bar;
var items = [];	// those on the menu, see available_items()
var typed_name = "";	// the key that began a name typed at the menu
var retry = null;	// the name and error message to show in the login form again
var fast_logon = false;	// the login form's checkbox is checked
var erased = false;	// part of the background, by editing a field of the form
var unused_margins = [];	// those already logged
var menu_box = null;	// the size and row of the menu on the screen, see form_covers_menu()
var message_shown = false;	// an error message, where the form's hint would be
var over_menu = null;	// the form is to be drawn over the menu: see form_covers_menu()
var placing_form = false;	// not the menu: see placement()
var org_palette = null;	// the caller's own colors: see set_palette()
var palette_set = false;	// the colors are the "palette" option's now
var custom_colors = {};	// those that the "palette" option changes
var org_rows = 0;	// the screen's, while it has the "text_rows" option's: see set_text_rows()
var buttons_active = false;	// there are RIPscrip buttons that can be clicked: see send_buttons()
var fading_in = 0;	// the menu is being drawn in the dark: milliseconds to fade it in
var image_shown = null;	// the background whose colors SyncTERM has now, see image_colors()
var image_dark = false;	// and they're all black
var font_size = null;	// the terminal's, see get_font_size()
var backgrounds = {};	// those found, see show_background()
var buffers_used = 0;	// of SyncTERM's, see background_saved()
var other_text = false;	// on the screen: not just the menu or login form, see clear_for()

function clear_screen()
{
	remove_buttons();
	// (nothing that would be cleared is unread: don't pause first)
	if(options.clear !== false)
		console.clear(LIGHTGRAY, false);
	else
		console.clear_hotspots();	// (forgets the last menu's items too)
	console.line_counter = 0;
}

// The terminal's current colors for these palette entries: an object of
// "rgb:..." strings, or null if it doesn't report them all
function read_palette(entries, timeout)
{
	var result = {};
	var found = 0;
	var input = "";

	console.write("\x1b]4;" + entries.join(";?;") + ";?\x1b\\");
	while(found < entries.length) {
		var ch = console.inkey(K_CTRLKEYS, timeout || 3000);
		if(!ch)
			break;
		input = (input + ch).replace(/\x1b\]4;(\d+);(rgb:[0-9a-f]+\/[0-9a-f]+\/[0-9a-f]+)(\x1b\\|\x07)/i
			, function(report, entry, rgb) {
				result[entry] = rgb;
				found++;
				return "";
			});
	}
	if(input)	// typed ahead
		console.ungetkeys(input);
	return found < entries.length ? null : result;
}

// RIPscrip buttons, in place of the lightbar menu and the login form's box (the
// "buttons" option). Clicking one sends the key that it's for.
function buttons_usable()
{
	return options.buttons === true && !!rip_lib && !!console.can_move
		&& console.screen_columns == 80 && options.clear !== false;
}

// The height of a text row in pixels (see rip_window()): a column is 8
function cell_height()
{
	return console.screen_rows > 25 ? 8 : 14;
}

// A color option's value as a number
function attr_number(value)
{
	return String(value).toUpperCase().split("").reduce(function(attr, code) {
		return attr | (from_attr_code[code] || 0);
	}, 0) & 0xff;
}

function rip_text(str)
{
	return strip_ctrl_a(bbs.expand_atcodes(str)).replace(/<>/g, "< >").replace(/[\\|!]/g, "\\$&");
}

// A raised (or sunken) surface's light and dark edges
function edge_colors(surface)
{
	return { bright: surface | 8, dark: surface == 7 ? 8 : 0 };
}

// The "button_style" option's flags and the width of its bevel
var button_styles = {
	sunken: { flags: ["SUNKEN"], bevel: 0 },
	raised: { flags: ["BEVEL", "RECESSED"], bevel: 2 },
	thick: { flags: ["BEVEL"], bevel: 4 },
	chisel: { flags: ["BEVEL", "RECESSED", "CHISEL_EFFECT"], bevel: 1 },
	stock: { flags: ["BEVEL", "RECESSED", "SUNKEN"], bevel: 1 },	// as the stock menus' (e.g. main.rip)
	flat: { flags: [], bevel: 0 }
};

function button_style()
{
	var name = String(options.button_style).toLowerCase();

	if(!button_styles.hasOwnProperty(name)) {
		log(LOG_WARNING, "matrix: invalid button_style: " + options.button_style);
		name = options.button_style = "sunken";
	}
	return button_styles[name];
}

// The commands for buttons of a size, each with a label, the key that it's for
// (to underline, if there is one) and what it sends
function button_commands(list, width, height)
{
	var style = button_style();
	var attr = attr_number(options.button_attr);
	var surface = (attr >> 4) & 7;
	var flags = style.flags.reduce(function(flags, name) {
		return flags | rip_lib["RIP_BTN_STYLE_" + name];
	}, rip_lib.RIP_BTN_STYLE_INVERTABLE | rip_lib.RIP_BTN_STYLE_PLAIN | rip_lib.RIP_BTN_STYLE_UNDERLINE_HOTKEY
		| (options.mouse === false ? 0 : rip_lib.RIP_BTN_STYLE_MOUSE));

	// (a black label's shadow would only blur it)
	if(style.bevel && (attr & 15))
		flags |= rip_lib.RIP_BTN_STYLE_DROPSHADOW_LBL;

	return [rip_lib.RIPFontStyleNumeric(rip_lib.RIP_FONT_DEFAULT, 0, 1, 0)
		+ rip_lib.RIPButtonStyleNumeric(width, height, /* centered: */2, flags, style.bevel, attr & 15
			, /* shadow: */0, /* bright edge: */15, /* dark edge: */8, surface, 0, 0, attr_number(options.button_key_attr) & 15, surface, 0)
	].concat(list.map(function(button) {
		return rip_lib.RIPButtonNumeric(button.x, button.y, button.x + width - 1, button.y + height - 1
			, button.key ? ascii(button.key) : 0, 0, 0, ["", rip_text(button.text)], button.send);
	}));
}

// Each command is a line of its own, which must start in the first column
function send_rip(commands)
{
	commands.forEach(function(command) {
		console.gotoxy(1, 1);
		console.write("!" + command + "\r\n");
	});
	console.gotoxy(1, 1);
	console.line_counter = 0;
}

// (the terminal would use the Tab key to choose a button, and not send it)
function send_buttons(commands)
{
	send_rip([rip_lib.RIPKillMouseFields() + rip_lib.RIPViewportNumeric(0, 0, 639, 349)
		, rip_lib.RIPQueryNumeric(0, 0, "$TABOFF$")].concat(commands));
	buttons_active = true;
}

// They're still displayed, but can't be clicked
function remove_buttons()
{
	if(!buttons_active)
		return;
	buttons_active = false;
	var x = console.current_column + 1;
	var y = console.current_row + 1;
	send_rip([rip_lib.RIPKillMouseFields(), rip_lib.RIPQueryNumeric(0, 0, "$TABON$")]);
	console.gotoxy(x, y);
}

// The pixel row that buttons at the screen row 'top' must end above: where the
// hint is, or the last row, that the cursor is left on
function buttons_bottom(top)
{
	var row = hint_row();

	return ((row > top ? row : console.screen_rows) - 1) * cell_height();
}

// The size (in pixels) and number of the menu's buttons, in as few columns as
// fit between the screen row 'top' and the hint, or null if they don't
function button_grid(top)
{
	var cell = cell_height();
	var room = buttons_bottom(top) - (top - 1) * cell;
	var longest = items.reduce(function(width, item) { return Math.max(width, text_width(item.text)); }, 0);
	var width = longest * 8 + 24;
	var sizes = [{ height: 24, gap: 12 }, { height: 20, gap: 6 }];

	for(var i = 0; i < sizes.length; i++) {
		var size = sizes[i];
		var lines = Math.floor((room - 8 + size.gap) / (size.height + size.gap));
		var columns = lines > 0 ? Math.ceil(items.length / lines) : 0;
		if(!columns || columns * (width + 16) - 16 > area().width * 8)
			continue;
		lines = Math.ceil(items.length / columns);
		return { width: width, height: size.height, gap: size.gap, columns: columns
			, total_width: Math.ceil((columns * (width + 16) - 16) / 8)
			, rows: Math.ceil((8 + lines * (size.height + size.gap) - size.gap) / cell) };
	}
	return null;
}

// Display the menu as buttons, from the cursor's row
function show_menu_buttons(grid)
{
	var left = indent(grid.total_width) * 8;
	var top = console.current_row * cell_height() + 8;

	menu_box = { row: console.current_row + 1, width: grid.total_width, height: grid.rows, buttons: true
		, grid: grid, left: left, top: top, current: items.indexOf(find_item(items, options.default_item)) };
	send_buttons(button_commands(items.map(function(item, i) {
		// (these have a meaning of their own in what a button sends, and not every
		// terminal can escape them: such a key can be typed, but not clicked)
		var key = /[\^`$(\[\\|!<]/.test(item.key) ? "" : item.key;
		return { x: left + (i % grid.columns) * (grid.width + 16)
			, y: top + Math.floor(i / grid.columns) * (grid.height + grid.gap)
			, text: item.text, key: key, send: key };
	}), grid.width, grid.height));
	select_button(menu_box.current);
}

// Mark the button that Enter chooses, and display its hint
function select_button(index)
{
	var grid = menu_box.grid;
	var commands = [];
	var inset = button_style().flags.indexOf("CHISEL_EFFECT") < 0 ? 4 : 5;	// (inside of the groove)

	function outline(index, color) {
		var x = menu_box.left + (index % grid.columns) * (grid.width + 16) + inset;
		var y = menu_box.top + Math.floor(index / grid.columns) * (grid.height + grid.gap) + 4;
		commands.push(rip_lib.RIPLineStyleNumeric(0, 0, 1) + rip_lib.RIPColorNumeric(color)
			+ rip_lib.RIPRectangleNumeric(x, y, x + grid.width - 1 - 2 * inset, y + grid.height - 9));
	}
	if(options.lightbar !== false) {
		if(menu_box.current >= 0 && index != menu_box.current)
			outline(menu_box.current, (attr_number(options.button_attr) >> 4) & 7);
		if(index >= 0)
			outline(index, attr_number(options.button_key_attr) & 15);
		send_rip(commands);
	}
	menu_box.current = index;
	if(options.hints) {
		var width = hint_width();
		var hint = index >= 0 && items[index].hint ? cut_text(items[index].hint, width) : "";
		var spaces = width - text_width(hint);
		console.gotoxy(indent(width) + 1, hint_row() || menu_box.row + menu_box.height);
		console.print(attr_option(options.hint_attr) + format("%*s", Math.floor(spaces / 2), "") + hint
			+ format("%*s", Math.ceil(spaces / 2), "") + "\x01n");
	}
	console.gotoxy(1, Math.min(menu_box.row + menu_box.height + 1, console.screen_rows));
}

// Returns what a key does at the menu's buttons: "" if it moved to another
function button_key(key)
{
	var index = menu_box.current;
	var columns = menu_box.grid.columns;

	if(key == "\r")
		return index >= 0 ? items[index].key : key;
	if(options.lightbar === false)
		return key;
	switch(key) {
		case "\t":
			index = (index + 1) % items.length;
			break;
		case KEY_RIGHT:
			index++;
			break;
		case KEY_LEFT:
			index--;
			break;
		case KEY_DOWN:
			index += index < 0 ? 1 : columns;
			break;
		case KEY_UP:
			index -= columns;
			break;
		case KEY_HOME:
			index = 0;
			break;
		case KEY_END:
			index = items.length - 1;
			break;
		default:
			return key;
	}
	if(index >= 0 && index < items.length && index != menu_box.current)
		select_button(index);
	return "";
}

// The login form's "Log on" and "Cancel" buttons
function form_button_width()
{
	return Math.max(80, Math.max(text_width(options.form_ok), text_width(options.form_cancel)) * 8 + 24);
}

// The panel's height in pixels, and its rows of text above the buttons: a title
// (or error message), login ID, blank (if there's room) and password.
// 'row': the screen row that it's at, if known
function panel_size(row)
{
	var cell = cell_height();
	var rows = row > 0 && (row + 3) * cell + 36 > buttons_bottom(row) ? 3 : 4;

	return { rows: rows, height: rows * cell + 36 };
}

// Display the login form as a RIPscrip panel with buttons, from the cursor's
// row, around fields of text. Returns false if it doesn't fit on the screen
function show_panel(form)
{
	var cell = cell_height();
	var row = console.current_row + 1;
	var left = indent(form_width());
	var x = left * 8;
	var y = (row - 1) * cell;
	var right = x + form_width() * 8 - 1;
	var size = panel_size(row);
	var bottom = y + size.height - 1;
	var attr = attr_number(options.panel_attr);
	var surface = (attr >> 4) & 7;
	var edge = edge_colors(surface);
	var field_attr = attr_number(options.form_field_attr);
	var button_width = form_button_width();
	var commands;

	if(bottom >= buttons_bottom(row))
		return false;
	form.buttons = true;
	form.login = { x: left + form_label_width() + 4, y: row + 1, width: form_field_width(), attr: field_attr };
	form.password = { x: form.login.x, y: row + size.rows - 1, width: form.login.width, attr: field_attr };
	form.message = error_row_field() || { x: left + 3, y: row, width: form_width() - 4, attr: attr
		, error_attr: attr_number(options.panel_error_attr) };
	form.below = row + Math.ceil(size.height / cell);

	function edges(x1, y1, x2, y2, top_color, bottom_color) {
		return rip_lib.RIPColorNumeric(top_color) + rip_lib.RIPLineNumeric(x1, y1, x2, y1) + rip_lib.RIPLineNumeric(x1, y1, x1, y2)
			+ rip_lib.RIPColorNumeric(bottom_color) + rip_lib.RIPLineNumeric(x2, y1, x2, y2) + rip_lib.RIPLineNumeric(x1, y2, x2, y2);
	}
	// (its top edge is above the title's row, whose text would cover it)
	var top = Math.max(0, y - 3);
	commands = [rip_lib.RIPLineStyleNumeric(0, 0, 1) + rip_lib.RIPFillStyleNumeric(1, surface) + rip_lib.RIPBarNumeric(x, top, right, bottom)
		, edges(x, top, right, bottom, edge.bright, edge.dark)];
	[form.login, form.password].forEach(function(field) {
		var x1 = (field.x - 1) * 8 - 1;
		var y1 = (field.y - 1) * cell - 1;
		commands.push(edges(x1, y1, x1 + field.width * 8 + 1, y1 + cell + 1, edge.dark, edge.bright));
	});
	var field_left = (form.login.x - 1) * 8;
	var button_top = y + size.rows * cell + 8;
	commands = commands.concat(button_commands([
		{ x: field_left, y: button_top, text: options.form_ok, send: "^M" },
		{ x: field_left + form.login.width * 8 - button_width, y: button_top, text: options.form_cancel, send: "^[" }
	], button_width, 20));
	if(form_has_checkbox()) {
		var width = text_width(options.form_fast) + 4;
		form.fast = { x: form.login.x + Math.floor((form.login.width - width) / 2), y: row + size.rows + Math.floor(18 / cell)
			, width: width, attr: attr & 0x7f };
		// Ctrl-R makes getstr() return, with what's been typed so far
		if(options.mouse !== false)
			commands.push(rip_lib.RIPMouseNumeric(0, (form.fast.x - 1) * 8, (form.fast.y - 1) * cell
				, (form.fast.x - 1 + width) * 8 - 1, form.fast.y * cell - 1, /* invert: */true, /* clear: */false, 0, "^R"));
	}
	send_buttons(commands);

	function show_text(col, at, str) {
		console.gotoxy(col, at);
		console.attributes = attr;
		console.print(str);
	}
	var title = options.title ? cut_text(options.title, form.message.width) : "";
	show_text(form.message.x + Math.floor((form.message.width - text_width(title)) / 2), row, title);
	show_text(left + 3, form.login.y, options.form_login);
	show_text(left + 3, form.password.y, options.form_password);
	if(form.fast) {
		show_text(form.fast.x, form.fast.y, "[ ] " + options.form_fast);
		show_checkbox(form.fast);
	}
	blank_fields(form);
	return true;
}

function blank_fields(form)
{
	[form.login, form.password].forEach(function(field) {
		goto_field(field);
		console.print(format("%*s", field.width, ""));
	});
	console.attributes = LIGHTGRAY;
	console.gotoxy(1, form.below);
}

// The size of the terminal's font (its character cells) in pixels: 0 if it
// doesn't report it
function get_font_size()
{
	if(font_size)
		return font_size;
	font_size = { width: 0, height: 0 };
	var input = "";
	// Every terminal answers the 2nd question: no need to wait for one that
	// doesn't answer the 1st. (SyncTERM has its own, CSI t sets colors there)
	console.write((console.cterm_version > 0 ? "\x1b[=3n" : "\x1b[16t") + "\x1b[5n");
	while(!/\x1b\[0n/.test(input)) {
		var ch = console.inkey(K_CTRLKEYS, 3000);
		if(!ch)
			break;
		input += ch;
	}
	input = input.replace(/\x1b\[(?:=3|6);(\d+);(\d+)[nt]/, function(report, height, width) {
		font_size = { width: Number(width), height: Number(height) };
		return "";
	}).replace("\x1b[0n", "");
	if(input)	// typed ahead
		console.ungetkeys(input);
	return font_size;
}

function write_palette(colors)
{
	var str = "";

	for(var i in colors)
		str += ";" + i + ";" + colors[i];
	if(str)
		console.write("\x1b]4" + str + "\x1b\\");
}

// The same colors, at a brightness of 0.0 (black) to 1.0
function dim(colors, level)
{
	var result = {};

	for(var i in colors)
		result[i] = "rgb:" + colors[i].substr(4).split("/").map(function(str) {
			return format("%02x", Math.round(parseInt(str.substr(0, 2), 16) * level));
		}).join("/");
	return result;
}

// SyncTERM keeps the colors of a Sixel image in its palette, after its own, so
// changing them changes an image that's already on the screen
function image_colors(background)
{
	if(!background.colors) {
		var first = console.cterm_version >= 2000 ? 290 : console.cterm_version >= 1319 ? 282 : 274;
		var regex = /#(\d+);2;(\d+);(\d+);(\d+)/g;
		var match;

		background.colors = {};
		while((match = regex.exec(background.sixel)))
			background.colors[first + Number(match[1])] = "rgb:" + match.slice(2).map(function(percent) {
				return format("%02x", Math.floor(Math.min(percent, 100) * 65535 / 100 / 256));
			}).join("/");
	}
	return background.colors;
}

// The "fade_in" or "fade_out" option: 0 if the screen can't be faded
function fade_time(name)
{
	if(!(options[name] > 0) || options.clear === false || !console.palette || !console.can_move)
		return 0;
	// (other terminals' images can't be faded)
	if(get_background(options.background).sixel && !(console.cterm_version >= 1316))
		return 0;
	return Math.min(options[name], 5000);
}

function fade(from, to, ms)
{
	var steps = Math.max(1, Math.round(ms / 50));
	var colors = {};
	var i;

	for(i in org_palette)
		colors[i] = custom_colors[i] || org_palette[i];
	if(image_shown) {
		var image = image_colors(backgrounds[image_shown]);
		for(i in image)
			colors[i] = image[i];
	}
	for(i = 1; i <= steps && bbs.online && !js.terminated; i++) {
		write_palette(dim(colors, from + (to - from) * i / steps));
		if(i < steps)
			mswait(ms / steps);
	}
	image_dark = !to;
}

// Fade in the menu, once the terminal has drawn it all: it answers a question
// (a large image can take a while)
function finish_fade_in()
{
	if(fading_in) {
		read_palette([0], 30000);
		fade(0, 1, fading_in);
	}
	fading_in = 0;
}

// The screen is to be cleared and the colors restored, after this
function fade_out()
{
	var ms = palette_set ? fade_time("fade_out") : 0;

	if(ms)
		fade(1, 0, ms);
}

// Change colors as the "palette" option says, while the menu or login form is
// displayed: only if they can be put back as they were. 'dark': all black, to
// fade in.
function set_palette(dark)
{
	var fades = fade_time("fade_in") || fade_time("fade_out");
	if(palette_set || !(options.palette || fades) || !console.palette)
		return;
	var colors = {};
	String(options.palette || "").split(",").forEach(function(str) {
		if(!str)
			return;
		var match = str.match(/^\s*(\d+)\s*:\s*#?([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})\s*$/i);
		if(match && Number(match[1]) < 16)
			colors[Number(match[1])] = "rgb:" + match.slice(2).join("/");
		else
			log(LOG_WARNING, "matrix: invalid palette color: " + str);
	});
	var entries = fades ? [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15] : Object.keys(colors);
	if(entries.length && !org_palette)
		org_palette = read_palette(entries);
	if(!entries.length || !org_palette) {
		options.palette = "";
		options.fade_in = options.fade_out = 0;
		return;
	}
	custom_colors = colors;
	write_palette(dark ? dim(org_palette, 0) : colors);
	palette_set = true;
}

function restore_palette()
{
	if(palette_set)
		write_palette(org_palette);
	palette_set = false;
}

// Change the font of a RIPscrip terminal to have the number of rows that the
// "text_rows" option says, while the menu or login form is displayed
function set_text_rows()
{
	var rows = parseInt(options.text_rows, 10) || 0;

	if(org_rows || !rows || !console.can_move || !console.term_supports(USER_RIP) || console.screen_columns != 80)
		return;
	if(rows != 25 && rows != 43) {
		log(LOG_WARNING, "matrix: invalid text_rows: " + options.text_rows);
		options.text_rows = 0;
		return;
	}
	// SyncTERM's status line takes one, of either font
	if(console.screen_rows == 24 || console.screen_rows == 42)
		rows--;
	if(rows == console.screen_rows)
		return;
	org_rows = console.screen_rows;
	write_text_rows(rows);
}

// 'keep': don't clear the screen, whose text is of the other font
function restore_text_rows(keep)
{
	remove_buttons();
	if(!org_rows)
		return;
	if(!keep)
		console.clear(LIGHTGRAY, false);
	write_text_rows(org_rows);
	org_rows = 0;
	if(keep)
		console.gotoxy(1, console.screen_rows);
}

function write_text_rows(rows)
{
	console.gotoxy(1, 1);
	console.screen_rows = rows;
	console.write("!" + rip_window() + "\r\n\x1b[H");
}

// The caller's time to press a key is the shorter of the 2 inactivity limits:
// the other one (no data received) has no message that can be read, so it's
// put off until after that
var org_limits = null;

function limit_inactivity()
{
	if(org_limits)
		return;
	org_limits = { key: console.max_getkey_inactivity, socket: console.max_socket_inactivity };
	if(org_limits.socket > 0) {
		if(!(org_limits.key > 0 && org_limits.key <= org_limits.socket))
			console.max_getkey_inactivity = org_limits.socket;
		console.max_socket_inactivity = console.max_getkey_inactivity * 2;
	}
	bbs.replace_text("InactivityAlert", "@JS:matrix_idle_alert@");
	bbs.replace_text("CallBackWhenYoureThere", "@JS:matrix_idle_notice@");
}

function restore_inactivity()
{
	if(!org_limits)
		return;
	console.max_getkey_inactivity = org_limits.key;
	console.max_socket_inactivity = org_limits.socket;
	org_limits = null;
	bbs.revert_text("InactivityAlert");
	bbs.revert_text("CallBackWhenYoureThere");
}

var cursor_hidden = false;

// (a plain list of commands has a prompt, for which the cursor is needed)
function hide_cursor()
{
	if(cursor_hidden || !options.hide_cursor || !bar.usable() || (menu_box && menu_box.buttons)
		|| !console.term_supports(USER_ANSI))
		return;
	ansiterm.send("ext_mode", "clear", "cursor");
	cursor_hidden = true;
}

function show_cursor()
{
	if(cursor_hidden)
		ansiterm.send("ext_mode", "set", "cursor");
	cursor_hidden = false;
}

// Called (by the @JS@ codes above) while waiting for a key
Object.defineProperty(js.global, "matrix_idle_alert", { configurable: true, get: function() {
	return options.idle_sound && console.play_sound && console.play_sound(options.idle_sound) ? "" : "\x07\x07\x07";
} });

Object.defineProperty(js.global, "matrix_idle_notice", { configurable: true, get: function() {
	show_cursor();
	fade_out();
	stop_music();
	clear_screen();
	restore_text_rows();
	restore_palette();
	console.putmsg(options.inactive);
	return "";
} });

var music_playing = false;

function start_music()
{
	if(!options.music || music_playing || !console.play_music)
		return;
	try {
		console.cache_sound(options.music);	// (may be larger than play_music() will send)
		music_playing = console.play_music(options.music, options.music_volume);
	} catch(e) {	// (e.g. an invalid volume)
		log(LOG_WARNING, "matrix: music: " + e);
		options.music = "";
	}
}

function stop_music()
{
	if(music_playing)
		console.stop_music(Number(options.music_fade) || 0);
	music_playing = false;
}

// (also called by login_lib.js, after a failed login)
var register_user = register_newuser;
register_newuser = function()
{
	other_text = true;
	restore_text_rows();
	restore_palette();
	restore_inactivity();
	stop_music();
	var result = register_user();
	if(!result && bbs.online)
		limit_inactivity();
	return result;
};

function disconnect()
{
	// (a terminal can keep its font and colors after the call)
	restore_text_rows(/* keep: */true);
	restore_palette();
	stop_music();
	bbs.hangup();
}

// SyncTERM can keep 2 copies of the screen: is there one of this background
// (and what's around it)? If so, it needn't be sent again
function background_saved(name)
{
	var saved = backgrounds[name] && backgrounds[name].saved;

	return !!saved && saved.columns == console.screen_columns && saved.rows == console.screen_rows;
}

// Clear the screen, if what's on it won't be replaced by this background
function clear_for(name)
{
	if(background_saved(name)) {
		// (text that an image covers can still be selected with the mouse)
		if(other_text)
			console.clear(LIGHTGRAY, false);
		console.clear_hotspots();
	} else
		clear_screen();
	other_text = false;
}

// The file (or undefined) in text/menu with this name and extension: the one
// for this screen width, if there is one, as the BBS chooses a menu file
function picture_file(name, ext)
{
	var dirs = [system.text_dir + "menu/"];

	if(system.mods_dir)
		dirs.unshift(system.mods_dir + "text/menu/");
	for(var d = 0; d < dirs.length; d++) {
		var path = dirs[d] + name;
		var found = file_getcase(path + "." + console.screen_columns + "col." + ext);
		if(found)
			return found;
		var widest = 0;
		directory(path + ".c*." + ext).forEach(function(file) {
			var match = file_getname(file).substr(name.length).match(/^\.c(\d+)\.[^.]+$/i);
			if(match && Number(match[1]) <= console.screen_columns && Number(match[1]) > widest) {
				widest = Number(match[1]);
				found = file;
			}
		});
		found = found || file_getcase(path + "." + ext);
		if(found)
			return found;
	}
	return undefined;
}

// One of the names that match a wildcard (e.g. "matrixbg*"), at random
function random_picture(pattern)
{
	var names = {};
	var exts = new RegExp("\\.(" + (console.term_supports(USER_RIP) ? "rip|" : "") + (console.sixel ? "sixel|" : "")
		+ "bin|ans|msg|asc)$", "i");

	[system.mods_dir ? system.mods_dir + "text/menu/" : "", system.text_dir + "menu/"].forEach(function(dir) {
		if(dir)
			directory(dir + pattern + ".*").forEach(function(file) {
				if(exts.test(file))
					names[file_getname(file).replace(/\..*$/, "")] = true;
			});
	});
	names = Object.keys(names);
	return names.length ? names[random(names.length)] : pattern;
}

// Returns the image's data, or undefined if it isn't a Sixel file
function load_sixel(path)
{
	var file = new File(path);

	if(!file.open("rb"))
		return undefined;
	var data = file.read();
	file.close();
	// (what's before or after the image might move the cursor)
	var start = data.search(/\x1bP[0-9;]*q/);
	var end = data.indexOf("\x1b\\", start);
	return start < 0 || end < 0 ? undefined : data.substring(start, end + 2);
}

// Returns the commands of a RIPscrip file, but those that set its text window:
// the menu needs the whole screen
function load_rip(path)
{
	var file = new File(path);

	if(!file.open("rb"))
		return undefined;
	var data = file.read();
	file.close();
	data = data.replace(/\x1a[\s\S]*$/, "").replace(/\|w[0-9A-Z]{10}/gi, "");
	return data.indexOf("!|") < 0 ? undefined : data;
}

// The RIPscrip command for a text window of the whole screen: 43 rows of an 8x8
// font, or 25 of an 8x14 font
function rip_window()
{
	return rip_lib.RIPWindowNumeric(0, 0, console.screen_columns - 1, console.screen_rows - 1
		, /* wrap: */true, /* font: */console.screen_rows > 25 ? 0 : 2);
}

// The image's size in pixels, from its raster attributes: 0 if it has none
function sixel_size(image)
{
	var match = image.match(/^\x1bP[0-9;]*q\s*"(\d+);(\d+);(\d+);(\d+)/);

	return match ? { width: match[2] * match[3], height: match[1] * match[4] } : { width: 0, height: 0 };
}

// Is this image no larger than the screen, or cut off by less than a character?
function sixel_fits(image)
{
	var font = get_font_size();
	var size = sixel_size(image);

	return !font.width || !font.height
		|| (size.width < (console.screen_columns + 1) * font.width && size.height < (console.screen_rows + 1) * font.height);
}

// A .bin file's size is in its SAUCE record: 80 columns if it doesn't have one
function load_bin(path)
{
	var Graphic = load({}, "graphic.js");
	var sauce = load({}, "sauce_lib.js").read(path);
	var cols = sauce && sauce.cols ? sauce.cols : 80;
	var size = sauce && sauce.filesize ? sauce.filesize : file_size(path);
	var graphic = new Graphic(cols, Math.floor(size / (cols * 2)));

	return graphic.height > 0 && graphic.load(path) ? graphic : undefined;
}

// The picture as the best type of file that there is and the terminal supports
function find_background(name)
{
	var path;
	var result;
	var too_large;

	if(/[*?]/.test(name))
		name = random_picture(name);
	if(console.term_supports(USER_RIP) && (path = picture_file(name, "rip"))) {
		if((result = load_rip(path)))
			return { rip: result };
		log(LOG_WARNING, "matrix: not a RIPscrip file: " + path);
	}
	if(console.sixel && (path = picture_file(name, "sixel"))) {
		if((result = load_sixel(path))) {
			if(sixel_fits(result))
				return { sixel: result };
			too_large = { sixel: result };
		} else
			log(LOG_WARNING, "matrix: not a Sixel image: " + path);
	}
	if((path = picture_file(name, "bin"))) {
		if((result = load_bin(path)))
			return { graphic: result };
		log(LOG_WARNING, "matrix: failed to load " + path);
	}
	if(bbs.menu_exists(name))
		return { menu: name };
	if(too_large)
		return too_large;
	log(LOG_WARNING, "matrix: background not found: " + name);
	return {};
}

function get_background(name)
{
	if(name && !backgrounds[name])
		backgrounds[name] = find_background(name);
	return backgrounds[name] || {};
}

// Display the picture that the menu or the form is drawn over, leaving the
// cursor at the top of the screen. 'rows': only those need to be redrawn.
function show_background(name, rows)
{
	if(!name || !console.can_move)
		return;
	var background = get_background(name);
	var saved = background_saved(name);
	if(options.clear === false && !rows && !saved)
		console.clear(LIGHTGRAY, false);
	var org_status = bbs.sys_status;
	bbs.sys_status |= SS_PAUSEOFF;	// (a full screen isn't to be read before the menu)
	console.gotoxy(1, 1);
	if(saved) {
		// (the copy doesn't have its own colors)
		if(image_shown != name || image_dark != !!fading_in)
			write_palette(dim(image_colors(background), fading_in ? 0 : 1));
		console.write("\x1b_SyncTERM:P;Paste;B=" + background.saved.buffer + "\x1b\\");
	} else if(background.rip)
		// (erase what's there, as it may be displayed again)
		console.write("!" + rip_window() + rip_lib.RIPViewportNumeric(0, 0, 639, 349) + rip_lib.RIPEraseGraphicsWindow()
			+ "\r\n" + background.rip + "\r\n\x1b[H");
	else if(background.sixel) {
		var image = background.sixel;
		if(fading_in)
			image = image.replace(/#(\d+);2;\d+;\d+;\d+/g, "#$1;2;0;0;0");
		// SyncTERM can cut an image off at the bottom of the screen, instead of
		// scrolling (DECSDM: saved, set and restored)
		// The BBS doesn't know that an image moves the cursor
		console.write((console.cterm_version > 0
			? "\x1b[?80s\x1b[?80h" + image + "\x1b[?80u" : image) + "\x1b[H");
		if(console.cterm_version >= 1316 && !rows && (background.saved || buffers_used < 2)) {
			background.saved = {
				buffer: background.saved ? background.saved.buffer : buffers_used++,
				columns: console.screen_columns,
				rows: console.screen_rows
			};
			console.write("\x1b_SyncTERM:P;Copy;B=" + background.saved.buffer + "\x1b\\");
		}
	}
	if(background.sixel && console.cterm_version >= 1316) {
		image_shown = name;
		image_dark = !!fading_in;
	}
	if(background.graphic) {
		var graphic = background.graphic;
		var width = Math.min(graphic.width, console.screen_columns);
		var left = Math.max(0, Math.floor((screen_width() - width) / 2)) + 1;
		var height = Math.min(graphic.height, console.screen_rows);
		if(!rows)
			graphic.draw(left, 1, width, height);
		else
			rows.forEach(function(row) {
				if(row <= height)
					graphic.draw(left, row, width, 1, 0, row - 1);
			});
	} else if(background.menu)
		bbs.menu(background.menu, P_NOERROR | P_NOSCROLL | print_mode(), options);
	if(!(org_status & SS_PAUSEOFF))
		bbs.sys_status &= ~SS_PAUSEOFF;
	console.attributes = LIGHTGRAY;
	console.gotoxy(1, 1);
	console.line_counter = 0;
}

// The columns that everything is placed in: the first 80 of a wider screen with
// the "cols80" option, where a Sixel image is
function screen_width()
{
	return options.cols80 === true ? Math.min(80, console.screen_columns) : console.screen_columns;
}

// The same, for the BBS to place boxes and centered lines
function print_mode()
{
	return options.cols80 === true ? P_80COLS : P_NONE;
}

function form_background()
{
	return options.form_background === undefined ? options.background : options.form_background;
}

// The "row", "margin" or "align" option, or the form's own (e.g. "form_align")
function placement(name)
{
	return String(placing_form && options["form_" + name] !== undefined ? options["form_" + name] : options[name]);
}

// The screen row that's at the same place on the background, if that's an image,
// as 'row' is with a font of the height that the options were chosen for.
// 'above': no part of it is to be lower than that (e.g. on a frame at the bottom)
function image_row(row, above)
{
	var height = parseInt(options.background_font_height, 10) || 0;

	if(row < 2 || height < 1 || !get_background(placing_form ? form_background() : options.background).sixel)
		return row;
	var ratio = height / (get_font_size().height || height);
	return above ? Math.max(1, Math.floor(row * ratio)) : Math.round((row - 1) * ratio) + 1;
}

// The "row" option as a screen row, if it isn't negative
function box_row()
{
	return image_row(parseInt(placement("row"), 10) || 0);
}

// The top row of a box that's placed from the bottom of the screen (a negative
// "row" option), 'height' rows with those below it
function bottom_row(height)
{
	return Math.max(1, console.screen_rows + 2 + parseInt(placement("row"), 10) - height);
}

// What's above the menu or the form. 'height': the rows that it takes, if known
// (with the one that the cursor is left on), to place it from the bottom.
function show_header(height)
{
	var row = box_row();

	console.putmsg(options.header, print_mode());
	if(row < 0)
		row = height ? bottom_row(height) : 0;
	if(row > 0 && console.can_move)
		console.gotoxy(1, row);
}

// How many of the "cols80" option's columns are to the right of an image, where
// its pixels make fewer columns (Windows Terminal: 64 of a 640 pixel image)
function columns_beside_image()
{
	var image = options.cols80 === true && get_background(placing_form ? form_background() : options.background).sixel;
	var columns = image ? Math.floor(sixel_size(image).width / get_font_size().width) : 0;

	// (0 or not finite when a size is unknown)
	return columns >= 40 && columns < screen_width() ? screen_width() - columns : 0;
}

// Display a menu file, centered on the image if that has fewer columns than the
// "cols80" option does. Returns false if there's no such file
function show_file(name)
{
	var mode = P_NOERROR | print_mode();
	var columns = console.screen_columns;
	var beside = columns_beside_image();
	var shown = false;

	if(beside) {
		console.screen_columns = screen_width() - beside;
		try {
			shown = bbs.menu(name, mode, options);
		} finally {
			console.screen_columns = columns;
		}
	}
	// (the only file may be one for a wider screen, e.g. matrix.c80.msg)
	return shown || bbs.menu(name, mode, options);
}

// The columns to keep clear at the left and right ("margin" option, as the
// @MARGIN@ code has them) and how many are left: all, on a narrow screen
function area()
{
	var margin = placement("margin").split(",");
	var left = parseInt(margin[0], 10) || 0;
	var right = margin.length > 1 ? parseInt(margin[1], 10) || 0 : left;
	var beside = columns_beside_image();

	if(left < 0 || right < 0 || screen_width() - beside - left - right < 40) {
		warn_of_margin(left, right);
		left = right = 0;
	}
	right += beside;
	return { left: left, right: right, width: screen_width() - left - right };
}

// Log (once) that a margin isn't used, if it's not just for this narrow a screen
function warn_of_margin(left, right)
{
	var margin = placement("margin");

	if(left >= 0 && right >= 0 && (console.screen_columns < 80 || left + right + 40 <= screen_width()))
		return;
	if(unused_margins.indexOf(margin) >= 0)
		return;
	unused_margins.push(margin);
	log(LOG_WARNING, "matrix: " + (placing_form ? "form_" : "") + "margin not used: " + margin
		+ (left < 0 || right < 0 ? "" : " (leaves " + Math.max(0, screen_width() - left - right) + " columns, needs 40)"));
}

// The columns at each side of a box: its border, if it has one, and its padding
// (the named option; blank is 'columns', and an unseen border's column)
function side_width(option, columns)
{
	var padding = parseInt(options[option], 10);

	if(!(padding >= 0))
		return columns + 1;
	return Math.min(padding, 10) + (String(options.box).toUpperCase() == "NONE" ? 0 : 1);
}

function menu_side()
{
	return side_width("padding", 1);
}

// (a RIPscrip panel has its own layout)
function form_side()
{
	return buttons_usable() ? 3 : side_width("form_padding", 2);
}

// The @-code that begins a box with this many columns at each side
function box_code(side)
{
	return "@BOX:" + options.box + (side == 2 ? "" : ":" + Math.max(0, side - 1)) + "@";
}

// The @-codes that place a box: the "margin" and "align" options
function layout_codes()
{
	var a = area();
	var align = placement("align").toUpperCase();

	return (a.left || a.right ? "@MARGIN:" + a.left + "," + a.right + "@" : "")
		+ (align == "LEFT" || align == "RIGHT" ? "@BLOCK:" + align + "@" : "");
}

// The columns to the left of text of this width that's aligned as a box is
function indent(width)
{
	var a = area();
	var room = a.width - width;

	switch(placement("align").toLowerCase()) {
		case "left":
			room = 0;
			break;
		case "right":	// (not in the screen's last column)
			room -= a.right ? 0 : 1;
			break;
		default:
			room = Math.floor(room / 2);
			break;
	}
	return a.left + Math.max(0, room);
}

// The screen row of the hints when that's not below the box, else 0 ("hint_row"
// option: negative is counted from the bottom, -1 is the last row)
function hint_row()
{
	var row = parseInt(options.hint_row, 10) || 0;

	if(!row || !console.can_move)
		return 0;
	if(row < 0)
		row += console.screen_rows + 1;
	else
		row = image_row(row, /* above: */true);
	return Math.max(1, Math.min(row, console.screen_rows));
}

// The width of the longest hint
function hint_width()
{
	var width = 1;

	// (no wider than the hints, to not blank the rest of a background's row)
	for(var i = 0; i < items.length; i++) {
		if(items[i].hint)
			width = Math.max(width, text_width(items[i].hint));
	}
	return Math.min(width, area().width - 1);
}

// The @-code that the highlighted item's hint is displayed at
function hint_field()
{
	var align = placement("align").toLowerCase();

	return attr_option(options.hint_attr)
		+ "@HINTHERE|" + (align == "left" ? "L" : align == "right" ? "R" : "C") + hint_width() + "@\x01n";
}

// Display a line of text below the form
function show_line(str)
{
	// (on the last row of the screen, a line break would scroll it)
	var at_end = console.can_move && console.current_row + 1 >= console.screen_rows;
	if(!layout_codes() && options.cols80 !== true && !at_end) {
		console.center(str);
		return;
	}
	console.creturn();
	console.right(indent(text_width(str)));
	console.print(str);
	if(!at_end)
		console.newline();
}

// The items this caller may choose, in the order they're listed
function available_items()
{
	var list = [];
	var names = String(options.items).split(",");

	// For a display file's @IFSET:JS:matrix_<name>@: blank if not available
	// (one that isn't set at all would not be blank)
	for(var stock_name in stock_items)
		js.global["matrix_" + stock_name] = "";
	for(var i = 0; i < names.length; i++) {
		var name = names[i].trim();
		var stock = stock_items.hasOwnProperty(name) ? stock_items[name] : {};
		var opt = function(which) {
			return options[name + "_" + which] === undefined ? stock[which] : options[name + "_" + which];
		};

		if(!name)
			continue;
		js.global["matrix_" + name] = "";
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
		js.global["matrix_" + name] = item.key;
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
	var room = area().width - 9;	// (corners, ends, spaces, a line each side)

	return cut_text(options.title, room);
}

function cut_text(text, width)
{
	if(text_width(text) <= width)
		return text;
	return strip_ctrl_a(bbs.expand_atcodes(text)).substr(0, width);
}

// The width of the longest item
function items_width()
{
	var width = 0;

	for(var i = 0; i < items.length; i++)
		width = Math.max(width, text_width(item_text(items[i])));
	return width;
}

// The width of the menu's box: the items have a space at each side, in the bar
function menu_width()
{
	return items_width() + 2 + menu_side() * 2;
}

// An item's text with the spaces that place it in the box ("item_align" option),
// if it's a lightbar: the keys of a plain list stay in a column
function aligned_item(text, width)
{
	var room = width - text_width(text);
	var left = 0;

	if(bar.usable()) {
		switch(String(options.item_align).toLowerCase()) {
			case "center":
				left = Math.floor(room / 2);
				break;
			case "right":
				left = room;
				break;
		}
	}
	return format("%*s", left, "") + text + format("%*s", room - left, "");
}

// A lightbar menu without a border (box = NONE) doesn't take rows for one: it's
// drawn without a @BOX@, if there's room for it
function borderless()
{
	return String(options.box).toUpperCase() == "NONE" && bar.usable() && borderless_width() < area().width;
}

// (unless the "padding" option is set: as wide, and with its items in the same
// columns, as a box would be)
function borderless_width()
{
	return Math.max(menu_width(), options.title ? text_width(box_title()) + 10 : 0);
}

// A box without a border: its title, if any, and its 'lines' (the text and width
// of each), 'margin' columns from its left edge
function borderless_lines(lines, box_width, margin)
{
	var left = indent(box_width);
	// (@RIGHT@ leaves a background as it is)
	var start = (left ? "@RIGHT:" + left + "@" : "") + attr_option(options.border_attr);
	var text = "";

	if(options.title) {
		var title = box_title();
		var room = box_width - text_width(title);
		text += start + format("%*s", Math.floor(room / 2), "") + attr_option(options.title_attr) + title
			+ attr_option(options.border_attr) + format("%*s", Math.ceil(room / 2), "") + "\x01n\r\n";
	}
	for(var i = 0; i < lines.length; i++) {
		text += start + format("%*s", margin, "") + lines[i].text + attr_option(options.border_attr)
			+ format("%*s", box_width - margin - lines[i].width, "") + "\x01n\r\n";
	}
	return text;
}

// The rows of the menu, without its hint
function menu_height()
{
	return items.length + (borderless() ? (options.title ? 1 : 0) : 2);
}

// Is a row needed below the menu, for what's displayed there next?
function row_below_menu()
{
	return !bar.usable() || !!options.footer || options.clear === false;
}

// The menu, as the display file it could be
function menu_text()
{
	var text = "";
	var lines = [];
	var width = items_width();
	var i;

	for(i = 0; i < items.length; i++) {
		if(options.hints && items[i].hint)
			text += "@HINT:" + items[i].key + "@" + items[i].hint + "\r\n";
		lines[i] = item_text(items[i]);
	}
	text += "@BARATTR:" + options.bar_attr + "@";
	if(borderless())
		text += borderless_lines(items.map(function (item, i) {
			return { text: attr_option(options.item_attr) + "@BAR:" + item.key + "@ " + aligned_item(lines[i], width) + " @BAR@"
				, width: width + 2 };
		}), borderless_width(), menu_side());
	else {
		// (just before the box: other codes after them would start an indented line)
		text += attr_option(options.border_attr) + layout_codes() + box_code(menu_side()) + "\r\n";
		if(options.title)
			text += "@BOX:HEAD:CENTER@" + attr_option(options.title_attr) + box_title() + "\r\n";
		for(i = 0; i < items.length; i++) {
			text += attr_option(options.item_attr) + "@BAR:" + items[i].key + "@ "
				+ aligned_item(lines[i], width) + " @BAR@\r\n";
		}
		text += "@BOX:OFF@\r\n\x01n";
	}
	if(options.hints && bar.usable() && !hint_row())
		// (@POS@ displays spaces, over a background, unless the line is laid out)
		text += (layout_codes() && !borderless() ? "@POS:" + (indent(hint_width()) + 1) : "@RIGHT:" + indent(hint_width()))
			+ "@" + hint_field() + "\r\n";
	return text;
}

function show_menu()
{
	placing_form = false;
	// (not when returning from the login form)
	fading_in = palette_set ? 0 : fade_time("fade_in");
	set_text_rows();
	clear_for(options.background);
	set_palette(fading_in);
	if(!palette_set)
		fading_in = 0;
	show_background(options.background);
	// (a wildcard, e.g. "matrix*", is one of the matching files at random)
	var file = options.menu && (/[*?]/.test(options.menu) || bbs.menu_exists(options.menu));
	var buttons = !file && options.hotkeys && buttons_usable();
	var grid = buttons && box_row() < 0 ? button_grid(1) : null;
	// (the menu, its hint and, if it's needed, the row that the cursor is left on)
	show_header(file ? 0 : (grid ? grid.rows + 1 : menu_height() + (row_below_menu() ? 1 : 0))
		+ (options.hints && (grid || bar.usable()) ? 1 : 0));
	menu_box = null;
	if(buttons && !grid)
		grid = button_grid(console.current_row + 1);
	if(grid)
		show_menu_buttons(grid);
	else if(!file || !show_file(options.menu)) {
		// (each item has a space on each side, and the box a border and a space)
		menu_box = { row: console.current_row + 1, width: menu_width(), height: menu_height() };
		if(options.hints && bar.usable() && hint_row()) {
			var row = console.current_row + 1;
			console.gotoxy(indent(hint_width()) + 1, hint_row());
			console.putmsg(hint_field());
			console.gotoxy(1, row);
		}
		var last_row = menu_box.row + menu_box.height - (options.hints && bar.usable() && !hint_row() ? 0 : 1);
		// (on the last row of the screen, a line break would scroll it)
		console.putmsg(menu_text(), print_mode()
			| (!row_below_menu() && last_row == console.screen_rows ? P_NOSCROLL : 0));
		console.attributes = LIGHTGRAY;
	}
	console.putmsg(options.footer, print_mode());
	if(!bar.usable() && !grid)
		console.putmsg(options.command_prompt, P_SAVEATR);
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
	hide_cursor();
	finish_fade_in();
	start_music();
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
	show_cursor();
	if(item && !bar.usable() && !(menu_box && menu_box.buttons)) {	// end the command prompt's line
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
		if(menu_box && menu_box.buttons)
			return button_key(key);
		return handle.call(this, key);
	};
	return menubar;
}

// Will the login form be displayed over the menu (but its hint)? Then the
// screen needn't be cleared, nor a background image sent again. Returns the rows
// of the menu that are to be erased, as the form isn't as tall, or null if not
function form_covers_menu(item)
{
	if(!menu_box || item.action !== login || item.menu || item.exec || item.eval
		|| options.clear === false || options.footer || !bar.usable() || !form_usable()
		|| form_background() != options.background
		|| (options.form_menu && bbs.menu_exists(options.form_menu)))
		return null;
	// (a long title, or corners, can make the menu's box wider than its items)
	var menu_width = menu_box.buttons ? menu_box.width : Math.max(menu_box.width, text_width(box_title()) + 10);
	var menu_left = indent(menu_width);
	var menu_row = box_row();
	placing_form = true;
	var width = form_width();
	var left = indent(width);
	var row = box_row();
	if(row < 0)
		row = bottom_row(form_rows());
	else if(row == menu_row)	// (0: below the header, as the menu is)
		row = menu_box.row;
	var end = row + form_height();
	placing_form = false;
	if(left > menu_left || left + width < menu_left + menu_width || row < 1)
		return null;
	var menu_end = menu_box.row + menu_box.height;
	if(row <= menu_box.row && end >= menu_end)
		return [];
	// (part of an image can't be displayed again)
	var background = backgrounds[options.background];
	if(row < menu_box.row || end > menu_end || (background && !background.graphic))
		return null;
	var rows = [];
	for(var i = menu_box.row; i < menu_end; i++) {
		if(i < row || i >= end)
			rows.push(i);
	}
	return rows;
}

function erase_rows(rows)
{
	if(backgrounds[options.background])
		show_background(options.background, rows);
	else
		rows.forEach(function (row) {
			console.attributes = LIGHTGRAY;
			console.gotoxy(1, row);
			console.cleartoeol();
		});
}

function erase_hint()
{
	if(!options.hints)
		return;
	console.attributes = LIGHTGRAY;
	console.gotoxy(indent(hint_width()) + 1, hint_row() || menu_box.row + menu_box.height);
	console.print(format("%*s", hint_width(), ""));
}

function run_item(item)
{
	over_menu = form_covers_menu(item);
	var form_only = item.action === login && !item.menu && !item.exec && !item.eval && form_usable();
	if(!form_only)
		fade_out();
	if(!over_menu)
		clear_for(form_only ? form_background() : undefined);
	if(!form_only) {
		other_text = true;
		restore_text_rows();
		restore_palette();
	}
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
	restore_text_rows();
	restore_palette();
	restore_inactivity();
	stop_music();
	bbs.logon();
	exit();
}

// The actions: each returns the number of login attempts used, or undefined
// when there's something displayed to read before the menu replaces it

function login()
{
	var str;
	var supplied_name = supplied_login_name();

	if(form_usable())
		return form_login(supplied_name);
	console.putmsg((options.legacy_prompts ? "NN: \x01[" : "") + options.login_prompt, P_SAVEATR);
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
			disconnect();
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

// The rows of the form's box
function form_height()
{
	if(buttons_usable())
		return Math.ceil(panel_size(box_row()).height / cell_height());
	return (form_has_checkbox() ? 3 : 2) + (form_borderless() ? (options.title ? 1 : 0) : 2);
}

// As for the menu, box = NONE doesn't take rows for a border
function form_borderless()
{
	return String(options.box).toUpperCase() == "NONE" && form_borderless_width() < area().width;
}

function form_borderless_width()
{
	return Math.max(form_width(), options.title ? text_width(box_title()) + 10 : 0);
}

// The form's box, with the row below it if something can be displayed there: the
// hint, or an error message (and below buttons, the row the cursor is left on)
function form_rows()
{
	if(buttons_usable())
		return form_height() + 2;
	var hint = options.form_hint || (form_has_checkbox() && options.form_fast_hint);
	return form_height() + ((hint && !hint_row()) || !error_row_field() ? 1 : 0);
}

// (not for a display file, which has one or not)
function form_has_checkbox()
{
	return !!options.form_fast && text_width(options.form_fast) + 4
		<= form_field_width() - (buttons_usable() ? Math.ceil(form_button_width() / 4) + 2 : 0);
}

function form_label_width()
{
	return Math.max(text_width(options.form_login), text_width(options.form_password));
}

function form_field_width()
{
	// (less the box's sides and padding, and the space after the label)
	var width = Math.max(min_field_width(), (parseInt(options.form_width, 10) || 0) - form_label_width() - 1 - form_side() * 2);
	// (and the last column)
	return Math.max(1, Math.min(width, area().width - form_label_width() - 2 - form_side() * 2));
}

// The width of the fields, unless the form_width option makes them wider: for the
// longest login ID (a longer password scrolls), and what's below the fields: the
// checkbox, and between buttons, if any
function min_field_width()
{
	var fast = options.form_fast ? text_width(options.form_fast) + 4 : 0;

	if(buttons_usable())
		fast += Math.ceil(form_button_width() / 4) + 2;
	return Math.max(LEN_ALIAS, fast);
}

// The width of the form's box
function form_width()
{
	return form_label_width() + 1 + form_field_width() + form_side() * 2;
}

// The form, as the display file (the "form_menu" option) it could be: its
// fields are the spaces of a @BAR:login@ and a @BAR:password@ item, and its
// checkbox (optional) is a @BAR:fast@ item, e.g. @BAR:fast@[ ] Fast logon@BAR@
// A display file can also have a @BAR:message@ item, where a failed login's
// message and the system password prompt go, instead of below the form
function form_text()
{
	var names = ["login", "password"];
	var label_width = form_label_width();
	var width = form_field_width();
	var lines = names.map(function (name) {
		var label = options["form_" + name];
		return { text: attr_option(options.item_attr) + label
			+ format("%*s", label_width - text_width(label) + 1, "")
			+ attr_option(options.form_field_attr) + "@BAR:" + name + "@"
			+ format("%*s", width, "") + "@BAR@" + attr_option(options.item_attr)
			, width: label_width + 1 + width };
	});

	if(form_has_checkbox())
		lines.push({ text: attr_option(options.item_attr) + format("%*s", label_width + 1, "")
			+ "@BAR:fast@[ ] " + options.form_fast + "@BAR@"
			, width: label_width + 5 + text_width(options.form_fast) });
	if(form_borderless())
		return borderless_lines(lines, form_borderless_width(), form_side());
	return attr_option(options.border_attr) + layout_codes() + box_code(form_side()) + "\r\n"
		+ (options.title ? "@BOX:HEAD:CENTER@" + attr_option(options.title_attr) + box_title() + "\r\n" : "")
		+ lines.map(function (line) { return line.text + "\r\n"; }).join("")
		+ "@BOX:OFF@\r\n\x01n";
}

// The form's message field when it's to be on a row of its own, or null
function error_row_field()
{
	var row = parseInt(options.form_error_row, 10);
	var width = form_width() - 4;

	if(!(row > 0 && row < console.screen_rows) || !console.can_move)
		return null;
	return { x: indent(width) + 1, y: row, width: width, attr: LIGHTGRAY, error_attr: attr_number(options.form_error_attr) };
}

// Display the form, returns where its fields are and the row below it, or
// null if it doesn't have both fields
function show_form(text)
{
	var form = { top: console.current_row + 1 };

	console.clear_hotspots();	// (forgets the menu's items)
	show_header(text === undefined ? 0 : form_rows());
	if(text !== undefined && buttons_usable() && show_panel(form))
		return form;
	if(text === undefined)
		show_file(options.form_menu);
	else {
		// (on the last row of the screen, a line break would scroll it)
		var at_end = console.can_move && console.current_row + form_height() == console.screen_rows;
		console.putmsg(text, print_mode() | (at_end ? P_NOSCROLL : 0));
	}
	if(console.current_column > 0 && !at_end)
		console.newline();
	var fields = console.bars;
	for(var i = 0; i < fields.length; i++)
		form[fields[i].cmd] = { x: fields[i].x, y: fields[i].y, width: fields[i].width, attr: fields[i].attr };
	form.below = at_end ? console.screen_rows + 1 : console.current_row + 1;
	console.clear_hotspots();	// the fields aren't for clicking
	console.line_counter = 0;
	if(!form.login || !form.password)
		return null;
	form.message = form.message || error_row_field();
	if(!options.form_fast)
		delete form.fast;
	if(form.fast) {
		show_checkbox(form.fast);
		console.attributes = LIGHTGRAY;
		console.gotoxy(1, Math.min(form.below, console.screen_rows));
		// Ctrl-R makes getstr() return, with what's been typed so far
		console.add_hotspot("\x12", /* hungry: */false, form.fast.x - 1, form.fast.x + form.fast.width - 2, form.fast.y - 1);
	}
	return form;
}

// Go to where the checkbox is marked: in its brackets, if it has them
function goto_checkbox(field)
{
	console.gotoxy(field.x + (field.width >= 3 ? 1 : 0), field.y);
	console.attributes = field.attr;
}

function show_checkbox(field)
{
	goto_checkbox(field);
	console.putmsg(fast_logon ? "@CHECKMARK@" : " ", P_SAVEATR);
}

function toggle_checkbox(field)
{
	fast_logon = !fast_logon;
	show_checkbox(field);
}

// getstr() returned because the checkbox was clicked
function checkbox_clicked(form, status)
{
	return !!form.fast && !!(status & CON_REDRAW) && (console.key_clicked || !!form.buttons);
}

// The checkbox has been moved to: returns the field to go to next, "" to log
// on or "quit"
function choose_checkbox(form)
{
	while(bbs.online && !js.terminated) {
		goto_checkbox(form.fast);
		var key = console.getkey(K_UPPER);
		if(console.aborted)
			return "quit";
		switch(key) {
			case " ":
			case "X":
				toggle_checkbox(form.fast);
				break;
			case "\x12":
				if(console.key_clicked || form.buttons)
					toggle_checkbox(form.fast);
				break;
			case "\r":
				return "";
			case "\t":
				return "login";
			case KEY_UP:
			case KEY_LEFT:
			case "\b":
				return "password";
			case "\x1b":
				var next = console.inkey(K_NONE, 0);
				if(next != "[" && next != "O") {
					console.ungetkeys(next, /* insert: */true);
					return "quit";
				}
				console.clearkeybuffer();	// an unsupported key's sequence
				break;
		}
	}
	return "";
}

// Input that's longer than the field is wide scrolls within it
function get_field(field, str, maxlen, mode)
{
	// (a build without the width argument uses the last number as the mode)
	return console.getstr(str, maxlen, mode, field.width, mode);
}

function goto_field(field)
{
	console.gotoxy(field.x, field.y);
	console.attributes = field.attr;
}

// Go to the row below the form, erasing what was displayed there
function goto_below(form, keep)
{
	console.attributes = LIGHTGRAY;
	console.gotoxy(1, Math.min(form.below, console.screen_rows));
	if(form.below > console.screen_rows)
		console.newline();
	else if(!keep)
		console.print("\x01J");
}

// Make room for a question about a failed login: if there isn't any below the
// form, on a clear screen, with the error message that it's about
function make_room(form, message)
{
	if(options.clear === false || form.below + 2 <= console.screen_rows) {
		if(form.message)
			goto_below(form);
		return;
	}
	clear_screen();
	other_text = true;
	show_line(attr_option(options.form_error_attr) + message + "\x01n");
}

// Go to the form's message field, erasing what's in it
function goto_message(field)
{
	goto_field(field);
	console.print(format("%*s", field.width, ""));
	goto_field(field);
}

function show_message(field, message)
{
	goto_message(field);
	if(field.error_attr !== undefined) {	// a label, in the middle
		message = " " + cut_text(message, field.width - 2) + " ";
		console.gotoxy(field.x + Math.floor((field.width - text_width(message)) / 2), field.y);
		console.attributes = field.error_attr;
	} else
		message = cut_text(message, field.width);
	console.print(message);
	console.attributes = LIGHTGRAY;
}

// Called (by a @JS@ code) when a sysop is asked for the system password, if
// the form has a message field
var system_password_field;
var system_password_asked = false;
Object.defineProperty(js.global, "matrix_system_password", { configurable: true, get: function() {
	system_password_asked = true;
	goto_message(system_password_field);
	return "";
} });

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

// Returns the password entered in its field, false to quit the form (Esc or
// Ctrl-C) or null to go back to the login ID: up-arrow, or left-arrow from the
// start of the field. Down-arrow and Tab go to the checkbox, if there is one
function get_password(form)
{
	var str = "";

	while(bbs.online && !js.terminated) {
		goto_field(form.password);
		console.status |= CON_PASSWORD;
		// (without K_AUTODEL, K_EDIT clears the rest of the line)
		// (K_MSG: down-arrow is the same as Enter, but control characters are allowed)
		str = get_field(form.password, str, LEN_PASS * 2, K_UPPER | K_LOWPRIO | K_TAB | K_EDIT | K_LEFTEXIT
			| (form.fast ? K_MSG : 0) | (str ? K_USEOFFSET : K_AUTODEL)).replace(/[\x00-\x1f]/g, "");
		console.status &= ~CON_PASSWORD;
		var status = console.status;
		if(console.aborted || (status & CON_ESC))
			return false;
		if(status & (CON_UPARROW | CON_LEFTARROW))
			return null;
		if(checkbox_clicked(form, status)) {
			toggle_checkbox(form.fast);
			continue;
		}
		// Backspace at the start of the field, etc. end the input too
		if(status & (CON_BACKSPACE | CON_DELETELINE | CON_REDRAW)) {
			erased = true;
			continue;
		}
		if(!form.fast || !(status & (CON_DOWNARROW | CON_TAB)))
			break;
		change_form_hint(form, options.form_fast_hint);
		var next = choose_checkbox(form);
		if(next != "quit")
			change_form_hint(form, options.form_hint);
		switch(next) {
			case "quit":
				return false;
			case "login":
				return null;
			case "password":
				console.getstr_offset = str.length;
				continue;
		}
		// Where Enter in the password field leaves the cursor
		console.attributes = LIGHTGRAY;
		console.gotoxy(1, form.password.y + 1);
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
	if(password === undefined && !bbs.pending_login) {
		if(form.message)
			goto_message(form.message);
		else
			goto_below(form, /* keep: */!!form_background());
	}
	remove_buttons();	// (a click would answer what's asked next)
	var row = console.current_row;

	bbs.replace_text("UnknownUser", "");
	bbs.replace_text("InvalidLogon", "");
	// A typed password already moved the cursor down. For a simulated
	// password, bbs.login() will do so before asking for the system password.
	var prompt_row = row + (password === undefined && bbs.pending_login ? 1 : 0);
	system_password_asked = false;
	system_password_field = form.message;
	if(form.message)
		bbs.replace_text("SystemPassword", "@JS:matrix_system_password@" + bbs.text("SystemPassword").replace(/[\r\n]/g, ""));
	else
		bbs.replace_text("SystemPassword", "\x01n"
			+ new Array(Math.max(0, form.below - prompt_row - 1) + 1).join("\r\n") + "\x01J" + bbs.text("SystemPassword"));
	try {
		if(bbs.login(name, "", password))
			return true;
	} finally {
		bbs.revert_text("UnknownUser");
		bbs.revert_text("InvalidLogon");
		bbs.revert_text("SystemPassword");
	}
	// The cursor hasn't moved if a password wasn't asked for
	return (password === undefined && !system_password_asked && console.current_row == row ? unknown : invalid).trim();
}

// 'message': there's an error message, in the hint's place (below the form)
// unless either of them has its own
function show_form_hint(form, message)
{
	message_shown = !!message && !hint_row() && !form.message;
	if(options.form_hint && !message_shown)
		display_form_hint(options.form_hint);
}

function display_form_hint(text)
{
	var width = text_width(text);
	// (as wide as the hint that it replaces, or that will replace it)
	if(form_has_checkbox() && options.form_fast_hint) {
		var spaces = Math.max(text_width(options.form_hint), text_width(options.form_fast_hint)) - width;
		text = format("%*s", Math.floor(spaces / 2), "") + text + format("%*s", Math.ceil(spaces / 2), "");
		width += spaces;
	}
	text = attr_option(options.hint_attr) + text + "\x01n";
	if(hint_row()) {	// (the last row: no line break after it)
		console.gotoxy(indent(width) + 1, hint_row());
		console.print(text);
	} else
		show_line(text);
}

// Replace the hint, unless there's an error message in its place
function change_form_hint(form, text)
{
	if(!options.form_fast_hint || message_shown)
		return;
	console.gotoxy(1, Math.min(form.below, console.screen_rows));
	display_form_hint(text);
}

// Editing a field may have cleared the rest of its line (an image, which may
// be large or slow to draw, is only sent again when that's likely)
function redraw_form(form, text, message)
{
	var name = form_background();
	var whole = false;	// the picture, so the hint was erased
	if(form.buttons && !erased) {
		blank_fields(form);
		return form;
	}
	if(erased || !(backgrounds[name] && (backgrounds[name].sixel || backgrounds[name].rip))) {
		show_background(name, [form.login.y, form.password.y]);
		whole = !!backgrounds[name] && !backgrounds[name].graphic;
	}
	erased = false;
	console.attributes = LIGHTGRAY;
	console.gotoxy(1, form.top);
	form = show_form(text) || form;
	if(whole)
		show_form_hint(form, message);
	if(message && form.message)
		show_message(form.message, message.message);
	return form;
}

// Returns the login ID entered in its field, or null to quit the form:
// Esc, or Backspace in an empty field
function get_login_id(form, str)
{
	var edit = K_EDIT | K_AUTODEL;

	while(bbs.online && !js.terminated) {
		var blank = !str;
		goto_field(form.login);
		str = get_field(form.login, str, LEN_ALIAS
			, K_UPRLWR | K_TAB | K_ANSI_CPR | K_NOCRLF | K_LEFTEXIT | K_MSG | (blank ? 0 : edit));
		// K_MSG: down-arrow is the same as Enter, but control characters are allowed
		str = str.replace(/[\x00-\x1f]/g, "");
		if(checkbox_clicked(form, console.status)) {
			toggle_checkbox(form.fast);
			// Typed again, as editing it would erase the rest of the line
			console.ungetkeys(str.split("").reverse().join(""), /* insert: */true);
			str = "";
			continue;
		}
		if(!(console.status & (CON_UPARROW | CON_LEFTARROW | CON_BACKSPACE | CON_DELETELINE | CON_REDRAW | CON_ESC))) {
			console.clear_hotspots();
			return truncsp(str);
		}
		if((console.status & CON_ESC) || (blank && !str && (console.status & CON_BACKSPACE))) {
			console.clear_hotspots();
			return null;
		}
		erased = true;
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
	erased = false;
	if(!again)
		fast_logon = false;
	set_text_rows();
	set_palette();
	if(over_menu) {
		erase_hint();
		if(over_menu.length)
			erase_rows(over_menu);
		console.gotoxy(1, 1);
		console.line_counter = 0;
	} else
		show_background(form_background());
	placing_form = true;
	over_menu = null;
	menu_box = null;
	if(options.form_menu && bbs.menu_exists(options.form_menu)) {
		form = show_form();
		if(!form) {
			log(LOG_WARNING, "matrix: display file " + options.form_menu + " not used: it needs a @BAR:login@ and a"
				+ " @BAR:password@ field (see form_menu in matrix.ini)");
			clear_screen();
			show_background(form_background());
		}
	}
	if(!form)
		form = show_form(text = form_text());
	if(!form) {	// (e.g. too narrow a screen)
		options.form = false;
		clear_screen();
		restore_text_rows();
		restore_palette();
		return login();
	}
	if(again && !form.message)
		show_line(attr_option(options.form_error_attr) + again.message + "\x01n");
	show_form_hint(form, again);
	if(again && form.message)
		show_message(form.message, again.message);

	var password;
	str = again ? again.name : "";
	if(supplied_name && !typed_name)
		str = supplied_name;
	else {
		if(typed_name)
			console.ungetkeys(typed_name, /* insert: */true);
		str = get_login_id(form, str);
	}
	while(true) {
		if(form.fast && str && str.charAt(0) == "!") {	// see bbs.login()
			fast_logon = true;
			str = str.charAt(1).toUpperCase() + str.substr(2);
		}
		if(str === null)
			return 0;
		if(!str)
			return 1;
		if(str.toUpperCase() == "NEW") {
			fade_out();
			clear_screen();
			other_text = true;
			restore_text_rows();
			restore_palette();
			return newuser();
		}
		form = redraw_form(form, text, again);
		goto_field(form.login);
		console.print(str.substr(0, form.login.width));
		goto_field(form.password);
		if(!needs_password(str))
			break;
		password = get_password(form);
		if(password !== null)
			break;
		form = redraw_form(form, text, again);
		str = get_login_id(form, str);
	}
	console.clear_hotspots();
	if(!bbs.online || password === false)
		return 0;
	var fast = form.fast && fast_logon && str.charAt(0) != "*";
	var result = login_in_form((fast ? "!" : "") + str, form, password);
	if(result === true && options.clear !== false) {
		fade_out();
		clear_screen();
	} else if(result === true || !form.message)
		goto_below(form);
	if(result === true)
		logged_in();
	if(!bbs.online)
		return 0;
	if(form.message)
		show_message(form.message, result);
	else
		show_line(attr_option(options.form_error_attr) + result + "\x01n");
	// (a question about the failed login needs more room than the message field)
	switch(handle_failed_login(str, options, function() { make_room(form, result); })) {
		case "newuser":
			logged_in();
			break;
		case "blocked":
			disconnect();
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
	disconnect();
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
	limit_inactivity();

	var attempts = 0;
	while(bbs.online && !js.terminated && attempts < options.login_prompts) {
		system.node_list[bbs.node_num - 1].status = NODE_LOGON;
		// The "node sync" is required for sysop interruption/chat/etc.
		bbs.nodesync();
		if(options.legacy_prompts)
			console.print("NN: \x01[");
		// Set by a No at the answer screen's [More] prompt: nothing would be
		// displayed, and replies from the terminal would be taken as typed
		console.aborted = false;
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
	if(bbs.online && !js.terminated) {
		fade_out();
		stop_music();
		clear_screen();
		restore_text_rows();
		restore_palette();
		console.putmsg(options.too_many_attempts);
	}
	if(bbs.online)
		disconnect();
}

js.on_exit("show_cursor(); restore_text_rows(true); restore_palette(); restore_inactivity(); stop_music();");	// (e.g. terminated by the sysop)
main();
