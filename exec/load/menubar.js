// Lightbar navigation for display files
//
// A display file marks each selectable region with a pair of @-codes:
//
//     @BAR:M@ Multi-player @BAR@
//
// or, when the label is plain text, with the single-code shorthand (whose
// underscores are displayed as spaces):
//
//     @[_Multi-player_]M@
//
// and may name the selected-state color with @BARATTR:<attr>@ (or a bare
// @BARATTR@ to use the attribute in effect at that point of the file) and,
// with @BARATTR:<attr>:<key-attr>@, a foreground color for each item's
// command key. @BARDEFAULT:<cmd>@ names the item to highlight first.
// The Terminal Server collects those regions while it displays the file and
// exposes them as console.bars; this library adds the arrow-key navigation.
//
// Regions that share a command are one item, so a multi-row button is just
// the same @BAR:<cmd>@ on each of its rows.
//
// Usage:
//     var bar = new (load({}, "menubar.js").MenuBar)();
//     console.printfile(menu_file, P_NOPAUSE);
//     bar.refresh();                       // after every (re)display of the file
//     var key = bar.getkey("MSQ");         // blocking, or...
//     key = bar.handle(console.inkey(K_UPPER, 1000));   // ...one key at a time
//
// With no @BAR codes in the file, handle() passes every key through unchanged
// and getkey() behaves like a plain hot-key prompt.

require("sbbsdefs.js", "K_UPPER");
require("key_defs.js", "KEY_HOVER");
require("lightbar_sound.js", "lightbar_sound");
require("cga_defs.js", "LIGHTGRAY");

// Lightbars may be turned off in ctrl/modopts.ini: "lightbar = false" in the
// [menubar] section, or "<shell>_lightbar = false" for the command shell of the
// current user (e.g. "default_lightbar = false"), which overrides "lightbar".
// The menus then work as plain hot-key prompts, as they always do on a terminal
// that can't move the cursor (see usable()).
function lightbars_enabled()
{
	var opt = load("modopts.js", "menubar");
	var shell = (typeof user == "object") ? user.command_shell : undefined;

	if (!opt)
		return true;
	if (shell && opt[shell + "_lightbar"] !== undefined)
		return !!opt[shell + "_lightbar"];
	return opt.lightbar !== false;
}

// 'cmd' is the item to highlight first (default: the one the file names with
// @BARDEFAULT:<cmd>@, else the first one in the file); pass false to highlight
// nothing until the user presses a navigation key
function MenuBar(cmd)
{
	this.items = [];
	this.current = -1;
	this.lit = -1;	// the item drawn highlighted (-1: none)
	this.cmd = cmd;
	this.attr = 0;
	this.hot_attr = 0;
	this.enabled = lightbars_enabled();
	// The alignment and colors of the hint in the row show() leaves for it
	this.hint_align = "left";	// "left", "right" or "center"
	this.hint_attr = LIGHTGRAY;
	// Other hot-keys of items: each (upper-case) key's item command
	this.aliases = {};
}

// Whether the items can be highlighted: not on a terminal that can't move the
// cursor, where a redrawn item would be displayed again wherever the cursor is.
// The menu then works as a plain hot-key prompt. (Not determined just once, as
// the terminal type can change between displays of the menu.)
MenuBar.prototype.usable = function()
{
	return this.enabled
		&& (console.can_move !== undefined ? console.can_move	// new in v3.22
			: (console.term_supports(USER_ANSI) || console.term_supports(USER_PETSCII)));
};

