// logon.js

// Synchronet v3.21 Default Logon Module

// @format.tab-size 4, @format.use-tabs true

"use strict";

require("sbbsdefs.js", 'SS_RLOGIN');
require("nodedefs.js", 'NODE_QUIET');
require("userdefs.js", 'USER_NETMAIL');
if(!bbs.mods.avatar_lib)
	bbs.mods.avatar_lib = load({}, 'avatar_lib.js');
if(!bbs.mods.logonlist_lib)
	bbs.mods.logonlist_lib = load({}, 'logonlist_lib.js');
load("fonts.js", "preload", "default");
if(!bbs.mods.userprops)
	bbs.mods.userprops = load({}, "userprops.js");
var options = load("modopts.js", "logon");
if(!options)
	options = {};
if(options.show_avatar === undefined)
	options.show_avatar = true;
if(options.draw_avatar_right === undefined)
	options.draw_avatar_right = true;
if(options.show_logon_list === undefined)
	options.show_logon_list = true;
if(options.guest_name === undefined || options.guest_name === true)
	options.guest_name = "\x01y\x01hFor our records, please enter your full name: \x01w";
if(options.guest_email === undefined || options.guest_email === true)
	options.guest_email = "\x01y\x01hPlease enter your e-mail address: \x01w";
if(options.guest_location === undefined || options.guest_location == true)
	options.guest_location = "\x01y\x01hPlease enter your location (City, State): \x01w";
if(options.guest_referral === undefined || options.guest_referral === true)
	options.guest_referral = "\x01y\x01hWhere did you hear about this BBS?\r\n: \x01w";
if(options.guest_skip_hint === undefined || options.guest_skip_hint === true)
	options.guest_skip_hint = " \x01\\\x01+\x01n(or Enter to skip)\x01-";
// Insert the hint ahead of the prompt's trailing colon/whitespace/Ctrl-A codes
["guest_name", "guest_email", "guest_location", "guest_referral"].forEach(function(opt) {
	if(options[opt] && options[opt + "_optional"] && options.guest_skip_hint) {
		const m = options[opt].match(/^([\s\S]*?)((?:\s|:|\x01.)*)$/);
		options[opt] = m[1] + options.guest_skip_hint + m[2];
	}
});
if(options.sysop_available) {
	var list = options.sysop_available.split(',');
	bbs.replace_text(bbs.text.LiSysopAvailable, list[random(list.length)].trim());
}
if(options.sysop_unavailable) {
	var list = options.sysop_unavailable.split(',');
	bbs.replace_text(bbs.text.LiSysopNotAvailable, list[random(list.length)].trim());
}

if(options.eval_first)
	eval(options.eval_first);

if(user.settings & USER_ICE_COLOR) {
	var cterm = load({}, "cterm_lib.js");
	cterm.bright_background(true);
}

if(options.email_validation !== undefined && options.email_validation === true) {
	js.exec("emailval.js", {});
	if(!bbs.online)
		exit();
}

// Check if we're being asked to auto-run an external (web interface external programs section uses this)
if ((options.rlogin_auto_xtrn) && (bbs.sys_status & SS_RLOGIN) && (console.terminal.indexOf("xtrn=") === 0)) {
    var external_code = console.terminal.substring(5);
	bbs.node_action = NODE_XTRN;
    if (!bbs.exec_xtrn(external_code)) {
        alert(log(LOG_ERR,"!ERROR Unable to launch external: '" + external_code + "'"));
    }
    bbs.hangup();
	exit();
}
//Disable spinning cursor at pause prompts
//bbs.node_settings|=NM_NOPAUSESPIN	

var prompts = bbs.mods.prompts || load(bbs.mods.prompts = {}, "user_info_prompts.js");
prompts.operation = "logon";

