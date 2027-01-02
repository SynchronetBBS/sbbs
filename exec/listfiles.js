// List Files loadable module: a customizable replacement for the built-in
// file lister (SCFG->System->Loadable Modules->List Files)
// for Synchronet v3.22+

// Invoked by the Terminal Server with arguments:
//   <dir code> <mode (FL_* flags)> [filespec or search expression]
// With no arguments, it lists every file of the user's current directory.
// Exits with the number of files listed, or -1 if the listing was aborted.

// Options: ctrl/modopts/listfiles.ini, overridden for one library by
// listfiles-lib<N>.ini and for one directory by listfiles-<code>.ini. In place
// of a file that doesn't exist, the [listfiles], [listfiles:lib<N>] or
// [listfiles:<code>] section of ctrl/modopts.ini is used

"use strict";

require("sbbsdefs.js", "FL_ULTIME");
require("userdefs.js", "USER_EXTDESC");
require("attrdefs.js", "ATTR_FILENAME");
require("cga_defs.js", "HIGH");
require("text.js", "BoxHdrLib");
require("key_defs.js", "KEY_UP");
require("select_item.js", "select_item");
require("menubar.js", "MenuBar");
load("listfiles_lib.js");

function opt_attr(opts, key, color_index)
{
	if (opts[key])
		return opts[key];
	return listfiles_attr_str(console.color_list[color_index]);
}

// The options for a directory, merged from the global, library and
// directory sections
function dir_options(dir)
{
	function section(name)
	{
		try {
			return load({}, "modopts.js", name);
		} catch (e) {
			return null;
		}
	}
	return attr_options(listfiles_options(listfiles_defaults()
		, section("listfiles")
		, section("listfiles:lib" + (dir.lib_number + 1))
		, section("listfiles:" + dir.code.toLowerCase())));
}

// Context of one directory's listing
function Listing(dir, mode, filespec)
{
	this.dir = dir;
	this.code = dir.code;
	this.lib = file_area.lib_list[dir.lib_index];
	this.mode = mode;
	// As the built-in lister does, a long filespec without wildcards is
	// widened before anything else (so it lists every match, with the
	// full header)
	this.filespec = (mode & FL_FIND) ? filespec : listfiles_widen_filespec(filespec);
	// What to highlight in the descriptions: the search expression's terms
	this.terms = (mode & FL_FIND) && filespec ? listfiles_search_terms(filespec) : [];
	this.opts = null;	// loaded once there are files to list (a scan visits many without)
	this.batch = (user.settings & USER_BATCHFLAG) && !(mode & (FL_EXT | FL_VIEW));
	this.files = [];
	this.total = 0;		// files in the directory (or new), before any search
	this.longest = 0;	// longest filename
}

// Load the files to list: false if there are none or the search expression
// is invalid
Listing.prototype.load = function ()
{
	var since = 0;
	if (this.mode & FL_FIND) {
		if (!this.filespec)	// as the built-in lister does: nothing to find, nothing displayed
			return false;
		try {
			bool_search(this.filespec, "");
		} catch (e) {
			console.print(format(bbs.text(InvalidSearchExpression), e.message || String(e)));
			return false;
		}
	}
	if (this.mode & FL_ULTIME) {
		bbs.last_new_file_time = time();
		since = bbs.new_file_time;
	}
	var fb = new FileBase(this.code);
	if (!fb.open())
		return false;
	var spec = (this.mode & FL_FIND) ? "" : this.filespec;
	var list = fb.get_list(spec || "*", FileBase.DETAIL.EXTENDED, since, /* sort: */ true);
	fb.close();
	if (!list || !list.length)
		return false;
	this.total = list.length;
	for (var i = 0; i < list.length; i++) {
		var f = list[i];
		if (f.name.length > this.longest)
			this.longest = f.name.length;
		if ((this.mode & FL_FIND)
			&& !bool_search(this.filespec, f.name, f.desc || "", f.extdesc || "", f.tags || ""
			, f.author || "", f.author_org || ""))
			continue;
		this.files.push(f);
	}
	if (!this.files.length)
		return false;
	if (!this.opts)
		this.opts = dir_options(this.dir);
	return true;
};

// Whether the full (not short) directory header applies
Listing.prototype.full_header = function ()
{
	return (!this.mode || !(user.settings & USER_EXPERT))
		&& (!this.filespec || /[*?]/.test(this.filespec));
};

// Call fn() with the listed directory as the user's current one, so that
// the @-codes of a header or footer file (@LIB@, @DIR@, @FILES@, etc.)
// describe it, even in a scan of other directories
Listing.prototype.as_current_dir = function (fn)
{
	var lib0 = bbs.curlib;
	var dir0 = bbs.curdir;
	bbs.curlib = this.dir.lib_index;
	var dir_of_lib = bbs.curdir;
	bbs.curdir = this.dir.index;
	try {
		return fn();
	} finally {
		bbs.curdir = dir_of_lib;
		bbs.curlib = lib0;
		bbs.curdir = dir0;
	}
};

// Display the first menu file that exists (of the given candidates)
function show_menu(candidates)
{
	for (var i = 0; i < candidates.length; i++) {
		if (bbs.menu_exists(candidates[i])) {
			bbs.menu(candidates[i]);
			return true;
		}
	}
	return false;
}

// The directory header, followed in the interactive mode by its command keys
// (unless the header was the command keys)
Listing.prototype.show_header = function ()
{
	this.bar_row = undefined;
	if (!this.print_header() && this.interactive)
		this.print_commands();
};

// Print the interactive mode's command keys, noting their row so they (and
// their mouse hotspots and @BAR items) can be redrawn
Listing.prototype.print_commands = function ()
{
	this.bar_row = console.current_row;
	console.putmsg(this.opts.interactive_commands, P_NOPAUSE);
};

// Print the directory header: true if it was (only) the command keys
Listing.prototype.print_header = function ()
{
	var opts = this.opts;
	var libnum = this.dir.lib_index + 1;
	var dirnum = this.dir.index + 1;
	var hdr;

	if (!this.full_header()) {
		if (this.interactive)	// the prompt names the library and directory
			return false;
		console.clearline();
		hdr = format(bbs.text(ShortHdrLib), libnum, this.lib.name);
		console.print(hdr);
		var len = console.strlen(hdr);
		hdr = format(bbs.text(ShortHdrDir), dirnum, this.dir.description);
		console.print(hdr);
		len += console.strlen(hdr);
		console.newline();
		console.print(opt_attr(opts, "hdr_line_attr", ATTR_FILELSTLINE) + repeat(opts.short_hdr_underline, Math.min(len, console.screen_columns - 1)));
		console.newline();
		return false;
	}
	var path = file_getcase(this.dir.data_dir + this.code + ".hdr");
	if (path) {
		this.as_current_dir(function () { console.printfile(path); });
		return false;
	}
	var candidates = listfiles_menu_candidates(this.code, this.dir.lib_number + 1, "head");
	if (this.as_current_dir(function () { return show_menu(candidates); }))
		return false;
	if (user.settings & USER_BATCHFLAG) {
		if (this.interactive)
			this.print_commands();
		else
			console.print(this.batch_commands());
		return true;
	}
	console.clear();
	// The narrow strings (Lib:, Dir:) on a narrow screen, when available
	var narrow = console.screen_columns < 80 && bbs.text(BoxHdrLibNarrow);
	var ids = narrow ? [BoxHdrLibNarrow, BoxHdrDirNarrow, BoxHdrFilesNarrow]
		: [BoxHdrLib, BoxHdrDir, BoxHdrFiles];
	var lines = [
		format(bbs.text(ids[0]), libnum, this.lib.description),
		format(bbs.text(ids[1]), dirnum, this.dir.description),
		format(bbs.text(ids[2]), this.total)
	];
	// The box's borders and padding take 4 columns, and the last column is
	// left blank: a name is shortened for its line to fit in the rest
	var room = console.screen_columns - 5;
	var names = [this.lib.description, this.dir.description];
	for (var i = 0; i < names.length; i++) {
		if (console.strlen(lines[i]) <= room)
			continue;
		var len = room - console.strlen(format(bbs.text(ids[i]), i ? dirnum : libnum, ""));
		lines[i] = format(bbs.text(ids[i]), i ? dirnum : libnum, names[i].substr(0, Math.max(0, len)));
	}
	var text = lines.join("\r\n") + "\r\n";
	var box_attr = opt_attr(opts, "hdr_box_attr", ATTR_FILELSTHDRBOX);
	console.print(box_attr);
	try {
		// Strings (putmsg_boxed() tells its arguments apart by type), in upper case
		console.putmsg_boxed(text, String(opts.hdr_box_style).toUpperCase(), 1, P_NOATCODES
			, String(opts.hdr_box_alignment).toUpperCase(), String(opts.hdr_text_alignment).toUpperCase());
	} catch (e) {	// not a box style or alignment
		log(LOG_WARNING, "listfiles: header box options: " + e);
		console.print(box_attr);
		console.putmsg_boxed(text, "DOUBLE", 1, P_NOATCODES, "LEFT", "LEFT");
	}
	return false;
};

