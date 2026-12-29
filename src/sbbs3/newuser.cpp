/* Synchronet new user routine */

/****************************************************************************
 * @format.tab-size 4		(Plain Text/Source Code File Header)			*
 * @format.use-tabs true	(see http://www.synchro.net/ptsc_hdr.html)		*
 *																			*
 * Copyright Rob Swindell - http://www.synchro.net/copyright.html			*
 *																			*
 * This program is free software; you can redistribute it and/or			*
 * modify it under the terms of the GNU General Public License				*
 * as published by the Free Software Foundation; either version 2			*
 * of the License, or (at your option) any later version.					*
 * See the GNU General Public License for more details: gpl.txt or			*
 * http://www.fsf.org/copyleft/gpl.html										*
 *																			*
 * For Synchronet coding style and modification guidelines, see				*
 * http://www.synchro.net/source.html										*
 *																			*
 * Note: If this box doesn't appear square, then you need to fix your tabs.	*
 ****************************************************************************/

#include "sbbs.h"
#include "petdefs.h"
#include "cmdshell.h"
#include "filedat.h"

/****************************************************************************/
/* This function is invoked when a user enters "NEW" at the NN: prompt		*/
/* Prompts user for personal information and then sends feedback to sysop.  */
/* Called from function waitforcall											*/
/****************************************************************************/
bool sbbs_t::newuser()
{
	char c, str[512];
	char tmp[512];
	int  i;

	max_socket_inactivity = startup->max_newuser_inactivity;
	bputs(text[StartingNewUserRegistration]);
	user_login_state = user_registering;
	logline("N", "New user registration begun");
	getnodedat(cfg.node_num, &thisnode);
	if (thisnode.misc & NODE_LOCK) {
		bputs(text[NodeLocked]);
		logline(LOG_WARNING, "N!", "New user locked node logon attempt");
		hangup();
		return false;
	}

	if (cfg.sys_misc & SM_CLOSED) {
		bputs(text[NoNewUsers]);
		logline(LOG_WARNING, "N!", "System is closed to new users");
		hangup();
		return false;
	}
	if (getnodedat(cfg.node_num, &thisnode, true)) {
		thisnode.status = NODE_NEWUSER;
		thisnode.connection = node_connection_type();
		putnodedat(cfg.node_num, &thisnode);
	}
	memset(&useron, 0, sizeof(user_t));     /* Initialize user info to null */
	newuserdefaults(&cfg, &useron);
	if (cfg.new_pass[0] && online == ON_REMOTE) {
		c = 0;
		while (++c < 4) {
			bputs(text[NewUserPasswordPrompt]);
			getstr(str, 40, K_UPPER | K_TRIM);
			if (!strcmp(str, cfg.new_pass))
				break;
			llprintf(LOG_NOTICE, "N!", "NUP Attempted: '%s'", str);
		}
		if (c == 4) {
			logline(LOG_NOTICE, "N!", "Failed all New User Password attempts");
			menu("../nupguess", P_NOABORT | P_NOERROR);
			hangup();
			return false;
		}
	}
	SAFECOPY(useron.alias, rlogin_name);
	truncsp(useron.alias);
	if (!(cfg.uq & UQ_NOUPRLWR))
		uprlwr_str(useron.alias);

	/* Sets defaults per sysop config */
	SAFECOPY(useron.host, client_name);  /* hostname or CID name */
	SAFECOPY(useron.ipaddr, cid);            /* IP address or CID number */
	if ((i = finduserstr(0, USER_IPADDR, cid, /* del */ true)) != 0) {    /* Duplicate IP address */
		SAFEPRINTF2(useron.comment, "Warning: same IP address as user #%d %s"
		            , i, username(&cfg, i, str));
		logline(LOG_NOTICE, "N!", useron.comment);
	}

	SAFECOPY(useron.connection, connection);
	if (!lastuser(&cfg)) {   /* Automatic sysop access for first user */
		bprintf("Creating sysop account... System password required.\r\n");
		if (!chksyspass())
			return false;
		newsysop(&cfg, &useron);
	}

	sys_status |= SS_NEWUSER;

	if (exec_mod(&cfg.newuser_prompts_mod) != 0)
		return false;
	if (!online)
		return false;
	truncsp(useron.alias);
	if (useron.alias[0] == '\0') {
		errormsg(WHERE, ERR_CHK, "New user alias (blank)", 0);
		return false;
	}
	if (!check_name(&cfg, useron.alias, /* unique: */true, /* reason: */NULL)) {
		errormsg(WHERE, ERR_CHK, "New user alias (invalid or duplicate)", 0, useron.alias);
		return false;
	}
	truncsp(useron.name);
	bool name_blank = useron.name[0] == '\0';
	if (name_blank) {
		lprintf(LOG_NOTICE, "New user name blank, using alias");
		SAFECOPY(useron.name, useron.alias);
	}
	// The real name checks apply to a real name that was asked for (not to the
	// alias, which a blank optional real name becomes, or a company name), and
	// to every name when aliases aren't allowed: then the login name is the
	// user's real name
	bool realname_asked = (cfg.uq & UQ_ALIASES) && (cfg.uq & UQ_REALNAME);
	bool check_as_realname = !(cfg.uq & UQ_ALIASES)
	                         || (realname_asked && !name_blank
	                             && !((cfg.uq_optional & UQ_REALNAME) && stricmp(useron.name, useron.alias) == 0));
	bool dupe_name = finduserstr(0, USER_NAME, useron.name) > 0;
	if (!check_name(&cfg, useron.name, /* unique: */true, /* reason: */NULL)
		|| (check_as_realname && !check_realname(&cfg, useron.name, /* reason: */NULL))
		|| ((cfg.uq & UQ_ALIASES) && (cfg.uq & UQ_REALNAME) && (cfg.uq & UQ_DUPREAL) && dupe_name)) {
		errormsg(WHERE, ERR_CHK, "New user name (invalid or duplicate)", 0, useron.name);
		return false;
	}
	if (dupe_name) {
		lprintf(LOG_NOTICE, "New user real name '%s' is a duplicate, setting O Restriction", useron.name);
		useron.rest |= UREST_REAL_NAME; // Can't post or send netmail using real name (it's a duplicate)
	}
	truncsp(useron.handle);
	if (useron.handle[0] == '\0') {
		lprintf(LOG_NOTICE, "New user handle blank, using alias");
		SAFECOPY(useron.handle, useron.alias);
		truncsp(useron.handle);
	}
	if (((cfg.uq & UQ_HANDLE) && (cfg.uq & UQ_DUPHAND) && finduserstr(0, USER_HANDLE, useron.handle))
	    || trashcan(useron.handle, "name")) {
		errormsg(WHERE, ERR_CHK, "New user handle (invalid or duplicate)", 0, useron.handle);
		return false;
	}
	truncsp(useron.address);
	truncsp(useron.location);
	truncsp(useron.zipcode);
	truncsp(useron.phone);
	truncsp(useron.birth);
	truncsp(useron.netmail);
	llprintf("N", "New user: %s (real name: %s, handle: %s)", useron.alias, useron.name, useron.handle);

	/* Default editor (moved here, after terminal type setup Jan-2003) */
	if (!set_editor(cfg.new_xedit))
		set_editor("");
	if (!set_shell(cfg.new_shell))
		set_shell(0);

	bool invoked;
	if (exec_mod(&cfg.newuser_info_mod, &invoked) != 0 && invoked)
		return false;
	if (!online)
		return false;
	answertime = time(NULL);      /* could take 10 minutes to get this far */

	if (rlogin_pass[0] && !str_has_ctrl(rlogin_pass) && chkpass(rlogin_pass, &useron)) {
		term->newline();
		SAFECOPY(useron.pass, rlogin_pass);
		strupr(useron.pass);    /* passwords are case insensitive, but assumed (in some places) to be uppercase in the user database */
	}
	else {
		if (rlogin_pass[0]) {
			if (cfg.sys_misc & SM_ECHO_PW) {
				char esc[sizeof(rlogin_pass) * 4 + 1];
				llprintf(LOG_NOTICE, "N!", "Rejected RLogin password for new user: '%s'"
				         , c_escape_str(rlogin_pass, esc, sizeof(esc) - 1, /* ctrl_only: */ true));
			} else
				llprintf(LOG_NOTICE, "N!", "Rejected RLogin password for new user");
		}
		lprintf(LOG_INFO, "Generating a random password for new user");
		if (!random_valid_password(&cfg, useron.pass, sizeof useron.pass, 0, &useron))
			lprintf(LOG_ERR, "No acceptable random password could be generated (minimum length: %u)"
			        , cfg.min_pwlen);

		if (!set_password(useron.pass, sizeof useron.pass, /* expired: */ false))
			return false;
	}

	if (!online)
		return false;
	if (cfg.new_magic[0] && text[MagicWordPrompt][0]) {
		bputs(text[MagicWordPrompt]);
		str[0] = 0;
		getstr(str, 50, K_UPPER | K_TRIM);
		if (strcmp(str, cfg.new_magic)) {
			bputs(text[FailedMagicWord]);
			llprintf("N!", "failed magic word: '%s'", str);
			hangup();
		}
		if (!online)
			return false;
	}

	bputs(text[CheckingSlots]);

	i = newuserdat_ex(&cfg, &useron, /* unique_alias: */ true);
	if (i == USER_ALIAS_EXISTS) {
		llprintf(LOG_NOTICE, "N!", "New user alias taken during sign-up: '%s'", useron.alias);
		bputs(text[NameAlreadyInUse]);
		return false;
	}
	if (i != 0) {
		SAFEPRINTF(str, "user record #%u", useron.number);
		errormsg(WHERE, ERR_CREATE, str, i);
		hangup();
		return false;
	}
	llprintf(nulstr, "Created user record #%u: %s", useron.number, useron.alias);

	snprintf(str, sizeof(str), "%u\t%s"
	         , useron.number, useron.alias);
	char topic[128];
	snprintf(topic, sizeof(topic), "newuser/%s", client.protocol);
	strlwr(topic);
	mqtt_pub_timestamped_msg(mqtt, TOPIC_BBS_ACTION, topic, answertime, str);

	if (cfg.new_sif[0]) {
		SAFEPRINTF2(str, "%suser/%4.4u.dat", cfg.data_dir, useron.number);
		create_sif_dat(cfg.new_sif, str);
	}

	if (!(cfg.uq & UQ_NODEF))
		user_config(&useron);

	if (useron.number != 1 && cfg.valuser) {
		menu("../feedback", P_NOABORT | P_NOERROR);
		std::string hdr = newuser_val_hdr(check_as_realname);
		email(cfg.valuser, hdr.c_str(), text[NewUserValEmailSubj], WM_SUBJ_RO | WM_FORCEFWD);
		if (!useron.fbacks && !useron.emails) {
			if (online) {                        /* didn't hang up */
				bprintf(text[NoFeedbackWarning], username(&cfg, cfg.valuser, tmp));
				email(cfg.valuser, hdr.c_str(), text[NewUserValEmailSubj], WM_SUBJ_RO | WM_FORCEFWD);
			}     /* give 'em a 2nd try */
			if (!useron.fbacks && !useron.emails) {
				bprintf(text[NoFeedbackWarning], username(&cfg, cfg.valuser, tmp));
				logline(LOG_NOTICE, "N!", "Aborted feedback");
				hangup();
				putuserstr(useron.number, USER_COMMENT, "Didn't leave feedback");
				del_user(&cfg, &useron);
				return false;
			}
		}
	}

	answertime = starttime = time(NULL);      /* set answertime to now */

#ifdef JAVASCRIPT
	js_create_user_objects(js_cx, js_glob);
#endif

	exec_mod(&cfg.newuser_mod);
	user_event(EVENT_NEWUSER);
	fixed_events("new user", &cfg.sys_newuser, EX_STDOUT);
	getuseron(WHERE);   // In case event(s) modified user data
	logline("N+", "New user registration completed");

	return true;
}