if(user.security.restrictions&UREST_EDIT_DEFAULTS) {
	console.cond_newline();
	if (system.version_hex >= 0x32100) { // Replaces the 3.20 Guest Logon user prompts
		var guest_options = load("modopts.js", "logon:guest_prompts");
		if(!guest_options)
			guest_options = {};
		if (guest_options.lang)
			prompts.get_lang();
		prompts.get_terminal(user, guest_options);
	}
	while(options.guest_name && bbs.online) {
		console.print(options.guest_name, P_WORDWRAP);
		const name = console.getstr(LEN_NAME,K_UPRLWR);
		if(!name || !name.length) {
			if(options.guest_name_optional) {
				user.name = ""; // Don't keep a previous Guest's answer
				break;
			}
			continue;
		}
		bbs.log_str("Guest: " + name);
		user.name = name;
		break;
	}

	while(options.guest_email&& bbs.online) {
		console.print(options.guest_email, P_WORDWRAP);
		const email = console.getstr(LEN_NETMAIL);
		if(!email || !email.length) {
			if(options.guest_email_optional) {
				user.netmail = "";
				user.settings &= ~USER_NETMAIL;
				break;
			}
			continue;
		}
		if(bbs.trashcan("email", email)) {
			bbs.hangup();
			exit();
		}
		bbs.log_str("  " + email);
		user.netmail=email;
		user.settings|=USER_NETMAIL;
		break;
	}

	while(options.guest_location && bbs.online) {
		console.print(options.guest_location, P_WORDWRAP);
		const location=console.getstr(LEN_LOCATION,K_UPRLWR);
		if(!location || !location.length) {
			if(options.guest_location_optional) {
				user.location = "";
				break;
			}
			continue;
		}
		if(bbs.trashcan("location", location)) {
			bbs.hangup();
			exit();
		}
		bbs.log_str("  " + location);
		user.location=location;
		break;
	}

	if(options.guest_referral) {
		if(bbs.online)
			bbs.log_str("\r\n");
		while(bbs.online) {
			console.print(options.guest_referral, P_WORDWRAP);
			const ref=console.getstr(70);
			if(!ref || !ref.length) {
				if(options.guest_referral_optional)
					break;
				continue;
			}
			bbs.log_str(ref + "\r\n");
			break;
		}
	}
}
else { // !Guest

	// Replaces the 3.20 Logon user prompts
	// (an optional question left unanswered is not asked again)
	if(!user.name)
		prompts.get_name();
	if((system.newuser_questions & UQ_HANDLE) && !user.handle)
		prompts.get_handle();
	if((system.newuser_questions & UQ_ADDRESS) && !user.address && !prompts.optional(UQ_ADDRESS))
		prompts.get_address();
	if((system.newuser_questions & (UQ_ADDRESS | UQ_LOCATION)) && !user.location
		&& !prompts.optional(prompts.location_bit()))
		prompts.get_location();
	if((system.newuser_questions & UQ_ADDRESS) && !user.zipcode && !prompts.optional(UQ_ADDRESS))
		prompts.get_zipcode();
	if((system.newuser_questions & UQ_PHONE) && !user.phone && !prompts.optional(UQ_PHONE))
		prompts.get_phone();
	if((system.newuser_questions & UQ_SEX) && !prompts.has_gender(user) && !prompts.optional(UQ_SEX))
		prompts.get_gender();
	if((system.newuser_questions & UQ_BIRTH) && prompts.birthdate_needs_prompt(user, prompts.optional(UQ_BIRTH)))
		prompts.get_birthdate();
	if(!(system.newuser_questions & UQ_NONETMAIL) && !user.netmail && !prompts.optional(UQ_NONETMAIL))
		prompts.get_netmail();
}

if(!bbs.online)
	exit(1);

// Force split-screen chat on ANSI users
if(!(user.chat_settings&CHAT_SPLITP) && console.term_supports(USER_ANSI))
	user.chat_settings|=CHAT_SPLITP;

// Inactivity exemption
if(user.security.exemptions&UEXEMPT_INACTIVITY)
	console.status|=CON_NO_INACT;