// The batch flagging command keys (the interactive mode's adds Space to tag)
Listing.prototype.batch_commands = function ()
{
	if (!this.interactive)
		return bbs.text(FileListBatchCommands);
	return this.opts.interactive_commands;
};

Listing.prototype.show_tail = function ()
{
	var candidates = listfiles_menu_candidates(this.code, this.dir.lib_number + 1, "tail");
	this.as_current_dir(function () { show_menu(candidates); });
};

function repeat(str, count)
{
	var result = "";
	for (var i = 0; i < count; i++)
		result += str;
	return result;
}

// The extended description to display under/beside a file's line, or null
Listing.prototype.extdesc = function (f)
{
	if (this.no_inline_extdesc || !(user.settings & USER_EXTDESC) || !f.extdesc)
		return null;
	if (strip_ctrl(f.extdesc).replace(/\s+$/, "") === "")
		return null;
	return this.highlight(f.extdesc);
};

// The search expression the files were found with (passed to the file
// information display, for an Extended File Info module to highlight), or
// undefined when not searching
Listing.prototype.search = function ()
{
	return (this.mode & FL_FIND) && this.filespec ? this.filespec : undefined;
};

// 'text' (a description, starting in color 'start_attr', Ctrl-A codes, or
// by default the description color) with what the search expression found
// in it in the found_attr color, by default the color it's in, brightened
// (or dimmed when already bright)
Listing.prototype.highlight = function (text, start_attr)
{
	if (!this.terms.length)
		return text;
	var opts = this.opts;
	var attr = opts.found_attr;
	if (!attr) {
		if (start_attr === undefined)
			start_attr = opts.desc_attr;
		attr = start_attr ? listfiles_apply_attr_codes(start_attr, LIGHTGRAY)
			: console.color_list[ATTR_FILEDESC];
	}
	return listfiles_highlight(text, this.terms, attr);
};

// Read which of the directory's files are in the user's batch download queue
// (none known on a BBS without bbs.batch_dnload_list(), new in v3.22)
Listing.prototype.load_queue = function ()
{
	var entries = (typeof bbs.batch_dnload_list === "function") ? bbs.batch_dnload_list() : null;
	this.queued = listfiles_queued(entries, this.code);
};

// The interactive styles' tag column for file f: tagged, in the batch
// download queue, or neither
Listing.prototype.tag_marker = function (f, tagged)
{
	var opts = this.opts;
	if (tagged)
		return opts.tagged_marker;
	if (this.queued && this.queued[f.name.toLowerCase()])
		return opts.queued_marker;
	return opts.untagged_marker;
};

// The filename column's width: 12, or on screens of 132 columns or more the
// longest filename (up to 64)
Listing.prototype.name_width = function ()
{
	return (this.longest < 12 || console.screen_columns < 132) ? 12 : Math.min(this.longest, 64);
};

// One file's line, as a string of text and Ctrl-A codes, from the template
// 'fmt' (default: line_fmt or line_fmt_nobatch), with optional overrides of
// the module-local code values (e.g. { tag: "*" })
Listing.prototype.file_line = function (f, letter, fmt, overrides)
{
	var opts = this.opts;
	var settings = this.dir.settings;
	var namelen = this.name_width();
	var name_attr_num = console.color_list[ATTR_FILENAME];
	var size_attr_num = console.color_list[ATTR_FILECDT];
	var exists = (f.size !== -1);
	var cost = f.cost || 0;
	if (!exists)
		size_attr_num = console.color_list[ATTR_ERROR];
	else if ((settings & (DIR_FREE | DIR_FCHK)) == (DIR_FREE | DIR_FCHK))
		cost = f.size;

	var values = {
		name: listfiles_format_filename(f.name, namelen),
		name_attr: opt_attr(opts, "name_attr", ATTR_FILENAME),
		flags: (f.extdesc && (this.no_inline_extdesc || !(user.settings & USER_EXTDESC)))
			? opts.extdesc_marker : " ",
		letter: letter || "",
		letter_attr: opts.letter_attr || listfiles_attr_str(name_attr_num ^ HIGH),
		tag_attr: opts.tag_attr || opt_attr(opts, "name_attr", ATTR_FILENAME),
		flags_attr: opts.flags_attr || opt_attr(opts, "name_attr", ATTR_FILENAME),
		size_attr: exists ? opt_attr(opts, "size_attr", ATTR_FILECDT) : listfiles_attr_str(size_attr_num),
		size: listfiles_size_str(cost),
		missing: exists ? " " : opts.missing_marker,
		desc_attr: opt_attr(opts, "desc_attr", ATTR_FILEDESC),
		desc: ""
	};
	if (!cost && !(settings & DIR_FREE)) {
		values.size = bbs.text(FREE);
		values.size_attr = opts.free_attr || listfiles_attr_str(size_attr_num ^ (HIGH | BLINK));
	}
	if (this.extdesc(f) === null) {
		var desc = (f.desc || "").replace(/^\s+/, "");
		if (desc === "")
			values.desc = f.name;
		else
			values.desc = this.highlight(desc);
	}
	for (var key in overrides)
		values[key] = overrides[key];
	var code = this.code;
	if (!fmt)
		fmt = this.batch ? opts.line_fmt : opts.line_fmt_nobatch;
	return listfiles_expand(fmt, values, function (text) {
		return bbs.expand_atcodes(text, f, code);
	});
};

// Display one file: its line (or 'text', if specified) and, beside it, any
// extended description, clipped to 'max_lines' screen lines if specified
Listing.prototype.show_file = function (f, letter, text, max_lines)
{
	console.cond_newline();
	console.print(text === undefined ? this.file_line(f, letter) : text, P_TRUNCATE);
	var ext = this.extdesc(f);
	if (ext === null) {
		console.newline();
		return;
	}
	print_extdesc(ext, max_lines);
};

// Whether an extended description goes on the lines below its file's line,
// at the left margin, rather than beside it (on a screen too narrow for that)
function extdesc_below()
{
	return console.screen_columns < 80;
}

// The screen lines of a file with extended description 'ext' (its line too)
function extdesc_rows(ext)
{
	return listfiles_extdesc_lines(ext).length + (extdesc_below() ? 1 : 0);
}