/****************************************************************************/
/* Expands the @-codes in the new user validation feedback template,		*/
/* text/newuser_val_hdr.msg (or mods/text), for the top of the message.	*/
/* A line with @-codes that are all blank (e.g. questions that weren't		*/
/* asked or answered) is left out.											*/
/****************************************************************************/
std::string sbbs_t::newuser_val_hdr(bool realname_given)
{
	char        path[MAX_PATH + 1];
	char        line[1024];
	std::string hdr;

	snprintf(path, sizeof path, "%stext/newuser_val_hdr.msg", cfg.mods_dir);
	if (cfg.mods_dir[0] == '\0' || !fexist(path))
		snprintf(path, sizeof path, "%snewuser_val_hdr.msg", cfg.text_dir);
	FILE* fp = fopen(path, "rb");
	if (fp == NULL) {
		lprintf(LOG_WARNING, "Error %d opening %s", errno, path);
		return hdr;
	}

	bool company_given = !realname_given && (cfg.uq & UQ_COMPANY) && !(cfg.uq & UQ_REALNAME)
	                     && stricmp(useron.name, useron.alias) != 0;
	// Both codes print the user's name, whatever it was given as
	auto unanswered = [&](const std::string& code) {
		std::string name = code.substr(0, code.find_first_of("|-:"));
		if (name == "REALNAME") // the alias, or a company name
			return !realname_given;
		if (name == "COMPANY")
			return !company_given;
		return false;
	};

	while (fgets(line, sizeof line, fp) != NULL) {
		std::string out;
		bool        has_code = false;
		bool        has_value = false;
		for (const char* p = line; *p != '\0';) {
			const char* end = (*p == '@') ? strpbrk(p + 1, "@ \t\r\n") : NULL;
			if (end != NULL && *end == '@' && end > p + 1) {
				char        value[256];
				std::string code(p + 1, end);
				const char* val = unanswered(code) ? ""
					: formatted_atcode(code.c_str(), value, sizeof value, /* pmode: */ NULL, /* measure: */ true);
				if (val != NULL) {
					has_code = true;
					if (val[strspn(val, " ")] != '\0')
						has_value = true;
					out += val;
					p = end + 1;
					continue;
				}
			}
			out += *(p++);
		}
		if (has_value || !has_code)
			hdr += out;
	}
	fclose(fp);
	return hdr;
}

