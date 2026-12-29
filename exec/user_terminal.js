// User terminal settings menu
// for Synchronet v3.21+

// Run from the Terminal Server via js.exec()

"use strict";

require("sbbsdefs.js", 'P_SAVEATR');
require("userdefs.js", 'USER_ANSI');
require("gettext.js", 'gettext');
require("cga_defs.js", 'LIGHTCYAN');
var prompts = bbs.mods.prompts || load(bbs.mods.prompts = {}, "user_info_prompts.js");
var termdesc = bbs.mods.termdesc || load(bbs.mods.termdesc = {}, "termdesc.js");
var options = load("modopts.js", "user_terminal", {});
if (!options.option_fmt)
	options.option_fmt = "\x01v[\x01V%c\x01v] %s";
if (!options.option_with_val_fmt)
	options.option_with_val_fmt = "\x01v[\x01V%c\x01v] %s: \x01V%s";

// The first item is highlighted at first, unless modopts.ini has highlight = false
// (then Enter quits until the user moves the bar)
var bar = new (load({}, "menubar.js").MenuBar)(options.highlight === false ? false : undefined);
// The highlighted item's hint is shown in the blank row above the prompt
bar.hint_align = "center";
bar.hint_attr = LIGHTCYAN;

// Adds an item "[key] label: value", cutting a long value to fit the width of
// the terminal, with its hint
function val_item(key, label, value, hint)
{
	var room = console.screen_columns - 1 - (4 + label.length + 2);
	value = String(value);
	if (room >= 4 && value.length > room)
		value = value.substr(0, room - 1) + "~";
	bar.item(key, format(options.option_with_val_fmt, key, label, value), hint);
}

// The sysop's Terminal Animations setting (formerly spinning_pause_prompt)
var main_cfg = load({}, "cfglib.js").read("main.ini");
var animation = (main_cfg.animation !== undefined) ? main_cfg.animation
	: (main_cfg.spinning_pause_prompt !== false);

prompts.operation = "";

function on_or_off(on)
{
	return bbs.text(on ? bbs.text.On : bbs.text.Off);
}

function confirm(text, yes)
{
	if (yes)
		return console.yesno(text, P_WORDWRAP) && !console.aborted;
	else
		return !console.noyes(text, P_WORDWRAP);
}

function term_supports(x)
{
	if (user.number == js.global.user.number)
		return x ? console.term_supports(x) : console.term_supports();
	return x ? (user.settings & x) : user.settings;
}

