// Set Password loadable module
// for Synchronet Terminal Server v3.22+
//
// The password step of new user sign-up (argument "new") and of an expired
// password change at logon ("expired"): shows a generated password, lets the
// user enter a different one, and has them enter it again to confirm it.
// Sets user.security.password and exits 0; any other exit code cancels the
// sign-up or fails the logon.
//
// To use it, set SCFG->System->Loadable Modules->Set Password to setpassword
//
// modopts.ini [setpassword] options:
//   offer_change   = true  ; offer to enter a different password
//                          ; (default: SCFG "Allow Users to Change Password")
//   require_choice = false ; no generated password: the user enters one
//   confirm        = true  ; have the user enter the password again
//   regenerate     = false ; a new generated password each time an empty
//                          ; confirmation goes back to the choice
//   length         = 8     ; length of a generated password (at least the
//                          ; minimum password length); for stronger
//                          ; generated passwords, raise the minimum instead

require("sbbsdefs.js", "SYS_PWEDIT");

"use strict";

// A boolean option: true/false, or their string forms
function bool_option(value, dflt)
{
	if (value === true || value === "true")
		return true;
	if (value === false || value === "false")
		return false;
	return dflt;
}

function main(mode)
{
	var expired = (mode === "expired");
	var options = load("modopts.js", "setpassword") || {};
	var pwedit = Boolean(system.settings & SYS_PWEDIT);
	var require_choice = bool_option(options.require_choice, false);
	var offer_change = !require_choice
		&& bool_option(options.offer_change, pwedit)
		&& Boolean(bbs.text(bbs.text.NewPasswordQ));
	var confirm = bool_option(options.confirm, true);
	var regenerate = bool_option(options.regenerate, false);
	var length = parseInt(options.length, 10);
	if (!(length > 0))
		length = 8;
	// An expired password change, when users may change their passwords,
	// uses the shorter VerifyPassword prompt
	var verify = bbs.text((expired && pwedit) ? bbs.text.VerifyPassword : bbs.text.NewUserPasswordVerify);
	if (!verify)
		confirm = false;
	var failures = 0;
	var password = "";
	var generated = false; // the password is a generated one

	// Count a wrong or empty answer (so that pressing only Enter can't go on
	// forever); at the limit, hang up
	function give_up()
	{
		if (++failures < 4)
			return false;
		bbs.logline(LOG_NOTICE, "N!", "Couldn't figure out password.");
		bbs.hangup();
		return true;
	}

	// In a centered box: the conditional continuation (Ctrl-A \) before the
	// password starts a second line on a narrow screen
	function show()
	{
		var text = format(bbs.text(bbs.text.YourPasswordIs), password);
		var codes = text.match(/^(\x01.)*/)[0]; // e.g. clear screen: before the box
		var lines = text.slice(codes.length).split("\x01\\");
		for (var i = 0; i < lines.length; i++)
			lines[i] = lines[i].replace(/\s+$/, "");
		console.print(codes);
		console.putmsg_boxed(lines.join(console.screen_columns < 80 ? "\r\n" : " ")
			, "", 1, P_NOATCODES, "CENTER", "CENTER");
	}

	// Prompt for a new password; returns it (empty if none was entered)
	function enter_password()
	{
		while (bbs.online) {
			console.print(format(bbs.text(bbs.text.NewPasswordPromptFmt)
				, system.min_password_length, system.max_password_length));
			console.status |= CON_PASSWORD | CON_PASSWORD_PEEK;
			var str = console.getstr(LEN_PASS, K_UPPER | K_LINE | K_TRIM);
			console.status &= ~(CON_PASSWORD | CON_PASSWORD_PEEK);
			if (!str || !bbs.online)
				return "";
			if (bbs.good_password(str, expired))
				return str;
			console.newline();
		}
		return "";
	}

	if (!require_choice) {
		password = system.random_password(length, user);
		if (password === null) { // none acceptable could be generated: the user enters one
			bbs.logline(LOG_WARNING, "N!", "No acceptable password could be generated");
			password = "";
			require_choice = true;
			offer_change = false;
		} else {
			generated = true;
			show();
		}
	}
	while (bbs.online) {
		if (require_choice) {
			var str = enter_password();
			if (!str) {
				if (give_up())
					return 1;
				continue;
			}
			password = str;
			generated = false;
			console.newline();
			show();
		} else if (offer_change && console.yesno(bbs.text(bbs.text.NewPasswordQ))) {
			var str = enter_password();
			if (str) {
				password = str;
				generated = false;
			}
			console.newline();
			show();
		}
		if (!bbs.online)
			break;
		if (!confirm) {
			user.security.password = password;
			return 0;
		}
		var ask_again = false; // an empty confirmation goes back to the choice
		while (bbs.online) {
			console.print(verify);
			console.status |= CON_PASSWORD;
			var str = console.getstr(LEN_PASS * 2, K_UPPER);
			console.status &= ~CON_PASSWORD;
			if (!bbs.online)
				break;
			if (!str && (offer_change || require_choice)) {
				if (give_up())
					return 1;
				ask_again = true;
				break;
			}
			if (str === password) {
				user.security.password = password;
				return 0;
			}
			bbs.logline(LOG_NOTICE, "N!", "FAILED Password verification");
			if (give_up())
				return 1;
			console.print(bbs.text(bbs.text.IncorrectPassword));
			show();
		}
		if (!ask_again)
			break;
		if (regenerate && generated) {
			var str = system.random_password(length, user);
			if (str !== null)
				password = str;
		}
		if (!require_choice)
			show();
	}
	return 1;
}

if (typeof SETPASSWORD_NO_MAIN === "undefined")
	exit(main(argv[0]));
