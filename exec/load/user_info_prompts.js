// User Information Prompts Library
// for Synchronet Terminal Server v3.21+

require("userdefs.js", "USER_AUTOTERM");
require("sbbsdefs.js", "UQ_ALIASES");
require("smbdefs.js", "NET_INTERNET");
require("key_defs.js", "KEY_DEL");
require("gettext.js", "gettext");

"use strict";

var PETSCII_DELETE = CTRL_T;
var PETSCII_UPPERLOWER = 14;

// Draw each answer's input field in the input line color ('input_line' option
// in the [user_info_prompts] section of modopts.ini, default: true)
var input_line = load("modopts.js", "user_info_prompts", "input_line", true) === false ? 0 : K_LINE;

var kmode = (system.newuser_questions & UQ_NOEXASC) | K_EDIT | K_AUTODEL | K_TRIM | input_line;
if (!(system.newuser_questions & UQ_NOUPRLWR))
	kmode |= K_UPRLWR;

var operation = this.argc ? argv[0] : "";

function confirm(text, yes)
{
	if (yes)
		return console.yesno(text, P_WORDWRAP) && !console.aborted;
	else
		return !console.noyes(text, P_WORDWRAP);
}

function ask_to_cancel(msg)
{
	console.aborted = false;
	if (msg) {
		console.print(msg, P_WORDWRAP);
		console.cond_newline();
	}
	if (operation && !console.yesno(gettext("Continue") + " " + gettext(operation), P_WORDWRAP))
		exit(1);
}

// Whether the question with the 'bit' (UQ_*) may be left unanswered
function optional(bit)
{
	return Boolean((system.newuser_questions_optional || 0) & bit);
}

// The question 'text' (a prompt), marked as optional when it is
function question(text, bit, maxlen)
{
	if (!text || !optional(bit))
		return fit_question(text, maxlen);
	// Before the colon ending the question's first line (and the conditional
	// continuation before it), else at the end of that line: after any example
	var eol = text.indexOf("\r\n");
	if (eol < 0)
		eol = text.length;
	var line = text.slice(0, eol);
	var m = line.match(/(\x01\\)?:(\s|\x01.)*$/) || line.match(/(\s|\x01.)*$/);
	var i = m.index;
	return fit_question(text.slice(0, i) + " " + gettext("(optional)", "optional_question") + text.slice(i), maxlen);
}

// Continue a question on the next line, before its colon, when the colon and
// an answer of maxlen characters wouldn't fit on the screen after it (getstr()
// would otherwise shorten the answer to fit). Narrower screens always continue
// there (Ctrl-A \).
function fit_question(text, maxlen)
{
	if (!text || !maxlen || console.screen_columns < 80)
		return text;
	var eol = text.indexOf("\r\n");
	if (eol < 0)
		eol = text.length;
	var line = text.slice(0, eol);
	var m = line.match(/\x01\\:(\s|\x01.)*$/);
	if (!m)
		return text;
	var width = console.strlen(bbs.expand_atcodes(line, true));
	if (width + maxlen < console.screen_columns)
		return text;
	return text.slice(0, m.index) + "\r\n" + text.slice(m.index);
}

// The UQ_* bit of the location question (also asked with the address)
function location_bit()
{
	return (system.newuser_questions & UQ_LOCATION) ? UQ_LOCATION : UQ_ADDRESS;
}

// Whether 'name' is the alias of the existing user 'user' (ignoring case),
// so not a name already in use by someone else
function own_alias(user, name)
{
	return user.number > 0 && name.toLowerCase() == String(user.alias).toLowerCase();
}

// What's said when a question is answered with nothing (or Ctrl-C): nothing
// when it's the optional question with the 'bit' (UQ_*)
function answer_required(bit)
{
	if (bit && optional(bit))
		return "";
	return gettext("An answer is required.", "answer_required");
}

// Whether 'name' is in use in 'field' by a user other than 'user'
function name_in_use(field, name, user)
{
	if (!bbs.matchuserdata(field, name, /* match_del: */false, user ? user.number : 0))
		return false;
	console.print(bbs.text(bbs.text.NameAlreadyInUse), P_WORDWRAP);
	return true;
}

function get_lang(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.Language))
		return;
	var lang = bbs.mods.lang || load(bbs.mods.lang = {}, "lang.js");
	if (lang.count() < 2)
		return;
	// No yes/no question first: the list names each language in that language
	while (bbs.online) {
		console.line_counter = 0; // the list's clear screen needn't pause first
		var chosen = lang.select(user);
		if (!bbs.online)
			return;
		if (!chosen || console.aborted) { // Quit isn't a choice of the default
			ask_to_cancel();
			continue;
		}
		break;
	}
	// Confirm the choice, in the chosen language, on a clear screen
	var i = lang.list().indexOf(user.lang || "");
	console.clear();
	console.print("\x01b\x01h[\x01c@CHECKMARK@\x01b] \x01y" + bbs.text(bbs.text.Language)
		+ ": \x01w" + lang.desc_list()[i < 0 ? 0 : i] + "\x01n\r\n", P_ATCODES);
}