// Display an extended description beside (indented to) the cursor column,
// or below it on a narrow screen, clipped to 'max_lines' lines if specified.
// Returns the lines displayed.
function print_extdesc(ext, max_lines)
{
	var below = extdesc_below();
	var lines = listfiles_extdesc_lines(ext);
	if (below && max_lines !== undefined)
		max_lines--;
	if (max_lines !== undefined && lines.length > max_lines)
		lines.length = Math.max(1, max_lines);
	if (below) {
		console.newline();
		console.putmsg(lines.join("\r\n"), P_NOATCODES | P_CPM_EOF | P_TRUNCATE | P_AUTO_UTF8);
		return lines.length + 1;
	}
	console.putmsg(lines.join("\r\n"), P_INDENT | P_NOATCODES | P_CPM_EOF | P_TRUNCATE | P_AUTO_UTF8);
	return lines.length;
}

function aborted()
{
	return console.aborted || (bbs.sys_status & SS_ABORT);
}

// The plain (scrolling) listing, and the extended information (FL_EXT) and
// file contents (FL_VIEW) modes. Returns the number of files listed, or -1.
Listing.prototype.list = function ()
{
	if (this.batch) {
		var style = listfiles_style(this.opts.style, true, cursor_capable());
		if (style === "lightbar")	// (no header or footer files)
			return this.list_pages(new LightbarLayout(this));
		var listed = (style === "classic") ? this.list_pages(new ClassicLayout(this)) : this.list_letters();
		if (listed > 0)
			this.show_tail();
		return listed;
	}
	var single = this.filespec && !/[*?]/.test(this.filespec) && !(this.mode & FL_FIND);
	var found = 0;
	for (var i = 0; i < this.files.length; i++) {
		if (aborted())
			return -1;
		var f = this.files[i];
		if (this.mode & (FL_EXT | FL_VIEW)) {
			if (!found)
				console.print("\x01[\x01>");
			// As listfileinfo() does: no newline after each file (the next
			// file's screen is cleared without a pause), and Previous goes
			// back a file
			var result = bbs.view_file_info(this.code, f.name, (this.mode & FL_EXT) ? true : false, this.search());
			if (result === 0)
				return -1;
			// Previous goes back a file: count each file once
			found = Math.max(found, i + 1);
			if (result === -2)
				i = Math.max(i - 1, 0) - 1;
		} else {
			if (!found)
				this.show_header();
			this.show_file(f);
			found++;
		}
		if (aborted())
			return -1;
		if (single)
			break;
	}
	if (found && !(this.mode & (FL_EXT | FL_VIEW)))
		this.show_tail();
	return found;
};

// Batch flagging: result codes of a command, as in the built-in lister
var CMD_QUIT = -1;
var CMD_SKIP = 0;		// skip the rest of the directory
var CMD_NEXT = 1;
var CMD_REDRAW = 2;
var CMD_PREV = 3;

Listing.prototype.can_remove = function ()
{
	return !(user.security.restrictions & UFLAG_R)
		&& (this.dir.is_operator || (user.security.exemptions & UFLAG_R));
};

// Choose a library and directory to move files to: a directory code, or null
Listing.prototype.choose_dest = function ()
{
	var libs = file_area.lib_list;
	function item(fmt, num, desc)
	{
		return format(bbs.text(fmt), num, desc).replace(/\r\n$/, "");
	}
	var lib = select_item({
		count: libs.length,
		current: this.dir.lib_index,
		prompt: function (num) { return format(bbs.text(MoveToLibPrompt), num); },
		print_item: function (i) { console.print(item(MoveToLibLstFmt, i + 1, libs[i].description)); }
	});
	if (lib < 0)
		return null;
	var dirs = libs[lib].dir_list;
	var dir = select_item({
		count: dirs.length,
		current: dirs.length - 1,
		prompt: function (num) { return format(bbs.text(MoveToDirPrompt), num); },
		print_item: function (i) { console.print(item(MoveToDirLstFmt, i + 1, dirs[i].description)); }
	});
	if (dir < 0)
		return null;
	return dirs[dir].code;
};

// Act on a batch flagging command key. 'choose' is a function returning the
// files to act on (an array), or null to prompt again.
// Returns a CMD_* value, or null to prompt again.
Listing.prototype.command = function (ch, choose)
{
	var code = this.code;
	var files, i;

	if (ch === "?") {
		if (!this.interactive || !bbs.menu("listfiles_help", P_NOERROR))
			bbs.menu("batflag");
		if (console.line_counter)
			console.pause();
		return CMD_REDRAW;
	}
	if (ch === console.quit_key || aborted())
		return CMD_QUIT;
	switch (ch) {
		case "S":
			return CMD_SKIP;
		case "P":
		case "-":
			return CMD_PREV;
		case "T":
			user.settings ^= USER_EXTDESC;
			return CMD_REDRAW;
		case "B":
		case "D":
			if (user.security.restrictions & UFLAG_D) {
				console.print(bbs.text(R_Download));
				console.pause();	// (before the redraw)
				return CMD_REDRAW;
			}
			if ((files = choose()) === null)
				return null;
			for (i = 0; i < files.length; i++) {
				if (!bbs.batch_add_file(code, files[i].name))
					this.report_vanished(files[i]);
			}
			if (ch === "D") {	// (not just what was queued before, if none of these files are)
				this.load_queue();
				if (listfiles_any_queued(files, this.queued))
					bbs.batch_download();
			}
			if (console.line_counter)	// (what was added, or why not, before the redraw)
				console.pause();
			console.newline();
			return CMD_REDRAW;
		case "E":
		case "V":
			if ((files = choose()) === null)
				return null;
			for (i = 0; i < files.length; i++) {
				if (bbs.view_file_info(code, files[i].name, ch === "E", this.search()) === 0)
					return CMD_QUIT;
			}
			console.cond_newline();
			return CMD_REDRAW;
		case "R":
		case "M":
			if (!this.can_remove())
				return CMD_NEXT;
			if ((files = choose()) === null)
				return null;
			var remfile = true;
			var remcdt = true;
			var dest = null;
			if (ch === "R") {
				if (console.noyes(bbs.text(RemoveFileQ)))
					return CMD_REDRAW;
				if (this.dir.is_operator) {
					remfile = !console.noyes(bbs.text(DeleteFileQ));
					remcdt = !console.noyes(bbs.text(RemoveCreditsQ));
				}
			} else if ((dest = this.choose_dest()) === null)
				return CMD_REDRAW;
			for (i = 0; i < files.length; i++) {
				var done = (ch === "R")
					? bbs.remove_file(code, files[i].name, remfile, remcdt)
					: bbs.move_file(code, files[i].name, dest);
				if (!done)
					this.report_vanished(files[i]);
			}
			this.reload();
			return CMD_REDRAW;
		case "F":
			if (!this.can_remove())
				return CMD_NEXT;
			if ((files = choose()) === null)
				return null;
			var fixed = 0;
			for (i = 0; i < files.length && bbs.online; i++) {
				console.print(bbs.text(EditDescription));
				var typed = console.getstr(files[i].desc || "", LEN_FDESC, K_LINE | K_EDIT | K_AUTODEL | K_TRIM);
				if (aborted() || !bbs.online) {	// (Ctrl-C: stop fixing, keep listing)
					console.aborted = false;
					bbs.sys_status &= ~SS_ABORT;
					break;
				}
				var desc = listfiles_desc_change(files[i].desc, typed);
				if (desc === null)
					continue;
				if (this.fix_desc(files[i], desc))
					fixed++;
				else
					this.report_vanished(files[i]);
			}
			if (fixed)
				this.reload();
			return CMD_REDRAW;
	}
	return CMD_NEXT;
};