// Collect the regions of the file(s) just displayed and highlight the current
// item; returns the number of items found
MenuBar.prototype.refresh = function()
{
	var bars = console.bars || [];
	var i, j;

	this.items = [];
	this.current = -1;
	this.lit = -1;
	this.nbars = bars.length;
	this.hint_row = undefined;	// the file's @HINTHERE@ (if any) is the hint field
	this.hint_field = undefined;
	if (!this.usable())	// the file's @BAR codes display nothing
		return 0;
	for (i = 0; i < bars.length; i++) {
		bars[i].index = i;
		for (j = 0; j < this.items.length; j++) {
			if (this.items[j].cmd == bars[i].cmd)
				break;
		}
		if (j == this.items.length)
			this.items.push({ cmd: bars[i].cmd, x: bars[i].x, y: bars[i].y, parts: [] });
		this.items[j].parts.push(bars[i]);
	}
	this.attr = console.bar_attr || 0;
	this.hot_attr = console.bar_hot_attr || 0;
	this.current = (this.items.length && this.cmd !== false) ? 0 : -1;
	var first = (this.cmd === undefined) ? console.bar_default : this.cmd;
	// (false selects nothing: never compare it loosely, as " " == false)
	for (i = 0; first !== false && first !== undefined && i < this.items.length; i++) {
		if (this.items[i].cmd == first)
			this.current = i;
	}
	if (this.hot_attr) {	// the file was displayed without the command keys highlighted
		for (i = 0; i < this.items.length; i++) {
			if (i != this.current)
				this.draw(i, false);
		}
	}
	this.draw(this.current, true);
	return this.items.length;
};

// For a script that displays its own items, rather than a display file with
// @BAR codes: item() queues an item (its command and the text of its row,
// which may have Ctrl-A codes and a trailing line break) and show() displays
// the queued items one to a row. An item's text may start with its command
// key column ("[K] "), which is not part of the item: the bar is the rest of
// the text, up to its last visible character. The items then work as those of a
// display file do (the highlighted item of the last call, if any, is
// highlighted again; the first at first, unless the MenuBar's cmd is false),
// and each is a mouse hot-spot.
MenuBar.prototype.item = function(cmd, text, hint)
{
	if (!this.queue)
		this.queue = [];
	// (console.add_hint() is missing from builds older than this script)
	if (hint !== undefined && this.usable()
		&& typeof console.add_hint == "function")
		console.add_hint(String(cmd), hint);
	// (Ctrl-A line-continuation codes would break a redrawn item's row)
	text = text.replace(/[\r\n]+$/, "").replace(/\x01[\\\/?]/g, "");
	// The command key column ("[K] ") is displayed as is: the item (the bar)
	// is what follows it, up to its last visible character
	var key = String(cmd);
	var m = text.match(new RegExp("^(?:\\x01.)*\\[(?:\\x01.)*" + key.replace(/[^\w]/g, "\\$&")
		+ "(?:\\x01.)*\\](?:\\x01.)* ", "i"));
	var prefix = m ? m[0] : "";
	var body = text.substr(prefix.length);
	var trail = body.match(/(?:\x01.| )+$/);
	trail = (trail && trail.index > 0) ? trail[0] : "";
	this.queue.push({ cmd: key, prefix: prefix, text: body.substr(0, body.length - trail.length), trail: trail });
};

MenuBar.prototype.show = function()
{
	var queue = this.queue || [];
	var i, item;

	this.queue = [];
	this.items = [];
	this.current = -1;
	this.lit = -1;
	if (!this.usable()) {	// plain rows
		for (i = 0; i < queue.length; i++) {
			console.print(queue[i].prefix + queue[i].text + queue[i].trail);
			console.newline();
		}
		return 0;
	}
	this.attr = console.bar_attr || 0;
	this.hot_attr = 0;
	for (i = 0; i < queue.length; i++) {
		item = queue[i];
		console.print("\x01n");
		console.print(item.prefix);
		// (the colors of the item as displayed, but a selected one is a bar
		// of the normal colors reversed)
		item = { cmd: item.cmd, x: console.current_column + 1, y: console.current_row + 1
			, parts: [{ cmd: item.cmd, x: console.current_column + 1, y: console.current_row + 1
				, attr: console.attributes, sel_attr: reversed(0x07), text: item.text, atcodes: false }] };
		console.add_hotspot(item.cmd);
		console.print(item.parts[0].text);
		console.print(queue[i].trail);
		console.newline();
		this.items.push(item);
	}
	// The row after the items: the hint field, if the script's prompt leaves
	// it blank (see adopt_hint_row())
	this.hint_row = console.current_row + 1;
	this.hint_field = undefined;
	// The item of the last call, else the first (unless this.cmd is false:
	// nothing is highlighted until the user moves the bar)
	this.current = (this.cmd === false || !this.items.length) ? -1 : 0;
	for (i = 0; this.cmd !== false && this.cmd !== undefined && i < this.items.length; i++) {
		if (this.items[i].cmd == this.cmd)
			this.current = i;
	}
	this.draw(this.current, true);
	return this.items.length;
};