/******************************
* Replaces the 2.1 Logon stuff
******************************/
if (!(bbs.sys_status&SS_RLOGIN) || options.rlogin_xtrn_logon !== false) {
	if(options.fast_logon !== true || !(bbs.sys_status&SS_FASTLOGON)
		|| !user.compare_ars(options.fast_logon_requirements)) {

		// Logon screens

		// Print successively numbered logon screens (logon, logon1, logon2, etc.)
		var highest_printed_logon_screen=-1;
		for(var i=0;;i++) {
			var fname="logon";
			if(i)
				fname+=i;
			if(!bbs.menu_exists(fname)) {
				if(i>1)
					break;
				continue;
			}
			bbs.menu(fname);
			highest_printed_logon_screen = i;
		}

		// Print logon screens based on security level
		if(user.security.level > highest_printed_logon_screen
			&& bbs.menu_exists("logon" + user.security.level))
			bbs.menu("logon" + user.security.level);

		// Print one of text/menu/random*.*, picked at random
		// e.g. random1.asc, random2.asc, random3.asc, etc.
		bbs.menu("random*");

		console.clear(LIGHTGRAY);
		bbs.user_event(EVENT_LOGON);
	}

	if(user.security.level==99				/* Sysop logging on */
		&& !system.matchuser("guest")		/* Guest account does not yet exist */
		&& bbs.mods.userprops.get("logon", "makeguest", true) /* Sysop has not asked to stop this question */
		) {
		if(console.yesno("\x01?Create Guest/Anonymous user account (highly recommended)"))
			load("makeguest.js");
		else if(!console.yesno("Ask again later")) {
			bbs.mods.userprops.set("logon", "makeguest", false);
			console.crlf();
		}
	}

	if(!bbs.online)
		exit(1);

	// Last few callers
	console.aborted=false;
	console.clear(LIGHTGRAY);
	if(options.show_logon_list === true)
		bbs.exec("?logonlist -l");
	if(bbs.node_status != NODE_QUIET && ((system.settings&SYS_SYSSTAT) || !user.is_sysop))
		bbs.mods.logonlist_lib.add();

	// Auto-message
	var pmode = P_NOATCODES|P_WORDWRAP;
	if(options.center_automsg)
		pmode |= P_CENTER;
	load({}, "automsg_lib.js").automsg_lib.show(pmode, options.center_automsg_heading);
	console.crlf();

	if(options.show_avatar && console.term_supports(USER_ANSI)) {
		if(options.draw_avatar_above || options.draw_avatar_right) {
			// Drawn at an absolute position beside/above the logon info: on a
			// terminal narrower than 80 columns it would overlap that text
			if(console.screen_columns >= 80)
				bbs.mods.avatar_lib.draw(user.number
					, /* name: */null, /* netaddr: */null
					, options.draw_avatar_above, options.draw_avatar_right
					, /* top */false
					, /* columns */ 80);
		} else
			bbs.mods.avatar_lib.show(user.number);
		console.attributes = 7;	// Clear the background attribute
	}
}

// Set rlogin_xtrn_menu=true in [logon] section of ctrl/modopts.ini
// if you want your RLogin server to act as a door game server only
if(options.rlogin_xtrn_menu
	&& bbs.sys_status&SS_RLOGIN) {
	var xtrn_sec;
	if (console.terminal.indexOf("xtrn_sec=") === 0)
		xtrn_sec = console.terminal.substring(9);
	while(bbs.online && !js.terminated) {
		bbs.xtrn_sec(xtrn_sec);
		if (!options.rlogin_xtrn_logoff)
			break;
		if (options.rlogin_xtrn_logoff == "full")
			bbs.logoff(/* prompt: */true);
		else {
			if (console.yesno(bbs.text(bbs.text.LogOffQ)))
				break;
		}
	}
	bbs.hangup();
} else if(!(user.security.restrictions&UREST_EDIT_DEFAULTS)
	&& console.term_supports(USER_ANSI) 
	&& options.set_avatar == true
	&& bbs.mods.avatar_lib.options.enabled !== false) {
	// read() returns a generated identicon for a user with no saved avatar
	var avatar = bbs.mods.avatar_lib.read_localuser(user.number);
	if(!avatar || (!avatar.data && !avatar.disabled)) {
		var select_avatar;
		console.crlf();
		if(bbs.mods.avatar_lib.is_enabled(bbs.mods.avatar_lib.read(user.number))) {
			console.print("\x01n\x01y\x01hThis is your avatar, which represents you to other users:\x01n\r\n", P_WORDWRAP);
			bbs.mods.avatar_lib.show(user.number);
			console.attributes = LIGHTGRAY;	// Clear the background attribute
			console.crlf();
			select_avatar = !console.noyes("Change your avatar");
			if(!select_avatar && bbs.online && !console.aborted)	// Keep it, so we don't ask again
				bbs.mods.avatar_lib.set_identicon(user);
		} else {
			console.print("\x01n\x01y\x01hYou do not have an avatar to represent you to other users.\x01n\r\n", P_WORDWRAP);
			select_avatar = console.yesno("Select an avatar");
		}
		if(select_avatar && bbs.online)
			load("avatar_chooser.js");
	}
}

if(options.eval_last)
	eval(options.eval_last);