function get_autoterm(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.AutoTerminalQ))
		return;
	while (bbs.online) {
		var autoterm = console.yesno(bbs.text(bbs.text.AutoTerminalQ), P_WORDWRAP);
		if (console.aborted) {
			ask_to_cancel();
			continue;
		}
		if (autoterm) {
			user.settings |= USER_AUTOTERM;
			user.settings |= console.autoterm;
		} else
			user.settings &= ~USER_AUTOTERM;
		console.term_updated();
		break;
	}
}

function get_ansi(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.AnsiTerminalQ))
		return;
	while (bbs.online) {
		var ansi = confirm(bbs.text(bbs.text.AnsiTerminalQ), user.settings & USER_ANSI);
		if (console.aborted) {
			ask_to_cancel();
			continue;
		}
		if (ansi)
			user.settings |= USER_ANSI;
		else
			user.settings &= ~(USER_ANSI | USER_AUTOTERM);
		console.term_updated();
		break;
	}
}

function get_color(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.ColorTerminalQ))
		return;
	while (bbs.online) {
		var color = confirm(bbs.text(bbs.text.ColorTerminalQ), user.settings & USER_COLOR);
		if (console.aborted) {
			ask_to_cancel();
			continue;
		}
		if (color) {
			var ice = user.settings & USER_ICE_COLOR;
			user.settings |= USER_COLOR;
			if (confirm(bbs.text(bbs.text.IceColorTerminalQ), ice))
				user.settings |= USER_ICE_COLOR;
			else
				user.settings &= ~USER_ICE_COLOR;
			if (user.number == js.global.user.number && (user.settings & USER_ICE_COLOR) != ice) {
				// Apply now: iCE color replaces the default blink fonts (and vice versa)
				js.global.user.settings = user.settings;
				load({}, "cterm_lib.js").bright_background(Boolean(user.settings & USER_ICE_COLOR));
				load({}, "fonts.js", "default");
			}
		}
		else
			user.settings &= ~(USER_COLOR | USER_AUTOTERM);
		console.term_updated();
		break;
	}
}

// What the terminal of the current session reported about mouse reporting
// support (1 = supported, 0 = not supported, -1 = no report), when the
// user's terminal settings are auto-detected
function mouse_detected(user)
{
	if (!user)
		user = js.global.user;
	if (user.number != js.global.user.number || !(user.settings & USER_AUTOTERM)
		|| console.mouse_detected === undefined)
		return -1;
	return console.mouse_detected;
}

// The question to ask about mouse reporting ("" when there's none to ask:
// the terminal reported it isn't supported)
function mouse_question(user)
{
	if (mouse_detected(user) == 0)
		return "";
	return bbs.text(bbs.text.MouseTerminalQ);
}

function get_mouse(user)
{
	if (!user)
		user = js.global.user;
	var question = mouse_question(user);
	if (!question)
		return;
	var dflt = user.settings & USER_MOUSE;
	if ((bbs.sys_status & SS_NEWUSER) && mouse_detected(user) > 0)
		dflt = true;
	while (bbs.online) {
		var mouse = confirm(question, dflt);
		if (console.aborted) {
			ask_to_cancel();
			continue;
		}
		if (mouse)
			user.settings |= USER_MOUSE;
		else
			user.settings &= ~USER_MOUSE;
		console.term_updated();
		break;
	}
}

function get_charset(user)
{
	if (!user)
		user = js.global.user;
	if (!(user.settings & USER_AUTOTERM)) {
		if (!console.noyes(bbs.text(bbs.text.Utf8TerminalQ), P_WORDWRAP))
			user.settings |= USER_UTF8;
		else {
			if (console.aborted)
				return false;
			user.settings &= ~USER_UTF8;
			/***
			if (!(user.settings & USER_UTF8)) {
				user.settings &= ~(USER_ANSI | USER_COLOR | USER_ICE_COLOR);
				if (!console.noyes(bbs.text(bbs.text.PetTerminalQ), P_WORDWRAP))
					user.settings |= USER_PETSCII | USER_COLOR;
				else if (!console.aborted)
					user.settings &= ~USER_PETSCII;
			}
			***/
		}
	}
	if (console.aborted)
		return false;
	if (!(user.settings & USER_PETSCII)) {
		if (!(user.settings & USER_UTF8) && !confirm(bbs.text(bbs.text.ExAsciiTerminalQ), !(user.settings & USER_NO_EXASCII)))
			user.settings |= USER_NO_EXASCII;
		else if (!console.aborted)
			user.settings &= ~USER_NO_EXASCII;
	}
	return true;
}

