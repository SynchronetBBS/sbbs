// Library for writing command shells
// portions derived from classic_shell.js, default.src, and exec*.cpp

// @format.tab-size 4

"use strict";

require("sbbsdefs.js", "USER_EXPERT");
require("nodedefs.js", "NODE_MAIN");
require("gettext.js", "gettext");
require("select_item.js", "select_item");
require("menu_cmds.js", "menu_cmd_keys");

var options = load("modopts.js", "shell");
if(!options)
	options = {};
require("attr_option.js", "attr_options");
options = attr_options(options);	// (selected_item_attr: attribute letters)

// modopts.ini [shell] key prefixes for the <prefix>_sound, <prefix>_music and
// <prefix>_enter options acted upon when entering a section of the BBS
var section_key = {};
section_key[NODE_MAIN] = "main";
section_key[NODE_XFER] = "file";

var usrsubs = [];
var usrdirs = [];
var usrgrps = msg_area.grp_list.length;
var usrlibs = file_area.lib_list.length;
for(var i = 0; i < usrgrps; ++i)
	usrsubs[i] = msg_area.grp_list[i].sub_list.length;
for(var i = 0; i < usrlibs; ++i)
	usrdirs[i] = file_area.lib_list[i].dir_list.length;

// The 'bbs' object only exposes the current sub/dir of the current
// group/library, so select the group/library briefly to read it
function cursub(grp)
{
	var curgrp = bbs.curgrp;
	bbs.curgrp = grp;
	var sub = bbs.cursub;
	bbs.curgrp = curgrp;
	return sub;
}

function curdir(lib)
{
	var curlib = bbs.curlib;
	bbs.curlib = lib;
	var dir = bbs.curdir;
	bbs.curlib = curlib;
	return dir;
}

function get_num(str, max)
{
	var num = Number(str);
	while(bbs.online && !js.terminated) {
		if(num * 10 > max)
			break;
		var ch = console.getkey(K_UPPER);
		if(ch < '0' || ch > '9') {
			if(ch > ' ')
				console.ungetstr(ch);
			break;
		}
		console.print(ch);
		num *= 10;
		num += Number(ch);
		if(num > max)
			return 0;
	}
	return num;
}

function get_grp_num(str)
{
	var num = get_num(str, usrgrps);
	if(num > 0)
		bbs.curgrp = num -1;
}

function get_sub_num(str)
{
	var num = get_num(str, usrsubs[bbs.curgrp]);
	if(num > 0)
		bbs.cursub = num - 1;
}

function get_lib_num(str)
{
	var num = get_num(str, usrlibs);
	if(num > 0)
		bbs.curlib = num -1;
}

function get_dir_num(str)
{
	var num = get_num(str, usrdirs[bbs.curlib]);
	if(num > 0)
		bbs.curdir = num - 1;
}

// The prefix (e.g. '*') printed before an item of an area list, per the
// modopts.ini [shell] selected_item_prefix and unselected_item_prefix options
function area_item_prefix(is_default)
{
	if(is_default)
		// (explicit colors: an item repainted in place, when the highlight bar
		// moves, starts with whatever attribute was last set, not the one the
		// list was first displayed with)
		return options.selected_item_prefix !== undefined ? options.selected_item_prefix : "\x01n\x01h\x01g*";
	return options.unselected_item_prefix !== undefined ? options.unselected_item_prefix : ' ';
}

// Indent of the "more" indicator: aligned with the item numbers that follow
// the default item prefix (e.g. '*')
function area_more_indent()
{
	return Math.max(strip_ctrl(area_item_prefix(true)).length
		, strip_ctrl(area_item_prefix(false)).length) + 1;
}

// The last %<n>u (count) field of an area list format
var area_count_field = /%\d+u(?![\s\S]*%\d*u)/;

// The layout of an area list on a terminal narrower than 80 columns, using
// the text.dat format 'fmt' with its item numbers padded to 'num_digits':
// - count_width: the digits of the largest count, from count(area)
// - fixed: the columns of everything but the description and the prefix
// Undefined (the format's own widths) at 80 columns or wider, or for a
// customized format without the stock %-60.60s description field.
function area_narrow_layout(list, count, fmt, num_digits)
{
	if(console.screen_columns >= 80 || fmt.indexOf("%-60.60s") < 0)
		return undefined;
	var max = 0;
	for(var i = 0; i < list.length; ++i)
		max = Math.max(max, count(list[i]));
	var count_width = String(max).length;
	var fixed = strip_ctrl(format(fmt.replace("%-60.60s", "")
		.replace(area_count_field, "%" + count_width + "u"), 0, "", "", 0)).replace(/[\r\n]/g, "");
	// The item number (0) is printed padded to num_digits or more
	return { count_width: count_width
		, fixed: fixed.length - 1 + Math.max(num_digits, String(list.length).length) };
}

