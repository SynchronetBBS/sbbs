// Login functions shared by the login modules (login.js and matrix.js)

// @format.tab-size 4

// 'options' is the module's modopts.ini section (see [login] in modopts.ini)

"use strict";

require("sbbsdefs.js", "SYS_CLOSED");
require("userdefs.js", "USER_DELETED");

// Restore the fast logon prefix for the login prompt and bbs.login().
function supplied_login_name()
{
	if(!bbs.pending_login)
		return bbs.rlogin_name;
	return (bbs.sys_status & SS_FASTLOGON ? "!" : "") + bbs.pending_login.alias;
}

// Disconnect an idle caller sooner when they have the last available node
function limit_last_node_inactivity()
{
	if(console.max_socket_inactivity > 0 && bbs.node_num == bbs.last_node) {
		console.max_socket_inactivity /= 2;
		log(LOG_NOTICE, "last node login inactivity timeout reduced to " + console.max_socket_inactivity);
	}
}

// Register a new user, returns false if they canceled
function register_newuser()
{
	if(bbs.newuser())
		return true;
	bbs.rlogin_name = '';	// Don't take the name (e.g. "new") from the protocol again
	if(typeof bbs.logline == "function")
		bbs.logline(LOG_NOTICE, "N-", "New user registration canceled");
	return false;
}

function ask(question, before_output)
{
	if(before_output)
		before_output();
	return !console.noyes(question);
}

// Unknown user name: offer to register it, unless that would reveal which
// names exist (Always Prompt for Password)
// Returns undefined if not offered or declined, else what register_newuser() does
function offer_newuser(str, options, before_output)
{
	if(options.offer_newuser === false
		|| (system.login_settings & LOGIN_PWPROMPT)
		|| (system.settings & SYS_CLOSED)
		|| /^\d+$/.test(str)
		|| !system.check_name(str))	// (silent: bbs.check_name() prints the reason)
		return undefined;
	if(!ask(format(options.offer_newuser_prompt
			|| "\x01?Create a new account with the login ID '%s'", str), before_output))
		return undefined;
	bbs.rlogin_name = str;	// the default user name of the new account
	return register_newuser();
}

// Tell the user of the failed login attempt and offer to e-mail them their password
// Returns true if e-mailing it was tried (not counted as a failed attempt)
function failed_login(usernum, options, before_output)
{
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
			&& ask("Email your password to you", before_output)) {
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
				return true;
			}
			alert(log(LOG_WARNING,"Incorrect e-mail address: " + email_addr));
		}
	}
	return false;
}

// Handle a failed bbs.login() of the login ID 'str'. Returns:
// "blocked":   a blocked user name, hang up
// "newuser":   the user registered a new account, log them on
// "retry":     prompt again
// "failed":    prompt again, a failed attempt
// 'before_output' (optional) is called before anything is displayed
function handle_failed_login(str, options, before_output)
{
	if(system.trashcan("name", str)) {
		if(before_output)
			before_output();
		alert(log(LOG_NOTICE, "!Failed login with blocked user name: " + str));
		return "blocked";
	}
	console.clearkeybuffer();	// Clear pending input (e.g. mistyped system password)
	bbs.rlogin_name='';		// Clear user/login name (if supplied via protocol)
	// The user this login ID names (alias, or real name or number when those
	// logins are allowed), as bbs.login() found it
	var usernum = system.find_login_id(str);
	if(!usernum) {
		var registered = offer_newuser(str, options, before_output);
		if(registered === undefined)
			return "failed";
		return registered ? "newuser" : "retry";
	}
	return failed_login(usernum, options, before_output) ? "retry" : "failed";
}

this;