function get_backspace(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.HitYourBackspaceKey))
		return;
	function set_settings(settings) {
		user.settings = settings;
		if (user.number == js.global.user.number)
			js.global.user.settings = settings;
	}
	// A reply that wouldn't fit after the prompt starts on the next line, under
	// the question text (after the "[*] " mark)
	function reply_line(text) {
		if (console.current_column + console.strlen(text.replace(/\s+$/, "")) >= console.screen_columns)
			console.print("\r\n    ");
	}
	var swap_delete = user.settings & USER_SWAP_DELETE;
	var decided = false;
	var tries = 0;
	while (bbs.online) {
		console.putmsg(bbs.text(bbs.text.HitYourBackspaceKey));
		set_settings(user.settings & ~USER_SWAP_DELETE); // defeat getkey() translating to BS automatically
		console.clearkeybuffer(); // drop type-ahead (e.g. Enter after a hot-key Y/N answer)
		var key = console.getkey(K_CTRLKEYS);
		if (operation && (key == '\r' || key == '\n')) {
			console.cond_newline();
			if (++tries >= 3) // don't trap the caller
				break;
			continue;
		}
		var code = key.charCodeAt(0);
		var reply = format(bbs.text(bbs.text.CharacterReceivedFmt), code, code);
		reply_line(reply);
		console.print(reply, P_WORDWRAP);
		if (key == '\b') {
			decided = true;
			break;
		}
		if (key == KEY_DEL) {
			if (console.yesno(bbs.text(bbs.text.SwapDeleteKeyQ), P_WORDWRAP))
				set_settings(user.settings | USER_SWAP_DELETE);
			decided = true;
			break;
		}
		if (key == PETSCII_DELETE) {
			set_settings(user.settings | USER_PETSCII | USER_COLOR);
			decided = true;
			break;
		}
		if (!operation)
			break;
		if (bbs.online) {
			bbs.logline(LOG_NOTICE, "N!", format("Unsupported backspace key received: %02Xh", code));
			var reply = format(bbs.text(bbs.text.InvalidBackspaceKeyFmt), code);
			reply_line(reply);
			console.putmsg(reply);
		}
		if (++tries >= 3) // don't trap the caller
			break;
	}
	if (!decided) // keep the backspace handling the user had
		set_settings(user.settings | swap_delete);
	console.term_updated();
}

function get_terminal(user, options)
{
	if (console.autoterm && options.autoterm !== false)
		get_autoterm();
	else if (user.settings & USER_AUTOTERM)
		user.settings |= console.autoterm;
	if (!(user.settings & USER_PETSCII)) {
		if (options.backspace !== false)
			get_backspace();
		if (!(user.settings & (USER_AUTOTERM | USER_PETSCII)))
			get_ansi();
	}
	if (user.settings & USER_ANSI) {
		user.rows = 0; // TERM_ROWS_AUTO
		user.cols = 0; // TERM_COLS_AUTO
		if ((system.newuser_questions & UQ_COLORTERM) && !(user.settings & USER_RIP))
			get_color();
		if (options.mouse !== false)
			get_mouse();
	}
	if (user.settings & USER_PETSCII) {
		console.autoterm |= USER_PETSCII;
		console.putbyte(PETSCII_UPPERLOWER);
		console.putmsg(bbs.text(bbs.text.PetTerminalDetected));
	} else if (!(user.settings & USER_UTF8)) {
		if (options.charset === false)
			user.settings &= ~USER_NO_EXASCII;
		else
			get_charset();
	}
	console.term_updated();
}

function get_columns(user)
{
	if (!user)
		user = js.global.user;
	console.putmsg(bbs.text(bbs.text.HowManyColumns));
	var val = String(user.screen_columns || "");
	val = console.getstr(val, 3, K_EDIT | K_AUTODEL | K_NUMBER | input_line);
	if (val < 0)
		return false;
	user.screen_columns = val;
	if (user.number === js.global.user.number) {
		js.global.user.screen_columns = user.screen_columns;
		console.getdimensions();
	}
	return true;
}

function get_rows(user)
{
	if (!user)
		user = js.global.user;
	console.putmsg(bbs.text(bbs.text.HowManyRows));
	var val = String(user.screen_rows || "");
	val = console.getstr(val, 3, K_EDIT | K_AUTODEL | K_NUMBER | input_line);
	if (val < 0)
		return false;
	user.screen_rows = val;
	if (user.number === js.global.user.number) {
		js.global.user.screen_rows = user.screen_rows;
		console.getdimensions();
	}
	return true;
}

function get_alias(user)
{
	if (!user)
		user = js.global.user;
	var prompt = bbs.text(bbs.text.EnterYourRealName);
	if (system.newuser_questions & UQ_ALIASES)
		prompt = bbs.text(bbs.text.EnterYourAlias);
	while (prompt && bbs.online) {
		console.putmsg(prompt, P_SAVEATR);
		var alias = console.getstr(user.alias, LEN_ALIAS, kmode);
		if (!operation && (alias == user.alias || console.aborted))
			return false;
		if (console.aborted || !alias) {
			ask_to_cancel(answer_required());
			if (!operation)
				return false;
			continue;
		}
		if (!bbs.check_name(alias, /* unique: */!own_alias(user, alias))
			|| name_in_use(U_NAME, alias, user)
			|| (!(system.newuser_questions & UQ_ALIASES) && !bbs.check_realname(alias))) {
			bbs.logline(LOG_NOTICE, "N!", format("Invalid or duplicate user real name or alias: '%s'", alias));
			ask_to_cancel();
			if (!operation)
				return false;
			continue;
		}
		user.alias = alias;
		break;
	}
	return true;
}