// Save file f's new description, keeping the rest of its stored record: false
// if it could not be saved (e.g. the file is no longer in the directory)
Listing.prototype.fix_desc = function (f, desc)
{
	var fb = new FileBase(this.code);
	if (!fb.open())
		return false;
	var saved = false;
	try {
		var rec = fb.get(f.name, FileBase.DETAIL.EXTENDED);
		// Passing the stored extended description keeps update() from
		// importing a FILE_ID.DIZ into a file that has none
		if (rec)
			saved = fb.update(f.name, { desc: desc, extdesc: rec.extdesc || "" });
	} catch (e) {
		alert(String(e));
	}
	fb.close();
	return saved;
};

// After an action on file f failed: if f is no longer in the directory
// (e.g. another node removed it since it was listed), say so; any other
// failure has already been reported by the action itself
Listing.prototype.report_vanished = function (f)
{
	var fb = new FileBase(this.code);
	if (!fb.open())
		return;
	var listed = fb.get(f.name) !== null;
	fb.close();
	if (!listed)
		console.print(format(bbs.text(FileDoesNotExist), f.name));
};

// Re-read the directory after files were removed or moved
Listing.prototype.reload = function ()
{
	this.files = [];
	this.longest = 0;
	this.load();
};

// The batch flagging prompt (with the number of files on this screen)
Listing.prototype.prompt = function (count, in_place)
{
	if (!in_place)
		console.cond_blankline();
	console.print(format(bbs.text(BatchFlagPrompt)
		, this.dir.lib_index + 1, this.lib.name
		, this.dir.index + 1, this.dir.name
		, count, this.files.length));
};

// Letters, filenames or filespecs typed to pick files of 'page' to act on
function letter_chooser(page)
{
	return function () {
		if (page.length === 1)
			return page;
		console.print(bbs.text(BatchDlFlags));
		var str = console.getstr(26, K_NOCRLF | K_UPPER);
		if (!str) {
			console.clearline();
			return null;
		}
		console.newline();
		var chosen = [];
		for (var c = 0; c < str.length; c++) {
			var rest = str.substr(c);
			if (rest.charAt(0) === "*" || rest.indexOf(".") >= 0) {
				var spec = rest.split(/[ ,]/)[0];
				for (var i = 0; i < page.length; i++) {
					if (wildmatch(page[i].name, spec))
						chosen.push(page[i]);
				}
				break;
			}
			var idx = str.charCodeAt(c) - 65;
			if (idx >= 0 && idx < page.length)
				chosen.push(page[idx]);
		}
		return chosen;
	};
}

// The built-in lister's batch flagging flow: up to 26 files (A-Z) per
// screenful, each followed by the batch flagging prompt
Listing.prototype.list_letters = function ()
{
	var single = this.filespec && !/[*?]/.test(this.filespec) && !(this.mode & FL_FIND);
	var rows = console.screen_rows;
	var found = 0;
	var anchor = 0;		// index of the screen's first file
	var i = 0;
	var page = [];

	while (bbs.online) {
		if (i >= this.files.length && !page.length)
			break;
		if (aborted())
			return -1;
		var full = false;
		if (i < this.files.length) {
			var f = this.files[i];
			if (!found)
				this.show_header();
			else if (!page.length)
				console.print(bbs.text(FileListBatchCommands));
			var ext = this.extdesc(f);
			if (ext !== null && page.length
				&& console.line_counter + extdesc_rows(ext) >= rows - 2) {
				full = true;
			} else {
				if (!page.length)
					anchor = i;
				this.show_file(f, String.fromCharCode(65 + page.length));
				page.push(f);
				found++;
				i++;
				full = single || (page.length === 26) || (console.line_counter >= rows - 2);
			}
		} else
			full = true;
		if (!full)
			continue;
		console.line_counter = 0;
		var result = null;
		while (result === null && bbs.online) {
			this.prompt(page.length);
			var ch = console.getkey(K_UPPER);
			console.clearline();
			result = this.command(ch, letter_chooser(page));
		}
		switch (result) {
			case CMD_QUIT:
				return -1;
			case CMD_SKIP:
				return found;
			case CMD_REDRAW:
				i = Math.min(anchor, this.files.length);
				found = i;	// the files before this screen's
				break;
			case CMD_PREV:
				i = Math.max(0, anchor - page.length);
				found = i;
				break;
			default:
				if (single || i >= this.files.length)
					return found;
		}
		page = [];
	}
	return found;
};

// Whether the terminal can position the cursor (for the interactive mode)
function cursor_capable()
{
	if (console.can_move !== undefined)	// new in v3.22
		return console.can_move;
	return console.term_supports(USER_ANSI) || console.term_supports(USER_PETSCII);
}

// Sent by a mouse click on a file's line, followed by a character for the
// file's position on the page (A for the first): a key no command or
// navigation key uses
var HOTSPOT_PREFIX = "\x1f";

// A second click on the same file within this many seconds is a double-click
// (which tags or untags the file)
var DOUBLE_CLICK_SECONDS = 0.5;

// The classic interactive layout: the directory header and command keys,
// the files with their extended descriptions beside them, and below the
// list the current file's position and the prompt. 'engine' (set by
// list_pages()) gives cur(), top(), bottom() and count().
function ClassicLayout(listing)
{
	this.listing = listing;
	this.opts = listing.opts;
	this.engine = null;
	this.shown_prompt = null;	// the prompt as displayed (with its hotspots)
	this.prompt_end = 0;		// screen column after the displayed prompt
	this.bar = null;			// the @BAR items above the list (the command keys)
}

// Collect the @BAR items just displayed above the list (e.g. the command
// keys), none of them selected until an arrow key is pressed
ClassicLayout.prototype.refresh_bar = function ()
{
	if (!this.bar)
		this.bar = new MenuBar(/* cmd: */ false);
	this.bar.refresh();
};

// Unselect the selected @BAR item, if any
ClassicLayout.prototype.unselect_bar = function ()
{
	var bar = this.bar;
	if (!bar || bar.current < 0)
		return;
	bar.draw(bar.current, false);
	bar.current = -1;
	bar.cmd = false;	// (and when the items are redisplayed)
};

// Clear the screen and draw what's above the list. Returns the first list
// row and the number of rows for files.
ClassicLayout.prototype.begin = function ()
{
	console.line_counter = 0;	// as the built-in's "\x01q" does: clear without a pause
	console.clear();
	this.listing.show_header();
	console.cond_newline();
	this.refresh_bar();
	var list_row = console.current_row;
	return { list_row: list_row
		, rows: Math.max(1, console.screen_rows - list_row - 2) };	// a blank line, then the prompt
};

// File i's screen lines: its line and any extended description beside it
ClassicLayout.prototype.height = function (i)
{
	var ext = this.listing.extdesc(this.listing.files[i]);
	return ext === null ? 1 : extdesc_rows(ext);
};

// File i's line, highlighted when it's the current file
ClassicLayout.prototype.line = function (i, current, tagged)
{
	var opts = this.opts;
	var f = this.listing.files[i];
	var overrides = { tag: this.listing.tag_marker(f, tagged) };
	if (current && !opts.highlight_line)
		overrides.name_attr = opts.selected_item_attr;
	var text = this.listing.file_line(f, "", opts.line_fmt_interactive, overrides);
	if (current && opts.highlight_line)
		text = "\x01n" + opts.selected_item_attr + listfiles_strip_colors(text);
	return text;
};

