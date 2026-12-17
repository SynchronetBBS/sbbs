// User personal information / credentials menu
// for Synchronet v3.21+

// Configurable via modopts.ini [user_personal]
// alias = false
// name = false
// handle = false
// netmail = true
// phone = false
// location = false
// gender = false

// Customizable look via modopts.ini [user_personal]
// header_prefix
// header
// user_fmt
// text_alias
// text_name
// text_handle
// text_phone
// text_location
// text_gender
// text_password
// text_ssh_keys
// text_signature
// text_mail_signature
// option_with_val_fmt
// option_with_date_fmt
// prompt

// Run from the Terminal Server via js.exec()

"use strict";

require("sbbsdefs.js", 'SYS_PWEDIT');
require("gettext.js", 'gettext');
require("cga_defs.js", 'LIGHTCYAN');
var prompts = bbs.mods.prompts || load(bbs.mods.prompts = {}, "user_info_prompts.js");
var options = load("modopts.js", "user_personal", {});
if (!options.option_with_val_fmt)
	options.option_with_val_fmt = "\x01v[\x01V%c\x01v] %s: \x01V%s";
if (!options.option_with_date_fmt)
	options.option_with_date_fmt = "\x01v[\x01V%c\x01v] %s (%s \x01V%s\x01v)";
var ssh_support = server.options & (1<< 12); // BBS_OPT_ALLOW_SSH

// The first item is highlighted at first, unless modopts.ini has highlight = false
// (then Enter quits until the user moves the bar)
var bar = new (load({}, "menubar.js").MenuBar)(options.highlight === false ? false : undefined);
// The highlighted item's hint is shown in the blank row above the prompt
bar.hint_align = "center";
bar.hint_attr = LIGHTCYAN;

// Adds an item "[key] label: value", cutting a long value (a NetMail address,
// a location) to fit the width of the terminal, with its hint
function val_item(key, label, value, hint)
{
	var room = console.screen_columns - 1 - (4 + label.length + 2);
	value = String(value);
	if (room >= 4 && value.length > room)
		value = value.substr(0, room - 1) + "~";
	bar.item(key, format(options.option_with_val_fmt, key, label, value), hint);
}


prompts.operation = "";

while(bbs.online && !js.terminated) {
	var keys = '\r';
	console.aborted = false;	
	console.clear();
	console.print((options.header_prefix || "\x01v")
		+ (options.header || (gettext("Personal Information") + " " + gettext("for")))
		+ format(options.user_fmt || " \x01V%s\x01v:", user.alias, user.number), P_WORDWRAP);
	console.newline(2);
	if (options.alias === true) {
		val_item('A', options.text_alias || gettext("Alias"), user.alias
			,gettext("The name you are known by here"));
		keys += 'A';
	}
	if (options.name === true) {
		val_item('R', options.text_name || gettext("Real Name"), user.name
			,gettext("Your real name"));
		keys += 'R';
	}
	if (options.handle === true) {
		val_item('H', options.text_handle || gettext("Handle"), user.handle
			,gettext("Your name in chat"));
		keys += 'H';
	}
	if (options.netmail !== false) {
		val_item('E', options.text_netmail || gettext("NetMail"), user.netmail
			,gettext("Where to forward your e-mail"));
		keys += 'E';
	}
	if (options.phone === true) {
		val_item('N', options.text_phone || gettext("Phone"), user.phone
			,gettext("Your phone number"));
		keys += 'N';
	}
	if (options.location === true) {
		var location = (system.newuser_questions & UQ_ADDRESS) ? user.address : "";
		if (location) location += " ";
		location += user.location;
		val_item('L', options.text_location || gettext("Location"), location
			,gettext("Where you are (city, state)"));
		keys += 'L';
	}
	if (options.gender === true) {
		val_item('G', options.text_gender || gettext("Gender"), user.gender
			,gettext("Your gender"));
		keys += 'G';
	}
	if (system.settings & SYS_PWEDIT) {
		bar.item('P', format(options.option_with_date_fmt, 'P', options.text_password || gettext("Password"), gettext("changed")
			, system.datestr(user.security.password_date))
			,gettext("Change your password"));
		keys += 'P';
	}
	if (ssh_support) {
		bar.item('S', format(options.option_with_date_fmt, 'S', options.text_ssh_keys || gettext("SSH Keys"), gettext("changed")
			, system.datestr(file_date(prompts.ssh_keys_filename(user))))
			,gettext("Public keys for logon by SSH"));
		keys += 'S';
	}
	bar.item('M', format(options.option_with_date_fmt, 'M', options.text_signature || gettext("Signature"), gettext("changed")
		, system.datestr(file_date(prompts.sig_filename(user))))
		,gettext("Added to the end of your messages"));
	keys += 'M';
	if (load("mailsig.js").enabled()) {
		bar.item('I', format(options.option_with_date_fmt, 'I', options.text_mail_signature || gettext("Mail Signature"), gettext("changed")
			, system.datestr(file_date(prompts.mail_sig_filename(user))))
			,gettext("Added to the end of your e-mail"));
		keys += 'I';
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
		console.mnemonics(prompt, P_ATCODES);
	} else {
		console.print(prompt, P_ATCODES);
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
		case 'A':
			prompts.get_alias(user);
			break;
		case 'R':
			prompts.get_name(user);
			break;
		case 'H':
			prompts.get_handle(user);
			break;
		case 'E':
			prompts.get_netmail(user);
			break;
		case 'L':
			if (system.newuser_questions & UQ_ADDRESS)
				prompts.get_address(user);
			prompts.get_location(user);
			if (system.newuser_questions & UQ_ADDRESS)
				prompts.get_zipcode(user);
			break;
		case 'N':
			prompts.get_phone(user);
			break;
		case 'G':
			prompts.get_gender(user);
			break;
		case 'P':
			prompts.change_password(user);
			break;
		case 'M':
			prompts.change_signature(user);
			break;
		case 'I':
			prompts.change_mail_signature(user);
			break;
		case 'S':
			prompts.change_ssh_keys(user);
			break;
		case quit_key:
		case '\r':
			console.clear_hotspots();
			exit();
	}
}