function get_name(user)
{
	if (!user)
		user = js.global.user;
	if ((system.newuser_questions & UQ_ALIASES) && (system.newuser_questions & UQ_REALNAME)) {
		while (bbs.online && bbs.text(bbs.text.EnterYourRealName)) {
			console.putmsg(question(bbs.text(bbs.text.EnterYourRealName), UQ_REALNAME, LEN_NAME), P_SAVEATR);
			var name = console.getstr(user.name, LEN_NAME, kmode);
			// (at logon, a blank answer to an optional question still stores the alias)
			if (!operation && ((name && name == user.name) || console.aborted))
				return false;
			if (!name && !console.aborted && optional(UQ_REALNAME)) {
				// A blank name becomes the alias: for a new user, newuser.cpp sets it
				user.name = operation ? "" : user.alias;
				break;
			}
			if (console.aborted || !name) {
				ask_to_cancel(answer_required(UQ_REALNAME));
				if (!operation)
					return false;
				continue;
			}
			// When the real name is optional, the alias is accepted as it is
			// (it's what a new user's blank answer becomes)
			var as_alias = optional(UQ_REALNAME)
				&& name.toLowerCase() == String(user.alias).toLowerCase();
			if (!bbs.check_name(name, /* unique: */!own_alias(user, name))
				|| (!as_alias && !bbs.check_realname(name))
				|| ((system.newuser_questions & UQ_DUPREAL)
					&& name_in_use(U_NAME, name, user))) {
				bbs.logline(LOG_NOTICE, "N!", format("Invalid or duplicate user real name: '%s'", name));
				ask_to_cancel();
				if (!operation)
					return false;
			} else {
				user.name = name;
				break;
			}
		}
	}
	else if (system.newuser_questions & UQ_COMPANY && bbs.text(bbs.text.EnterYourCompany)) {
		console.putmsg(bbs.text(bbs.text.EnterYourCompany), P_SAVEATR);
		user.name = console.getstr(user.name, LEN_NAME, kmode);
		if (console.aborted)
			ask_to_cancel();
	}
}

function get_handle(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.EnterYourHandle))
		return;
	while (bbs.online) {
		console.putmsg(bbs.text(bbs.text.EnterYourHandle), P_SAVEATR);
		var handle = console.getstr(user.handle, LEN_HANDLE
			, input_line | K_EDIT | K_AUTODEL | K_TRIM | (system.newuser_questions & UQ_NOEXASC)); // don't use kmode here
		if (!operation && (handle == user.handle || console.aborted))
			return false;
		if (console.aborted) {
			ask_to_cancel(answer_required());
			continue;
		}
		if (!handle) {
			ask_to_cancel(answer_required());
			continue;
		}
		var reason = 0; // var is function-scoped: reset it for each attempt
		if (handle.indexOf('\xff') >= 0)
			reason = bbs.text.NameHasInvalidChars;
		else if (bbs.trashcan("name", handle))
			reason = bbs.text.NameNotAllowed;
		else if ((system.newuser_questions & UQ_DUPHAND)
				&& bbs.matchuserdata(U_HANDLE, handle))
			reason = bbs.text.NameAlreadyInUse;
		if (reason) {
			bbs.logline(LOG_NOTICE, "N!", format("Invalid or duplicate user handle: '%s'", handle));
			ask_to_cancel(bbs.text(reason));
		} else {
			user.handle = handle;
			break;
		}
	}
}

function get_address(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.EnterYourAddress))
		return;
	while (bbs.online) {
		console.putmsg(question(bbs.text(bbs.text.EnterYourAddress), UQ_ADDRESS, LEN_ADDRESS), P_SAVEATR);
		user.address = console.getstr(user.address, LEN_ADDRESS, kmode)
		if (!operation && console.aborted)
			return false;
		if (console.aborted) {
			ask_to_cancel(answer_required(UQ_ADDRESS));
			continue;
		}
		if (user.address || optional(UQ_ADDRESS))
			break;
		ask_to_cancel(gettext("Sorry, that address is not acceptable", "bad_user_address"));
	}
}

function get_location(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.EnterYourCityState))
		return;
	while (bbs.online) {
		console.putmsg(question(bbs.text(bbs.text.EnterYourCityState), location_bit(), LEN_LOCATION), P_SAVEATR);
		var location = console.getstr(user.location, LEN_LOCATION, kmode)
		if (!operation && (location == user.location || console.aborted))
			return false;
		if (console.aborted) {
			ask_to_cancel(answer_required(location_bit()));
			continue;
		}
		if (!location && optional(location_bit())) {
			user.location = location;
			break;
		}
		if (!(system.newuser_questions & UQ_NOCOMMAS) && location.indexOf(',') < 1)
			ask_to_cancel(bbs.text(bbs.text.CommaInLocationRequired));
		else if (location) {
			user.location = location;
			break;
		}
		else
			ask_to_cancel(answer_required(location_bit()));
	}
}