// Without an @BARATTR code, a selected item is its own colors swapped
function reversed(attr)
{
	var fg = attr & 0x07, bg = (attr >> 4) & 0x07;

	if (fg == bg)
		return 0x70;
	return (fg << 4) | bg;
}

// Display an item's text as the file did, but with its command key (the first
// occurrence of a single-character command in the text) in the hot attribute's
// foreground color
MenuBar.prototype.print = function(part)
{
	// (spaces, not skipped cells: the bar's colors are left in a skipped cell)
	var text = skips_as_spaces(part.text);
	var i, attr;

	if (this.hot_attr && part.cmd.length == 1 && text.indexOf('@') < 0) {
		for (i = 0; i < text.length; i++) {
			if (text.charAt(i) == '\x01') {	// skip a Ctrl-A code
				i++;
				continue;
			}
			if (text.charAt(i).toUpperCase() == part.cmd.toUpperCase()) {
				console.print(text.substr(0, i));
				attr = console.attributes;
				console.attributes = (attr & ~0x0f) | (this.hot_attr & 0x0f);
				console.print(text.charAt(i));
				console.attributes = attr;
				console.print(text.substr(i + 1));
				return;
			}
		}
	}
	// A display file's own @-codes (but not those of a script's item text)
	console.print(text, part.atcodes === false ? P_NONE : P_ATCODES);
};

// A Ctrl-A "move right" code (0x80 and up) as the spaces it skips, and the
// text of an item without its attributes, for displaying it in the bar's colors
function skips_as_spaces(text)
{
	return text.replace(/\x01([\x80-\xff])/g, function(match, code) {
		return format("%*s", code.charCodeAt(0) - 0x7f, "");
	});
}

function plain_text(text)
{
	return strip_ctrl_a(skips_as_spaces(text));
}

// The regions' rows as of now: when the screen scrolls (e.g. a node or
// telegram message is displayed after the menu), the terminal moves the
// regions up with it and drops those that scrolled off the top, so
// console.bars is then a tail of the list collected by refresh().
// The items that scrolled off are removed.
MenuBar.prototype.sync = function()
{
	var bars, lost, i, j, item, part, cmd;

	if (!this.nbars)	// not collected from console.bars (see show())
		return;
	bars = console.bars || [];
	lost = this.nbars - bars.length;
	if (lost < 0)
		lost = this.nbars;
	cmd = this.items[this.current] ? this.items[this.current].cmd : undefined;
	for (i = this.items.length - 1; i >= 0; i--) {
		item = this.items[i];
		for (j = item.parts.length - 1; j >= 0; j--) {
			part = item.parts[j];
			if (part.index < lost || !bars[part.index - lost])
				item.parts.splice(j, 1);
			else {
				part.x = bars[part.index - lost].x;
				part.y = bars[part.index - lost].y;
			}
		}
		if (!item.parts.length)
			this.items.splice(i, 1);
		else {
			item.x = item.parts[0].x;
			item.y = item.parts[0].y;
		}
	}
	this.current = this.items.length ? 0 : -1;
	for (i = 0; cmd !== undefined && i < this.items.length; i++) {
		if (this.items[i].cmd == cmd)
			this.current = i;
	}
};