// Draw file i at screen row 'row' (0-based): its line and any extended
// description beside it, at most 'max_lines' lines, each cleared to its
// end. Returns the number of lines drawn.
ClassicLayout.prototype.draw_file = function (i, row, max_lines, current, tagged)
{
	console.gotoxy(1, row + 1);
	console.print(this.line(i, current, tagged), P_TRUNCATE);
	var lines = 1;
	var ext = this.listing.extdesc(this.listing.files[i]);
	if (ext !== null) {
		var below = extdesc_below() ? 1 : 0;	// on the lines below, at the margin
		var col = below ? 0 : console.current_column;
		var ext_lines = listfiles_extdesc_lines(ext);
		if (ext_lines.length > max_lines - below)
			ext_lines.length = Math.max(1, max_lines - below);
		for (var k = 0; k < ext_lines.length; k++) {
			if (k || below) {	// blank the line up to the description column too
				clear_to_eol();
				console.gotoxy(1, row + k + below + 1);
				var attr = console.attributes;
				console.print("\x01n" + format("%*s", col, ""));
				console.attributes = attr;
			}
			console.putmsg(ext_lines[k], P_NOATCODES | P_CPM_EOF | P_TRUNCATE | P_AUTO_UTF8);
		}
		lines = ext_lines.length + below;
	}
	clear_to_eol();
	console.attributes = LIGHTGRAY;	// (the current file's background mustn't fill what's cleared next)
	return lines;
};

// The mouse hotspots were cleared: the prompt's must be printed again, and
// (when the screen wasn't cleared) the command keys'
ClassicLayout.prototype.hotspots_cleared = function (full)
{
	this.shown_prompt = null;
	if (!full && this.listing.bar_row !== undefined && this.opts.interactive_commands) {
		console.gotoxy(1, this.listing.bar_row + 1);
		console.putmsg(this.opts.interactive_commands, P_NOPAUSE);
		this.refresh_bar();
	}
};

// The list ends before row 'end_row': clear what's left of a longer list
// (when the screen wasn't cleared) and its prompt, and place the prompt
ClassicLayout.prototype.after_list = function (end_row, full, empty)
{
	var listing = this.listing;
	if (empty) {	// all removed or moved: leave() from here
		listing.list_end_row = end_row;
		listing.prompt_row = end_row;
		return;
	}
	if (!full) {	// what's left of a longer list, and its prompt
		for (var r = end_row; r <= listing.prompt_row; r++) {
			console.gotoxy(1, r + 1);
			console.cleartoeol();
		}
	}
	listing.list_end_row = end_row;
	listing.prompt_row = Math.min(end_row + 1, console.screen_rows - 1);
};

// The current file's position, right-justified on the (blank) line
// above the prompt
ClassicLayout.prototype.draw_position = function ()
{
	var listing = this.listing;
	var opts = this.opts;
	var row = listing.prompt_row - 1;
	if (!opts.position_fmt || row < listing.list_end_row)
		return;
	var text = format(opts.position_fmt, this.engine.cur() + 1, listing.files.length);
	var col = console.screen_columns - console.strlen(text);	// clear of the last column
	console.gotoxy(1, row + 1);
	console.cleartoeol();
	if (col > 0) {
		console.gotoxy(col, row + 1);
		console.print(text + "\x01n");
	}
};

// Draw what's below the list (the position and the prompt), leaving the
// cursor at the end of the prompt
ClassicLayout.prototype.draw_below = function ()
{
	var listing = this.listing;
	var opts = this.opts;
	var engine = this.engine;
	this.draw_position();
	var up = engine.top() > 0 ? opts.more_above : opts.no_more;
	var down = engine.bottom() < engine.count() - 1 ? opts.more_below : opts.no_more;
	// Long library/directory names are shortened so the end of the prompt
	// fits; the prompt is still truncated, never wrapped (which would
	// scroll the screen), if even that isn't enough
	var prompt = listfiles_shorten_to_fit([listing.lib.name, listing.dir.name]
		, function (names) {
			return format(opts.interactive_prompt, up, down
				, listing.dir.lib_index + 1, names[0]
				, listing.dir.index + 1, names[1]
				, listing.files.length);
		}
		, function (text) { return console.strlen(text); }
		, console.screen_columns - 1);
	// Print the prompt (adding its mouse hotspots) only when it changed or
	// the hotspots were cleared; otherwise just return to its end
	if (prompt !== this.shown_prompt) {
		console.gotoxy(1, listing.prompt_row + 1);
		console.cleartoeol();
		console.print(prompt, P_TRUNCATE);
		this.shown_prompt = prompt;
		this.prompt_end = console.current_column;
	} else
		console.gotoxy(this.prompt_end + 1, listing.prompt_row + 1);
};

// A key for the layout itself: Left and Right select an @BAR item above the
// list (the command keys) and Enter chooses the selected one (returned as
// { command: key }); any other key unselects it. Returns null for other keys
// (Enter included, while no item is selected).
ClassicLayout.prototype.key = function (ch)
{
	var bar = this.bar;
	if (!bar || !bar.items.length)
		return null;
	if (ch === KEY_LEFT || ch === KEY_RIGHT) {
		var moved = bar.handle(ch);
		if (moved !== "" && moved !== ch) {	// (Right with a single item: chosen)
			this.unselect_bar();
			return { command: moved.toUpperCase() };
		}
		return "done";
	}
	if (ch === "\r" && bar.current >= 0) {
		var cmd = bar.items[bar.current].cmd;
		this.unselect_bar();
		return { command: cmd.toUpperCase() };
	}
	this.unselect_bar();
	return null;
};

// Before a command's output: the prompt line is cleared
ClassicLayout.prototype.before_command = function ()
{
	console.clearline();
	this.shown_prompt = null;	// cleared along with its hotspots
};

// Done with this directory: clear the position and prompt lines, leaving
// the cursor where they were (for a footer, or the next directory)
ClassicLayout.prototype.leave = function ()
{
	var listing = this.listing;
	console.clear_hotspots();
	this.bar = null;
	var row = Math.max(listing.list_end_row, listing.prompt_row - 1);
	for (var r = row; r <= listing.prompt_row; r++) {
		console.gotoxy(1, r + 1);
		console.cleartoeol();
	}
	console.gotoxy(1, row + 1);
};

// The lightbar layout: the library and directory names and the current
// file's position on the top row, any column headings, the files (one row
// each, the current one a full-width bar) and the key tips on the bottom row
function LightbarLayout(listing)
{
	listing.no_inline_extdesc = true;
	this.listing = listing;
	this.opts = listing.opts;
	this.engine = null;
	this.shape = null;		// listfiles_lightbar_rows()
	// The wheel moves the bar while listing: restored however the module
	// exits (e.g. quitting from a full-screen command), as msglist.js does
	if (!(console.status & CON_MOUSE_SCROLL))
		js.on_exit("console.status &= ~" + CON_MOUSE_SCROLL);
	this.n_is_pgdn = true;	// N is PgDn (not "next directory", as Enter is)
	this.area_pos = null;	// the position displayed on the top row
	this.keys_end = 0;		// screen column after the key tips
	this.list_end = 0;		// screen row after the last file
	// The preview pane (of the current file's information): shown with the
	// extended descriptions setting
	this.pane_shown = (user.settings & USER_EXTDESC) ? true : false;
	this.focus = "list";	// or "pane": where the navigation keys go
	this.pane_scroll = 0;	// the pane's first line shown
	this.pane_file = -1;	// the file the pane shows
	this.pane_drawn = null;	// what the pane last displayed (file, scroll, focus)
	this.lines = [];		// the pane's lines
}