// The width of the text.dat area list formats' description field (60),
// less any columns taken by a prefix wider than the stock 1-column '*', so
// that a line of an area list doesn't reach the last column and wrap. The
// stock formats' other fields ("[nnn] " and " %11u") take up to 18 columns.
// With a narrow 'layout', the line ends in the column before the last,
// where the list headers end their count column titles.
function area_desc_field_width(layout)
{
	var prefix_width = Math.max(strip_ctrl(area_item_prefix(true)).length
		, strip_ctrl(area_item_prefix(false)).length);
	if(layout !== undefined)
		return Math.max(console.screen_columns - 1 - prefix_width - layout.fixed, 1);
	return Math.max(Math.min(60 - Math.max(prefix_width - 1, 0)
		, console.screen_columns - (prefix_width + 18) - 1), 1);
}

// An area list header (a title, padding, then a count column title) for a
// terminal narrower than 80 columns: the column title ends in the column
// before the last, over a narrow layout's count column, after the title or
// (when they don't fit together) on a line of its own.
// Unchanged at 80 columns or wider, when it doesn't have that form, or when
// its line already fits the screen (e.g. customized, without a count column).
function area_list_hdr(hdr)
{
	if(console.screen_columns >= 80)
		return hdr;
	var m = hdr.match(/^([\s\S]*\S)( +)((?:\x01[^\r\n])*)([^\s\x01]+)(\r\n[\s\S]*)?$/);
	if(!m)
		return hdr;
	var title_width = strip_ctrl(m[1].slice(m[1].lastIndexOf("\n") + 1)).length;
	if(title_width + m[2].length + m[4].length < console.screen_columns)
		return hdr;
	var pad = console.screen_columns - 1 - m[4].length - title_width;
	var eol = "";
	if(pad < 1) {
		if(title_width % console.screen_columns != 0) // else it wrapped already
			eol = "\r\n";
		pad = Math.max(console.screen_columns - 1 - m[4].length, 0);
	}
	return m[1] + eol + m[3] + new Array(pad + 1).join(" ") + m[4] + (m[5] || "");
}

// The widest description in a list of areas (as displayed in the description field)
function area_desc_widest(list, layout)
{
	var field_width = area_desc_field_width(layout);
	var widest = 0;
	for(var i = 0; i < list.length; ++i)
		widest = Math.max(widest, Math.min(list[i].description.length, field_width));
	return widest;
}

// Format an area list item using the text.dat format 'fmt', narrowing its
// description field to fit a wide prefix, and highlighting the description
// of the default item with the modopts.ini [shell] selected_item_attr option
// (only in an interactive list: a printed list marks it with the prefix alone).
// Both apply only if the format's description field is the expected width
// (%-60.60s), so that a customized format is never misaligned. A narrow
// 'layout' also narrows the format's count field.
function area_item_str(fmt, num, desc, count, widest, is_default, layout)
{
	var field = "%-60.60s";
	if(fmt.indexOf(field) >= 0) {
		if(layout !== undefined)
			fmt = fmt.replace(area_count_field, "%" + layout.count_width + "u");
		var width = area_desc_field_width(layout);
		if(is_default && options.selected_item_attr) {
			desc = options.selected_item_attr + format("%-*s", widest, desc.substr(0, widest))
				+ "\x01n" + format("%-*s", width - widest, "");
			fmt = fmt.replace(field, "%s");
		} else
			fmt = fmt.replace(field, "%-" + width + "." + width + "s");
	}
	// The caller (or select_item) ends the line
	return format(fmt, num, desc, "", count).replace(/[\r\n]+$/, "");
}

// Group and library numbers are padded to 2 digits, sub-board and
// directory numbers to 3 (by print_grp(), print_sub(), etc.)
function grp_layout()
{
	return area_narrow_layout(msg_area.grp_list, function(grp) { return grp.sub_list.length; }
		, bbs.text(bbs.text.GrpLstFmt), 2);
}

function sub_layout(grp)
{
	return area_narrow_layout(msg_area.grp_list[grp].sub_list, function(sub) { return sub.posts; }
		, bbs.text(bbs.text.SubLstFmt), 3);
}

function lib_layout()
{
	return area_narrow_layout(file_area.lib_list, function(lib) { return lib.dir_list.length; }
		, bbs.text(bbs.text.LibLstFmt), 2);
}

function dir_layout(lib)
{
	return area_narrow_layout(file_area.lib_list[lib].dir_list, function(dir) { return dir.files; }
		, bbs.text(bbs.text.DirLstFmt), 3);
}

