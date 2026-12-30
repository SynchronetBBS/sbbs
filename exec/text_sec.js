// [General] Text File Section ("G-Files")
// Replacement for Baja TEXT_FILE_SECTION and JS bbs.text_sec() functions
// Ported from src/sbbs3/text_sec.cpp

"use strict";

require("text.js", 'TextSectionLstHdr');
require("nodedefs.js", 'NODE_RTXT');
require("cga_defs.js", 'LIGHTGRAY');
require("sbbsdefs.js", 'P_CPM_EOF');
require("select_item.js", "select_item");
require("attr_option.js", "attr_options");
require("gettext.js", "gettext");

// modopts.ini [text_sec] options:
// - selected_item_prefix, unselected_item_prefix: what marks the default item
//   of a list (and what takes its place before the other items)
// - selected_item_attr: the default item's highlighted name's colors, as
//   attribute letters (e.g. "WH4")
// - more_fmt: the indicator shown when a list doesn't fit on the screen
// - glint: the color (attribute letters) of the highlight that sweeps across
//   the highlighted name, or false for none (default: the glint color of
//   attr.ini, none when that is blank)
// Without any of the first three, no default item is marked and the
// navigation keys only scroll a list that is longer than the screen.
var options = attr_options(load("modopts.js", "text_sec", {}));
var marked = options.selected_item_prefix !== undefined
	|| options.unselected_item_prefix !== undefined
	|| Boolean(options.selected_item_attr);

var file_cnf = new File(system.ctrl_dir + "file.ini");
if(!file_cnf.open('r')) {
	alert("Error opening " + file_cnf.name);
	exit(0);
}

function txtsec_data(sec)
{
	return system.data_dir + "text/" + sec.code.toLowerCase();
}

function get_fpath(sec, fname)
{
	var path = file_getcase(txtsec_data(sec) + "/" + fname);
	if(!path)
		path = file_getcase(bbs.cmdstr(fname));
	if(!path)
		path = txtsec_data(sec) + "/" + file_getname(fname);
	return path;
}

function read_list(sec)
{
	var f = new File(txtsec_data(sec) + ".ini");
	if(!f.open("r"))
		return [];
	var list = f.iniGetAllObjects();
	f.close();
	return list;
}

// A section-wide setting, from the root section of the section's .ini file
function read_setting(sec, key, dflt)
{
	var f = new File(txtsec_data(sec) + ".ini");
	if(!f.open("r"))
		return dflt;
	var value = f.iniGetValue(null, key, dflt);
	f.close();
	return value;
}

function read_mode(sec)
{
	return read_setting(sec, "mode", "P_CPM_EOF");
}

function read_cols(sec)
{
	return read_setting(sec, "cols", undefined);
}

// The speed files are displayed at, in bits per second (0 = unlimited)
function read_bps(sec)
{
	return read_setting(sec, "bps", 0);
}

// The pause after each line, in milliseconds, when "bps" isn't set or the
// terminal can't change its output rate (0 = none)
function read_line_delay(sec)
{
	return read_setting(sec, "line_delay", 0);
}

// A usable line delay from a setting or what was typed: 0 to 9999
function line_delay(ms)
{
	return Math.max(0, Math.min(parseInt(ms, 10) || 0, 9999));
}

// The rates a terminal can be asked to display at (see console.output_rate)
var output_rates = [300, 600, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 76800, 115200];

// The fastest of those rates that doesn't exceed 'bps', or 0 for unlimited
function output_rate(bps)
{
	bps = parseInt(bps, 10) || 0;
	if(bps <= 0)
		return 0;
	var rate = output_rates[0];
	for(var i = 0; i < output_rates.length && output_rates[i] <= bps; i++)
		rate = output_rates[i];
	return rate;
}

// Display a file (or its last 'tail' lines), at 'bps' when that isn't 0 and
// the terminal can change its output rate, else pausing 'delay' milliseconds
// after each line. Returns the output rate to pass to restore_rate().
function display_file(path, mode, cols, bps, delay, tail)
{
	var rate = output_rate(bps);
	var saved_rate = console.output_rate;
	var saved_delay = console.line_delay;
	if(rate)
		console.output_rate = rate;
	delay = line_delay(delay);
	// The rate reads back as 0 when the terminal can't change it
	if(delay && (!rate || console.output_rate != rate))
		console.line_delay = delay;
	if(tail)
		console.printtail(path, tail, mode, cols);
	else
		console.printfile(path, mode, cols);
	console.line_delay = saved_delay;
	return rate ? saved_rate : undefined;
}