function get_zipcode(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.EnterYourZipCode))
		return;
	while (bbs.online) {
		console.putmsg(question(bbs.text(bbs.text.EnterYourZipCode), UQ_ADDRESS, LEN_ZIPCODE), P_SAVEATR);
		var zipcode = console.getstr(user.zipcode, LEN_ZIPCODE, kmode | K_UPPER);
		if (!operation && (zipcode == user.zipcode || console.aborted))
			return false;
		if (console.aborted) {
			ask_to_cancel(answer_required(UQ_ADDRESS));
			continue;
		}
		if (zipcode || optional(UQ_ADDRESS)) {
			user.zipcode = zipcode;
			break;
		}
		ask_to_cancel(answer_required(UQ_ADDRESS));
	}
}

function get_phone(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.EnterYourPhoneNumber))
		return;
	var usa = false;
	if (bbs.text(bbs.text.CallingFromNorthAmericaQ))
		usa = console.yesno(bbs.text(bbs.text.CallingFromNorthAmericaQ), P_WORDWRAP);
	while (bbs.online) {
		console.putmsg(question(bbs.text(bbs.text.EnterYourPhoneNumber), UQ_PHONE, LEN_PHONE));
		var phone;
		if (!usa) {
			phone = console.getstr(user.phone, LEN_PHONE, kmode);
			if (!operation && (phone == user.phone || console.aborted))
				return false;
			if (console.aborted) {
				ask_to_cancel(answer_required(UQ_PHONE));
				continue;
			}
			if (!phone && optional(UQ_PHONE)) {
				user.phone = phone;
				break;
			}
			if (phone.length < 5) {
				ask_to_cancel(gettext("Sorry, that phone number is not acceptable", "bad_user_phone"));
				continue;
			}
		}
		else {
			phone = console.gettemplate(system.phonenumber_template, user.phone, kmode);
			if (!operation && (phone == user.phone || console.aborted))
				return false;
			if (console.aborted) {
				ask_to_cancel(answer_required(UQ_PHONE));
				continue;
			}
			if (!phone.replace(/[^0-9]/g, "") && optional(UQ_PHONE)) {
				user.phone = "";
				break;
			}
			if (phone.length < system.phonenumber_template.length) {
				ask_to_cancel(gettext("Sorry, that phone number is not acceptable", "bad_user_phone"));
				continue;
			}
		}
		if (!bbs.trashcan("phone", phone)) {
			user.phone = phone;
			break;
		}
		ask_to_cancel(gettext("Sorry, that phone number is not acceptable", "bad_user_phone"));
	}
}

// The system's gender options, one character each
function gender_options()
{
	if (system.newuser_gender_options !== undefined)
		return system.newuser_gender_options;
	return bbs.atcode("GENDERS"); // builds before system.newuser_gender_options
}

// Whether the user's gender is one of the system's gender options (an unset
// gender is stored as a space or '?')
function has_gender(user)
{
	if (!user)
		user = js.global.user;
	return user.gender != "" && gender_options().indexOf(user.gender) >= 0;
}

// Whether the gender question takes a single key ('gender_hotkey' option in
// the [user_info_prompts] section of modopts.ini), as it did before v3.22,
// instead of a line ending with Enter
function gender_hotkey()
{
	var hotkey = load("modopts.js", "user_info_prompts", "gender_hotkey", false);
	return hotkey === true || String(hotkey).toLowerCase() == "true";
}

function get_gender(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.EnterYourGender))
		return;
	while (gender_options() && bbs.online) {
		console.putmsg(question(bbs.text(bbs.text.EnterYourGender), UQ_SEX));
		// Answered with Enter, like the questions around it, unless the
		// sysop chose a single key: then an Enter typed after the key
		// answers the next question
		var gender;
		if (gender_hotkey())
			gender = console.getkeys(gender_options() + (optional(UQ_SEX) ? "\r" : ""), 0);
		else
			gender = console.getstr("", 1, K_UPPER | K_TRIM | input_line);
		if (!operation && console.aborted)
			return false;
		if (console.aborted) {
			ask_to_cancel(answer_required(UQ_SEX));
			continue;
		}
		if (gender == "\r") { // no answer to the single key (getkeys() doesn't echo it)
			console.newline();
			gender = "";
		}
		gender = gender.toUpperCase();
		if (!gender) {
			if (!operation && has_gender(user)
				&& console.noyes(gettext("Clear your gender"), P_WORDWRAP))
				return false;
		} else {
			var options = gender_options();
			var i = options.toUpperCase().indexOf(gender);
			if (i < 0) {
				console.print(format(gettext("Please enter one of: %s", "invalid_user_gender")
					, options.split("").join(" ")), P_WORDWRAP);
				console.cond_newline();
				continue;
			}
			gender = options.charAt(i);
		}
		if (gender || optional(UQ_SEX)) {
			user.gender = gender;
			break;
		}
		ask_to_cancel(answer_required(UQ_SEX));
	}
}