function print_grp(i, is_default, widest, redraw, eol, layout, highlight)
{
	if(widest === undefined) {
		layout = grp_layout();
		widest = area_desc_widest(msg_area.grp_list, layout);
	}
	console.print(area_item_prefix(is_default));
	if(i<9) console.print(' ');
	if(!redraw)
		console.add_hotspot(i+1);
	console.print(area_item_str(bbs.text(bbs.text.GrpLstFmt), i+1
		,msg_area.grp_list[i].description, msg_area.grp_list[i].sub_list.length
		,widest, is_default && highlight, layout));
	if(eol !== false)
		console.newline();
}

function print_sub(grp, i, is_default, widest, redraw, eol, layout, highlight)
{
	if(widest === undefined) {
		layout = sub_layout(grp);
		widest = area_desc_widest(msg_area.grp_list[grp].sub_list, layout);
	}
	console.print(area_item_prefix(is_default));
	var str = area_item_str(bbs.text(bbs.text.SubLstFmt), i+1
		,msg_area.grp_list[grp].sub_list[i].description
		,msg_area.grp_list[grp].sub_list[i].posts
		,widest, is_default && highlight, layout);
	if(i<9) console.print(' ');
	if(i<99) console.print(' ');
	if(!redraw)
		console.add_hotspot(i+1);
	console.print(str);
	if(eol !== false)
		console.newline();
}

function sub_list_hdr(grp)
{
	return area_list_hdr(format(bbs.text(bbs.text.SubLstHdr), msg_area.grp_list[grp].description));
}

// List Message Groups
function show_grps()
{
	if(msg_area.grp_list.length < 1)
		return;
	if(bbs.menu("grps", P_NOERROR))
		return;
	console.print(area_list_hdr(bbs.text(bbs.text.GrpLstHdr)));
	var layout = grp_layout();
	var widest = area_desc_widest(msg_area.grp_list, layout);
	for(var i=0; i < msg_area.grp_list.length && !console.aborted; i++)
		print_grp(i, i == bbs.curgrp, widest, false, true, layout);
}

function show_subs(grp)
{
	if(msg_area.grp_list.length < 1)
		return;
	if(bbs.menu("subs" + (msg_area.grp_list[grp].number + 1), P_NOERROR))
		return;
	console.print(sub_list_hdr(grp));
	var sub = cursub(grp);
	var layout = sub_layout(grp);
	var widest = area_desc_widest(msg_area.grp_list[grp].sub_list, layout);
	for(var i=0; i < usrsubs[grp] && !console.aborted; ++i)
		print_sub(grp, i, i == sub, widest, false, true, layout);
}

function select_msg_area()
{
	if(usrgrps < 1)
		return false;
	var grp = bbs.curgrp;
	var grp_lay = grp_layout();
	var grp_widest = area_desc_widest(msg_area.grp_list, grp_lay);
	while(bbs.online) {
		if(usrgrps > 1) {
			var i = select_item({
				count: usrgrps,
				current: grp,
				header: area_list_hdr(bbs.text(bbs.text.GrpLstHdr)),
				prompt: function(num) { return format(bbs.text(bbs.text.JoinWhichGrp), num); },
				print_item: function(i, is_default, redraw) { print_grp(i, is_default, grp_widest, redraw, false, grp_lay, true); },
				search: function(i) { return [msg_area.grp_list[i].description, msg_area.grp_list[i].name]; },
				menu: function() { return bbs.menu("grps", P_NOERROR); },
				more_fmt: options.more_fmt,
				more_indent: area_more_indent()
			});
			if(i < 0)
				return false;
			grp = i;
		}
		var sub_lay = sub_layout(grp);
		var sub_widest = area_desc_widest(msg_area.grp_list[grp].sub_list, sub_lay);
		var sub = select_item({
			count: usrsubs[grp],
			current: cursub(grp),
			header: sub_list_hdr(grp),
			prompt: function(num) { return format(bbs.text(bbs.text.JoinWhichSub), num); },
			print_item: function(i, is_default, redraw) { print_sub(grp, i, is_default, sub_widest, redraw, false, sub_lay, true); },
			search: function(i) {
				var sub = msg_area.grp_list[grp].sub_list[i];
				return [sub.description, sub.name, sub.code];
			},
			menu: function() { return bbs.menu("subs" + (msg_area.grp_list[grp].number + 1), P_NOERROR); },
			more_fmt: options.more_fmt,
			more_indent: area_more_indent()
		});
		if(sub < 0) {
			if(usrgrps==1)
				return false;
			continue;
		}
		bbs.curgrp=grp;
		bbs.cursub=sub;
		return true;
	}
	return false;
}

