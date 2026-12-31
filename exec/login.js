// Login module for Synchronet BBS v3.21
// Handles user authentication for terminal clients (e.g. Telnet)

"use strict";

load("sbbsdefs.js");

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
if(console.max_socket_inactivity > 0 && bbs.node_num == bbs.last_node) {
	console.max_socket_inactivity /= 2;
	log(LOG_NOTICE, "last node login inactivity timeout reduced to " + console.max_socket_inactivity);
}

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
		if(bbs.newuser()) {
			bbs.logon();
			exit();
		}
		bbs.rlogin_name = '';	// Don't take "new" from the protocol again
		if(typeof bbs.logline == "function")
			bbs.logline(LOG_NOTICE, "N-", "New user registration canceled");
		continue;
	}
	// Continue normal login (prompting for password)
	if(bbs.login(str, legacy_password_prompt + (options.password_prompt || "\x01n\x01c\x01hPassword: \x01w"))) {
		bbs.logon();
		exit();
	}
	if(system.trashcan("name", str)) {
		alert(log(LOG_NOTICE, "!Failed login with blocked user name: " + str));
		break;
	}
	console.clearkeybuffer();	// Clear pending input (e.g. mistyped system password)
	bbs.rlogin_name='';		// Clear user/login name (if supplied via protocol)
	// The user this login ID names (alias, or real name or number when those
	// logins are allowed), as bbs.login() found it
	var usernum = system.find_login_id(str);
	// Unknown user name: offer to register it, unless that would reveal which
	// names exist (Always Prompt for Password)
	if(!usernum && options.offer_newuser !== false
		&& !(system.login_settings & LOGIN_PWPROMPT)
		&& !(system.settings & SYS_CLOSED)
		&& !/^\d+$/.test(str)
		&& system.check_name(str)	// (silent: bbs.check_name() prints the reason)
		&& !console.noyes(format(options.offer_newuser_prompt
			|| "\x01?Create a new account with the login ID '%s'", str))) {
		bbs.rlogin_name = str;	// the default user name of the new account
		if(bbs.newuser()) {
			bbs.logon();
			exit();
		}
		bbs.rlogin_name = '';
		if(typeof bbs.logline == "function")
			bbs.logline(LOG_NOTICE, "N-", "New user registration canceled");
		continue;
	}
	if(usernum) {
		system.put_telegram(usernum,
			format("\x01n\x01h%s %s \x01rFailed login attempt\x01c\r\n" +
				"from %s [%s] via %s (TCP port %u)\x01n\r\n"
				,system.timestr(), system.zonestr()
				,client.host_name, client.ip_address
				,client.protocol, client.port));
		if(options && options.email_passwords) {
			var u = new User(usernum);
			if(!(u.settings&(USER_DELETED|USER_INACTIVE))
				&& !u.is_sysop
				&& u.security.password
				&& netaddr_type(u.netmail) == NET_INTERNET
				&& !console.noyes("Email your password to you")) {
				var email_addr = u.netmail;
				if(options.confirm_email_address !== false) {
					console.print("\x01n\x01c\x01hPlease confirm your Internet e-mail address:\r\n\x01y");
					var email_addr = console.getstr(LEN_NETMAIL, K_LINEWRAP);
				}
				if(email_addr.toLowerCase() == u.netmail.toLowerCase()) {

					var msgbase = new MsgBase("mail");
					if(msgbase.open()==false)
						alert(log(LOG_ERR,"!ERROR " + msgbase.last_error));
					else {
						var hdr = { to: u.alias,
									to_net_addr: u.netmail, 
									to_net_type: NET_INTERNET,
									from: system.operator, 
									from_ext: "1", 
									subject: system.name + " user account information"
						};

						var msgtxt = "Your user account information was requested on " + system.timestr() + "\r\n";
						msgtxt += "by " + client.host_name + " [" + client.ip_address +"] via " + 
							client.protocol + " (TCP port " + client.port + "):\r\n\r\n";

						msgtxt += "Account Number: " + u.number + "\r\n";
						msgtxt += "Account Created: " + system.timestr(u.stats.firston_date) + "\r\n";
						msgtxt += "Last Login: " + system.timestr(u.stats.laston_date) + "\r\n";
						msgtxt += "Last Login From: " + u.host_name + " [" + u.ip_address + "]" +
										" via " + u.connection + "\r\n";
						msgtxt += "Password: " + u.security.password + "\r\n";
						msgtxt += "Password Last Modified: " + system.datestr(u.security.password_date) + "\r\n";

						if(msgbase.save_msg(hdr, msgtxt)) {
							console.print("\r\n\x01n\x01h\x01mAccount Information Emailed Successfully\r\n");
							system.put_telegram(usernum, 
								format("\x01n\x01h%s %s \x01rEmailed account info\x01c\r\nto \x01w%s\x01n\r\n"
									,system.timestr(), system.zonestr()
									,u.netmail));
							log(LOG_NOTICE, "Account information (i.e. password) e-mailed to: " + u.netmail);
						} else
							alert(log(LOG_ERR,"!ERROR " + msgbase.last_error + "saving bulkmail message"));

						msgbase.close();
					}
					continue;
				}
				alert(log(LOG_WARNING,"Incorrect e-mail address: " + email_addr));
			}
		}
	}
	// Password failure counts as 2 attempts
	c++;
}

// Login failure
bbs.hangup();