// The birthday question: one that names the year (or month and year) when
// that is all the system asks for, else the EnterYourBirthday text
function birthdate_question()
{
	var q;
	if (system.birthdate_precision == "year")
		q = gettext("Enter your birth year", "user_birth_year");
	else if (system.birthdate_precision == "month")
		q = gettext("Enter your birth month and year", "user_birth_month");
	else
		return format(bbs.text(bbs.text.EnterYourBirthday), system.birthdate_format);
	return "\x01_\x01b\x01h[\x01c@CHECKMARK@\x01b\x01|] \x01y" + q
		+ " (" + system.birthdate_format + ")\x01\\: \x01w";
}

function get_birthdate(user)
{
	if (!user)
		user = js.global.user;
	if (!bbs.text(bbs.text.EnterYourBirthday))
		return;
	while (bbs.online) {
		console.putmsg(question(birthdate_question(), UQ_BIRTH), P_SAVEATR);
		var prefill = "";
		if (user.birthdate) {
			if (system.birthdate_precision !== undefined)
				prefill = system.format_birthdate(user.birthdate, system.birthdate_precision);
			else
				prefill = bbs.atcode("BIRTH");
		}
		var birthdate = console.gettemplate(system.birthdate_template, prefill, K_EDIT | input_line);
		if (console.aborted) {
			ask_to_cancel(answer_required(UQ_BIRTH));
			continue;
		}
		if (!birthdate.replace(/[^0-9]/g, "")) {
			if (optional(UQ_BIRTH)) {
				user.birthdate = "";
				break;
			}
			ask_to_cancel(answer_required(UQ_BIRTH));
			continue;
		}
		// A date that is incomplete or not acceptable says what's expected
		// and asks again
		if (birthdate.length != system.birthdate_template.length) {
			var incomplete;
			if (system.birthdate_precision == "year")
				incomplete = gettext("Please enter your complete birth year (%s)", "incomplete_user_birth_year");
			else if (system.birthdate_precision == "month")
				incomplete = gettext("Please enter your complete birth month and year (%s)", "incomplete_user_birth_month");
			else
				incomplete = gettext("Please enter your complete birthday (%s)", "incomplete_user_birth");
			console.print(format(incomplete, system.birthdate_format), P_WORDWRAP);
			console.cond_newline();
			continue;
		}
		if (typeof system.check_birthdate != "function" || system.check_birthdate(birthdate, system.birthdate_precision)) {
			user.birthdate = birthdate;
			break;
		}
		console.print(format(gettext("Sorry, that birthdate is not acceptable (%s)", "bad_user_birth")
			, system.birthdate_format), P_WORDWRAP);
		console.cond_newline();
	}
}

// Whether logon should ask for the birth date again: when the question is
// required and the stored date is missing or less precise than the system
// asks for, or when it is optional and a stored date is invalid
function birthdate_needs_prompt(user, optional)
{
	if (!user)
		user = js.global.user;
	if (typeof system.check_birthdate != "function")
		return false;
	if (optional)
		return Boolean(user.birthdate) && !system.check_birthdate(user.birthdate);
	return !system.check_birthdate(user.birthdate, system.birthdate_precision);
}

function netmail_supported(user)
{
	return ((system.settings & SYS_FWDTONET)
		&& (typeof system.check_netmail_addr !== "function" || system.check_netmail_addr(user.netmail)));
}

// Why a network mail address can't be used, per the 'netmail_type'
// option ([user_info_prompts] in modopts.ini): any (the default: an address
// of any kind, but not text that is no address at all), supported (a NetMail
// address format this system supports) or internet (an Internet e-mail
// address); "" when it can be used
function netmail_type_problem(netmail)
{
	var type = String(load("modopts.js", "user_info_prompts", "netmail_type", "any")).toLowerCase();
	if (type == "internet") {
		if (netaddr_type(netmail) != NET_INTERNET)
			return gettext("An Internet e-mail address (user@domain) is required.") + "\r\n";
	} else if (type == "supported") {
		if (!system.check_netmail_addr(netmail))
			return format(bbs.text(bbs.text.InvalidNetMailAddr), netmail);
	} else if (netaddr_type(netmail) == NET_NONE) // not an address of any kind
		return format(bbs.text(bbs.text.InvalidNetMailAddr), netmail);
	return "";
}