function print_lib(i, is_default, widest, redraw, eol, layout, highlight)
{
	if(widest === undefined) {
		layout = lib_layout();
		widest = area_desc_widest(file_area.lib_list, layout);
	}
	console.print(area_item_prefix(is_default));
	if(i<9) console.print(' ');
	if(!redraw)
		console.add_hotspot(i+1);
	console.print(area_item_str(bbs.text(bbs.text.LibLstFmt), i+1
		,file_area.lib_list[i].description, file_area.lib_list[i].dir_list.length
		,widest, is_default && highlight, layout));
	if(eol !== false)
		console.newline();
}

function print_dir(lib, i, is_default, widest, redraw, eol, layout, highlight)
{
	if(widest === undefined) {
		layout = dir_layout(lib);
		widest = area_desc_widest(file_area.lib_list[lib].dir_list, layout);
	}
	console.print(area_item_prefix(is_default));
	var str = area_item_str(bbs.text(bbs.text.DirLstFmt), i+1
		,file_area.lib_list[lib].dir_list[i].description
		,file_area.lib_list[lib].dir_list[i].files
		,widest, is_default && highlight, layout);
	if(i<9) console.print(' ');
	if(i<99) console.print(' ');
	if(!redraw)
		console.add_hotspot(i+1);
	console.print(str);
	if(eol !== false)
		console.newline();
}

function dir_list_hdr(lib)
{
	return area_list_hdr(format(bbs.text(bbs.text.DirLstHdr), file_area.lib_list[lib].description));
}

// List File Libraries
function show_libs()
{
	if(file_area.lib_list.length < 1)
		return;
	if(bbs.menu("libs", P_NOERROR))
		return;
	console.print(area_list_hdr(bbs.text(bbs.text.LibLstHdr)));
	var layout = lib_layout();
	var widest = area_desc_widest(file_area.lib_list, layout);
	for(var i=0; i < file_area.lib_list.length && !console.aborted; i++)
		print_lib(i, i == bbs.curlib, widest, false, true, layout);
}

function show_dirs(lib)
{
	if(file_area.lib_list.length < 1)
		return;
	if(bbs.menu("dirs" + (file_area.lib_list[lib].number + 1), P_NOERROR))
		return;
	console.print(dir_list_hdr(lib));
	var dir = curdir(lib);
	var layout = dir_layout(lib);
	var widest = area_desc_widest(file_area.lib_list[lib].dir_list, layout);
	for(var i=0; i < usrdirs[lib] && !console.aborted; ++i)
		print_dir(lib, i, i == dir, widest, false, true, layout);
}

function select_file_area()
{
	var usrlibs = file_area.lib_list.length;
	if(usrlibs < 1)
		return false;
	var lib = bbs.curlib;
	var lib_lay = lib_layout();
	var lib_widest = area_desc_widest(file_area.lib_list, lib_lay);
	while(bbs.online) {
		if(usrlibs > 1) {
			var i = select_item({
				count: usrlibs,
				current: lib,
				header: area_list_hdr(bbs.text(bbs.text.LibLstHdr)),
				prompt: function(num) { return format(bbs.text(bbs.text.JoinWhichLib), num); },
				print_item: function(i, is_default, redraw) { print_lib(i, is_default, lib_widest, redraw, false, lib_lay, true); },
				search: function(i) { return [file_area.lib_list[i].description, file_area.lib_list[i].name]; },
				menu: function() { return bbs.menu("libs", P_NOERROR); },
				more_fmt: options.more_fmt,
				more_indent: area_more_indent()
			});
			if(i < 0)
				return false;
			lib = i;
		}
		var dir_lay = dir_layout(lib);
		var dir_widest = area_desc_widest(file_area.lib_list[lib].dir_list, dir_lay);
		var dir = select_item({
			count: usrdirs[lib],
			current: curdir(lib),
			header: dir_list_hdr(lib),
			prompt: function(num) { return format(bbs.text(bbs.text.JoinWhichDir), num); },
			print_item: function(i, is_default, redraw) { print_dir(lib, i, is_default, dir_widest, redraw, false, dir_lay, true); },
			search: function(i) {
				var dir = file_area.lib_list[lib].dir_list[i];
				return [dir.description, dir.name, dir.code];
			},
			menu: function() { return bbs.menu("dirs" + (file_area.lib_list[lib].number + 1), P_NOERROR); },
			more_fmt: options.more_fmt,
			more_indent: area_more_indent()
		});
		if(dir < 0) {
			if(usrlibs==1)
				return false;
			continue;
		}
		bbs.curlib=lib;
		bbs.curdir=dir;
		return true;
	}
	return false;
}