// Call after the pause that follows a file, not before: a slow terminal can
// still be displaying the file then, and Ctrl-C discards what's queued for it,
// which would include the change of rate
function restore_rate(rate)
{
	if(rate !== undefined)
		console.output_rate = rate;
}

// After a file is read, the next one is the default (what Enter reads)
function read_auto_advance(sec)
{
	return read_setting(sec, "auto_advance", false);
}

// Set (or, with undefined, remove) a section-wide setting, leaving the rest
// of the section's .ini file as it is
function write_setting(sec, key, value)
{
	var f = new File(txtsec_data(sec) + ".ini");
	if(!f.open(f.exists ? 'r+':'w+'))
		return false;
	var result = value === undefined ? f.iniRemoveKey(null, key) : f.iniSetValue(null, key, value);
	f.close();
	return result;
}

// The display mode flags the Configure command offers by name (inverted: the
// flag set shows as "No")
var mode_flags = [
	{ name: "P_OPENCLOSE", value: P_OPENCLOSE, desc: "Read the whole file first (needed for @BOX@)", id: "mode_openclose" },
	{ name: "P_SEEK", value: P_SEEK, desc: "Allow paging and search", id: "mode_seek" },
	{ name: "P_NOATCODES", value: P_NOATCODES, desc: "Process @-codes", id: "mode_atcodes", inverted: true },
	{ name: "P_AUTO_UTF8", value: P_AUTO_UTF8, desc: "Auto-detect UTF-8", id: "mode_auto_utf8" },
	{ name: "P_WORDWRAP", value: P_WORDWRAP, desc: "Word-wrap long lines", id: "mode_wordwrap" },
	{ name: "P_CPM_EOF", value: P_CPM_EOF, desc: "Stop at Ctrl-Z (end-of-file)", id: "mode_cpm_eof" },
	{ name: "P_NOPAUSE", value: P_NOPAUSE, desc: "Pause at each screenful", id: "mode_pause", inverted: true }
];

// A mode expression (e.g. "P_OPENCLOSE|P_CPM_EOF") split into the flags
// offered by name and the parts that aren't, which are kept as they are
function parse_mode(expr)
{
	var mode = { flags: 0, other: [] };
	var parts = String(expr).split("|");
	for(var i = 0; i < parts.length; i++) {
		var part = parts[i].trim();
		if(!part || part == "P_NONE")
			continue;
		var known = false;
		for(var j = 0; j < mode_flags.length && !known; j++) {
			if(part == mode_flags[j].name) {
				mode.flags |= mode_flags[j].value;
				known = true;
			}
		}
		if(!known && /^(0x[0-9a-f]+|[0-9]+)$/i.test(part)) {
			var num = parseInt(part);
			for(var j = 0; j < mode_flags.length; j++) {
				var bit = mode_flags[j].value;
				if(num & bit) {
					mode.flags |= bit;
					num &= ~bit;
				}
			}
			if(num)
				mode.other.push(String(num));
			known = true;
		}
		if(!known)
			mode.other.push(part);
	}
	return mode;
}

function mode_expr(mode)
{
	var parts = [];
	for(var i = 0; i < mode_flags.length; i++) {
		if(mode.flags & mode_flags[i].value)
			parts.push(mode_flags[i].name);
	}
	parts = parts.concat(mode.other);
	return parts.length ? parts.join("|") : "P_NONE";
}