function get_netmail(user)
{
	if (!user)
		user = js.global.user;
	while (bbs.online && bbs.text(bbs.text.EnterNetMailAddress)) {
		console.putmsg(question(bbs.text(bbs.text.EnterNetMailAddress), UQ_NONETMAIL));
		var netmail = console.getstr(user.netmail, LEN_NETMAIL
			, K_EDIT | K_AUTODEL | K_TRIM | input_line); // don't use kmode here
		if (!operation) {
			if (console.aborted)
				return false;
			 if (netmail == user.netmail)
				break;
		}
		if (console.aborted) {
			ask_to_cancel(answer_required(UQ_NONETMAIL));
			continue;
		}
		if (!netmail && optional(UQ_NONETMAIL)) {
			user.netmail = "";
			break;
		}
		if (!netmail
			|| bbs.trashcan("email", netmail)
			|| ((system.newuser_questions & UQ_DUPNETMAIL) && bbs.matchuserdata(U_NETMAIL, netmail)))
			ask_to_cancel(bbs.text(bbs.text.YouCantUseThatNetmail));
		else {
			var problem = netmail_type_problem(netmail);
			if (problem) {
				ask_to_cancel(problem);
				continue;
			}
			user.netmail = netmail;
			break;
		}
	}
	if (!netmail_supported(user))
		user.settings &= ~USER_NETMAIL;
}

function get_netmail_forwarding(user)
{
	if (!user)
		user = js.global.user;

	if (!netmail_supported(user)) {
		user.settings &= ~USER_NETMAIL;
		if (!operation) {
			console.print(format(bbs.text(bbs.text.InvalidNetMailAddr), user.netmail), P_WORDWRAP);
			get_netmail(user);
			if (netmail_supported(user))
				user.settings |= USER_NETMAIL;
		}
	} else {
		if (confirm(bbs.text(bbs.text.ForwardMailQ), user.settings & USER_NETMAIL))
			user.settings |= USER_NETMAIL;
		else if (!console.aborted)
			user.settings &= ~USER_NETMAIL;
	}
}

function change_password(user)
{
	if (!user)
		user = js.global.user;
	console.putmsg(bbs.text(bbs.text.CurrentPassword));
	console.status |= CON_PASSWORD;
	var str = console.getstr(LEN_PASS * 2, K_UPPER | input_line);
	console.status &= ~CON_PASSWORD;
	if (!str)
		return false;
	bbs.user_sync();
	if (str !== user.security.password.toUpperCase()) {
		console.putmsg(bbs.text(bbs.text.WrongPassword));
		return false;
	}
	console.putmsg(format(bbs.text(bbs.text.NewPasswordPromptFmt)
		,system.min_password_length, system.max_password_length));
	console.status |= CON_PASSWORD | CON_PASSWORD_PEEK;
	str = console.getstr(LEN_PASS, K_UPPER | K_TRIM | input_line);
	console.status &= ~(CON_PASSWORD | CON_PASSWORD_PEEK);
	if (!str)
		return false;
	if (str === user.security.password.toUpperCase()) {
		console.putmsg(bbs.text(bbs.text.PasswordNotChanged));
		console.newline();
		return false;
	}
	if (!bbs.good_password(str)) {
		console.newline();
		return false;
	}
	console.putmsg(bbs.text(bbs.text.VerifyPassword));
	console.status |= CON_PASSWORD;
	var pw = console.getstr(LEN_PASS, K_UPPER | K_TRIM | input_line);
	console.status &= ~CON_PASSWORD;
	if (str !== pw) {
		console.putmsg(bbs.text(bbs.text.WrongPassword));
		return false;
	}
	user.security.password = str;
	user.security.password_date = time(); // the password expires counting from now
	console.putmsg(bbs.text(bbs.text.PasswordChanged));
	log(LOG_NOTICE, "changed password");
	return true;
}

function sig_filename(user)
{
	if (!user)
		user = js.global.user;
	return  system.data_dir + "user/" + format("%04d.sig", user.number);
}

function change_signature(user)
{
	const userSigFilename = sig_filename(user);

	if (!file_exists(userSigFilename)) {
		if (console.yesno(gettext("Create signature"), P_WORDWRAP))
			console.editfile(userSigFilename);
	} else {
		console.printfile(userSigFilename);
		if (!console.noyes(gettext("Edit signature"), P_WORDWRAP))
			console.editfile(userSigFilename);
		if (!console.noyes(bbs.text(bbs.text.DeleteSignatureQ), P_WORDWRAP))
			file_remove(userSigFilename);
	}
}

function mail_sig_filename(user)
{
	if (!user)
		user = js.global.user;
	return  system.data_dir + "user/" + format("%04d.mail.sig", user.number);
}

// A signature problem reported by MailSig, as text for this user
function mail_sig_error_text(e)
{
	if (e && e.code == "invalid")
		return format(gettext("The signature is not valid text or is longer than %u characters")
			, load("mailsig.js").MAX_LENGTH);
	return gettext("The signature could not be saved");
}