LightbarLayout.prototype.begin = function ()
{
	console.line_counter = 0;	// clear without a pause
	console.attributes = LIGHTGRAY;	// (the screen is cleared in the current attribute)
	console.clear();
	console.status |= CON_MOUSE_SCROLL;	// the wheel moves the bar
	var headings = this.headings();
	this.shape = listfiles_lightbar_rows(console.screen_rows, headings !== "", this.pane_shown, this.opts.preview_percent);
	if (!this.shape.pane_rows)
		this.focus = "list";
	this.pane_file = -1;	// (to be drawn)
	this.pane_drawn = null;
	this.area_pos = null;
	this.draw_area();
	if (headings !== "") {
		console.gotoxy(1, 2);
		console.print(headings, P_TRUNCATE);
		console.cleartoeol();	// in the headings' color
		console.attributes = LIGHTGRAY;
	}
	this.draw_keys();
	return { list_row: this.shape.list_top, rows: this.shape.list_rows };
};

// The column headings row: generated from the file line (lightbar_headings
// true), the sysop's text, or "" for none (false or "")
LightbarLayout.prototype.headings = function ()
{
	var opts = this.opts;
	if (opts.lightbar_headings === true)
		return opts.lightbar_headings_attr + listfiles_headings(opts.line_fmt_lightbar
			, { name: opts.heading_name, size: opts.heading_size, desc: opts.heading_desc }
			, this.listing.name_width());
	return opts.lightbar_headings ? String(opts.lightbar_headings) : "";
};

// The top row: the library and directory names (shortened to fit) and, on
// screens of 80 columns or more, the current file's position
LightbarLayout.prototype.draw_area = function ()
{
	var listing = this.listing;
	var opts = this.opts;
	var width = console.screen_columns - 1;	// clear of the last column
	var pos = "";
	if (this.engine && listing.files.length && console.screen_columns >= 80 && opts.lightbar_position_fmt)
		pos = format(opts.lightbar_position_fmt, this.engine.cur() + 1, listing.files.length);
	if (pos === this.area_pos)
		return;	// (unchanged)
	this.area_pos = pos;
	var left = listfiles_shorten_to_fit([listing.lib.name, listing.dir.description]
		, function (names) { return format(opts.lightbar_area_fmt, names[0], names[1]); }
		, function (text) { return console.strlen(text); }
		, width - pos.length - 1);
	var fill = width - console.strlen(left) - pos.length;
	console.gotoxy(1, 1);
	console.print(left + format("%*s", Math.max(0, fill), "") + pos, P_TRUNCATE);
	console.cleartoeol();	// in the area line's color, as msglist.js does
	console.attributes = LIGHTGRAY;
};

// The bottom row: the key tips (with their mouse hotspots), never in the
// last column (which would scroll the screen)
LightbarLayout.prototype.draw_keys = function ()
{
	var keys = this.listing.can_remove() ? this.opts.lightbar_keys_operator : this.opts.lightbar_keys;
	console.gotoxy(1, console.screen_rows);
	console.attributes = LIGHTGRAY;
	console.cleartoeol();
	var prefix = this.opts.lightbar_keys_prefix || "";
	console.print(prefix, P_TRUNCATE);
	// (fitted after expanding any @-codes, which console.mnemonics() would expand)
	keys = listfiles_key_tips_fit(bbs.expand_atcodes(keys), console.screen_columns - 1 - console.strlen(prefix)
		, console.quit_key);
	console.mnemonics(listfiles_key_tips(keys, this.opts.lightbar_keys_attr, this.opts.lightbar_key_attr));
	this.keys_end = console.current_column;
	if (this.opts.lightbar_keys_attr)
		console.cleartoeol();	// the rest of the row in its color
	console.attributes = LIGHTGRAY;
};

LightbarLayout.prototype.height = function (i)
{
	return 1;
};

// Draw file i's row: the current file as a full-width bar
LightbarLayout.prototype.draw_file = function (i, row, max_lines, current, tagged)
{
	var opts = this.opts;
	var f = this.listing.files[i];
	var text = this.listing.file_line(f, "", opts.line_fmt_lightbar, { tag: this.listing.tag_marker(f, tagged) });
	console.gotoxy(1, row + 1);
	if (current) {
		var width = console.screen_columns - 1;
		var plain = listfiles_strip_colors(text).substr(0, width);
		console.print("\x01n" + opts.lightbar_attr + plain + format("%*s", width - plain.length, "") + "\x01n");
	} else {
		console.print(text, P_TRUNCATE);
		clear_to_eol();
	}
	return 1;
};

// The mouse hotspots were cleared: the key tips' must be added again
LightbarLayout.prototype.hotspots_cleared = function (full)
{
	if (!full)
		this.draw_keys();
};

// Clear the list's rows after its last file (left from a longer list)
LightbarLayout.prototype.after_list = function (end_row, full, empty)
{
	this.list_end = end_row;
	if (full)
		return;
	for (var r = end_row; r < this.shape.list_top + this.shape.list_rows; r++) {
		console.gotoxy(1, r + 1);
		console.attributes = LIGHTGRAY;
		console.cleartoeol();
	}
};

// Update the position on the top row and the preview pane, leaving the
// cursor at the end of the key tips (as at a prompt)
LightbarLayout.prototype.draw_below = function ()
{
	this.draw_area();
	if (this.shape.pane_rows)
		this.draw_pane();
	console.gotoxy(this.keys_end + 1, console.screen_rows);
};

// The preview pane's lines for file i: its details (with its full name when
// neither its name nor its description shows it) and extended description
LightbarLayout.prototype.pane_lines = function (i)
{
	var listing = this.listing;
	var f = listing.files[i];
	var fmt = listfiles_preview_info_fmt(this.opts, f);
	var named = listfiles_pane_shows_name(f.name, f.desc, listing.name_width());
	if (named)
		fmt = this.opts.preview_name_fmt + fmt;
	var lines = bbs.expand_atcodes(fmt, f, listing.code)
		.replace(/(\r?\n)+$/, "").split(/\r?\n/);
	// The whole description, when the list's row for the file cut it short
	var width = console.screen_columns - 1;
	if (f.desc && listfiles_strip_colors(listing.file_line(f, "", this.opts.line_fmt_lightbar, { tag: " " })).length > width) {
		// After its label, its wrapped lines indented to the label's width
		var label = this.opts.preview_desc_label;
		var attr = (label.match(/\x01./g) || []).join("");	// (each line is drawn on its own)
		var text = label + listing.highlight(f.desc, attr);
		var desc = word_wrap(text, width, text.length, /* handle_quotes: */false, /* pmode: */0, console.strlen(label))
			.replace(/(\r?\n)+$/, "").split(/\r?\n/);
		var at = named ? 1 : 0;	// after the full name, if shown
		lines = lines.slice(0, at).concat(desc.map(function (line) { return attr + line; }), lines.slice(at));
	}
	if (f.extdesc && strip_ctrl(f.extdesc).replace(/\s+$/, "") !== "") {
		var attr = this.opts.preview_extdesc_attr;
		lines = lines.concat(listfiles_extdesc_lines(listing.highlight(f.extdesc, attr)).map(function (line) { return attr + line; }));
	}
	return lines;
};