// Each command of the Main Info and File Info menus is on unless turned off
// in modopts.ini [shell] (e.g. "main_info_subs = false", with no comment
// after the value):
// main_info_system   I  System information
// main_info_subs     S  Sub-board information
// main_info_user     Y  Your statistics
// main_info_version  V  Version information
// file_info_policy   T  File transfer policy
// file_info_user     Y  Your statistics
// file_info_dirs     D  Directory information
// file_info_version  V  Version information
// file_info_users    U  Users with access to the directory
function main_info()
{
	var bar = new (load({}, "menubar.js").MenuBar)();
	var menu_shown = false;	// the menu is still on the screen (an expert user's '?')
	function show_menu()
	{
		bbs.menu("maininfo");
		return bar.refresh() > 0;
	}
	var cmdkeys = menu_cmd_keys("?Q\r", {
		I: "main_info_system",
		S: "main_info_subs",
		Y: "main_info_user",
		V: "main_info_version"
	}, options);
	while(bbs.online && !js.terminated) {
		var lightbar = menu_shown;
		menu_shown = false;
		if(!(user.settings & USER_EXPERT))
			lightbar = show_menu();
		bbs.nodesync();
		console.print("\x01?\x01y\x01h"+ gettext("Main") + " " + gettext("Info") + ": \x01n");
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
			break;
		case 'I':
			bbs.sys_info();
			break;
		case 'S':
			bbs.sub_info();
			break;
		case 'Y':
			bbs.user_info();
			break;
		case 'V':
			bbs.ver();
			break;
		default:
			return;
		}
	}
}

// Prompts for new-file-scan the first time the user enters the file section
function enter_file_section()
{
	bbs.menu("tmessage", P_NOERROR);
	if(bbs.file_cmds > 0)
		return;
	if(!(user.settings & USER_ASK_NSCAN))
		return;
	if(user.new_file_time == 0)
		return;
	console.cond_blankline();
	if(console.yesno(gettext("Search all libraries for new files")))
		bbs.scan_dirs(FL_ULTIME, /* all */true);
}

function file_info()
{
	var bar = new (load({}, "menubar.js").MenuBar)();
	var menu_shown = false;	// the menu is still on the screen (an expert user's '?')
	function show_menu()
	{
		bbs.menu("xferinfo");
		// The hints (after the menu, which clears any from before it)
		var hints = {
			Y: gettext("Your uploads, downloads and credits"),
			T: gettext("Download limits and credit awards"),
			D: gettext("About the current file directory"),
			V: gettext("BBS software and version details"),
			U: gettext("Who can access this directory"),
		};
		if(typeof console.add_hint == "function") {
			for(var h in hints) {
				if(cmdkeys.indexOf(h) >= 0)
					console.add_hint(h, hints[h]);
			}
		}
		return bar.refresh() > 0;
	}
	var key;
	var cmdkeys = menu_cmd_keys("?Q\r", {
		T: "file_info_policy",
		Y: "file_info_user",
		D: "file_info_dirs",
		V: "file_info_version",
		U: "file_info_users"
	}, options);

	while(1) {
		var lightbar = menu_shown;
		menu_shown = false;
		if(!(user.settings & USER_EXPERT))
			lightbar = show_menu();
		bbs.nodesync();
		console.print("\x01?\x01y\x01h" + gettext("File Transfer Info") + ": \x01n");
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
				break;

			case 'T':
				bbs.xfer_policy();
				break;

			case 'Y':
				bbs.user_info();
				break;

			case 'D':
				bbs.dir_info();
				break;

			case 'V':
				bbs.ver();
				break;

			case 'U':
				bbs.list_users(UL_DIR);
				break;

			case 'Q':
			default:
				return;
		}
	}
}

function list_users()
{
	console.print("\r\n\x01c\x01h" + "List Users" + "\r\n");
	console.cmd_keys = "LYS" + console.all_key;
	console.mnemonics("\r\n~" + gettext("Logons Today") + ", ~" + gettext("Yesterday") + ", ~" + gettext("Sub-board") + ", ~@All@, " + gettext("or") + " [~@Quit@]: ");
	var key = console.getkeys("LSY\r" + console.all_key + console.quit_key, 0);
	console.cmd_keys = "";
	switch(key) {
	case 'L':
		bbs.list_logons();
		break;
	case 'Y':
		bbs.exec("?logonlist -y");
		break;
	case 'S':
		bbs.list_users(UL_SUB);
		break;
	case console.all_key:
		bbs.list_users(UL_ALL);
		break;
	}
}

function list_files()
{
	var result = bbs.list_files();
	if(result < 0)
		return;
	if(result == 0)
		console.print(bbs.text(bbs.text.EmptyDir));
	else
		console.print(format(bbs.text(bbs.text.NFilesListed), result));
}