while(bbs.online && !js.terminated) {
	var keys = '\r';
	console.aborted = false;
	if (user.number === js.global.user.number) {
		js.global.user.settings = user.settings;
		bbs.load_user_text();
		console.term_updated();
	}
	console.clear();
	console.print((options.header_prefix || "\x01v")
		+ (options.header || (gettext("Terminal Settings") + " " + gettext("for")))
		+ format(options.user_fmt || " \x01V%s\x01v:", user.alias, user.number), P_WORDWRAP);
	console.newline(2);
	val_item('T', gettext("Type")
				,termdesc.type(/* verbosity: */1, (bbs.sys_status & SS_USERON)
					&& (user.number == js.global.user.number && !user.is_guest && false) ? undefined : user)
				,gettext("Detect or choose your terminal type"));
	keys += 'T';
	
	bar.item('W', format(options.option_with_val_fmt, 'W', options.text_width || gettext("Width"), termdesc.columns(true, user))
		,gettext("Columns: detected or a fixed number"));
	keys += 'W';
	
	bar.item('H', format(options.option_with_val_fmt, 'H', options.text_height || gettext("Height"), termdesc.rows(true, user))
		,gettext("Rows: detected or a fixed number"));
	keys += 'H';

	bar.item('P', format(options.option_with_val_fmt, 'P', options.text_pause || gettext("Screen Pause")
		, on_or_off(user.settings & USER_PAUSE))
		,gettext("Pause after each screenful"));
	keys += 'P';

	if (term_supports(USER_ANSI)) {
		bar.item('C', format(options.option_with_val_fmt, 'C', options.text_color || gettext("Color")
			, (term_supports(USER_ICE_COLOR) ? bbs.text(bbs.text.TerminalIceColor) : "") + on_or_off(term_supports(USER_COLOR)))
			,gettext("Colors, and bright (iCE) backgrounds"));
		keys += 'C';
	}
	if (term_supports(USER_ANSI) && prompts.mouse_question(user)) {
		bar.item('M', format(options.option_with_val_fmt, 'M', options.text_mouse || gettext("Mouse"), on_or_off(term_supports(USER_MOUSE)))
			,gettext("Click menu items with the mouse"));
		keys += 'M';
	}
	bar.item('S', format(options.option_with_val_fmt, 'S', options.text_sound || gettext("Sound")
		, on_or_off(!(user.settings & USER_NO_SOUND)))
		,gettext("Allow beeps and other sounds"));
	keys += 'S';
	if (animation) {
		// Off (the "no spinning cursor at pause prompts" setting), on with a
		// spinning cursor at every prompt, or on (only at pause prompts)
		val_item('A', options.text_animation || gettext("Animation")
			, (user.settings & USER_NOPAUSESPIN) ? bbs.text(bbs.text.Off)
			: (user.settings & USER_SPIN) ? bbs.text(bbs.text.On) + ", " + gettext("Spinning Cursor")
			: bbs.text(bbs.text.On)
			, gettext("Text and colors that move, fade or pulse"));
		keys += 'A';
	}
	if (!term_supports(USER_PETSCII)) {
		bar.item('B', format(options.option_with_val_fmt, 'B', options.text_backspace || gettext("Backspace")
			, (user.settings & USER_SWAP_DELETE) ? options.text_del || gettext("DEL") : options.text_ctrl_h || gettext("Ctrl-H"))
			,gettext("What your Backspace key sends"));
		keys += 'B';
	}
	if ((user.settings & (USER_AUTOTERM | USER_PETSCII)) != (USER_AUTOTERM | USER_PETSCII)) {
		bar.item('E', format(options.option_fmt, 'E', options.text_charset || gettext("Character Set/Encoding"))
			,gettext("Choose your character set (encoding)"));
		keys += 'E';
	}
	bar.show();
	if (bar.hint_row && console.screen_columns < 80) {	// a blank row between the items and the hint
		console.newline();
		bar.hint_row = console.current_row + 1;
	}
	console.newline();
	var prompt = options.prompt || "\x01v@Which@ or \x01V~@QUITCHAR@\x01v to @Quit@: \x01V";
	// A prompt with command words (~) is a lightbar too, and its Quit key is
	// the one that doesn't collide with an item's
	var mnemonic_prompt = (prompt.indexOf('~') >= 0);
	var quit_key = 'Q';
	if (mnemonic_prompt) {
		console.cmd_keys = keys.replace('\r', '');
		quit_key = console.quit_key;
		console.mnemonics(prompt, P_SAVEATR);
	} else {
		console.putmsg(prompt, P_SAVEATR);
		console.add_hotspot(quit_key);
	}
	keys += quit_key;
	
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
		case 'T':
			if (confirm(bbs.text(bbs.text.AutoTerminalQ), user.settings & USER_AUTOTERM)) {
				user.settings |= USER_AUTOTERM;
				user.settings &= ~(USER_ANSI | USER_RIP | USER_WIP | USER_HTML | USER_PETSCII | USER_UTF8);
				if (user.number === js.global.user.number)
					user.settings |= console.autoterm;
			}
			else if (!console.aborted)
				user.settings &= ~USER_AUTOTERM;
			if (console.aborted)
				break;
			if (!(user.settings & USER_AUTOTERM)) {
				if (confirm(bbs.text(bbs.text.AnsiTerminalQ), user.settings & USER_ANSI)) {
					user.settings |= USER_ANSI;
					user.settings &= ~USER_PETSCII;
				} else
					user.settings &= ~USER_ANSI;
			}
			if (console.aborted)
				break;
			if (!(user.settings & USER_AUTOTERM)
				&& (term_supports() & (USER_ANSI|USER_NO_EXASCII)) == USER_ANSI) {
				if (!console.noyes(bbs.text(bbs.text.RipTerminalQ), P_WORDWRAP) && !console.aborted)
					user.settings |= USER_RIP;
				else
					user.settings &= ~USER_RIP;
			}
			break;
		case 'E':
			prompts.get_charset(user);
			break;
		case 'B':
			prompts.get_backspace(user);
			break;
		case 'C':
			prompts.get_color(user);
			break;
		case 'W':
			prompts.get_columns(user);
			break;
		case 'H':
			prompts.get_rows(user);
			break;
		case 'M':
			prompts.get_mouse(user);
			break;
		case 'S':
			var sound = confirm(gettext("Allow beeps and other sounds"), !(user.settings & USER_NO_SOUND));
			if (console.aborted)
				break;
			if (sound)
				user.settings &= ~USER_NO_SOUND;
			else
				user.settings |= USER_NO_SOUND;
			break;
		case 'P':
			var pause = confirm(gettext("Pause after each screenful"), user.settings & USER_PAUSE);
			if (console.aborted)
				break;
			if (pause)
				user.settings |= USER_PAUSE;
			else
				user.settings &= ~USER_PAUSE;
			break;
		case 'A':	// Animation: off, on, or on with a spinning cursor at every prompt
			var animated = confirm(gettext("Text and colors that move, fade or pulse")
				, !(user.settings & USER_NOPAUSESPIN));
			if (console.aborted)
				break;
			if (!animated) {
				user.settings |= USER_NOPAUSESPIN;
				user.settings &= ~USER_SPIN;
				break;
			}
			user.settings &= ~USER_NOPAUSESPIN;
			var spin = confirm(gettext("Spinning cursor at every prompt"), user.settings & USER_SPIN);
			if (console.aborted)
				break;
			if (spin)
				user.settings |= USER_SPIN;
			else
				user.settings &= ~USER_SPIN;
			break;
		case quit_key:
		case '\r':
			console.clear_hotspots();
			exit();
	}
}