// Draw the preview pane: its separator line (the lines shown, and whether it
// has the focus) and the current file's lines
LightbarLayout.prototype.draw_pane = function ()
{
	var opts = this.opts;
	var shape = this.shape;
	var cur = this.engine.cur();
	if (cur !== this.pane_file) {
		this.pane_file = cur;
		this.pane_scroll = 0;
		this.lines = this.pane_lines(cur);
	}
	var drawn = [cur, this.pane_scroll, this.focus].join("\t");
	if (drawn === this.pane_drawn)
		return;
	this.pane_drawn = drawn;
	var lines = this.lines;
	var shown = Math.min(shape.pane_rows, lines.length - this.pane_scroll);
	var width = console.screen_columns - 1;
	var label = opts.preview_info_label;
	var range = format(opts.preview_lines_fmt, this.pane_scroll + 1, this.pane_scroll + shown, lines.length);
	var fill = width - 2 - console.strlen(label) - console.strlen(range);
	var sep = "";
	for (var k = 0; k < fill; k++)
		sep += opts.preview_separator;
	console.gotoxy(1, shape.pane_top);
	console.print((this.focus === "pane" ? opts.preview_focus_attr : opts.preview_attr)
		+ opts.preview_separator + label + sep + range + opts.preview_separator, P_TRUNCATE);
	clear_to_eol();
	for (var r = 0; r < shape.pane_rows; r++) {
		console.gotoxy(1, shape.pane_top + r + 1);
		console.attributes = LIGHTGRAY;
		if (r < shown)
			console.putmsg(lines[this.pane_scroll + r], P_NOATCODES | P_CPM_EOF | P_TRUNCATE | P_AUTO_UTF8);
		clear_to_eol();
	}
	console.attributes = LIGHTGRAY;
};

// Show or hide the preview pane, saving it as the extended descriptions
// setting. Returns whether the screen must be laid out again.
LightbarLayout.prototype.set_pane = function (show)
{
	if (show && !listfiles_lightbar_rows(console.screen_rows, this.headings() !== "", true, this.opts.preview_percent).pane_rows)
		return false;	// no room for it on this screen
	if (show !== ((user.settings & USER_EXTDESC) ? true : false))
		user.settings ^= USER_EXTDESC;
	if (!show)
		this.focus = "list";
	if (show === this.pane_shown)
		return false;
	this.pane_shown = show;
	return true;
};

// Navigation keys, as listfiles_pane_scroll() names them
var LISTFILES_SCROLL_KEYS = {};
LISTFILES_SCROLL_KEYS[KEY_UP] = "up";
LISTFILES_SCROLL_KEYS[KEY_DOWN] = "down";
LISTFILES_SCROLL_KEYS[KEY_PAGEUP] = "pgup";
LISTFILES_SCROLL_KEYS["\b"] = "pgup";
LISTFILES_SCROLL_KEYS[KEY_PAGEDN] = "pgdn";
LISTFILES_SCROLL_KEYS["N"] = "pgdn";
LISTFILES_SCROLL_KEYS[KEY_HOME] = "home";
LISTFILES_SCROLL_KEYS[KEY_END] = "end";

// The layout's own keys: the preview pane's (T and E to show or hide it,
// Tab, and the navigation keys while it has the focus), I (the full-screen
// extended information: the E command), and help. Returns null for other
// keys.
LightbarLayout.prototype.key = function (ch)
{
	// On a screen too short for the pane, its keys do nothing (and leave the
	// saved setting alone)
	var room = listfiles_lightbar_rows(console.screen_rows, this.headings() !== "", true, this.opts.preview_percent).pane_rows > 0;
	switch (ch) {
		case "T":
		case "E":
			if (!room)
				return "done";
			return this.set_pane(!this.pane_shown) ? "relayout" : "done";
		case "\t":
			if (!room)
				return "done";
			if (!this.pane_shown) {
				if (!this.set_pane(true))
					return "done";
				this.focus = "pane";
				return "relayout";
			}
			if (this.shape.pane_rows)
				this.focus = (this.focus === "pane") ? "list" : "pane";
			return "done";
		case "I":
			return { command: "E" };
	}
	if (this.focus === "pane") {
		if (ch === " ")
			return "done";
		var scroll_key = LISTFILES_SCROLL_KEYS[ch];
		if (scroll_key) {
			this.pane_scroll = listfiles_pane_scroll(this.pane_scroll, scroll_key
				, this.lines.length, this.shape.pane_rows);
			return "done";
		}
	}
	if (ch !== "?" && ch !== "H")
		return null;
	console.clear_hotspots();
	console.attributes = LIGHTGRAY;
	console.line_counter = 0;	// clear without a pause
	console.clear();
	if (!bbs.menu("listfiles_lightbar_help", P_NOERROR))
		bbs.menu("batflag");
	if (console.line_counter)
		console.pause();
	return "relayout";
};

// Before command 'ch's output: the full-screen ones (V, E: the I key, and
// the batch queue's B and D) on a cleared screen, others on the bottom row,
// cleared (the screen is redrawn after any output). Returns whether the
// screen was cleared.
LightbarLayout.prototype.before_command = function (ch)
{
	console.attributes = LIGHTGRAY;
	if (ch === "V" || ch === "E" || ch === "B" || ch === "D") {
		console.line_counter = 0;	// clear without a pause
		console.clear();
		return true;
	}
	console.gotoxy(1, console.screen_rows);
	console.cleartoeol();
	return false;
};

// Done with this directory: everything below the list (the preview pane and
// the key tips) cleared, and the cursor on the row after the last file (for
// whatever follows, e.g. the number of files listed)
LightbarLayout.prototype.leave = function ()
{
	console.clear_hotspots();
	console.attributes = LIGHTGRAY;
	if (!this.listing.files.length) {	// all removed or moved: nothing to keep on the screen
		console.line_counter = 0;	// clear without a pause
		console.clear();
		return;
	}
	for (var r = this.list_end; r < console.screen_rows; r++) {
		console.gotoxy(1, r + 1);
		console.cleartoeol();
	}
	// To the start of the row after the last file by a carriage return from
	// the last file's row (no new line: one blank line follows the list
	// whether what follows starts with a new line or a conditional blank line)
	console.gotoxy(2, this.list_end);
	console.crlf();
};

// Clear the rest of the line in the normal attribute, keeping the
// current one for what follows
function clear_to_eol()
{
	var attr = console.attributes;
	console.attributes = LIGHTGRAY;
	console.cleartoeol();
	console.attributes = attr;
}