MenuBar.prototype.draw = function(index, selected)
{
	var item = this.items[index];
	var attr = console.attributes;
	var i, part;

	if (!item)
		return;
	console.pushxy();
	for (i = 0; i < item.parts.length; i++) {
		part = item.parts[i];
		console.gotoxy(part.x, part.y);
		if (selected) {
			// A highlight sweeps across the selected bar ('glint' in attr.ini)
			var glint = console.glint_attr && typeof console.glint_start == "function"
				&& console.glint_start();
			console.attributes = this.attr || part.sel_attr || reversed(part.attr);
			console.print(plain_text(part.text), part.atcodes === false ? P_NONE : P_ATCODES);
			if (glint)
				console.glint_end();
		} else {
			console.attributes = part.attr;
			this.print(part);
		}
	}
	console.popxy();
	console.attributes = attr;
	if (selected)
		this.lit = index;
	else if (index == this.lit)
		this.lit = -1;
	if (selected)
		this.show_hint(index);
	else if (index == this.current)
		this.show_hint(-1);
};

// Draws the hint of item 'index' (none: blank) where the display file's
// @HINTHERE@ code was, or in the row a script-drawn menu left for it
MenuBar.prototype.show_hint = function(index)
{
	var item = this.items[index];

	if (!this.usable() || typeof console.show_hint != "function")
		return false;
	return console.show_hint(item ? item.cmd : "", this.hint_field || console.hint_field);
};

// For items displayed by show(): at the first wait for a key (once the
// script's prompt is displayed), the row after the items becomes the hint
// field if the prompt began with a line break and so left it blank
MenuBar.prototype.adopt_hint_row = function()
{
	if (!this.hint_row || this.hint_field || console.hint_field)
		return;
	if (console.current_row + 1 > this.hint_row)
		this.hint_field = { x: 1, y: this.hint_row, width: console.screen_columns - 1
			, align: this.hint_align, attr: this.hint_attr };
	this.hint_row = undefined;
	this.show_hint(this.current);
};

// Draws the highlighted item (if any) as it is when not selected, and blanks
// its hint: e.g. for a menu left on the screen when the user quits it
MenuBar.prototype.unhighlight = function()
{
	this.draw(this.current, false);
};

// The index of the item with the hot-key 'key' (-1: none)
MenuBar.prototype.find_key = function(key)
{
	key = this.aliases[key.toUpperCase()] || key;
	for (var i = 0; i < this.items.length; i++) {
		if (this.items[i].cmd.toUpperCase() == key.toUpperCase())
			return i;
	}
	return -1;
};

// The index of the item with the command 'cmd' (-1: none)
MenuBar.prototype.find = function(cmd)
{
	for (var i = 0; i < this.items.length; i++) {
		if (this.items[i].cmd == cmd)
			return i;
	}
	return -1;
};

MenuBar.prototype.select = function(index)
{
	if (index == this.current || !this.items[index])
		return;
	this.draw(this.current, false);
	this.current = index;
	this.cmd = this.items[index].cmd;
	this.draw(index, true);
};

// Move to the nearest item in the direction (dx, dy); with nothing further
// that way, wrap around to the far end of the same line of items. Returns
// false when there's no item to move to: none is before or beyond the
// current one in that dimension (e.g. left or right in a single column).
MenuBar.prototype.move = function(dx, dy)
{
	var cur = this.items[this.current];
	var best = -1, wrap = -1, best_score, wrap_score;
	var i, along, across, score;

	if (!cur) {	// nothing highlighted yet
		this.select((dx < 0 || dy < 0) ? this.items.length - 1 : 0);
		return true;
	}
	for (i = 0; i < this.items.length; i++) {
		if (i == this.current)
			continue;
		// A character cell is about twice as tall as it is wide
		along = dx ? (this.items[i].x - cur.x) * dx : (this.items[i].y - cur.y) * dy * 2;
		across = dx ? Math.abs(this.items[i].y - cur.y) * 2 : Math.abs(this.items[i].x - cur.x);
		if (along > 0) {
			score = along + across * 2;
			if (best < 0 || score < best_score) {
				best = i;
				best_score = score;
			}
		} else if (along < 0) {
			score = along + across * 2;
			if (wrap < 0 || score < wrap_score) {
				wrap = i;
				wrap_score = score;
			}
		}
	}
	if (best < 0 && wrap < 0)
		return false;
	this.select(best >= 0 ? best : wrap);
	return true;
};