function view_file_info(mode, filespec)
{
	var str=filespec || bbs.get_filespec();
	if(!str)
		return;
	if(!bbs.list_file_info(file_area.lib_list[bbs.curlib].dir_list[bbs.curdir].number, str, mode) && str != '*') {
		var s=0;
		var found=false;
		console.putmsg(bbs.text(bbs.text.SearchingAllDirs));
		for(var i=0; i<file_area.lib_list[bbs.curlib].dir_list.length; i++) {
			if(i!=bbs.curdir &&
					(s=bbs.list_file_info(file_area.lib_list[bbs.curlib].dir_list[i].number, str, mode))!=0) {
				found=true;
				if(s==-1 || (str.indexOf('?')==-1 && str.indexOf('*')==-1)) {
					return;
				}
			}
			if(console.aborted)
				return;
		}
		console.putmsg(bbs.text(bbs.text.SearchingAllLibs));
		for(var i=0; i<file_area.lib_list.length; i++) {
			if(i==bbs.curlib)
				continue;
			for(var j=0; j<file_area.lib_list[i].dir_list.length; j++) {
				if((s=bbs.list_file_info(file_area.lib_list[i].dir_list[j].number, str, mode))!=0) {
					found=true;
					if(s==-1 || (str.indexOf('?')==-1 && str.indexOf('*')==-1)) {
						return;
					}
				}
				if(console.aborted)
					return;
			}
		}
		if(!found)
			console.putmsg(bbs.text(bbs.text.FileNotFound));
	}
}

function view_files(filespec)
{
	var str=filespec || bbs.get_filespec();
	if(!str)
		return;
	if(!bbs.list_files(file_area.lib_list[bbs.curlib].dir_list[bbs.curdir].number, str, FL_VIEW) && str != '*') {
		console.putmsg(bbs.text(bbs.text.SearchingAllDirs));
		for(var i=0; i<file_area.lib_list[bbs.curlib].dir_list.length; i++) {
			if(i==bbs.curdir)
				continue;
			if(bbs.list_files(file_area.lib_list[bbs.curlib].dir_list[i].number, str, FL_VIEW))
				break;
			if(console.aborted)
				return;
		}
		if(i<file_area.lib_list[bbs.curlib].dir_list.length)
			return;
		console.putmsg(bbs.text(bbs.text.SearchingAllLibs));
		for(var i=0; i<file_area.lib_list.length; i++) {
			if(i==bbs.curlib)
				continue;
			for(var j=0; j<file_area.lib_list[i].dir_list.length; j++) {
				if(bbs.list_files(file_area.lib_list[i].dir_list[j].number, str, FL_VIEW))
					return;
				if(console.aborted)
					return;
			}
		}
		console.putmsg(bbs.text(bbs.text.FileNotFound));
	}
}

function sub_up()
{
	if(bbs.cursub == msg_area.grp_list[bbs.curgrp].sub_list.length - 1)
		bbs.cursub = 0;
	else
		bbs.cursub++;
}

function sub_down()
{
	if(bbs.cursub == 0)
		bbs.cursub = msg_area.grp_list[bbs.curgrp].sub_list.length - 1;
	else
		bbs.cursub--;
}

function grp_up()
{
	if(bbs.curgrp == msg_area.grp_list.length - 1)
		bbs.curgrp = 0;
	else
		bbs.curgrp++;
}

function grp_down()
{
	if(bbs.curgrp == 0)
		bbs.curgrp = msg_area.grp_list.length - 1;
	else
		bbs.curgrp--;
}

function dir_up()
{
	if(bbs.curdir == file_area.lib_list[bbs.curlib].dir_list.length - 1)
		bbs.curdir = 0;
	else
		bbs.curdir++;
}

function dir_down()
{
	if(bbs.curdir == 0)
		bbs.curdir = file_area.lib_list[bbs.curlib].dir_list.length - 1;
	else
		bbs.curdir--;
}

function lib_up()
{
	if(bbs.curlib == file_area.lib_list.length - 1)
		bbs.curlib = 0;
	else
		bbs.curlib++;
}

function lib_down()
{
	if(bbs.curlib == 0)
		bbs.curlib = file_area.lib_list.length - 1;
	else
		bbs.curlib--;
}

function logoff(fast)
{
	if(bbs.batch_dnload_total) {
		var prompt = bbs.text(bbs.text.DownloadBatchQ);
		if(prompt.length) {
			if(console.yesno(prompt)) {
				bbs.batch_download();
				return false; // hang-up is handled in bbs.batch_download()
			}
			// No blank line between this prompt and the one just answered
			prompt = bbs.text(bbs.text.ClearDownloadQueueQ).replace(/^(\r\n|\x01\?)+/, "");
			if(!console.noyes(prompt))
				if(bbs.batch_clear(/* upload_queue */false))
					console.putmsg(bbs.text(bbs.text.DownloadQueueCleared));
				else
					alert(gettext("Failed to clear batch download queue!"));
		}
	}
	if(fast) {
		bbs.hangup(/* keep_sftp: */true);
		return true;
	}
	return bbs.logoff(/* prompt: */true);
}