// Sysop command: view and change the section-wide display settings
function configure(sec)
{
	var dflt_mode = "P_CPM_EOF";
	while(bbs.online) {
		var expr = String(read_mode(sec));
		var mode = parse_mode(expr);
		var cols = parseInt(read_cols(sec), 10) || 0;
		var bps = output_rate(read_bps(sec));
		var delay = line_delay(read_line_delay(sec));
		var auto_advance = Boolean(read_auto_advance(sec));
		var n = 0;
		console.aborted = false;
		console.clear(LIGHTGRAY);
		console.print("\x01y\x01h" + format(gettext("%s Display Settings", "configure_hdr"), sec.name) + "\r\n\r\n");
		var show = function(desc, value) {
			console.print(format("\x01h\x01w%2d\x01n\x01g: \x01n%-46s\x01h%s\r\n", ++n, desc, value));
		};
		for(var i = 0; i < mode_flags.length; i++) {
			var set = (mode.flags & mode_flags[i].value) != 0;
			show(gettext(mode_flags[i].desc, mode_flags[i].id)
				, bbs.text(set != Boolean(mode_flags[i].inverted) ? Yes : No));
		}
		show(gettext("Screen columns the files are formatted for", "configure_cols")
			, cols ? cols : gettext("Any", "configure_cols_any"));
		show(gettext("Display speed (bits per second)", "configure_bps")
			, bps ? bps : gettext("Unlimited", "configure_bps_unlimited"));
		show(gettext("Line delay in ms (when speed isn't in effect)", "configure_line_delay")
			, delay ? delay : gettext("None", "configure_line_delay_none"));
		show(gettext("Next file becomes the default after reading", "configure_auto_advance")
			, bbs.text(auto_advance ? Yes : No));
		if(mode.other.length)
			console.print("\x01n    " + format(gettext("Other display mode flags: %s", "configure_other"), mode.other.join("|")) + "\r\n");
		console.mnemonics(bbs.text(WhichTextFile));
		var i = console.getnum(n);
		if(i < 1 || console.aborted)
			break;
		i--;
		if(i < mode_flags.length) {
			mode.flags ^= mode_flags[i].value;
			// A whole file read at once isn't paged by line, so these exclude each other
			if(mode_flags[i].name == "P_OPENCLOSE" && (mode.flags & P_OPENCLOSE))
				mode.flags &= ~P_SEEK;
			else if(mode_flags[i].name == "P_SEEK" && (mode.flags & P_SEEK))
				mode.flags &= ~P_OPENCLOSE;
			var new_expr = mode_expr(mode);
			if(new_expr != expr)
				write_setting(sec, "mode", new_expr == dflt_mode ? undefined : new_expr);
		} else if(i == mode_flags.length) {
			console.print("\r\n" + gettext("Columns (0 = any): ", "configure_cols_prompt"));
			var str = console.getstr(String(cols), 3, K_NUMBER|K_EDIT|K_AUTODEL|K_LINE);
			if(console.aborted || str === "")
				continue;
			var val = Math.min(parseInt(str, 10) || 0, 999);
			if(val != cols)
				write_setting(sec, "cols", val ? val : undefined);
		} else if(i == mode_flags.length + 1) {
			console.print("\r\n" + gettext("Bits per second, 300 to 115200 (0 = unlimited): ", "configure_bps_prompt"));
			var str = console.getstr(String(bps), 6, K_NUMBER|K_EDIT|K_AUTODEL|K_LINE);
			if(console.aborted || str === "")
				continue;
			var val = output_rate(str);
			if(val != bps)
				write_setting(sec, "bps", val ? val : undefined);
		} else if(i == mode_flags.length + 2) {
			console.print("\r\n" + gettext("Milliseconds after each line (0 = none): ", "configure_line_delay_prompt"));
			var str = console.getstr(String(delay), 4, K_NUMBER|K_EDIT|K_AUTODEL|K_LINE);
			if(console.aborted || str === "")
				continue;
			var val = line_delay(str);
			if(val != delay)
				write_setting(sec, "line_delay", val ? val : undefined);
		} else
			write_setting(sec, "auto_advance", auto_advance ? undefined : true);
	}
	console.aborted = false;
}

function write_list(sec, list)
{
	var f = new File(txtsec_data(sec) + ".ini");
	if(!f.open(f.exists ? 'r+':'w+'))
		return false;
	f.iniRemoveSections();
	f.iniSetAllObjects(list);
	f.close();
	return true;
}

function item_prefix(is_default)
{
	var prefix = is_default ? options.selected_item_prefix : options.unselected_item_prefix;
	return prefix === undefined ? "" : prefix;
}

function prefix_width()
{
	return Math.max(strip_ctrl(item_prefix(true)).length, strip_ctrl(item_prefix(false)).length);
}

// The widest name (or description) in a list, as far as fits on a line
// after the item's prefix and number
function widest_name(list, prop)
{
	var max = Math.max(console.screen_columns - prefix_width() - 6, 1);
	var widest = 0;
	for(var i = 0; i < list.length; i++)
		widest = Math.max(widest, Math.min(String(list[i][prop]).length, max));
	return widest;
}

// The default item's name is padded to the list's widest and highlighted,
// but only when the text.dat format displays it with a plain %s, so that a
// customized format is never misaligned
function item_name(fmt, name, widest, is_default)
{
	if(!is_default || !options.selected_item_attr || fmt.indexOf("%s") < 0)
		return name;
	return options.selected_item_attr + format("%-*s", widest, String(name).substr(0, widest)) + "\x01n";
}

// Enter completes a clicked number that could be the start of a longer one
function add_hotspot(num, count)
{
	console.add_hotspot(num * 10 <= count ? num + "\r" : num);
}