// Interactive batch flagging (the engine of the interactive styles, drawn
// by 'layout'): a highlighted current file moved with the arrow keys
// (scrolling as needed) and paged with PgUp/PgDn, Space or a double-click
// to tag files, and mouse selection of files
Listing.prototype.list_pages = function (layout)
{
	var cur = 0;			// index of the current file
	var tagged = {};		// tagged filenames
	var last_click = null;	// { file: index, time: system.timer } of the last click
	var listing = this;
	var top = 0;			// index of the first file on the screen
	var heights;			// screen lines of each file
	var rows;				// screen lines for files
	var list_row;			// screen row of the first file
	var file_rows = [];		// screen row of each file on the screen
	var file_heights = [];	// and its lines drawn

	function measure()
	{
		heights = [];
		for (var i = 0; i < listing.files.length; i++)
			heights.push(layout.height(i));
	}

	// The number of files on the screen, and the index of the last one
	function visible()
	{
		return listfiles_window_count(heights, top, rows);
	}
	function bottom()
	{
		return top + visible() - 1;
	}

	layout.engine = {
		cur: function () { return cur; },
		top: function () { return top; },
		bottom: bottom,
		count: function () { return listing.files.length; }
	};

	// Redraw file i in place
	function draw(i)
	{
		var k = i - top;
		layout.draw_file(i, file_rows[k], file_heights[k], i === cur, tagged[listing.files[i].name]);
	}

	// Draw the files on the screen: 'full' to clear the screen and display
	// what's above the list first, otherwise (scrolling) each file's lines
	// are redrawn in place, without the flash of a cleared screen
	function draw_page(full)
	{
		console.clear_hotspots();
		full = full || list_row === undefined;
		layout.hotspots_cleared(full);
		if (full) {
			var shape = layout.begin();
			list_row = shape.list_row;
			if (rows === undefined) {
				rows = shape.rows;
				measure();
			}
		}
		if (!listing.files.length) {
			layout.after_list(list_row, full, /* empty: */ true);
			return;
		}
		if (cur < top)
			top = cur;
		else if (cur > bottom())
			top = listfiles_window_top(heights, cur, rows);
		file_rows = [];
		file_heights = [];
		var row = list_row;
		for (var i = top; i <= bottom(); i++) {
			var drawn = layout.draw_file(i, row, rows - (row - list_row), i === cur
				, tagged[listing.files[i].name]);
			file_rows.push(row);
			file_heights.push(drawn);
			console.add_hotspot(HOTSPOT_PREFIX + String.fromCharCode(65 + i - top), false
				, 0, console.screen_columns - 1, row);
			row += drawn;
		}
		layout.after_list(row, full, /* empty: */ false);
		console.line_counter = 0;
	}

	// Done with this directory: the files on the screen redrawn without the
	// highlight or tagged markers (a record of what was listed), then the
	// layout's tidying up
	function leave()
	{
		if (listing.files.length) {
			for (var i = top; i <= bottom(); i++)
				layout.draw_file(i, file_rows[i - top], file_heights[i - top]
					, /* current: */ false, /* tagged: */ false);
		}
		layout.leave();
	}

	function toggle_tag(i)
	{
		var name = listing.files[i].name;
		if (tagged[name])
			delete tagged[name];
		else
			tagged[name] = true;
		draw(i);
	}

	// The files to act on: the tagged ones, if any, otherwise the current one
	function chooser()
	{
		var chosen = [];
		for (var i = 0; i < listing.files.length; i++) {
			if (tagged[listing.files[i].name])
				chosen.push(listing.files[i]);
		}
		if (!chosen.length)
			chosen.push(listing.files[cur]);
		return chosen;
	}

	// Make file 'to' the current one, scrolling (redrawing) only as far as
	// needed to show it
	function move(to)
	{
		to = Math.max(0, Math.min(listing.files.length - 1, to));
		if (to === cur)
			return;
		var old = cur;
		cur = to;
		if (cur < top || cur > bottom())
			draw_page(/* full: */ false);
		else {
			draw(old);
			draw(cur);
		}
	}

	// Show the next/previous screenful of files, the first one current
	function page_down()
	{
		if (bottom() >= listing.files.length - 1) {
			move(listing.files.length - 1);
			return;
		}
		top = bottom() + 1;
		cur = top;
		draw_page(/* full: */ false);
	}
	function page_up()
	{
		if (top === 0) {
			move(0);
			return;
		}
		top = listfiles_window_top(heights, top - 1, rows);
		cur = top;
		draw_page(/* full: */ false);
	}

	this.interactive = true;
	this.load_queue();
	var total = this.files.length;	// the files listed, including any removed
	draw_page(/* full: */ true);
	while (bbs.online) {
		if (!this.files.length) {
			leave();
			return total;
		}
		layout.draw_below();
		// Tab is this list's own key (passthru: not Right-arrow in the lightbar)
		var passthru = console.ctrlkey_passthru;
		console.ctrlkey_passthru |= (1 << 9);
		var ch = console.getkey(K_UPPER | K_NOCRLF | K_LIGHTBAR);
		console.ctrlkey_passthru = passthru;
		if (aborted()) {
			leave();
			return -1;
		}
		if (ch === HOTSPOT_PREFIX) {	// a mouse click on a file
			var idx = console.getkey().charCodeAt(0) - 65;
			if (idx >= 0 && idx < visible()) {
				var clicked = top + idx;
				var now = system.timer;
				if (last_click && last_click.file === clicked
					&& now - last_click.time < DOUBLE_CLICK_SECONDS) {
					toggle_tag(clicked);
					last_click = null;
				} else {
					move(clicked);
					last_click = { file: clicked, time: now };
				}
			}
			continue;
		}
		last_click = null;
		var handled = layout.key(ch);
		if (handled !== null && typeof handled === "object")	// another command's key
			ch = handled.command;
		else if (handled !== null) {
			if (handled === "redraw")
				draw_page(/* full: */ false);
			else if (handled === "relayout") {
				rows = undefined;
				draw_page(/* full: */ true);
			}
			continue;
		}
		switch (ch) {
			case KEY_UP:
				move(cur - 1);
				continue;
			case KEY_DOWN:
				move(cur + 1);
				continue;
			case KEY_PAGEUP:
			case "\b":
				page_up();
				continue;
			case KEY_PAGEDN:
				page_down();
				continue;
			case KEY_HOME:
				move(0);
				continue;
			case KEY_END:
				move(this.files.length - 1);
				continue;
			case " ":
				toggle_tag(cur);
				move(cur + 1);	// as in msglist.js
				continue;
			case CTRL_A:	// tag all files, or (if the first is tagged) none, as in msglist.js
				var tag_all = !tagged[this.files[0].name];
				tagged = {};
				if (tag_all) {
					for (var t = 0; t < this.files.length; t++)
						tagged[this.files[t].name] = true;
				}
				draw_page(/* full: */ false);
				continue;
		}
		if (ch === "N" && layout.n_is_pgdn) {
			page_down();
			continue;
		}
		if (ch === "\r" || ch === "N") {
			if (bottom() >= this.files.length - 1) {
				leave();
				return total;
			}
			page_down();
			continue;
		}
		if (ch === KEY_DEL)	// as in msglist.js
			ch = "R";
		console.clear_hotspots();
		var cleared = layout.before_command(ch);	// (true: the screen was cleared)
		var result = this.command(ch, chooser);
		if (result === null)
			continue;
		this.load_queue();	// (e.g. files added to it)
		switch (result) {
			case CMD_QUIT:
				if (ch !== "E" && ch !== "V")	// (their file info replaced the list)
					leave();
				if (layout instanceof LightbarLayout)
					console.line_counter = 0;	// nothing is unread: the menu's clear need not pause
				return -1;
			case CMD_SKIP:
				leave();
				return total;
			case CMD_PREV:
				if (top > 0) {
					top = listfiles_window_top(heights, top - 1, rows);
					cur = top;
				}
				break;
			case CMD_NEXT:	// nothing done: restore the hotspots cleared above
				draw_page(/* full: */ cleared ? true : false);
				continue;
		}
		if (result === CMD_REDRAW && (ch === "B" || ch === "D"))
			tagged = {};
		rows = undefined;	// files or extended descriptions may have changed
		cur = Math.max(0, Math.min(cur, this.files.length - 1));
		top = Math.min(top, cur);
		draw_page(/* full: */ true);
	}
	return -1;
};

function main(args)
{
	var code = String(args[0] || "").toLowerCase();
	if (!code) {	// run with no arguments (e.g. ;EXEC ?listfiles): the current directory
		var lib = file_area.lib_list[bbs.curlib];
		if (!lib || !lib.dir_list[bbs.curdir])
			return 0;
		code = lib.dir_list[bbs.curdir].code;
	}
	var dir = file_area.dir[code];
	if (!dir || dir.lib_index < 0 || dir.index < 0)	// not accessible to this user
		return 0;
	var mode = parseInt(args[1], 10) || 0;
	var filespec = args.slice(2).join(" ");
	var listing = new Listing(dir, mode, filespec);
	if (!listing.load())
		return 0;
	return listing.list();
}

exit(main(argv));