function upload_file()
{
	bbs.menu("upload", P_NOERROR);
	var i=0xffff;	/* INVALID_DIR */
	if(usrlibs) {
		i = file_area.lib_list[bbs.curlib].dir_list[bbs.curdir].number;
		if(file_area.upload_dir != undefined
			&& !file_area.lib_list[bbs.curlib].dir_list[bbs.curdir].can_upload)
			i = file_area.upload_dir.number;
	}
	else {
		if(file_area.upload_dir != undefined)
			i = file_area.upload_dir.number;
	}
	console.newline();
	console.print(bbs.text(bbs.text.Filename));
	var fname = console.getstr(file_area.max_filename_length, K_TRIM);
	if(fname)
		bbs.upload_file(i, fname);
	else if(!console.aborted
		&& (file_area.upload_dir !== undefined || bbs.batch_upload_total)
		&& confirm("\r\n" + gettext("Start batch upload")))
		bbs.batch_upload();
}

function upload_user_file()
{
	if(file_area.user_dir == undefined)
		console.print(bbs.text(bbs.text.NoUserDir));
	else
		bbs.upload_file(file_area.user_dir.number);
}

function upload_sysop_file()
{
	if(file_area.sysop_dir == undefined)
		console.print(bbs.text(bbs.text.NoSysopDir));
	else
		bbs.upload_file(file_area.sysop_dir.number);
}

function download_files()
{
	if(bbs.batch_dnload_total && console.yesno(bbs.text(bbs.text.DownloadBatchQ))) {
		bbs.batch_download();
		return;
	}

	view_file_info(FI_DOWNLOAD);
}

function download_user_files()
{
	if(file_area.user_dir == undefined)
		console.print(bbs.text(bbs.text.NoUserDir));
	else {
		if(!bbs.list_file_info(file_area.user_dir.number, FI_USERXFER))
			console.print(bbs.text(bbs.text.NoFilesForYou));
	}
}

// From email_sec.js
function send_email(name, wm_mode)
{
	if(!name) {
		console.putmsg(bbs.text(bbs.text.Email));
		name = console.getstr(40, K_TRIM);
		if(!name)
			return false;
	}
	if(name.indexOf('@') > 0)
		return bbs.netmail(name, wm_mode);
	var number = bbs.finduser(name);
	if(console.aborted)
		return false;
	if(!number)
		number = system.matchuser(name);
	if(!number && (msg_area.settings&MM_REALNAME))
		number = system.matchuserdata(U_NAME, name);
	if(number)
		return bbs.email(number, wm_mode || WM_NONE);
	console.putmsg(bbs.text(bbs.text.UnknownUser));
	return false;
}

// From email_sec.js
var NetmailAddressHistoryLength = 10;
function send_netmail(addr, wm_mode)
{
	var userprops = bbs.mods.userprops || load(bbs.mods.userprops = {}, "userprops.js");
	var netmail = msg_area.fido_netmail_settings | msg_area.inet_netmail_settings;
	const ini_section = "netmail sent";
	console.crlf();
	wm_mode = wm_mode || WM_NONE;
	if(!(wm_mode & WM_FILE) && (netmail&NMAIL_FILE) && !console.noyes(gettext("Attach a file")))
		wm_mode |= WM_FILE;
	if(console.aborted)
		return false;
	var addr_list = userprops.get(ini_section, "address", []) || [];
	if(!addr) {
		console.putmsg(bbs.text(bbs.text.EnterNetMailAddress));
		addr = console.getstr(256, K_LINE | K_TRIM, addr_list);
		if(!addr || console.aborted)
			return false;
	}
	if(bbs.netmail(addr.split(','), wm_mode)) {
		var addr_idx = addr_list.indexOf(addr);
		if(addr_idx >= 0)
			addr_list.splice(addr_idx, 1);
		addr_list.unshift(addr);
		if(addr_list.length > NetmailAddressHistoryLength)
			addr_list.length = NetmailAddressHistoryLength;
		userprops.set(ini_section, "address", addr_list);
		userprops.set(ini_section, "localtime", new Date().toString());
		return true;
	}
	return false;
}

function send_feedback(wm_mode)
{
	return bbs.email(/* user # */1, wm_mode || WM_NONE, bbs.text(bbs.text.ReFeedback));
}