/****************************************************************************/
/* The password step of new user sign-up and of an expired password change:	*/
/* shows the generated password in pass, lets the user enter a different	*/
/* one (when the system allows it) and has them enter it again to confirm	*/
/* it. Returns true with the chosen password in pass, false if the user		*/
/* disconnected or failed the confirmation too many times (and was			*/
/* disconnected).															*/
/****************************************************************************/
bool sbbs_t::choose_password(char* pass, size_t size, bool expired)
{
	char str[LEN_PASS * 2 + 1];
	int  failures = 0;
	bool pwedit = (cfg.sys_misc & SM_PWEDIT) && text[NewPasswordQ][0];
	// The confirmation prompt: an expired password change with password
	// editing allowed uses the shorter VerifyPassword
	int  verify = (expired && (cfg.sys_misc & SM_PWEDIT)) ? VerifyPassword : NewUserPasswordVerify;
	// No password could be generated: the user must enter one
	bool must_choose = (pass[0] == '\0');
	// Count a wrong or empty answer (so that pressing only Enter can't go on
	// forever); at the limit, hang up
	auto give_up = [&]() {
		if (++failures < 4)
			return false;
		logline(LOG_NOTICE, "N!", "Couldn't figure out password.");
		hangup();
		return true;
	};

	if (must_choose) {
		if (!(cfg.sys_misc & SM_PWEDIT)) {
			lprintf(LOG_ERR, "No password generated and users may not choose their own");
			return false;
		}
	} else
		bprintf(text[YourPasswordIs], pass);
	while (online) {
		if (must_choose || (pwedit && yesno(text[NewPasswordQ]))) {
			while (online) {
				bprintf(text[NewPasswordPromptFmt], cfg.min_pwlen, LEN_PASS);
				console |= CON_PASSWORD | CON_PASSWORD_PEEK;
				getstr(str, LEN_PASS, K_UPPER | K_LINE | K_TRIM);
				console &= ~(CON_PASSWORD | CON_PASSWORD_PEEK);
				truncsp(str);
				if (str[0] == '\0') { // keep the generated password
					if (must_choose) {
						if (give_up())
							return false;
						continue;
					}
					term->newline();
					bprintf(text[YourPasswordIs], pass);
					break;
				}
				if (chkpass(str, &useron, /* unique: */ expired)) {
					strlcpy(pass, str, size);
					must_choose = false;
					term->newline();
					bprintf(text[YourPasswordIs], pass);
					break;
				}
				term->newline();
			}
		}
		bool ask_again = false; // an empty confirmation goes back to "Enter a different password?"
		while (online && text[verify][0]) {
			bputs(text[verify]);
			console |= CON_PASSWORD;
			str[0] = '\0';
			getstr(str, sizeof str - 1, K_UPPER);
			console &= ~CON_PASSWORD;
			if (str[0] == '\0' && pwedit) {
				if (give_up())
					return false;
				ask_again = true;
				break;
			}
			if (strcmp(str, pass) == 0)
				break;
			if (cfg.sys_misc & SM_ECHO_PW)
				llprintf(LOG_NOTICE, "N!", "FAILED Password verification: '%s' instead of '%s'"
				            , str
				            , pass);
			else
				logline(LOG_NOTICE, "N!", "FAILED Password verification");
			if (give_up())
				return false;
			bputs(text[IncorrectPassword]);
			bprintf(text[YourPasswordIs], pass);
		}
		if (!ask_again)
			break;
		bprintf(text[YourPasswordIs], pass);
	}
	return online;
}

