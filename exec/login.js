// Login module for Synchronet BBS v3.21
// Handles user authentication for terminal clients (e.g. Telnet)

"use strict";

load("sbbsdefs.js");
load("login_lib.js");

var options;
if((options=load("modopts.js","login")) == null)
	options={email_passwords: true};
if(!options.login_prompts)
	options.login_prompts = 10;
if(options.guest === undefined)
	options.guest = true;

if(bbs.sys_status & SS_USERON)// Only required for "Re-login" capability
	bbs.logout();

var guest = options.guest && system.matchuser("guest");

if(!bbs.online)
	exit();
if(options.mouse === false)
	console.login_mouse = false;
limit_last_node_inactivity();

for(var c=0; c < options.login_prompts && bbs.online; c++) {

	system.node_list[bbs.node_num-1].status = NODE_LOGON;

	// The "node sync" is required for sysop interruption/chat/etc.
	bbs.nodesync();

	// Display login prompt
	const legacy_login_prompt = options.legacy_prompts ? "NN: \x01[" : "";
	const legacy_password_prompt = options.legacy_prompts ? "PW: \x01[" : "";
	var str = options.name_prompt || "\x01n\x01h\x01cEnter \x01wUser Name";
	if(system.login_settings & LOGIN_USERNUM)
		str += options.number_prompt || "\x01c or \x01wNumber";
	if(!(system.settings&SYS_CLOSED))
		str += options.new_prompt || "\x01c or '\x01yNew\x01c'";
	if(guest)
		str += options.guest_prompt || "\x01c or '\x01yGuest\x01c'";
	str += options.login_prompt_str || "\r\nLogin: \x01w";
	console.print("\r\n"
		+ legacy_login_prompt
		+ word_wrap(options.login_prompt || str, console.screen_columns-1).trimRight());

	// Get login string
	var str;
	var supplied_name = bbs.pending_login ? bbs.pending_login.alias : bbs.rlogin_name;
	if(supplied_name)
		print(str=supplied_name);
	else
		str=console.getstr(/* maximum user name length: */ LEN_ALIAS
						 , /* getkey/str mode flags: */ K_UPRLWR | K_TAB | K_ANSI_CPR);
	truncsp(str);
	if(!str.length) // blank
		continue;

	// New user application?
	if(str.toUpperCase()=="NEW") {
		if(register_newuser()) {
			bbs.logon();
			exit();
		}
		continue;
	}
	// Continue normal login (prompting for password)
	if(bbs.login(str, legacy_password_prompt + (options.password_prompt || "\x01n\x01c\x01hPassword: \x01w"))) {
		bbs.logon();
		exit();
	}
	var result = handle_failed_login(str, options);
	if(result == "newuser") {
		bbs.logon();
		exit();
	}
	if(result == "blocked")
		break;
	if(result == "retry")
		continue;
	// Password failure counts as 2 attempts
	c++;
}

// Login failure
bbs.hangup();