function page_sysop()
{
	if(!bbs.page_sysop()
		&& !deny(format(bbs.text(bbs.text.ChatWithGuruInsteadQ), system.guru || "The Guru")))
		bbs.page_guru();
}

// From default.js
function menu_loop()
{
	var bar = new (load({}, "menubar.js").MenuBar)();
	var lightbar = false;	// the menu on the screen has lightbar (@BAR) items
	var menu_shown = false;	// an expert user's '?' just displayed the menu
	var bar_file;			// the menu file the bar's remembered item belongs to
	var last_str_cmd = "";
	var last_action = menu.node_action;	// No "enter" event for the initial menu

	// Returns whether the menu has lightbar items
	function show_menu()
	{
		if (menu.cls)
			console.clear();
		if(bar_file !== menu.file) {	// another menu: start at its first item
			bar_file = menu.file;
			bar.cmd = undefined;
		}
		bbs.menu(menu.file);
		return bar.refresh() > 0;
	}

	// The menu-display/command-prompt loop
	while(bbs.online && !js.terminated) {
		if(menu.node_action !== last_action) {
			last_action = menu.node_action;
			var key = section_key[menu.node_action];
			if(key) {
				if(options[key + "_sound"])
					console.play_sound(options[key + "_sound"]);
				if(options[key + "_music"])
					console.play_music(options[key + "_music"]);
				if(options[key + "_enter"])
					eval(options[key + "_enter"]);
			}
		}
		lightbar = menu_shown;
		menu_shown = false;
		if(!(user.settings & USER_EXPERT)) {
			lightbar = show_menu();
		}
		if (menu.node_action !== undefined)
			bbs.node_action = menu.node_action;
		bbs.nodesync();
		eval(menu.eval);
		console.newline();
		console.aborted = false;
		// Printed (not putmsg) so the prompt word-wraps as it is displayed
		console.print(menu.prompt, P_ATCODES | P_WORDWRAP | P_SAVEATR);
		var cmd;
		if(lightbar) {	// the arrow keys and Tab move the highlight, Enter chooses it
			cmd = bar.getkey(undefined, K_UPPER);
		} else
			cmd = console.getkey(K_UPPER);
		// A long string command scrolls on the rest of the line, or on the next
		// line when the prompt has left little room (e.g. on a 40-column screen)
		if(cmd == ';' && console.screen_columns - console.current_column <= 20)
			console.newline();
		if(cmd > ' ')
			console.print(cmd);
		if(cmd == ';') {
			cmd = console.getstr(100);
			if(cmd == '!')
				cmd = last_str_cmd;
			load({}, "str_cmds.js", cmd);
			last_str_cmd = cmd;
			continue;
		}
		if(cmd == '/') {
			cmd = console.getkey(K_UPPER);
			console.print(cmd);
			if(cmd >= '1' && cmd <= '9' && typeof menu.slash_num_input == "function") {
				menu.slash_num_input(cmd);
				continue;
			}
			cmd = '/' + cmd;
		}
		if(cmd >= '1' && cmd <= '9' && typeof menu.num_input == "function") {
			menu.num_input(cmd);
			continue;
		}
		if(cmd > ' ') {
			bbs.log_key(cmd, /* comma: */true);
		}
		if(menu.nav[cmd]) {
			if(menu.nav[cmd].eval)
				eval(menu.nav[cmd].eval);
			continue;
		}
		console.newline();
		console.line_counter = 0;
		if(cmd == help_key) {
			if(user.settings & USER_EXPERT) {
				menu_shown = show_menu();
			}
			continue;
		}
		var menu_cmd = menu.command[cmd];
		if(!menu_cmd) {
			console.print("\r\n\x01c\x01h" + gettext("Unrecognized command."));
			if(user.settings & USER_EXPERT)
				console.print("  " + gettext("Hit") + " '\x01i" + help_key + "\x01n\x01c\x01h' " + gettext("for a menu."));
			console.print("  " + gettext("Type \x01y;help\x01c for more commands."));
			console.newline();
			continue;
		}
		if(menu_cmd.ars === undefined || bbs.compare_ars(menu_cmd.ars)) {
			if(menu_cmd.msg)
				console.putmsg(menu_cmd.msg, P_WORDWRAP);
			if(menu_cmd.eval)
				eval(menu_cmd.eval);
			if(menu_cmd.exec) {
				var script = system.mods_dir + menu_cmd.exec;
				if(!file_exists(script))
					script = system.exec_dir + menu_cmd.exec;
				if(menu_cmd.args)
					js.exec.apply(null, [script, {}].concat(menu_cmd.args));
				else
					js.exec(script, {});
			}
		}
		else if(menu_cmd.err)
			console.print(menu_cmd.err);
	}
}

this;