// The index of the item after the current one when the items are taken row
// by row, left to right (the first one, after the last), so that Tab reaches
// every item of a menu with its items in more than one column
MenuBar.prototype.next_in_order = function()
{
	var cur = this.items[this.current];
	var best = -1, first = 0;
	var i, it, b;

	for (i = 0; i < this.items.length; i++) {
		it = this.items[i];
		b = this.items[first];
		if (it.y < b.y || (it.y == b.y && it.x < b.x))
			first = i;
		if (!cur)
			continue;
		if (it.y < cur.y || (it.y == cur.y && it.x <= cur.x))
			continue;
		if (best < 0 || it.y < this.items[best].y
			|| (it.y == this.items[best].y && it.x < this.items[best].x))
			best = i;
	}
	return best >= 0 ? best : first;
};

// Returns '' for a key that moved the bar (the arrow keys, Home, End and Tab),
// the current item's command for Enter, and any other key unchanged (a
// hot-key also moves the bar to its item)
// Where the items are in a single column, the left and right arrow keys have
// no item to move to: the right arrow key then returns the current item's
// command, as Enter does, and the left arrow key is returned unchanged (for
// the caller to back out of the menu with, if it has somewhere to go)
MenuBar.prototype.handle = function(key)
{
	var before = this.current;
	var ret = this.handle_key(key);

	if (this.current != before) {
		if (key == KEY_HOVER)
			lightbar_sound("hover");
		else if (ret === '')
			lightbar_sound("move");
	} else if (ret && before >= 0 && (key == '\r' || key == KEY_RIGHT)
		&& ret == this.items[before].cmd)
		lightbar_sound("choose");
	if (ret && ret === key && this.find_key(key) >= 0)	// an item's hot-key
		lightbar_sound("hotkey");
	return ret;
};

MenuBar.prototype.handle_key = function(key)
{
	this.sync();
	if (!key || !this.items.length)
		return key;
	switch (key) {
		case KEY_UP:
			this.move(0, -1);
			return '';
		case KEY_DOWN:
			this.move(0, 1);
			return '';
		case KEY_LEFT:
			return this.move(-1, 0) ? '' : key;
		case KEY_RIGHT:
			if (this.move(1, 0))
				return '';
			return (this.current < 0) ? key : this.items[this.current].cmd;
		case '\t':	// the next item in reading order (row by row), wrapping at the end
			if (this.items.length < 2)
				return key;
			this.select(this.next_in_order());
			return '';
		case KEY_HOME:
			this.select(0);
			return '';
		case KEY_END:
			this.select(this.items.length - 1);
			return '';
		case KEY_HOVER:	// the mouse pointer moved onto a hot-spot: an item's is selected
			var hover = (typeof console.get_hover == "function") ? console.get_hover() : "";
			if (!hover)	// (typed)
				break;
			if (this.find(hover) >= 0)
				this.select(this.find(hover));
			return '';
		case '\r':
			if (this.current < 0)
				return key;
			return this.items[this.current].cmd;
	}
	this.select(this.find_key(key));
	return key;
};

// Leaves only the items whose command is one of 'keys' selectable (for a menu
// that lists commands the user may not have): the highlighted item stays
// highlighted unless it is one of those removed, then the first one is
MenuBar.prototype.restrict = function(keys)
{
	var i;
	var cmd;

	this.sync();
	cmd = this.items[this.current] ? this.items[this.current].cmd : undefined;
	this.draw(this.current, false);
	for (i = this.items.length - 1; i >= 0; i--) {
		if (keys.indexOf(this.items[i].cmd.toUpperCase()) < 0)
			this.items.splice(i, 1);
	}
	this.current = this.items.length ? 0 : -1;
	for (i = 0; cmd !== undefined && i < this.items.length; i++) {
		if (this.items[i].cmd == cmd)
			this.current = i;
	}
	this.draw(this.current, true);
};

// While waiting for a key: moving the mouse pointer onto an item selects it,
// where the terminal reports mouse movement (any-event tracking) and
// console.get_hover() exists. Returns whether this turned the tracking on.
MenuBar.prototype.hover_on = function()
{
	if (!this.usable() || !this.items.length || typeof console.get_hover != "function")
		return false;
	var mode = console.mouse_mode;
	if (!mode || (mode & MOUSE_MODE_ANY))	// no mouse (hot-spots), or already on
		return false;
	console.mouse_mode = mode | MOUSE_MODE_ANY;
	return true;
};