function change_mail_signature(user)
{
	if (!user)
		user = js.global.user;
	var MailSig = load("mailsig.js");
	var utf8 = console.term_supports(USER_UTF8);

	var cur = MailSig.get(user.number);
	console.newline();
	if (cur.source == "mail" && cur.text.length)
		console.print(gettext("Mail uses your mail signature:"), P_WORDWRAP);
	else if (cur.source == "mail")
		console.print(gettext("Mail uses no signature."), P_WORDWRAP);
	else if (cur.source == "general")
		console.print(gettext("Mail uses your general signature:"), P_WORDWRAP);
	else
		console.print(gettext("Mail uses no signature."), P_WORDWRAP);
	console.newline();
	if (cur.text.length) {
		// MailSig text has "\n" line ends; the terminal needs "\r\n"
		console.print(MailSig.to_terminal(cur.text, utf8).replace(/\n/g, "\r\n"), P_NOATCODES);
		console.newline();
	}
	console.newline();
	console.print(gettext("\x01h\x01wE\x01n)dit the mail signature, \x01h\x01wN\x01n)o signature on mail, use the \x01h\x01wG\x01n)eneral signature, or \x01h\x01wQ\x01n)uit: "), P_WORDWRAP);
	switch (console.getkeys("ENGQ", 0, K_UPPER)) {
		case 'E':
		{
			var before = MailSig.to_terminal(cur.text, utf8);
			if (!utf8 && MailSig.lossy(cur.text)) {
				console.print(gettext("Your mail signature has characters this terminal cannot show; editing it here would damage them."), P_WORDWRAP);
				console.newline();
				if (!confirm(gettext("Edit the mail signature anyway"), false))
					break;
			}
			var tmp = system.temp_dir + format("mailsig-%04d.txt", user.number);
			var f = new File(tmp);
			if (!f.open("wb"))
				break;
			f.write(before.replace(/\r?\n/g, "\r\n"));
			f.close();
			console.editfile(tmp);
			var after = null;
			if (f.open("rb")) {
				after = f.read();
				f.close();
			}
			file_remove(tmp);
			if (after === null || after === undefined)
				break;
			after = after.replace(/\r\n?/g, "\n");
			if (after == before.replace(/\r\n?/g, "\n"))
				break;	// unchanged: never write back what the terminal could not show
			try {
				var typed = MailSig.from_editor(after, utf8);
				MailSig.set(user.number, typed.text);
				if (typed.stripped) {
					console.print(gettext("Color and control codes were removed: a mail signature is plain text."), P_WORDWRAP);
					console.newline();
				}
				console.print(typed.text.length ? gettext("Mail signature saved.") : gettext("Mail will have no signature."), P_WORDWRAP);
				console.newline();
			} catch (e) {
				console.print(mail_sig_error_text(e), P_WORDWRAP);
				console.newline();
			}
			break;
		}
		case 'N':
			try {
				MailSig.set(user.number, "");
				console.print(gettext("Mail will have no signature."), P_WORDWRAP);
				console.newline();
			} catch (e) {
				console.print(mail_sig_error_text(e), P_WORDWRAP);
				console.newline();
			}
			break;
		case 'G':
			try {
				MailSig.set(user.number, null);
				console.print(gettext("Mail will use your general signature."), P_WORDWRAP);
				console.newline();
			} catch (e) {
				console.print(mail_sig_error_text(e), P_WORDWRAP);
				console.newline();
			}
			break;
	}
}

function ssh_keys_filename(user)
{
	if (!user)
		user = js.global.user;
	return system.data_dir + "user/" + format("%04d.sshkeys", user.number);
}

function change_ssh_keys(user)
{
	const userSSHKeysFilename = ssh_keys_filename(user);

	if (!file_exists(userSSHKeysFilename)) {
		if (!console.noyes(gettext('Create SSH Keys'), P_WORDWRAP))
			console.editfile(userSSHKeysFilename);
	} else {
		console.printfile(userSSHKeysFilename);
		if (!console.noyes(gettext('Edit SSH Keys'), P_WORDWRAP))
			console.editfile(userSSHKeysFilename);
		else if (!console.noyes(gettext('Delete SSH Keys'), P_WORDWRAP))
			file_remove(userSSHKeysFilename);
	}
}

function get_protocol(user, options)
{
	if (!user)
		user = js.global.user;
	if (!options)
		options = {};
	console.cond_blankline();
	console.print(options.choose_protocol_or_none
		|| gettext("Choose a default file transfer protocol (or [ENTER] for None):", "choose_protocol_or_none"), P_WORDWRAP);
	console.newline(2);
	var keylist = bbs.xfer_prot_menu();
	console.cmd_keys = keylist;
	var quit = console.quit_key;
	console.mnemonics(options.ProtocolOrQuit || bbs.text(bbs.text.ProtocolOrQuit));
	var kp = console.getkeys(keylist + quit);
	console.cmd_keys = "";
	if ((quit && kp === quit) || console.aborted)
		return false;
	user.download_protocol = kp;
	if (kp && console.yesno(options.HangUpAfterXferQ || bbs.text(bbs.text.HangUpAfterXferQ), P_WORDWRAP))
		user.settings |= USER_AUTOHANG;
	else if (!console.aborted)
		user.settings &= ~USER_AUTOHANG;
	return true;
}

this;