/****************************************************************************/
/* The password step of new user sign-up and of an expired password change:	*/
/* runs the Set Password loadable module ("new" or "expired") when one is	*/
/* configured, else choose_password(). pass holds the generated password	*/
/* (used only by choose_password()). Returns true with the new password in	*/
/* pass (and useron.pass), false when the step was canceled, failed or left	*/
/* no valid new password.													*/
/****************************************************************************/
bool sbbs_t::set_password(char* pass, size_t size, bool expired)
{
	char before[LEN_PASS + 1];
	bool invoked;

	SAFECOPY(before, useron.pass);
	if (!expired) // a module chooses the password itself: none until it does
		useron.pass[0] = '\0';
	int result = exec_mod(&cfg.setpassword_mod, &invoked, "%s", expired ? "expired" : "new");
	if (!invoked) {
		if (!expired)
			SAFECOPY(useron.pass, before);
		return choose_password(pass, size, expired);
	}
	strupr(useron.pass); // passwords are stored in upper case
	bool valid = result == 0 && online;
	if (valid && (useron.pass[0] == '\0'
	              || !check_pass(&cfg, useron.pass, &useron, /* unique: */ false, /* reason: */ NULL)
	              || (expired && stricmp(useron.pass, before) == 0))) {
		lprintf(LOG_WARNING, "%s module didn't set a valid new password"
		        , loadable_module_name(&cfg, &cfg.setpassword_mod));
		valid = false;
	}
	if (!valid) {
		if (expired && strcmp(useron.pass, before) != 0) { // the module may have saved it
			SAFECOPY(useron.pass, before);
			putuserstr(useron.number, USER_PASS, useron.pass);
		}
		return false;
	}
	if (pass != useron.pass)
		strlcpy(pass, useron.pass, size);
	return true;
}