MenuBar.prototype.hover_off = function(was_off)
{
	if (was_off && (console.mouse_mode & MOUSE_MODE_ANY))
		console.mouse_mode &= ~MOUSE_MODE_ANY;
};

// The highlighted item is highlighted only while waiting for a key: once one
// is returned, a menu left on the screen (e.g. when the user quits it) shows
// no highlighted item. Waiting again highlights it again, when the menu came
// from a display file that is still on the screen (a script's show() draws
// the highlight itself).
MenuBar.prototype.light = function()
{
	if (!this.nbars)
		return;
	this.sync();
	if (this.current >= 0 && this.lit != this.current)
		this.draw(this.current, true);
};

MenuBar.prototype.unlight = function()
{
	if (this.lit >= 0)
		this.draw(this.lit, false);
};

// Like getkey(), for a prompt displayed with console.mnemonics(): the arrow
// keys, Home and End move the bar until the user presses Tab, which moves the
// focus to the prompt's command words (see K_LIGHTBAR in sbbsdefs.js). Keys
// are not echoed.
MenuBar.prototype.getkeys = function(keys)
{
	var key;
	var nav = KEY_UP + KEY_DOWN + KEY_LEFT + KEY_RIGHT + KEY_HOME + KEY_END;

	var mode = K_UPPER | (this.usable() ? K_LIGHTBAR : 0) | K_NOCRLF | K_NOECHO;

	this.adopt_hint_row();
	this.light();
	var hover = this.hover_on();
	if (hover)
		nav += KEY_HOVER;
	key = this.getkeys_loop(keys, nav, mode);
	this.hover_off(hover);
	this.unlight();
	return key;
};

MenuBar.prototype.getkeys_loop = function(keys, nav, mode)
{
	var key;

	while (bbs.online && !js.terminated) {
		// Tab is handled here (not by the terminal server) while the items
		// have the focus, so that the item can be un-highlighted when the
		// focus moves to the prompt's command words
		key = console.getkeys(keys + nav + (this.usable() && this.items.length ? "\t" : ""), 0, mode);
		if (typeof key !== 'string')	// Ctrl-C
			return '';
		// The mouse pointer moved onto a command word of the prompt (one of
		// 'keys' that isn't an item's): the focus moves to the prompt, as
		// with Tab, and the terminal server selects that word
		if (key == KEY_HOVER && this.usable() && this.items.length) {
			var hover = console.get_hover(/* peek: */true);
			if (hover && this.find(hover) < 0
				&& (hover == '\r' || (keys && keys.indexOf(hover.toUpperCase()) >= 0))) {
				console.ungetkeys(KEY_HOVER, true);	// (after the Tab, below)
				key = '\t';
			}
		}
		if (key == '\t') {
			// the prompt's command words get the focus (the terminal server
			// takes this Tab), and the current item is no longer highlighted
			this.draw(this.current, false);
			console.ungetkeys('\t', true);
			key = console.getkeys(keys + nav, 0, mode);
			if (typeof key !== 'string')
				return '';
			if (keys && keys.indexOf(key) >= 0)
				return key;
			this.draw(this.current, true);	// any other key: the focus is back on the items
		}
		key = this.handle(key);
		if (key === '')
			continue;
		if (!keys || keys.indexOf(key) >= 0)
			return key;
	}
	return '';
};

// Wait for one of 'keys' (any key when omitted), moving the bar meanwhile;
// returns '' on disconnect
MenuBar.prototype.getkey = function(keys, mode)
{
	var key = '';

	this.adopt_hint_row();
	this.light();
	var hover = this.hover_on();
	while (bbs.online && !js.terminated) {
		key = this.handle(console.getkey(mode === undefined ? K_UPPER : mode));
		if (key === '')
			continue;
		if (!keys || keys.indexOf(key) >= 0)
			break;
	}
	this.hover_off(hover);
	this.unlight();
	return key;
};

this;