function item_str(fmt, num, name, widest, is_default)
{
	// select_item() ends the line
	return format(fmt, num, item_name(fmt, name, widest, is_default)).replace(/[\r\n]+$/, "");
}

function show_menu(name)
{
	if(!bbs.menu_exists(name))
		return false;
	bbs.menu(name);
	return true;
}

var usrsec = [];
var txtsec = file_cnf.iniGetAllObjects("code", "text:");
file_cnf.close();
for(var i in txtsec) {
	if(bbs.compare_ars(txtsec[i].ars))
		usrsec.push(txtsec[i]);
}
if(!usrsec.length) {
	console.print(bbs.text(NoTextSections));
	exit();
}
bbs.node_action = NODE_RTXT;
var cursec = 0;
var sec_widest = widest_name(usrsec, "name");
while(bbs.online) {
	console.aborted = false;
	bbs.nodesync();
	// A menu file displayed in place of the list can't mark a default item
	var sec_marked = marked && !bbs.menu_exists("text_sec");
	cursec = select_item({
		count: usrsec.length,
		current: sec_marked ? cursec : -1,
		no_default: !sec_marked,
		header: bbs.text(TextSectionLstHdr),
		prompt: function() { return bbs.text(WhichTextSection); },
		print_item: function(i, is_default, redraw) {
			console.print(item_prefix(is_default));
			if(i<9) console.print(' ');
			if(!redraw)
				add_hotspot(i + 1, usrsec.length);
			select_item_print(item_str(bbs.text(TextSectionLstFmt), i + 1, usrsec[i].name, sec_widest, is_default)
				, is_default && options.selected_item_attr, P_NONE, options.glint);
		},
		search: function(i) { return usrsec[i].name; },
		menu: function() { return show_menu("text_sec"); },
		more_fmt: options.more_fmt,
		more_indent: prefix_width() + 1
	});
	if(cursec < 0)	// Quit
		break;
	var curfile = 0;
	while(bbs.online) {
		var prev;
		var list = read_list(usrsec[cursec]);
		var menu = "text" + (cursec + 1);
		var cmd;
		var selected = -1;	// the highlighted item when a command key was hit
		console.aborted = false;
		var keys = user.is_sysop ? "?AREDC" : "?";
		console.cmd_keys = keys;
		bbs.nodesync();
		if(list.length < 1) {	// nothing to select from
			if(!show_menu(menu))
				console.print(format(bbs.text(TextFilesLstHdr), usrsec[cursec].name));
			console.mnemonics(bbs.text(user.is_sysop ? WhichTextFileSysop : WhichTextFile));
			cmd = console.getkeys(console.quit_key + keys, 0);
		} else {
			var file_marked = marked && !bbs.menu_exists(menu);
			var file_widest = widest_name(list, "desc");
			var sel = {
				count: list.length,
				current: file_marked ? Math.min(curfile, list.length - 1) : -1,
				no_default: !file_marked,
				keys: keys,
				header: format(bbs.text(TextFilesLstHdr), usrsec[cursec].name),
				prompt: function() { return bbs.text(user.is_sysop ? WhichTextFileSysop : WhichTextFile); },
				print_item: function(i, is_default, redraw) {
					console.print(item_prefix(is_default));
					if(!redraw)
						add_hotspot(i + 1, list.length);
					select_item_print(item_str(bbs.text(TextFilesLstFmt), i + 1, list[i].desc, file_widest, is_default)
						, is_default && options.selected_item_attr, P_NONE, options.glint);
				},
				search: function(i) { return [list[i].desc, file_getname(list[i].name)]; },
				menu: function() { return show_menu(menu); },
				more_fmt: options.more_fmt,
				more_indent: prefix_width() + 1
			};
			cmd = select_item(sel);
			if(cmd === -1)	// Quit
				break;
			if(cmd === -2)	// Enter, with no default item
				cmd = "";
			else if(typeof cmd == "number")
				cmd++;
			else {
				curfile = sel.current;
				if(file_marked)	// else nothing shows which item is selected
					selected = sel.current;
			}
		}
		if(cmd == console.quit_key || (!cmd && !prev))
			break;
		switch(cmd) {
			case 'C':
				configure(usrsec[cursec]);
				break;
			case 'D':
				print(lfexpand(JSON.stringify(list, null, 4)));
				break;
			case 'A':
			{	
				var i = 0;
				if(list.length) {
					console.print(bbs.text(AddTextFileBeforeWhich));
					i = console.getnum(list.length + 1, list.length + 2);
					if(i < 1)
						break;
					i--;
				}
				var fname = '';
				var files = directory(backslash(txtsec_data(usrsec[cursec])) + "*");
				for(var f = 0; f < files.length; f++) {
					var match = false;
					for(var j = 0; j < list.length && !match; j++) {
						if(file_getname(list[j].name) == file_getname(files[f]))
							match = true;
					}
					if(!match) {
						fname = file_getname(files[f]);
						break;
					}
				}
				console.print(format(bbs.text(AddTextFilePath)
					,system.data_dir, usrsec[cursec].code.toLowerCase()));
				fname = console.getstr(fname, 128, K_EDIT|K_LINE|K_TRIM);
				if(!fname || console.aborted)
					break;
				var path = fname;
				if(!file_exists(path))
					path = backslash(txtsec_data(usrsec[cursec])) + fname;
				if(!file_exists(path)) {
					console.print(format(bbs.text(FileDoesNotExist), path));
					if(confirm(gettext("Create it")))
						if(!(console.editfile(path)))
							break;
				}
				restore_rate(display_file(path, eval(read_mode(usrsec[cursec])), read_cols(usrsec[cursec])
					, read_bps(usrsec[cursec]), read_line_delay(usrsec[cursec])));
				console.crlf();
				console.print(bbs.text(AddTextFileDesc));
				var desc = console.getstr(file_getname(path), 70, K_EDIT|K_LINE|K_TRIM|K_AUTODEL);
				if(!desc || console.aborted)
					break;
				list.splice(i, 0, { name: path, desc: desc });
				write_list(usrsec[cursec], list);
				break;
			}
			case 'R':
				var i = selected;
				if(i >= 0) {
					if(console.noyes(format(gettext("Remove %s", "remove_file"), list[i].desc)))
						break;
				} else {
					console.putmsg(bbs.text(RemoveWhichTextFile));
					i = console.getnum(list.length);
					if(i < 1)
						break;
					i--;
				}
				var fpath = get_fpath(usrsec[cursec], list[i].name);
				list.splice(i, 1);
				if(write_list(usrsec[cursec], list) == true) {
					if(file_exists(fpath) && !console.noyes(format(bbs.text(DeleteTextFileQ), fpath)))
						file_remove(fpath);
				}
				break;
			case 'E':
				var i = selected;
				if(i < 0) {
					console.putmsg(bbs.text(EditWhichTextFile));
					i = console.getnum(list.length);
					if(i < 1)
						break;
					i--;
				}
				console.print(gettext(bbs.text(AddTextFileDesc), "file_desc"));
				{
					var str = console.getstr(list[i].desc, 75, K_EDIT|K_LINE|K_AUTODEL|K_TRIM);
					if(str && !console.aborted) {
						list[i].desc = str;
						write_list(usrsec[cursec], list);
					}
				}
				var fpath = get_fpath(usrsec[cursec], list[i].name);
				if(!console.aborted
					&& !console.noyes(format(gettext("Edit %s", "edit_file"), fpath)))
					console.editfile(fpath);
				break;
			default:
				if(!cmd && typeof(prev) == "number")
					cmd = prev + 1;
				if(typeof(cmd) == "number" && cmd <= list.length) {
					if(read_auto_advance(usrsec[cursec])) {
						prev = cmd;
						curfile = cmd;	// the next file is the new default
					} else
						curfile = cmd - 1;
					cmd--;
					console.attributes = LIGHTGRAY;
					if(list[cmd].ars !== undefined && !bbs.compare_ars(list[cmd].ars)) {
						alert(gettext("Sorry, you can't read that file"));
						break;
					}
					var mode = list[cmd].mode || read_mode(usrsec[cursec]);
					var cols = list[cmd].cols || read_cols(usrsec[cursec]);
					var bps = list[cmd].bps;
					var delay = list[cmd].line_delay;
					// A file's own "bps = 0" is full speed: no section-wide delay either
					if(delay === undefined && (bps === undefined || output_rate(bps)))
						delay = read_line_delay(usrsec[cursec]);
					if(bps === undefined)	// else 0 overrides the section's speed
						bps = read_bps(usrsec[cursec]);
					if(list[cmd].petscii_graphics)
						console.putbyte(142);
					if(console.term_supports(USER_RIP))
						console.write("\x02|*\r\n");
					var fpath = get_fpath(usrsec[cursec], list[cmd].name);
					var saved_rate = display_file(fpath, eval(mode), cols, bps, delay, list[cmd].tail);
					log(LOG_INFO, "read text file: " + fpath);
					console.pause();
					restore_rate(saved_rate);
					if(console.term_supports(USER_RIP))
						console.write("\x02|*\r\n");
				}
				break;
		}
	}
	console.cmd_keys = "";
}
