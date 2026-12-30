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

#include "scfg.h"
#include "ciolib.h" // CIO_KEY_*
#include "filedat.h" // LOG_ARCHIVE_FORMATS

extern char* strDisabled;

static int wiz_help(int page, int total, const char* buf)
{
	wizard_msg(page, total, buf);
	uifc.helpbuf = NULL;
	return WIN_SAV | WIN_L2R | WIN_NOBRDR;
}

int edit_sys_name(int page, int total)
{
	int mode = WIN_SAV | WIN_MID;
	uifc.helpbuf =
		"`BBS Name:`\n"
		"\n"
		"This is the name of your Bulletin Board System.  Try to be original.\n"
		"If you want to see BBS names already in use, reference Internet indexes\n"
		"such as `http://synchro.net/sbbslist.html` and `http://telnetbbsguide.com`"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	return uifc.input(mode, 0, 10, "BBS Name", cfg.sys_name, sizeof(cfg.sys_name) - 1, K_EDIT);
}

int edit_sys_location(int page, int total)
{
	int mode = WIN_SAV | WIN_MID;
	uifc.helpbuf =
		"`System Location:`\n"
		"\n"
		"This is the location of the BBS.  The format is flexible, but it is\n"
		"suggested you use the `City, State` format for U.S. locations.\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	return uifc.input(mode, 0, 10, "System Location", cfg.sys_location, sizeof(cfg.sys_location) - 1, K_EDIT);
}

int edit_sys_operator(int page, int total)
{
	int mode = WIN_SAV | WIN_MID;
	uifc.helpbuf =
		"`System Operator:`\n"
		"\n"
		"This is the name or alias of the system operator (you).  This does not\n"
		"have to be the same name or alias as user #1.  This value is used for\n"
		"informational/display purposes only.\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	return uifc.input(mode, 0, 10, "System Operator Name", cfg.sys_op, sizeof(cfg.sys_op) - 1, K_EDIT);
}

int edit_sys_password(int page, int total)
{
	int mode = WIN_SAV | WIN_MID;
	uifc.helpbuf =
		"`System Password:`\n"
		"\n"
		"This is an extra security password may be required for sysop login and\n"
		"sysop functions.  This password should be something not easily guessed\n"
		"and should be kept absolutely confidential.  This password must be\n"
		"entered at the Terminal Server `SY:` prompt.\n"
		"\n"
		"This system password can also be used to enable sysop access to the\n"
		"FTP Server by authenticating with a password that combines a sysop's\n"
		"password with the system password, separated by a colon\n"
		"(i.e. '`user-pass:system-pass`').\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	return uifc.input(mode, 0, 16, "System Password", cfg.sys_pass, sizeof(cfg.sys_pass) - 1, K_EDIT | K_UPPER);
}

int edit_sys_inetaddr(int page, int total)
{
	int mode = WIN_SAV | WIN_MID;
	uifc.helpbuf =
		"`System Internet Address:`\n"
		"\n"
		"Enter your system's Internet address (hostname or IP address) here\n"
		"(e.g. `joesbbs.com`).\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	return uifc.input(mode, 0, 10, "System Internet Address"
	                  , cfg.sys_inetaddr, 32, K_EDIT | K_NOSPACE);
}

int edit_sys_id(int page, int total)
{
	int  mode = WIN_SAV | WIN_MID;
	char str[LEN_QWKID + 1];

	do {
		SAFECOPY(str, cfg.sys_id);
		uifc.helpbuf =
			"`BBS ID for QWK Packets:`\n"
			"\n"
			"Enter an ID for your BBS that will be used for QWK message packets.\n"
			"This ID should be an abbreviation of your BBS name or other related\n"
			"words.\n"
			"\n"
			"The maximum length of the ID is eight characters and cannot contain\n"
			"spaces or other invalid DOS filename characters.  This ID should not\n"
			"begin with a number.\n"
			"\n"
			"In a QWK packet network, each system must have a unique BBS ID.\n"
		;
		if (page)
			mode = wiz_help(page, total, uifc.helpbuf);
		if (uifc.input(mode, 0, 16, "BBS ID for QWK Packets"
		               , str, LEN_QWKID, K_EDIT | K_UPPER) < 1)
			break;
		if (code_ok(str)) {
			SAFECOPY(cfg.sys_id, str);
			return 1;
		}
	} while (uifc.msg("Invalid QWK-ID (view help for constraints)") >= 0);

	return -1;
}

static int configure_dst(int page, int total)
{
	int mode = WIN_SAV | WIN_MID;
	strcpy(opt[0], "Yes");
	strcpy(opt[1], "No");
	strcpy(opt[2], "Automatic");
	opt[3][0] = 0;
	int i = 2;
	if (!(cfg.sys_misc & SM_AUTO_DST))
		i = !(cfg.sys_timezone & DAYLIGHT);
	uifc.helpbuf =
		"`Daylight Saving Time (DST):`\n"
		"\n"
		"If your system is using a U.S. standard time zone, and you would like\n"
		"to have the daylight saving time `flag` automatically toggled for you,\n"
		"set this option to ~Automatic~ (recommended).\n"
		"\n"
		"The ~DST~ `flag` is used for display purposes only (e.g. to display \"PDT\"\n"
		"instead of \"PST\" and calculate the correct offset from UTC), it does not\n"
		"actually change the time on your computer system(s) for you.\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	i = uifc.list(mode, 0, 14, 0, &i, 0
	              , "Daylight Saving Time (DST)", opt);
	if (i == -1)
		return -1;
	cfg.sys_misc &= ~SM_AUTO_DST;
	switch (i) {
		case 0:
			cfg.sys_timezone |= DAYLIGHT;
			break;
		case 1:
			cfg.sys_timezone &= ~DAYLIGHT;
			break;
		case 2:
			cfg.sys_misc |= SM_AUTO_DST;
			sys_timezone(&cfg);
			break;
	}
	return i;
}

#define UTC_OFFSET_HELP \
		"The UTC offset alone can be ambiguous as some time zones share the same\n" \
		"offset from UTC as other time zones for some or all months of the year.\n"

int edit_sys_timezone(int page, int total)
{
	int  mode = WIN_SAV | WIN_MID;
	char str[128];
	int  i;
	int  bar;

	i = cfg.sys_timezone != SYS_TIMEZONE_AUTO;
	uifc.helpbuf =
		"`Automatically Determine Time Zone:`\n"
		"\n"
		"Query the operating system for the current local time zone as an offset\n"
		"(i.e. minutes east or west) from UTC.\n"
		"\n"
		UTC_OFFSET_HELP
		"\n"
		"If enabled, this query will occur automatically each time the local time\n"
		"zone is needed, so any affect of daylight saving time will be applied\n"
		"automatically as well.\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	i = uifc.list(mode, 0, 15, 0, &i, 0
	              , "Automatically Determine Time Zone (as offset from UTC)"
	              , uifcYesNoOpts);
	if (i == -1)
		return -1;
	if (i == 0) {
		cfg.sys_timezone = SYS_TIMEZONE_AUTO;
		return 0;
	}
	if (cfg.sys_timezone == SYS_TIMEZONE_AUTO)
		cfg.sys_timezone = 0;
	i = OTHER_ZONE(cfg.sys_timezone) || !(cfg.sys_timezone & US_ZONE);
	uifc.helpbuf =
		"`United States Time Zone:`\n"
		"\n"
		"If your local time zone is the United States, select `Yes`.\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	i = uifc.list(mode, 0, 10, 0, &i, 0
	              , "United States Time Zone", uifcYesNoOpts);
	if (i == -1)
		return -1;
	if (i == 0) {
		strcpy(opt[i++], "Atlantic");
		strcpy(opt[i++], "Eastern");
		strcpy(opt[i++], "Central");
		strcpy(opt[i++], "Mountain");
		strcpy(opt[i++], "Pacific");
		strcpy(opt[i++], "Yukon");
		strcpy(opt[i++], "Hawaii/Alaska");
		strcpy(opt[i++], "Bering");
		opt[i][0] = 0;
		switch (((uint16_t)cfg.sys_timezone) & ~DAYLIGHT) {
			default:
			case AST: i = 0; break;
			case EST: i = 1; break;
			case CST: i = 2; break;
			case MST: i = 3; break;
			case PST: i = 4; break;
			case YST: i = 5; break;
			case HST: i = 6; break;
			case BST: i = 7; break;
		}
		uifc.helpbuf =
			"`U.S. Time Zone:`\n"
			"\n"
			"Choose the region which most closely reflects your local U.S. time zone.\n"
		;
		if (page)
			mode = wiz_help(page, total, uifc.helpbuf);
		i = uifc.list(mode, 0, 9, 0, &i, 0
		              , "U.S. Time Zone", opt);
		if (i == -1)
			return -1;
		switch (i) {
			case 0:
				cfg.sys_timezone = AST;
				break;
			case 1:
				cfg.sys_timezone = EST;
				break;
			case 2:
				cfg.sys_timezone = CST;
				break;
			case 3:
				cfg.sys_timezone = MST;
				break;
			case 4:
				cfg.sys_timezone = PST;
				break;
			case 5:
				cfg.sys_timezone = YST;
				break;
			case 6:
				cfg.sys_timezone = HST;
				break;
			case 7:
				cfg.sys_timezone = BST;
				break;
		}
		return configure_dst(page, total);
	}
	i = 0;
	strcpy(opt[i++], "Midway");
	strcpy(opt[i++], "Vancouver");
	strcpy(opt[i++], "Edmonton");
	strcpy(opt[i++], "Winnipeg");
	strcpy(opt[i++], "Bogota");
	strcpy(opt[i++], "Caracas");
	strcpy(opt[i++], "Rio de Janeiro");
	strcpy(opt[i++], "Fernando de Noronha");
	strcpy(opt[i++], "Azores");
	strcpy(opt[i++], "Western Europe (WET)");
	strcpy(opt[i++], "Central Europe (CET)");
	strcpy(opt[i++], "Eastern Europe (EET)");
	strcpy(opt[i++], "Moscow");
	strcpy(opt[i++], "Dubai");
	strcpy(opt[i++], "Kabul");
	strcpy(opt[i++], "Karachi");
	strcpy(opt[i++], "Bombay");
	strcpy(opt[i++], "Kathmandu");
	strcpy(opt[i++], "Dhaka");
	strcpy(opt[i++], "Bangkok");
	strcpy(opt[i++], "Hong Kong");
	strcpy(opt[i++], "Tokyo");
	strcpy(opt[i++], "Australian Central");
	strcpy(opt[i++], "Australian Eastern");
	strcpy(opt[i++], "Noumea");
	strcpy(opt[i++], "New Zealand");
	strcpy(opt[i++], "Other...");
	opt[i][0] = 0;
	switch (cfg.sys_timezone) {
		case MID: i = 0; break;
		case VAN: i = 1; break;
		case EDM: i = 2; break;
		case WIN: i = 3; break;
		case BOG: i = 4; break;
		case CAR: i = 5; break;
		case RIO: i = 6; break;
		case FER: i = 7; break;
		case AZO: i = 8; break;
		case WET: i = 9; break;
		case CET: i = 10; break;
		case EET: i = 11; break;
		case MOS: i = 12; break;
		case DUB: i = 13; break;
		case KAB: i = 14; break;
		case KAR: i = 15; break;
		case BOM: i = 16; break;
		case KAT: i = 17; break;
		case DHA: i = 18; break;
		case BAN: i = 19; break;
		case HON: i = 20; break;
		case TOK: i = 21; break;
		case ACST: i = 22; break;
		case AEST: i = 23; break;
		case NOU: i = 24; break;
		case NZST: i = 25; break;
		default: i = 26; break;
	}
	uifc.helpbuf =
		"`Non-U.S. Time Zone:`\n"
		"\n"
		"Choose the region which most closely reflects your local time zone.\n"
		"\n"
		"Choose `Other...` if a region representing your local time zone is not\n"
		"listed (you will be able to set the exact UTC offset manually)."
	;
	if (page) {
		mode = wiz_help(page, total, uifc.helpbuf);
		mode |= WIN_FIXEDHEIGHT;
	}
	bar = i;
	uifc.list_height = 8;
	i = uifc.list(mode, 0, 10, 0, &i, &bar
	              , "Non-U.S. Time Zone", opt);
	if (i == -1)
		return -1;
	switch (i) {
		case 0:
			cfg.sys_timezone = MID;
			break;
		case 1:
			cfg.sys_timezone = VAN;
			break;
		case 2:
			cfg.sys_timezone = EDM;
			break;
		case 3:
			cfg.sys_timezone = WIN;
			break;
		case 4:
			cfg.sys_timezone = BOG;
			break;
		case 5:
			cfg.sys_timezone = CAR;
			break;
		case 6:
			cfg.sys_timezone = RIO;
			break;
		case 7:
			cfg.sys_timezone = FER;
			break;
		case 8:
			cfg.sys_timezone = AZO;
			break;
		case 9:
			cfg.sys_timezone = WET;
			break;
		case 10:
			cfg.sys_timezone = CET;
			break;
		case 11:
			cfg.sys_timezone = EET;
			break;
		case 12:
			cfg.sys_timezone = MOS;
			break;
		case 13:
			cfg.sys_timezone = DUB;
			break;
		case 14:
			cfg.sys_timezone = KAB;
			break;
		case 15:
			cfg.sys_timezone = KAR;
			break;
		case 16:
			cfg.sys_timezone = BOM;
			break;
		case 17:
			cfg.sys_timezone = KAT;
			break;
		case 18:
			cfg.sys_timezone = DHA;
			break;
		case 19:
			cfg.sys_timezone = BAN;
			break;
		case 20:
			cfg.sys_timezone = HON;
			break;
		case 21:
			cfg.sys_timezone = TOK;
			break;
		case 22:
			cfg.sys_timezone = ACST;
			break;
		case 23:
			cfg.sys_timezone = AEST;
			break;
		case 24:
			cfg.sys_timezone = NOU;
			break;
		case 25:
			cfg.sys_timezone = NZST;
			break;
		default:
			if (cfg.sys_timezone > 720 || cfg.sys_timezone < -720)
				cfg.sys_timezone = 0;
			snprintf(str, sizeof(str), "%02d:%02d"
			         , cfg.sys_timezone / 60, cfg.sys_timezone < 0
			    ? (-cfg.sys_timezone) % 60 : cfg.sys_timezone % 60);
			uifc.helpbuf =
				"`Time Zone Offset:`\n"
				"\n"
				"Enter your local time zone offset from Universal Time (UTC/GMT) in\n"
				"`HH:MM` format.\n"
				"\n"
				UTC_OFFSET_HELP
			;
			if (page)
				mode = wiz_help(page, total, uifc.helpbuf);
			if (uifc.input(mode, 0, 10
			               , "Time (HH:MM) East (+) or West (-) of Universal Time"
			               , str, 6, K_EDIT | K_UPPER) < 1)
				return -1;
			cfg.sys_timezone = atoi(str) * 60;
			char *p = strchr(str, ':');
			if (p) {
				if (cfg.sys_timezone < 0)
					cfg.sys_timezone -= atoi(p + 1);
				else
					cfg.sys_timezone += atoi(p + 1);
			}
			return 0;
	}
	if (SMB_TZ_HAS_DST(cfg.sys_timezone))
		return configure_dst(page, total);
	return 1;
}

int edit_sys_newuser_policy(int page, int total)
{
	int mode = WIN_SAV | WIN_MID;
	int i = cfg.sys_misc & SM_CLOSED ? 1:0;
	uifc.helpbuf =
		"`Open to New Users:`\n"
		"\n"
		"If you want callers to be able to register as a new user of your system\n"
		"(e.g. create a new user account by logging-in as `New`), set this option\n"
		"to `Yes`.\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	i = uifc.list(mode, 0, 11, 0, &i, 0
	              , "Open to New Users", uifcYesNoOpts);
	if (i == 0) {
		cfg.sys_misc &= ~SM_CLOSED;
		uifc.helpbuf =
			"`New User Password:`\n"
			"\n"
			"If you want callers to be able to register ~ only ~ if they know a secret\n"
			"password, enter that password here.  If you prefer that `any` caller be\n"
			"able to register a new user account, leave this option blank.\n"
		;
		if (page)
			mode = wiz_help(page, total, uifc.helpbuf);
		if (uifc.input(mode, 0, 10, "New User Password (optional)", cfg.new_pass, sizeof(cfg.new_pass) - 1
		               , K_EDIT | K_UPPER) < 0)
			return -1;
	}
	else if (i == 1) {
		cfg.sys_misc |= SM_CLOSED;
	}
	return i;
}

int edit_sys_delmsg_policy(int page, int total)
{
	int   mode = WIN_SAV | WIN_MID;
	char* opt[] = {"Yes", "No", "Sysops Only", NULL };
	int   i;
	switch (cfg.sys_misc & (SM_USRVDELM | SM_SYSVDELM)) {
		default:
		case SM_USRVDELM | SM_SYSVDELM:
			i = 0;
			break;
		case 0:
			i = 1;
			break;
		case SM_SYSVDELM:
			i = 2;
			break;
	}
	uifc.helpbuf =
		"`Users Can View Deleted Messages:`\n"
		"\n"
		"If this option is set to `Yes`, then users will be able to view messages\n"
		"they've sent and deleted, or messages sent to them and they've deleted\n"
		"with the option of un-deleting the message before the message is\n"
		"physically purged from the e-mail database.\n"
		"\n"
		"If this option is set to `No`, then when a message is deleted, it is no\n"
		"longer viewable (with SBBS) by anyone.\n"
		"\n"
		"If this option is set to `Sysops Only`, then only sysops and sub-ops (when\n"
		"appropriate) can view deleted messages.\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	i = uifc.list(mode, 0, 15, 0, &i, 0
	              , "Users Can View Deleted Messages", opt);
	if (!i && (cfg.sys_misc & (SM_USRVDELM | SM_SYSVDELM))
	    != (SM_USRVDELM | SM_SYSVDELM)) {
		cfg.sys_misc |= (SM_USRVDELM | SM_SYSVDELM);
		uifc.changes = TRUE;
	}
	else if (i == 1 && cfg.sys_misc & (SM_USRVDELM | SM_SYSVDELM)) {
		cfg.sys_misc &= ~(SM_USRVDELM | SM_SYSVDELM);
		uifc.changes = TRUE;
	}
	else if (i == 2 && (cfg.sys_misc & (SM_USRVDELM | SM_SYSVDELM))
	         != SM_SYSVDELM) {
		cfg.sys_misc |= SM_SYSVDELM;
		cfg.sys_misc &= ~SM_USRVDELM;
		uifc.changes = TRUE;
	}
	return i;
}

void security_cfg(void)
{
	char       str[128];
	static int dflt;
	static int quick_dflt;
	static int expired_dflt;
	static int seclevel_dflt, seclevel_bar;
	int        i, j, k;
	BOOL       done;

	while (1) {
		i = 0;
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "System Password", "*******");
		if (cfg.sys_misc & SM_R_SYSOP) {
			*str = '\0';
			if (cfg.sys_misc & SM_SYSPASSLOGIN)
				SAFECOPY(str, "At Login and ");
			sprintf(str + strlen(str), "After %u minutes", cfg.sys_pass_timeout);
		} else
			SAFECOPY(str, "N/A");
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "Prompt for System Password", str);
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "Allow Sysop Access"
		         , (cfg.sys_misc & SM_R_SYSOP) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "Allow Login by Real Name"
		         , (!(cfg.uq & UQ_ALIASES) || cfg.sys_login & LOGIN_REALNAME) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "Allow Login by User Number"
		         , (cfg.sys_login & LOGIN_USERNUM) ? "Yes" : "No");
		SAFEPRINTF(str, "%s Password"
		           , cfg.sys_misc & SM_PWEDIT && cfg.sys_pwdays ? "Users Must Change"
		    : cfg.sys_pwdays ? "Users Get New Random" : "Users Can Choose");
		if (cfg.sys_pwdays)
			SAFEPRINTF(tmp, "Every %u Days", cfg.sys_pwdays);
		else if (cfg.sys_misc & SM_PWEDIT)
			SAFECOPY(tmp, "Yes");
		else
			SAFECOPY(tmp, "No");
		if (cfg.sys_misc & SM_PWEDIT)
			sprintf(tmp + strlen(tmp), ", %u chars minimum", cfg.min_pwlen);
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", str, tmp);
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "Demand High Quality Password"
				, cfg.hq_password ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "Always Prompt for Password"
		         , cfg.sys_login & LOGIN_PWPROMPT ? "Yes":"No");
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "Display/Log Passwords Locally"
		         , cfg.sys_misc & SM_ECHO_PW ? "Yes" : "No");

		snprintf(opt[i++], MAX_OPLN, "%-33.33s%u", "Days to Preserve Deleted Users"
		         , cfg.sys_deldays);
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "Maximum Days of User Inactivity"
		         , cfg.sys_autodel ? ultoa(cfg.sys_autodel, tmp, 10) : "Unlimited");
		if (cfg.sys_misc & SM_CLOSED)
			SAFECOPY(str, "No");
		else {
			if (*cfg.new_pass)
				SAFEPRINTF(str, "Yes, PW: %s", cfg.new_pass);
			else
				SAFECOPY(str, "Yes");
		}
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "Open to New Users", str);
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "User Expires When Out-of-time"
		         , cfg.sys_misc & SM_TIME_EXP ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-33.33s%s", "Create Self-signed Certificate"
		         , cfg.create_self_signed_cert ? "Yes" : "No");
		strcpy(opt[i++], "Security Level Values...");
		strcpy(opt[i++], "Expired Account Values...");
		strcpy(opt[i++], "Quick-Validation Values...");

		opt[i][0] = 0;
		uifc.helpbuf =
			"`System Security Options:`\n"
			"\n"
			"System-wide authentication, password, and account-security policy.\n"
			"Most knobs here have a \"tighten for elevated security at the cost of\n"
			"usability\" axis -- press F1 on individual options for the per-knob\n"
			"guidance.  Changes save immediately; session-level effects apply on\n"
			"next logon.\n"
			"\n"
			"`System Password`: extra password gating sysop functions (entered at\n"
			"the `SY:` prompt and required before privileged commands).  Should be\n"
			"non-guessable and kept confidential -- not the same as user #1's\n"
			"password.\n"
			"\n"
			"`Prompt for System Password`: when (and how often) the system password\n"
			"is required.  `At Login` requires it immediately at sysop login; the\n"
			"timeout sets how many minutes a sysop stays \"vouched\" before being\n"
			"re-prompted.  `0` = always re-prompt.\n"
			"\n"
			"`Allow Sysop Access`: when `No`, accounts at sysop security level lose\n"
			"access to privileged functions entirely (regardless of password).\n"
			"Useful when a sysop wants to use their own account as a regular user.\n"
			"\n"
			"`Allow Login by Real Name`: accept the user's real name (in addition\n"
			"to their alias) at the login prompt.  Disable for elevated security.\n"
			"\n"
			"`Allow Login by User Number`: accept the numeric user number at the\n"
			"login prompt.  Disable for elevated security.\n"
			"\n"
			"`Users Can/Must Change Password`: whether users may pick their own\n"
			"passwords, the minimum length, and whether they're forced to rotate\n"
			"periodically.  Sub-prompts cover the related minimum-length and\n"
			"maximum-password-age knobs.\n"
			"\n"
			"`Demand High Quality Password`: require an entropy-based \"quality\"\n"
			"check on user-chosen passwords.\n"
			"\n"
			"`Always Prompt for Password`: even when the login name is unknown,\n"
			"still ask for a password.  Reduces user-enumeration leakage.\n"
			"\n"
			"`Display/Log Passwords Locally`: write passwords to the local console\n"
			"and logs (e.g. on failed logins).  Set `No` for elevated security.\n"
			"\n"
			"`Days to Preserve Deleted Users`: how long a deleted user slot is\n"
			"kept before being reusable for a new signup.\n"
			"\n"
			"`Maximum Days of User Inactivity`: auto-delete accounts that haven't\n"
			"logged on for this many days.  `0` = unlimited.  Accounts with the\n"
			"`P` (permanent) exemption are never auto-deleted.\n"
			"\n"
			"`Open to New Users`: allow self-registration via the `New` login.  If\n"
			"set to `Yes` with a `New User Password`, only callers who know that\n"
			"password may register; blank = anyone may register.  `No` closes\n"
			"registration entirely.\n"
			"\n"
			"`User Expires When Out-of-time`: when a user runs out of time online,\n"
			"apply the Expired Account Values to their account.  Rarely enabled.\n"
			"\n"
			"`Create Self-signed Certificate`: when no TLS certificate is found,\n"
			"automatically generate a self-signed one for TLS-using servers.\n"
			"\n"
			"`Security Level Values...`: per-level resource limits (time per day,\n"
			"posts per day, downloads, free credits, expiration target).\n"
			"\n"
			"`Expired Account Values...`: the security level, flags removed, and\n"
			"restrictions added when an account expires.\n"
			"\n"
			"`Quick-Validation Values...`: ten preset (level + flags + extras)\n"
			"combinations selectable from UEDIT for fast user validation.\n"
		;
		switch (uifc.list(WIN_ACT | WIN_BOT | WIN_RHT, 0, 0, 72, &dflt, 0
		                  , "Security Options", opt)) {
			case -1:
				return;
			case __COUNTER__:
				edit_sys_password(false, false);
				break;
			case __COUNTER__:
				if (!(cfg.sys_misc & SM_R_SYSOP))
					break;
				i = cfg.sys_misc & SM_SYSPASSLOGIN ? 0:1;
				uifc.helpbuf =
					"`Require System Password for Sysop Login:`\n"
					"\n"
					"If you want to require the correct system password to be provided during\n"
					"system operator logins (in addition to the sysop's personal user account\n"
					"password), set this option to `Yes`.\n"
					"\n"
					"For elevated security, set this option to `Yes`.\n"
				;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
				              , "Require System Password for Sysop Login", uifcYesNoOpts);
				if (i == 1)
					cfg.sys_misc &= ~SM_SYSPASSLOGIN;
				else if (i == 0)
					cfg.sys_misc |= SM_SYSPASSLOGIN;
				else
					break;
				sprintf(str, "%u", cfg.sys_pass_timeout);
				uifc.helpbuf =
					"`System Password Timeout:`\n"
					"\n"
					"Set this value to the number of minutes after which the system password\n"
					"will again have to be successfully entered to engage in system operator\n"
					"activities.\n"
					"\n"
					"For elevated security, set this option to `0`.\n"
				;
				if (uifc.input(WIN_MID | WIN_SAV, 0, 0, "System Password Timeout (minutes)", str, 5, K_EDIT | K_NUMBER) > 0)
					cfg.sys_pass_timeout = atoi(str);
				break;
			case __COUNTER__:
				i = cfg.sys_misc & SM_R_SYSOP ? 0:1;
				uifc.helpbuf =
					"`Allow Sysop Access:`\n"
					"\n"
					"Setting this option to `No` will prevent users with sysop security level\n"
					"from invoking functions that require system-password authentication.\n"
				;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
				              , "Allow Sysop Access", uifcYesNoOpts);
				if (i == 0)
					cfg.sys_misc |= SM_R_SYSOP;
				else if (i == 1)
					cfg.sys_misc &= ~SM_R_SYSOP;
				break;
			case __COUNTER__:
				if (!(cfg.uq & UQ_ALIASES))
					break;
				i = (cfg.sys_login & LOGIN_REALNAME) ? 0:1;
				uifc.helpbuf =
					"`Allow Login by Real Name:`\n"
					"\n"
					"If you want users to be able login using their real name as well as\n"
					"their alias, set this option to `Yes`.\n"
					"\n"
					"For elevated security, set this option to `No`.\n"
				;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 10, 0, &i, 0
				              , "Allow Login by Real Name", uifcYesNoOpts);
				if ((i == 0 && !(cfg.sys_login & LOGIN_REALNAME))
				    || (i == 1 && (cfg.sys_login & LOGIN_REALNAME))) {
					cfg.sys_login ^= LOGIN_REALNAME;
				}
				break;
			case __COUNTER__:
				i = (cfg.sys_login & LOGIN_USERNUM) ? 0:1;
				uifc.helpbuf =
					"`Allow Login by User Number:`\n"
					"\n"
					"If you want users to be able login using their user number at the\n"
					"login prompt, set this option to `Yes`.\n"
					"\n"
					"For elevated security, set this option to `No`.\n"
				;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 10, 0, &i, 0
				              , "Allow Login by User Number", uifcYesNoOpts);
				if ((i == 0 && !(cfg.sys_login & LOGIN_USERNUM))
				    || (i == 1 && (cfg.sys_login & LOGIN_USERNUM))) {
					cfg.sys_login ^= LOGIN_USERNUM;
				}
				break;
			case __COUNTER__:
				i = (cfg.sys_misc & SM_PWEDIT) ? 0 : 1;
				uifc.helpbuf =
					"`Allow Users to Choose Their Password:`\n"
					"\n"
					"If you want the users of your system to have the option of changing\n"
					"their randomly-generated password to a string of their choice, set this\n"
					"option to `Yes`.\n"
					"\n"
					"For elevated security, set this option to `No`.\n"
				;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
				              , "Allow Users to Choose Their Password", uifcYesNoOpts);
				if (!i && !(cfg.sys_misc & SM_PWEDIT)) {
					cfg.sys_misc |= SM_PWEDIT;
				}
				else if (i == 1 && cfg.sys_misc & SM_PWEDIT) {
					cfg.sys_misc &= ~SM_PWEDIT;
				} else if (i == -1)
					break;

				if (cfg.sys_misc & SM_PWEDIT) {
					uifc.helpbuf =
						"`Minimum Password Length`\n"
						"\n"
						"Set the minimum required user password length, in characters.\n"
						"\n"
						"For elevated of security, set this to at least `8`.\n"
					;
					SAFEPRINTF(tmp, "%u", cfg.min_pwlen);
					SAFEPRINTF2(str, "Minimum Password Length (between %u and %u)", MIN_PASS_LEN, LEN_PASS);
					if (uifc.input(WIN_MID | WIN_SAV, 0, 0, str
					               , tmp, 2, K_NUMBER | K_EDIT) < 1)
						break;
					cfg.min_pwlen = atoi(tmp);
					if (cfg.min_pwlen < MIN_PASS_LEN)
						cfg.min_pwlen = MIN_PASS_LEN;
					if (cfg.min_pwlen > LEN_PASS)
						cfg.min_pwlen = LEN_PASS;
				}
				i = cfg.sys_pwdays ? 0 : 1;
				uifc.helpbuf =
					"`Force Periodic New Password:`\n"
					"\n"
					"\n"
					"If you want your users to be forced to change their password\n"
					"periodically, select `Yes`.\n"
					"\n"
					"For elevated security, set this option to `Yes`.\n"
				;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
				              , "Force Periodic New Password", uifcYesNoOpts);
				if (!i) {
					ultoa(cfg.sys_pwdays, str, 10);
					uifc.helpbuf =
						"`Maximum Days Between New Passwords:`\n"
						"\n"
						"Enter the maximum number of days allowed between password changes.  If a\n"
						"user has not voluntarily changed his or her password in this many days,\n"
						"he or she will be forced to change their password upon logon.\n"
						"\n"
						"Setting this value to `0` disables the forced periodic password change.\n"
						"\n"
						"For elevated security, set this to `90` or less.\n"
					;
					uifc.input(WIN_MID, 0, 0, "Maximum Days Between New Password"
					           , str, 5, K_NUMBER | K_EDIT);
					cfg.sys_pwdays = atoi(str);
				}
				else if (i == 1 && cfg.sys_pwdays) {
					cfg.sys_pwdays = 0;
				}
				break;
			case __COUNTER__:
				i = (cfg.hq_password) ? 0:1;
				uifc.helpbuf =
					"`Demand High Quality Password:`\n"
					"\n"
					"If you want users to be required to have a \"high quality\" password\n"
					"based on calculated entropy, set this option to `Yes`.\n"
					"\n"
					"For elevated security, set this option to `Yes`.\n"
				;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 10, 0, &i, 0
				              , "Require Users to use High Quality/Entropy Passwords", uifcYesNoOpts);
				if ((i == 0 && !cfg.hq_password) || (i == 1 && cfg.hq_password))
					cfg.hq_password = !cfg.hq_password;
				break;
			case __COUNTER__:
				i = cfg.sys_login & LOGIN_PWPROMPT ? 0:1;
				uifc.helpbuf =
					"`Always Prompt for Password:`\n"
					"\n"
					"If you want to have attempted logins using an unknown login ID still\n"
					"prompt for a password, set this option to `Yes`.\n"
					"\n"
					"For elevated security, set this option to `Yes`.\n"
				;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 10, 0, &i, 0
				              , "Always Prompt for Password", uifcYesNoOpts);
				if ((i == 0 && !(cfg.sys_login & LOGIN_PWPROMPT))
				    || (i == 1 && (cfg.sys_login & LOGIN_PWPROMPT))) {
					cfg.sys_login ^= LOGIN_PWPROMPT;
				}
				break;
			case __COUNTER__:
				i = cfg.sys_misc & SM_ECHO_PW ? 0:1;
				uifc.helpbuf =
					"`Display/Log Passwords Locally:`\n"
					"\n"
					"If you want attempted passwords to be displayed locally and/or logged to\n"
					"disk (e.g. when there's a failed login attempt), set this option to `Yes`.\n"
					"\n"
					"For elevated security, set this option to `No`.\n"
				;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
				              , "Display/Log Passwords Locally", uifcYesNoOpts);
				if (!i && !(cfg.sys_misc & SM_ECHO_PW)) {
					cfg.sys_misc |= SM_ECHO_PW;
				}
				else if (i == 1 && cfg.sys_misc & SM_ECHO_PW) {
					cfg.sys_misc &= ~SM_ECHO_PW;
				}
				break;
			case __COUNTER__:
				sprintf(str, "%u", cfg.sys_deldays);
				uifc.helpbuf =
					"`Days to Preserve Deleted Users:`\n"
					"\n"
					"Deleted user records can be `undeleted` until the slot is over-written\n"
					"by a new user.  If you want deleted user records to be preserved for a\n"
					"period of time after deletion, set this value to the number of days to\n"
					"keep new users from taking over a deleted user's slot.\n"
				;
				uifc.input(WIN_MID | WIN_SAV, 0, 0, "Days to Preserve Deleted Users"
				           , str, 5, K_EDIT | K_NUMBER);
				cfg.sys_deldays = atoi(str);
				break;
			case __COUNTER__:
				sprintf(str, "%u", cfg.sys_autodel);
				uifc.helpbuf =
					"`Maximum Days of User Inactivity Before Auto-Deletion:`\n"
					"\n"
					"If you want users that have not logged-on in a certain period of time to\n"
					"be automatically deleted, set this value to the maximum number of days\n"
					"of inactivity before the user is deleted. Setting this value to `0`\n"
					"disables this feature.\n"
					"\n"
					"Users with the `P` exemption will not be deleted due to inactivity.\n"
				;
				uifc.input(WIN_MID | WIN_SAV, 0, 0, "Maximum Days of User Inactivity Before Auto-Deletion"
				           , str, 5, K_EDIT | K_NUMBER);
				cfg.sys_autodel = atoi(str);
				break;
			case __COUNTER__:
				edit_sys_newuser_policy(false, false);
				break;
			case __COUNTER__:
				i = cfg.sys_misc & SM_TIME_EXP ? 0:1;
				uifc.helpbuf =
					"`User Expires When Out-of-time:`\n"
					"\n"
					"If you want users to be set to `Expired Account Values` if they run out of\n"
					"time online, then set this option to `Yes`.\n"
				;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
				              , "User Expires When Out-of-time", uifcYesNoOpts);
				if (!i && !(cfg.sys_misc & SM_TIME_EXP)) {
					cfg.sys_misc |= SM_TIME_EXP;
				}
				else if (i == 1 && cfg.sys_misc & SM_TIME_EXP) {
					cfg.sys_misc &= ~SM_TIME_EXP;
				}
				break;
			case __COUNTER__:
				i = cfg.create_self_signed_cert ? 0 : 1;
				uifc.helpbuf =
					"`Create Self-signed TLS Certificate:`\n"
					"\n"
					"If you want Synchronet to automatically create a self-signed certificate\n"
					"(for TLS connections) on a new installation with no `ctrl/tls.keys` or\n"
					"legacy certificate to import, set this option to `Yes`.\n"
				;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
				              , "Create Self-signed Certificate", uifcYesNoOpts);
				if (!i && !cfg.create_self_signed_cert) {
					cfg.create_self_signed_cert = true;
				}
				else if (i == 1 && cfg.create_self_signed_cert) {
					cfg.create_self_signed_cert = false;
				}
				break;
			case __COUNTER__: /* Security Levels */
				k = 0;
				while (1) {
					for (i = 0; i < 100; i++) {
						if (cfg.level_downloadsperday[i] < 1)
							SAFECOPY(str, "*");
						else
							snprintf(str, sizeof str, "%u", cfg.level_downloadsperday[i]);
						byte_count_to_str(cfg.level_freecdtperday[i], tmp, sizeof(tmp));
						snprintf(opt[i], MAX_OPLN, "%-2d    %5d %5d "
						         "%5d %5d %5d %5d %5s %6s %7s %2u", i
						         , cfg.level_timeperday[i], cfg.level_timepercall[i]
						         , cfg.level_callsperday[i], cfg.level_emailperday[i]
						         , cfg.level_postsperday[i], cfg.level_linespermsg[i]
						         , str
						         , tmp
						         , cfg.level_misc[i] & LEVEL_EXPTOVAL ? "Val Set" : "Level"
						         , cfg.level_misc[i] & (LEVEL_EXPTOVAL | LEVEL_EXPTOLVL) ?
						         cfg.level_expireto[i] : cfg.expired_level);
					}
					opt[i][0] = 0;
					i = 0;
					uifc.helpbuf =
						"`Security Level Values:`\n"
						"\n"
						"This menu allows you to change the security options for every possible\n"
						"security level from 0 to 99. The available options for each level are:\n"
						"\n"
						"    Time Per Day           Maximum online time per day\n"
						"    Time Per Call          Maximum online time per call (session)\n"
						"    Calls Per Day          Maximum number of calls (logins) per day\n"
						"    Email Per Day          Maximum number of email sent per day\n"
						"    Posts Per Day          Maximum number of posted messages per day\n"
						"    Lines Per Message      Maximum number of lines per message\n"
						"    Downloads Per Day      Maximum number of files downloaded per day\n"
						"    Free Credits Per Day   Number of free credits awarded per day\n"
						"    Expire To              Level or validation set to Expire to\n"
					;
					i = uifc.list(WIN_RHT | WIN_ACT | WIN_SAV, 0, 3, 0, &seclevel_dflt, &seclevel_bar
					              , "Level   T/D   T/C   C/D   E/D   P/D   L/M   D/D    F/D  "
					              "Expire To", opt);
					if (i == -1)
						break;
					while (1) {
						sprintf(str, "Security Level %d Values", i);
						j = 0;
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%-5u", "Time Per Day"
						         , cfg.level_timeperday[i]);
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%-5u", "Time Per Call"
						         , cfg.level_timepercall[i]);
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%-5u", "Calls Per Day"
						         , cfg.level_callsperday[i]);
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%-5u", "Email Per Day"
						         , cfg.level_emailperday[i]);
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%-5u", "Posts Per Day"
						         , cfg.level_postsperday[i]);
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%-5u", "Lines Per Message"
						         , cfg.level_linespermsg[i]);
						if (cfg.level_downloadsperday[i] < 1)
							SAFECOPY(tmp, "Unlimited");
						else
							snprintf(tmp, sizeof tmp, "%u", cfg.level_downloadsperday[i]);
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%s", "Downloads Per Day", tmp);
						byte_count_to_str(cfg.level_freecdtperday[i], tmp, sizeof(tmp));
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%-6s", "Free Credits Per Day"
						         , tmp);
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%s %u", "Expire To"
						         , cfg.level_misc[i] & LEVEL_EXPTOVAL ? "Validation Set"
						        : "Level"
						         , cfg.level_misc[i] & (LEVEL_EXPTOVAL | LEVEL_EXPTOLVL) ?
						         cfg.level_expireto[i] : cfg.expired_level);
						opt[j][0] = 0;
						uifc_winmode_t wmode = WIN_RHT | WIN_SAV | WIN_ACT | WIN_EXTKEYS;
						if (i > 0)
							wmode |= WIN_LEFTKEY;
						if (i + 1 < 100)
							wmode |= WIN_RIGHTKEY;
						j = uifc.list(wmode, 2, 1, 0, &k, 0
						              , str, opt);
						if (j == -1)
							break;
						switch (j) {
							case -CIO_KEY_LEFT - 2:
								if (i > 0)
									i--;
								break;
							case -CIO_KEY_RIGHT - 2:
								if (i + 1 < 100)
									i++;
								break;
							case 0:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Total Time Allowed Per Day (in minutes)"
								           , ultoa(cfg.level_timeperday[i], tmp, 10), 4
								           , K_NUMBER | K_EDIT);
								cfg.level_timeperday[i] = atoi(tmp);
								if (cfg.level_timeperday[i] > 1440)
									cfg.level_timeperday[i] = 1440;
								break;
							case 1:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Time Allowed Per Call (in minutes)"
								           , ultoa(cfg.level_timepercall[i], tmp, 10), 4
								           , K_NUMBER | K_EDIT);
								cfg.level_timepercall[i] = atoi(tmp);
								if (cfg.level_timepercall[i] > 1440)
									cfg.level_timepercall[i] = 1440;
								break;
							case 2:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Calls (Logons) Allowed Per Day"
								           , ultoa(cfg.level_callsperday[i], tmp, 10), 4
								           , K_NUMBER | K_EDIT);
								cfg.level_callsperday[i] = atoi(tmp);
								break;
							case 3:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Email (Sent) Allowed Per Day"
								           , ultoa(cfg.level_emailperday[i], tmp, 10), 4
								           , K_NUMBER | K_EDIT);
								cfg.level_emailperday[i] = atoi(tmp);
								break;
							case 4:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Posted Messages Allowed Per Day"
								           , ultoa(cfg.level_postsperday[i], tmp, 10), 4
								           , K_NUMBER | K_EDIT);
								cfg.level_postsperday[i] = atoi(tmp);
								break;
							case 5:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Lines Allowed Per Message (Post/Email)"
								           , ultoa(cfg.level_linespermsg[i], tmp, 10), 5
								           , K_NUMBER | K_EDIT);
								cfg.level_linespermsg[i] = atoi(tmp);
								break;
							case 6:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Downloaded Files Allowed Per Day (0=Unlimited)"
								           , ultoa(cfg.level_downloadsperday[i], tmp, 10), 5
								           , K_NUMBER | K_EDIT);
								cfg.level_downloadsperday[i] = strtoul(tmp, NULL, 10);
								break;
							case 7:
								byte_count_to_str(cfg.level_freecdtperday[i], tmp, sizeof(tmp));
								if (uifc.input(WIN_MID | WIN_SAV, 0, 0
								               , "Free Credits Awarded Per Day"
								               , tmp, 19
								               , K_EDIT | K_UPPER) > 0)
									cfg.level_freecdtperday[i] = parse_byte_count(tmp, 1);
								break;
							case 8:
								j = 0;
								snprintf(opt[j++], MAX_OPLN, "Default Expired Level "
								         "(Currently %u)", cfg.expired_level);
								snprintf(opt[j++], MAX_OPLN, "Specific Level");
								snprintf(opt[j++], MAX_OPLN, "Quick-Validation Set");
								opt[j][0] = 0;
								j = 0;
								sprintf(str, "Level %u Expires To", i);
								j = uifc.list(WIN_SAV, 2, 1, 0, &j, 0
								              , str, opt);
								if (j == -1)
									break;
								if (j == 0) {
									cfg.level_misc[i] &=
										~(LEVEL_EXPTOLVL | LEVEL_EXPTOVAL);
									break;
								}
								if (j == 1) {
									cfg.level_misc[i] &= ~LEVEL_EXPTOVAL;
									cfg.level_misc[i] |= LEVEL_EXPTOLVL;
									uifc.input(WIN_MID | WIN_SAV, 0, 0
									           , "Expired Level"
									           , ultoa(cfg.level_expireto[i], tmp, 10), 2
									           , K_EDIT | K_NUMBER);
									cfg.level_expireto[i] = atoi(tmp);
									break;
								}
								cfg.level_misc[i] &= ~LEVEL_EXPTOLVL;
								cfg.level_misc[i] |= LEVEL_EXPTOVAL;
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Quick-Validation Set to Expire To"
								           , ultoa(cfg.level_expireto[i], tmp, 10), 1
								           , K_EDIT | K_NUMBER);
								cfg.level_expireto[i] = atoi(tmp);
								break;
						}
					}
				}
				break;
			case __COUNTER__:   /* Expired Account Values */
				done = 0;
				while (!done) {
					i = 0;
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%u", "Level", cfg.expired_level);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Flag Set #1 to Remove"
					         , u32toaf(cfg.expired_flags1, str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Flag Set #2 to Remove"
					         , u32toaf(cfg.expired_flags2, str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Flag Set #3 to Remove"
					         , u32toaf(cfg.expired_flags3, str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Flag Set #4 to Remove"
					         , u32toaf(cfg.expired_flags4, str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Exemptions to Remove"
					         , u32toaf(cfg.expired_exempt, str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Restrictions to Add"
					         , u32toaf(cfg.expired_rest, str));
					opt[i][0] = 0;
					uifc.helpbuf =
						"`Expired Account Values:`\n"
						"\n"
						"If a user's account expires, the security levels for that account will\n"
						"be modified according to the settings of this menu.  The account's\n"
						"security level will be set to the value listed on this menu.  The `Flags`\n"
						"and `Exemptions` listed on this menu will be removed from the account\n"
						"if they are set.  The `Restrictions` listed will be added to the account.\n"
					;
					switch (uifc.list(WIN_ACT | WIN_MID | WIN_SAV, 0, 0, 60, &expired_dflt, 0
					                  , "Expired Account Values", opt)) {
						case -1:
							done = 1;
							break;
						case 0:
							ultoa(cfg.expired_level, str, 10);
							uifc.helpbuf =
								"`Expired Account Security Level:`\n"
								"\n"
								"This is the security level automatically given to expired user accounts.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Security Level"
							           , str, 2, K_EDIT | K_NUMBER);
							cfg.expired_level = atoi(str);
							break;
						case 1:
							truncsp(u32toaf(cfg.expired_flags1, str));
							uifc.helpbuf =
								"`Expired Security Flags to Remove:`\n"
								"\n"
								"These are the security flags automatically removed when a user account\n"
								"has expired.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Flags Set #1"
							           , str, 26, K_EDIT | K_UPPER | K_ALPHA);
							cfg.expired_flags1 = aftou32(str);
							break;
						case 2:
							truncsp(u32toaf(cfg.expired_flags2, str));
							uifc.helpbuf =
								"`Expired Security Flags to Remove:`\n"
								"\n"
								"These are the security flags automatically removed when a user account\n"
								"has expired.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Flags Set #2"
							           , str, 26, K_EDIT | K_UPPER | K_ALPHA);
							cfg.expired_flags2 = aftou32(str);
							break;
						case 3:
							truncsp(u32toaf(cfg.expired_flags3, str));
							uifc.helpbuf =
								"`Expired Security Flags to Remove:`\n"
								"\n"
								"These are the security flags automatically removed when a user account\n"
								"has expired.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Flags Set #3"
							           , str, 26, K_EDIT | K_UPPER | K_ALPHA);
							cfg.expired_flags3 = aftou32(str);
							break;
						case 4:
							truncsp(u32toaf(cfg.expired_flags4, str));
							uifc.helpbuf =
								"`Expired Security Flags to Remove:`\n"
								"\n"
								"These are the security flags automatically removed when a user account\n"
								"has expired.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Flags Set #4"
							           , str, 26, K_EDIT | K_UPPER | K_ALPHA);
							cfg.expired_flags4 = aftou32(str);
							break;
						case 5:
							truncsp(u32toaf(cfg.expired_exempt, str));
							uifc.helpbuf =
								"`Expired Exemption Flags to Remove:`\n"
								"\n"
								"These are the exemptions that are automatically removed from a user\n"
								"account if it expires.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Exemption Flags", str, 26
							           , K_EDIT | K_UPPER | K_ALPHA);
							cfg.expired_exempt = aftou32(str);
							break;
						case 6:
							truncsp(u32toaf(cfg.expired_rest, str));
							uifc.helpbuf =
								"`Expired Restriction Flags to Add:`\n"
								"\n"
								"These are the restrictions that are automatically added to a user\n"
								"account if it expires.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Restriction Flags", str, 26
							           , K_EDIT | K_UPPER | K_ALPHA);
							cfg.expired_rest = aftou32(str);
							break;
					}
				}
				break;
			case __COUNTER__:   /* Quick-Validation Values */
				k = 0;
				while (1) {
					for (i = 0; i < 10; i++)
						snprintf(opt[i], MAX_OPLN, "%d  SL: %-2d  F1: %s"
						         , i, cfg.val_level[i], u32toaf(cfg.val_flags1[i], str));
					opt[i][0] = 0;
					i = 0;
					uifc.helpbuf =
						"`Quick-Validation Values:`\n"
						"\n"
						"This is a list of the ten quick-validation sets.  These sets are used to\n"
						"quickly set a user's security values (Level, Flags, Exemptions,\n"
						"Restrictions, Expiration Date, and Credits) with one key stroke.  The\n"
						"user's expiration date may be extended and additional credits may also\n"
						"be added using quick-validation sets.\n"
						"\n"
						"From within the `User Edit` function, a sysop can use the `V`alidate\n"
						"User command and select from this quick-validation list to change a\n"
						"user's security values with very few key-strokes.\n"
					;
					i = uifc.list(WIN_L2R | WIN_BOT | WIN_ACT | WIN_SAV, 0, 0, 0, &quick_dflt, 0
					              , "Quick-Validation Values", opt);
					if (i == -1)
						break;
					while (1) {
						j = 0;
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%u", "Level", cfg.val_level[i]);
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%s", "Flag Set #1"
						         , u32toaf(cfg.val_flags1[i], tmp));
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%s", "Flag Set #2"
						         , u32toaf(cfg.val_flags2[i], tmp));
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%s", "Flag Set #3"
						         , u32toaf(cfg.val_flags3[i], tmp));
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%s", "Flag Set #4"
						         , u32toaf(cfg.val_flags4[i], tmp));
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%s", "Exemptions"
						         , u32toaf(cfg.val_exempt[i], tmp));
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%s", "Restrictions"
						         , u32toaf(cfg.val_rest[i], tmp));
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%u days", "Extend Expiration"
						         , cfg.val_expire[i]);
						snprintf(opt[j++], MAX_OPLN, "%-22.22s%u", "Additional Credits"
						         , cfg.val_cdt[i]);
						opt[j][0] = 0;

						uifc_winmode_t wmode = WIN_RHT | WIN_SAV | WIN_ACT | WIN_EXTKEYS;
						if (i > 0)
							wmode |= WIN_LEFTKEY;
						if (i + 1 < 10)
							wmode |= WIN_RIGHTKEY;
						SAFEPRINTF(str, "Quick-Validation Set %d", i);
						j = uifc.list(wmode, 2, 1, 0, &k, 0, str, opt);
						if (j == -1)
							break;
						switch (j) {
							case -CIO_KEY_LEFT - 2:
								if (i > 0)
									i--;
								break;
							case -CIO_KEY_RIGHT - 2:
								if (i + 1 < 10)
									i++;
								break;
							case 0:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Level"
								           , ultoa(cfg.val_level[i], tmp, 10), 2
								           , K_NUMBER | K_EDIT);
								cfg.val_level[i] = atoi(tmp);
								break;
							case 1:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Flag Set #1"
								           , truncsp(u32toaf(cfg.val_flags1[i], tmp)), 26
								           , K_UPPER | K_ALPHA | K_EDIT);
								cfg.val_flags1[i] = aftou32(tmp);
								break;
							case 2:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Flag Set #2"
								           , truncsp(u32toaf(cfg.val_flags2[i], tmp)), 26
								           , K_UPPER | K_ALPHA | K_EDIT);
								cfg.val_flags2[i] = aftou32(tmp);
								break;
							case 3:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Flag Set #3"
								           , truncsp(u32toaf(cfg.val_flags3[i], tmp)), 26
								           , K_UPPER | K_ALPHA | K_EDIT);
								cfg.val_flags3[i] = aftou32(tmp);
								break;
							case 4:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Flag Set #4"
								           , truncsp(u32toaf(cfg.val_flags4[i], tmp)), 26
								           , K_UPPER | K_ALPHA | K_EDIT);
								cfg.val_flags4[i] = aftou32(tmp);
								break;
							case 5:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Exemption Flags"
								           , truncsp(u32toaf(cfg.val_exempt[i], tmp)), 26
								           , K_UPPER | K_ALPHA | K_EDIT);
								cfg.val_exempt[i] = aftou32(tmp);
								break;
							case 6:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Restriction Flags"
								           , truncsp(u32toaf(cfg.val_rest[i], tmp)), 26
								           , K_UPPER | K_ALPHA | K_EDIT);
								cfg.val_rest[i] = aftou32(tmp);
								break;
							case 7:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Days to Extend Expiration"
								           , ultoa(cfg.val_expire[i], tmp, 10), 4
								           , K_NUMBER | K_EDIT);
								cfg.val_expire[i] = atoi(tmp);
								break;
							case 8:
								uifc.input(WIN_MID | WIN_SAV, 0, 0
								           , "Additional Credits"
								           , ultoa(cfg.val_cdt[i], tmp, 10), 10
								           , K_NUMBER | K_EDIT);
								cfg.val_cdt[i] = atol(tmp);
								break;
						}
					}
				}
				break;
		}
	}
}

int edit_sys_timefmt(int page, int total)
{
	int   mode = WIN_SAV | WIN_MID;
	int   i = (cfg.sys_misc & SM_MILITARY) ? 1:0;
	char* opts[3] = { "12 hour (AM/PM)", "24 hour", NULL };
	uifc.helpbuf =
		"`Time Display Format:`\n"
		"\n"
		"If you would like the time-of-day to be displayed and entered in 24 hour\n"
		"format always, set this option to `24 hour`.\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	i = uifc.list(mode, 0, 10, 0, &i, 0
	              , "Time Display Format", opts);
	if (i == 0)
		cfg.sys_misc &= ~SM_MILITARY;
	else if (i == 1)
		cfg.sys_misc |= SM_MILITARY;
	return i;
}

int edit_sys_datefmt(int page, int total)
{
	int mode = WIN_SAV | WIN_MID;
	int i = cfg.sys_date_fmt;
	char* opts[] = {
		"Month First", "Day First", "Year First",
		NULL
	};
	uifc.helpbuf =
		"`Short Date Format:`\n"
		"\n"
		"If you would like dates to be entered and displayed in the traditional\n"
		"U.S. date format of month first (e.g. 'MM/DD/YY'), choose `Month First`.\n"
		"If you prefer the European traditional date format of day first, choose\n"
		"`Day First`.  If you and your users would prefer year first format, choose\n"
		"`Year First`.\n"
	;
	if (page) {
		mode = wiz_help(page, total, uifc.helpbuf);
		mode |= WIN_FIXEDHEIGHT;
		uifc.list_height = 3;
	}
	i = uifc.list(mode, 0, 11, 0, &i, 0
	              , "Short Date Format", opts);
	if (i < 0)
		return i;
	cfg.sys_date_fmt = i;
	return i;
}

int edit_sys_date_sep(int page, int total)
{
	char str[2] = { cfg.sys_date_sep };
	int mode = WIN_SAV | WIN_MID;
	uifc.helpbuf =
		"`Numeric Date Separator:`\n"
		"\n"
		"Choose a preferred short numeric date field separating character.\n"
		"\n"
		"Default: `/`\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	int i = uifc.input(mode, 0, 16, "Numeric Date Field Separator"
	                   , str, 1, K_EDIT | K_SPACE);
	if (i >= 0 && *str >= ' ')
		cfg.sys_date_sep = *str;
	return i;
}

int edit_sys_vdate_sep(int page, int total)
{
	char str[3] = { cfg.sys_vdate_sep };
	int mode = WIN_SAV | WIN_MID;
	uifc.helpbuf =
		"`Verbal Date Separator:`\n"
		"\n"
		"Choose a preferred verbal numeric date field separating character.\n"
		"\n"
		"Default: `'`\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	int i = uifc.input(mode, 0, 16, "Verbal Date Field Separator"
	                   , str, 2, K_EDIT | K_SPACE);
	if (i >= 0 && *str >= ' ')
		cfg.sys_vdate_sep = *str;
	return i;
}

int edit_sys_date_verbal(int page, int total)
{
	int    mode = WIN_SAV | WIN_MID;
	int    i = cfg.sys_date_verbal;
	time_t t = time(NULL);
	snprintf(opt[0], MAX_OPLN, "Numeric (e.g. %s)", unixtodstr(&cfg, (time32_t)t, tmp));
	snprintf(opt[1], MAX_OPLN, "Verbal  (e.g. %s)", verbal_datestr(&cfg, (time32_t)t, tmp));
	opt[2][0] = '\0';
	uifc.helpbuf =
		"`Short Date Display Format:`\n"
		"\n"
		"If you would like short (8 character) dates to be displayed using verbal\n"
		"(non-numeric, less ambiguous) month name abbreviations, choose `Verbal`.";
	;
	if (page) {
		mode = wiz_help(page, total, uifc.helpbuf);
		mode |= WIN_FIXEDHEIGHT;
		uifc.list_height = 2;
	}
	i = uifc.list(mode, 0, 11, 0, &i, 0
	              , "Short Date Display Format", opt);
	if (i < 0)
		return i;
	cfg.sys_date_verbal = i;
	return i;
}

int edit_sys_alias_policy(int page, int total)
{
	int mode = WIN_SAV | WIN_MID;
	int i = (cfg.uq & UQ_ALIASES) ? 0:1;
	uifc.helpbuf =
		"`Allow Users to Use Aliases:`\n"
		"\n"
		"If you want the users of your system to be allowed to be known by a\n"
		"false name, handle, or alias, set this option to `Yes`.  If you want all\n"
		"users on your system to be known only by their real names, select `No`.\n"
		"\n"
		"Note: real names may be required to consist of more than one word.\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	i = uifc.list(mode, 0, 10, 0, &i, 0
	              , "Allow Users to Use Aliases", uifcYesNoOpts);
	if (!i && !(cfg.uq & UQ_ALIASES)) {
		cfg.uq |= UQ_ALIASES;
	}
	else if (i == 1 && cfg.uq & UQ_ALIASES) {
		cfg.uq &= ~UQ_ALIASES;
	}
	return i;
}

int edit_sys_newuser_fback_policy(int page, int total)
{
	int  mode = WIN_SAV | WIN_MID;
	char str[128];
	ultoa(cfg.valuser, str, 10);
	uifc.helpbuf =
		"`Require New User Feedback:`\n"
		"\n"
		"When a caller registers as a new user, they can be required to send a\n"
		"validation request via feedback message to the sysop.\n"
		"\n"
		"If you want new users of this system to be forced to send validation\n"
		"feedback, set this value to the number of the user to whom the feedback\n"
		"is sent, e.g. `1` for user number one.\n"
		"\n"
		"This feature can be disabled by setting this value to `0`, allowing new\n"
		"users to register and logon without sending validation feedback.\n"
	;
	if (page)
		mode = wiz_help(page, total, uifc.helpbuf);
	int i = uifc.input(mode, 0, 16, "Require New User Feedback to (0=Nobody)"
	                   , str, 5, K_NUMBER | K_EDIT);
	if (i >= 0)
		cfg.valuser = atoi(str);
	return i;
}

/* These correlate with the LOG_* definitions in syslog.h/gen_defs.h */
static char* errLevelStringList[]
    = {"Emergency", "Alert", "Critical", "Error", NULL};

void cfg_notify(void)
{
	char       str[128];
	static int dflt;

	while (1) {
		int i = 0;
		if (cfg.valuser)
			SAFEPRINTF(str, "User #%u", cfg.valuser);
		else
			SAFECOPY(str, "Nobody");
		snprintf(opt[i++], MAX_OPLN, "%-23.23s%s", "New User Feedback", str);
		if (cfg.erruser)
			SAFEPRINTF(str, "User #%u", cfg.erruser);
		else
			SAFECOPY(str, "Nobody");
		snprintf(opt[i++], MAX_OPLN, "%-23.23s%s", "Error Notifications", str);
		if (cfg.erruser)
			snprintf(opt[i++], MAX_OPLN, "%-23.23s%s", "Error Level", errLevelStringList[cfg.errlevel]);
		opt[i][0] = '\0';
		uifc.helpbuf =
			"`System Operator Notifications:`\n"
			"\n"
			"Configure settings related to notifications sent to the operators of\n"
			"the system via emails and instant messages.\n"
		;
		switch (uifc.list(WIN_BOT | WIN_RHT | WIN_ACT | WIN_SAV, 0, 0, 0, &dflt, 0
		                  , "System Operator Notifications", opt)) {
			case -1:
				return;
				break;
			case 0:
				edit_sys_newuser_fback_policy(false, false);
				break;
			case 1:
				ultoa(cfg.erruser, str, 10);
				uifc.helpbuf =
					"`Error Notifications:`\n"
					"\n"
					"When an error has occurred, a notification message can be sent to a\n"
					"configured user number (i.e. a sysop).  This feature can be disabled by\n"
					"setting this value to `0`.  The normal value of this option is `1` for\n"
					"user number one.\n"
					"\n"
					"Note: error messages are always logged as well (e.g. to `data/error.log`)."
				;
				uifc.input(WIN_MID | WIN_SAV, 0, 13, "Send Error Notifications to (0=Nobody)"
				           , str, 5, K_NUMBER | K_EDIT);
				cfg.erruser = atoi(str);
				break;
			case 2:
				uifc.helpbuf =
					"`Notification Error Level`\n"
					"\n"
					"Select the minimum severity of error messages that should be forwarded\n"
					"to the Error Notification User.  `Error` is the lowest severity level\n"
					"while `Emergency` is the highest.\n"
					"\n"
					"The default minimum level for error notifications is `Critical`.";
				int i = cfg.errlevel;
				i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0, "Notification Error Level", errLevelStringList);
				if (i >= 0 && i <= LOG_ERR)
					cfg.errlevel = i;
				break;
		}
	}
}

void newuser_qwk_opts(void)
{
	static int cur, bar;

	uifc.helpbuf =
		"`New User QWK Message Packet Settings:`\n"
		"\n"
		"This menu contains the default state of new user QWK message packet\n"
		"related settings.\n"
		"\n"
		"Note that while most of the options may be toggled between 2 states\n"
		"(`Yes` and `No`), some options offer 3 states:\n"
		"  `Include Ctrl-A Codes:` Yes, Expand (to ANSI), and No\n"
		"  `Include Email Messages`: All, Unread (only), and No\n"
	;
	while (1) {
		int i = 0;
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include QWKE Extensions"
		         , (cfg.new_qwk & QWK_EXT) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include Ctrl-A Codes"
		         , (cfg.new_qwk & QWK_RETCTLA) ? "Yes" : (cfg.new_qwk & QWK_EXPCTLA) ? "Expand" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include UTF-8 Characters"
		         , (cfg.new_qwk & QWK_UTF8) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include New Files List"
		         , (cfg.new_qwk & QWK_FILES) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include File Attachments"
		         , (cfg.new_qwk & QWK_ATTACH) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include Messages From Self"
		         , (cfg.new_qwk & QWK_BYSELF) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include Email Messages"
		         , (cfg.new_qwk & QWK_ALLMAIL) ? "All" : (cfg.new_qwk & QWK_EMAIL) ? "Unread" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Delete Downloaded Email"
		         , (cfg.new_qwk & QWK_DELMAIL) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include Index Files"
		         , (cfg.new_qwk & QWK_NOINDEX) ? "No" : "Yes");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include Control Files"
		         , (cfg.new_qwk & QWK_NOCTRL) ? "No" : "Yes");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include Time Zone Kludges"
		         , (cfg.new_qwk & QWK_TZ) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include Via/Routing Kludges"
		         , (cfg.new_qwk & QWK_VIA) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include Message-ID Kludges"
		         , (cfg.new_qwk & QWK_MSGID) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include HEADERS.DAT File"
		         , (cfg.new_qwk & QWK_HEADERS) ? "Yes" : "No");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
		         , "Include VOTING.DAT File"
		         , (cfg.new_qwk & QWK_VOTING) ? "Yes" : "No");
		opt[i][0] = '\0';
		switch (uifc.list(WIN_BOT | WIN_SAV, 0, 0, 0, &cur, &bar
		                  , "QWK Message Packet Settings", opt)) {
			case -1:
				return;
			case 0:
				cfg.new_qwk ^= QWK_EXT;
				break;
			case 1:
				switch (cfg.new_qwk & (QWK_RETCTLA | QWK_EXPCTLA)) {
					case QWK_RETCTLA:
						cfg.new_qwk ^= QWK_RETCTLA;
						cfg.new_qwk |= QWK_EXPCTLA;
						break;
					case QWK_EXPCTLA:
						cfg.new_qwk ^= QWK_EXPCTLA;
						break;
					default:
						cfg.new_qwk |= QWK_RETCTLA;
						break;
				}
				break;
			case 2:
				cfg.new_qwk ^= QWK_UTF8;
				break;
			case 3:
				cfg.new_qwk ^= QWK_FILES;
				break;
			case 4:
				cfg.new_qwk ^= QWK_ATTACH;
				break;
			case 5:
				cfg.new_qwk ^= QWK_BYSELF;
				break;
			case 6:
				switch (cfg.new_qwk & (QWK_ALLMAIL | QWK_EMAIL)) {
					case QWK_ALLMAIL:
						cfg.new_qwk ^= QWK_ALLMAIL;
						cfg.new_qwk |= QWK_EMAIL;
						break;
					case QWK_EMAIL:
						cfg.new_qwk ^= QWK_EMAIL;
						break;
					default:
						cfg.new_qwk |= QWK_ALLMAIL;
						break;
				}
				break;
			case 7:
				cfg.new_qwk ^= QWK_DELMAIL;
				break;
			case 8:
				cfg.new_qwk ^= QWK_NOINDEX;
				break;
			case 9:
				cfg.new_qwk ^= QWK_NOCTRL;
				break;
			case 10:
				cfg.new_qwk ^= QWK_TZ;
				break;
			case 11:
				cfg.new_qwk ^= QWK_VIA;
				break;
			case 12:
				cfg.new_qwk ^= QWK_MSGID;
				break;
			case 13:
				cfg.new_qwk ^= QWK_HEADERS;
				break;
			case 14:
				cfg.new_qwk ^= QWK_VOTING;
				break;
		}
	}
}

bool edit_loadable_module(const char* name, char* cmd, char* ars)
{
	char title[128];
	int  i;
	int  cur = 0, bar = 0;
	snprintf(title, sizeof title, "%s Module", name);
	while (1) {
		i = 0;
		snprintf(opt[i++], MAX_OPLN, "%-32.32s %-32.32s", "Name / Command-line", cmd);
		snprintf(opt[i++], MAX_OPLN, "%-32.32s %-32.32s", "Access Requirements", ars);
		opt[i][0] = 0;
		switch(uifc.list(WIN_BOT | WIN_SAV | WIN_ACT | WIN_CHE, 0, 0, 0, &cur, &bar, title, opt)) {
			case 0:
				uifc.input(WIN_MID | WIN_SAV, 0, 0, "Module Name/Command-line", cmd, LEN_CMD, K_EDIT);
				break;
			case 1:
				getar(title, ars, /* helpbuf: */ NULL);
				break;
			case 2:
				return true;
			default:
				return *cmd != '\0';
		}
	}
}

/* The loadable modules' command lines, or what is used when there are none */
static const char* loadable_module_summary(struct loadable_module* mod, char* str, size_t size)
{
	if (mod->cmd == NULL || mod->cmd[0] == NULL)
		return loadable_module_replaces_builtin(&cfg, mod) ? "<built-in>" : "<none>";
	return strListCombine(mod->cmd, str, size, ", ");
}

bool cfg_loadable_modules(const char* name, struct loadable_module* mod, int top, int minimum_count)
{
	char title[128];
	int i;
	int cur = 0, bar = 0;
	bool changed = false;
	static char save_cmd[LEN_CMD + 1] = "";
	static char save_ars[LEN_ARSTR + 1] = "";

	if (++top > (int)uifc.scrn_len - 10)
		top = uifc.scrn_len - 10;

	const char* key = loadable_module_key(&cfg, mod);
	if (key != NULL)
		snprintf(title, sizeof title, "%s Modules (%s)", name, key);
	else
		snprintf(title, sizeof title, "%s Modules", name);
	while (1) {
		for (i = 0; mod->cmd != NULL && mod->cmd[i] != NULL; ++i)
			snprintf(opt[i], MAX_OPLN, "%-32.32s %-32.32s", mod->cmd[i], mod->ars[i]);
		opt[i][0] = 0;
		uifc_winmode_t wmode = WIN_RHT | WIN_SAV | WIN_ACT | WIN_INS | WIN_INSACT | WIN_XTR;
		if (i > minimum_count)
			wmode |= WIN_DEL | WIN_CUT | WIN_COPY;
		if (save_cmd[0] != '\0')
			wmode |= WIN_PASTE | WIN_PASTEXTR;
		i = uifc.list(wmode, 2, top, 0, &cur, &bar, title, opt);
		if (i == -1)
			return changed;
		char cmd[LEN_CMD + 1];
		char ars[LEN_ARSTR + 1];
		int msk = i & MSK_ON;
		i &= MSK_OFF;
		if (msk == MSK_INS) {
			SAFECOPY(cmd, "modname");
			*ars = '\0';
			if (edit_loadable_module(name, cmd, ars)) {
				strListInsert(&mod->cmd, cmd, i);
				strListInsert(&mod->ars, ars, i);
				changed = true;
			}
			continue;
		}
		if (msk == MSK_DEL || msk == MSK_CUT) {
			if (msk == MSK_CUT) {
				SAFECOPY(save_cmd, mod->cmd[i]);
				SAFECOPY(save_ars, mod->ars[i]);
			}
			strListFastDelete(mod->cmd, i, 1);
			strListFastDelete(mod->ars, i, 1);
			changed = true;
			continue;
		}
		if (msk == MSK_COPY) {
			SAFECOPY(save_cmd, mod->cmd[i]);
			SAFECOPY(save_ars, mod->ars[i]);
			continue;
		}
		if (msk == MSK_PASTE) {
			strListInsert(&mod->cmd, save_cmd, i);
			strListInsert(&mod->ars, save_ars, i);
			uifc.changes = TRUE;
			continue;
		}
		if (msk != 0)
			continue;
		SAFECOPY(cmd, mod->cmd[i]);
		SAFECOPY(ars, mod->ars[i]);
		if (edit_loadable_module(name, cmd, ars)) {
			if (strcmp(cmd, mod->cmd[i]) != 0) {
				free(mod->cmd[i]);
				mod->cmd[i] = strdup(cmd);
				changed = true;
			}
			if (strcmp(ars, mod->ars[i]) != 0) {
				free(mod->ars[i]);
				mod->ars[i] = strdup(ars);
				changed = true;
			}
		}
	}
}

static char dated_log_help[] =
	"`Dated Log Files:`\n"
	"\n"
	"Synchronet writes one log file per day in the `logs` sub-directory of\n"
	"the log files `Directory` (e.g. `MMDDYY.log`, `MMDDYY.lol` and\n"
	"`http-*.log`).  Nothing else removes them, so they accumulate until they\n"
	"are archived or removed here, once a day, by age (in days since they\n"
	"were last written to).\n"
	"\n"
	"Each entry is a file name `Pattern` (with `*` and `?` wildcards) for the\n"
	"files that it applies to, relative to the `Directory` (e.g.\n"
	"`logs/http-*.log`), with:\n"
	"\n"
	"`Archive After`   Days old a file is archived, `0` = never\n"
	"`Archive Format`  Compression of an archived file (e.g. `gz`), or none\n"
	"`Remove After`    Days old a file (archived or not) is removed, `0` = never\n"
	"\n"
	"An archived file is compressed in the `Archive Format`, if one is set,\n"
	"and moved to the `Archive Directory`, if one is set; with neither,\n"
	"files are not archived.  A file keeps its age when archived.\n"
	"\n"
	"The undated log files in the `Directory` itself (e.g. `error.log`) are\n"
	"rotated by size (`Maximum Undated File Size`).  A pattern for the\n"
	"timestamped copies (see `Maximum Undated File Size`) can archive them.\n"
	"\n"
	"A daily run is limited in time, so a large backlog of old files is\n"
	"worked through over several days.\n"
;

static bool dated_log_pattern_ok(const char* pattern)
{
	const char* slash;

	if (*pattern == '\0' || *pattern == '/' || strpbrk(pattern, "\\:") != NULL || strstr(pattern, "..") != NULL)
		return false;
	slash = strchr(pattern, '/');
	if (slash == NULL)
		return true;
	return slash[1] != '\0' && strchr(slash + 1, '/') == NULL
	       && memchr(pattern, '*', slash - pattern) == NULL && memchr(pattern, '?', slash - pattern) == NULL;
}

static bool dated_log_pattern_dupe(const char* pattern, int except)
{
	for (int i = 0; i < cfg.total_dated_logs; i++) {
		if (i != except && stricmp(cfg.dated_log[i]->pattern, pattern) == 0)
			return true;
	}
	return false;
}

static char* dated_log_age(uint16_t days, char* str, size_t size)
{
	if (days)
		snprintf(str, size, "%u day%s", days, days == 1 ? "" : "s");
	else
		strlcpy(str, "Never", size);
	return str;
}

static bool dated_log_cfg(void)
{
	static int        dflt, bar;
	static dated_log_t savlog;
	char              str[128];
	char              archive[64];
	char              remove[32];
	char              title[128];
	int               i, j;
	bool              changed = false;

	while (1) {
		for (i = 0; i < cfg.total_dated_logs && i < MAX_OPTS; i++) {
			dated_log_t* log = cfg.dated_log[i];
			dated_log_age(log->archive_days, archive, sizeof archive);
			if (log->archive_days && log->format[0])
				snprintf(archive + strlen(archive), sizeof archive - strlen(archive), " (%s)", log->format);
			snprintf(opt[i], MAX_OPLN, "%-24.24s Archive: %-16s Remove: %s"
			         , log->pattern, archive, dated_log_age(log->remove_days, remove, sizeof remove));
		}
		opt[i][0] = 0;
		j = WIN_ACT | WIN_CHE | WIN_SAV | WIN_MID;
		if (cfg.total_dated_logs)
			j |= WIN_DEL | WIN_COPY | WIN_CUT;
		if (cfg.total_dated_logs < MAX_OPTS)
			j |= WIN_INS | WIN_INSACT | WIN_XTR;
		if (savlog.pattern[0])
			j |= WIN_PASTE;
		uifc.helpbuf = dated_log_help;
		SAFECOPY(title, "Dated Log Files");
		i = uifc.list(j, 0, 0, 0, &dflt, &bar, title, opt);
		if (i == -1)
			return changed;
		int msk = i & MSK_ON;
		i &= MSK_OFF;
		if (msk == MSK_INS) {
			str[0] = '\0';
			if (uifc.input(WIN_MID | WIN_SAV, 0, 0, "Dated Log File Pattern", str
			               , sizeof(savlog.pattern) - 1, K_EDIT) < 1)
				continue;
			if (!dated_log_pattern_ok(str)) {
				uifc.msg("Invalid Pattern (file names only, no path) Rejected!");
				continue;
			}
			if (dated_log_pattern_dupe(str, -1)) {
				uifc.msg("Duplicate Pattern Rejected!");
				continue;
			}
			dated_log_t** list = (dated_log_t **)realloc(cfg.dated_log, sizeof(dated_log_t *) * (cfg.total_dated_logs + 1));
			if (list == NULL) {
				errormsg(WHERE, ERR_ALLOC, nulstr, cfg.total_dated_logs + 1);
				continue;
			}
			cfg.dated_log = list;
			dated_log_t* log = (dated_log_t *)calloc(1, sizeof(dated_log_t));
			if (log == NULL) {
				errormsg(WHERE, ERR_ALLOC, nulstr, sizeof(dated_log_t));
				continue;
			}
			for (j = cfg.total_dated_logs; j > i; j--)
				cfg.dated_log[j] = cfg.dated_log[j - 1];
			cfg.dated_log[i] = log;
			SAFECOPY(log->pattern, str);
			cfg.total_dated_logs++;
			uifc.changes = TRUE;
			continue;
		}
		if (msk == MSK_DEL || msk == MSK_CUT) {
			if (msk == MSK_CUT)
				savlog = *cfg.dated_log[i];
			free(cfg.dated_log[i]);
			cfg.total_dated_logs--;
			for (j = i; j < cfg.total_dated_logs; j++)
				cfg.dated_log[j] = cfg.dated_log[j + 1];
			uifc.changes = TRUE;
			continue;
		}
		if (msk == MSK_COPY) {
			savlog = *cfg.dated_log[i];
			continue;
		}
		if (msk == MSK_PASTE) {
			if (dated_log_pattern_dupe(savlog.pattern, i)) {
				uifc.msg("Duplicate Pattern Rejected!");
				continue;
			}
			*cfg.dated_log[i] = savlog;
			uifc.changes = TRUE;
			changed = true;
			continue;
		}
		if (msk != 0)
			continue;
		dated_log_t* log = cfg.dated_log[i];
		dated_log_t  before = *log;
		static int   edit_dflt, edit_bar;
		bool         done = false;
		while (!done) {
			int k = 0;
			snprintf(opt[k++], MAX_OPLN, "%-20.20s%s", "Pattern", log->pattern);
			snprintf(opt[k++], MAX_OPLN, "%-20.20s%s", "Archive After", dated_log_age(log->archive_days, archive, sizeof archive));
			snprintf(opt[k++], MAX_OPLN, "%-20.20s%s", "Archive Format", log->format[0] ? log->format : "None");
			snprintf(opt[k++], MAX_OPLN, "%-20.20s%s", "Remove After", dated_log_age(log->remove_days, remove, sizeof remove));
			opt[k][0] = 0;
			uifc.helpbuf = dated_log_help;
			switch (uifc.list(WIN_ACT | WIN_MID | WIN_SAV, 0, 0, 0, &edit_dflt, &edit_bar, "Dated Log File", opt)) {
				case -1:
					done = true;
					break;
				case 0:
					uifc.helpbuf =
						"`Dated Log File Pattern:`\n"
						"\n"
						"The names of the files in the `logs` sub-directory of the `Directory`\n"
						"that this entry applies to, with `*` (any characters) and `?` (any one\n"
						"character) wildcards, e.g. `http-*.log` or `??????.log`.  Case is ignored.\n"
						"\n"
						"Archived (compressed) files match too, e.g. `http-2026-12-01.log.gz`.\n"
					;
					SAFECOPY(str, log->pattern);
					if (uifc.input(WIN_MID | WIN_SAV, 0, 0, "Pattern", str, sizeof(log->pattern) - 1, K_EDIT) < 1)
						break;
					if (!dated_log_pattern_ok(str))
						uifc.msg("Invalid Pattern (file names only, no path) Rejected!");
					else if (dated_log_pattern_dupe(str, i))
						uifc.msg("Duplicate Pattern Rejected!");
					else
						SAFECOPY(log->pattern, str);
					break;
				case 1:
					uifc.helpbuf =
						"`Archive After:`\n"
						"\n"
						"The number of days since a matching file was last written to, at which\n"
						"it is archived: compressed in the `Archive Format`, if one is set, and\n"
						"moved to the `Archive Directory`, if one is set.\n"
						"\n"
						"Set this to `0` to never archive these files.\n"
					;
					SAFEPRINTF(str, "%u", log->archive_days);
					if (uifc.input(WIN_MID | WIN_SAV, 0, 0, "Archive After (days, 0 = never)", str, 5, K_EDIT | K_NUMBER) >= 0)
						log->archive_days = (uint16_t)strtoul(str, NULL, 10);
					break;
				case 2: {
					static int fmt_dflt;
					char       formats[] = LOG_ARCHIVE_FORMATS;
					char*      fmt_opt[16];
					char*      p;
					int        n = 0;
					fmt_opt[n++] = (char*)"None";
					for (p = strtok(formats, ", "); p != NULL && n < 15; p = strtok(NULL, ", "))
						fmt_opt[n++] = p;
					fmt_opt[n] = (char*)"";
					fmt_dflt = 0;
					for (j = 1; j < n; j++) {
						if (stricmp(fmt_opt[j], log->format) == 0)
							fmt_dflt = j;
					}
					uifc.helpbuf =
						"`Archive Format:`\n"
						"\n"
						"The compression of an archived file, which is named after the original\n"
						"with the format's extension added (e.g. `http-2026-12-01.log.gz`):\n"
						"\n"
						"`gz`   The file compressed with gzip (view with `zcat` or `zless`)\n"
						"`zip`  A ZIP archive of the file\n"
						"`7z`   A 7-Zip archive of the file\n"
						"`tgz`  A gzip-compressed tar archive of the file\n"
						"`tbz`  A bzip2-compressed tar archive of the file\n"
						"\n"
						"Choose `None` to archive files uncompressed (by moving them to the\n"
						"`Archive Directory`).\n"
					;
					j = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &fmt_dflt, NULL, "Archive Format", fmt_opt);
					if (j == 0)
						log->format[0] = '\0';
					else if (j > 0)
						strlcpy(log->format, fmt_opt[j], sizeof log->format);
					break;
				}
				case 3:
					uifc.helpbuf =
						"`Remove After:`\n"
						"\n"
						"The number of days since a matching file was last written to, at which\n"
						"it is removed (deleted), whether archived or not, from the `logs`\n"
						"sub-directory and from the `Archive Directory`.\n"
						"\n"
						"Set this to `0` to never remove these files.\n"
					;
					SAFEPRINTF(str, "%u", log->remove_days);
					if (uifc.input(WIN_MID | WIN_SAV, 0, 0, "Remove After (days, 0 = never)", str, 5, K_EDIT | K_NUMBER) >= 0)
						log->remove_days = (uint16_t)strtoul(str, NULL, 10);
					break;
			}
		}
		if (memcmp(&before, log, sizeof before) != 0)
			changed = true;
	}
}

/* Returns true if a dated log file entry was changed in place, which the
 * caller's comparison of the cfg structure cannot detect */
static bool log_cfg(void)
{
	static int dflt, bar;
	char       str[128];
	char       size[32];
	char       dir[LEN_SYSDIR + 2]; /* + backslash() */
	int        i;
	bool       changed = false;

	while (1) {
		i = 0;
		snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Directory", cfg.logs_dir);
		if (cfg.max_log_size && cfg.timestamp_rotated_logs)
			snprintf(str, sizeof str, "%s bytes, timestamped"
			         , byte_count_to_str(cfg.max_log_size, size, sizeof size));
		else if (cfg.max_log_size && cfg.max_logs_kept)
			snprintf(str, sizeof str, "%s bytes, keep %u"
			         , byte_count_to_str(cfg.max_log_size, size, sizeof size), cfg.max_logs_kept);
		else
			SAFECOPY(str, "Unlimited");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Maximum Undated File Size", str);
		snprintf(opt[i++], MAX_OPLN, "%-27.27s%d pattern%s", "Dated Files..."
		         , cfg.total_dated_logs, cfg.total_dated_logs == 1 ? "" : "s");
		snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Archive Directory"
		         , cfg.logs_archive_dir[0] ? cfg.logs_archive_dir : "None");
		opt[i][0] = 0;
		uifc.helpbuf =
			"`Log Files:`\n"
			"\n"
			"`Directory`: where Synchronet writes its log files.  Dated log files\n"
			"(one per day) go in its `logs` sub-directory.\n"
			"\n"
			"`Maximum Undated File Size`: the size at which an undated log file (e.g.\n"
			"`error.log`) is rotated, and whether the rotated files are numbered\n"
			"(and how many to keep) or timestamped.\n"
			"\n"
			"`Dated Files...`: file name patterns of dated log files, with the days\n"
			"after which matching files are archived and removed.\n"
			"\n"
			"`Archive Directory`: where dated log files are moved to when they are\n"
			"archived.\n"
		;
		switch (uifc.list(WIN_ACT | WIN_BOT | WIN_RHT | WIN_SAV, 0, 0, 0, &dflt, &bar, "Log Files", opt)) {
			case -1:
				return changed;
			case 0:
				uifc.helpbuf =
					"`Directory:`\n"
					"\n"
					"Parent directory of the log files that Synchronet creates.  By default,\n"
					"this is the same as the `Data Directory` (e.g. `../data/`).\n"
					"\n"
					"Undated log files are written `directly` in this directory and may be\n"
					"rotated by size (see `Maximum Undated File Size`).  These include:\n"
					"\n"
					"  `error.log`, `hack.log`, `spam.log`, `guru.log`, `hungup.log`, `crash.log`,\n"
					"  and `events.log` (or `events#.log`)\n"
					"\n"
					"Dated log files, one per day, are written in the `logs` sub-directory of\n"
					"this directory (e.g. `../data/logs/`), which is created automatically:\n"
					"\n"
					"  `MMDDYY.log`  System activity log (calls, logons and events)\n"
					"  `MMDDYY.lol`  Logoff list: one line per user session\n"
					"  `http-*.log`  Web Server access logs (when enabled)\n"
					"\n"
					"For example, if this is set to `/var/log/sbbs/`, then `error.log` is written\n"
					"to `/var/log/sbbs/error.log` while today's system activity log is\n"
					"written to `/var/log/sbbs/logs/MMDDYY.log`.\n"
					"\n"
					"Dated log files can be archived and removed by age (see `Dated Files`).\n"
				;
				strcpy(dir, cfg.logs_dir);
				if (uifc.input(WIN_MID | WIN_SAV, 0, 9, "Log Files Directory"
				               , dir, sizeof(cfg.logs_dir) - 1, K_EDIT) > 0) {
					backslash(dir);
					SAFECOPY(cfg.logs_dir, dir);
				}
				break;
			case 1:
				uifc.helpbuf =
					"`Maximum Undated File Size:`\n"
					"\n"
					"This option allows you to limit the size of the following log files\n"
					"created and appended-to by Synchronet, in the `Directory`:\n"
					"\n"
					"  `hungup.log`\n"
					"  `error.log`\n"
					"  `crash.log`\n"
					"  `hack.log`\n"
					"  `spam.log`\n"
					"  `guru.log`\n"
					"  `events.log` (or `events#.log`)\n"
					"\n"
					"A log file that has reached or exceeded the size limit is rotated.\n"
					"The rotated files are either `Numbered` (renamed to `*.#.log`,\n"
					"beginning with `*.0.log`) or `Timestamped` (renamed to\n"
					"`*.YYYYMMDDTHHMMSS.log`, e.g. `error.20261204T191020.log`).\n"
					"\n"
					"For numbered files, you must also specify the number of old files to\n"
					"retain; the oldest are deleted to save disk space.  Retaining `0`\n"
					"files disables the size limit.  The largest number is 9999.\n"
					"\n"
					"Timestamped files are never renamed again and not deleted for you.\n"
					"Add a `Dated Files` pattern for them (e.g. `*.????????T??????.log`)\n"
					"to have them compressed, moved to the `Archive Directory` and\n"
					"removed by age.\n"
				;
				byte_count_to_str(cfg.max_log_size, str, sizeof(str));
				if (uifc.input(WIN_MID | WIN_SAV, 0, 0, "Maximum Undated Log File Size (in bytes, 0=Unlimited)", str, 10, K_EDIT | K_UPPER) > 0) {
					cfg.max_log_size = parse_byte_count(str, 1);
					if (cfg.max_log_size) {
						i = cfg.timestamp_rotated_logs ? 1 : 0;
						strcpy(opt[0], "Numbered");
						strcpy(opt[1], "Timestamped");
						opt[2][0] = 0;
						i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0, "Rotated Files", opt);
						if (i == 0 || i == 1)
							cfg.timestamp_rotated_logs = (i == 1);
						if (!cfg.timestamp_rotated_logs) {
							SAFEPRINTF(str, "%u", cfg.max_logs_kept);
							if (uifc.input(WIN_MID | WIN_SAV, 0, 0, "Maximum Number of old Log Files to Keep", str, 4, K_EDIT | K_NUMBER) > 0)
								cfg.max_logs_kept = atoi(str);
						}
					}
				}
				break;
			case 2:
				changed |= dated_log_cfg();
				break;
			case 3:
				uifc.helpbuf =
					"`Archive Directory:`\n"
					"\n"
					"Directory that dated log files are moved to when they are archived (see\n"
					"`Dated Files`), compressed or not.  It may be on another volume.\n"
					"A relative path is relative to the data directory (e.g. `logs/archive/`\n"
					"is the `archive` sub-directory of `data/logs/`).  An absolute path\n"
					"(e.g. `/mnt/backup/logs/` or `D:\\logs\\`) may also be used.\n"
					"\n"
					"When this is blank, dated log files are archived in place.\n"
					"\n"
					"Files in this directory that match a dated log file pattern are removed\n"
					"when they reach the pattern's removal age.\n"
				;
				strcpy(dir, cfg.logs_archive_dir);
				if (uifc.input(WIN_MID | WIN_SAV, 0, 9, "Log Files Archive Directory"
				               , dir, sizeof(cfg.logs_archive_dir) - 1, K_EDIT) >= 0) {
					if (dir[0])
						backslash(dir);
					SAFECOPY(cfg.logs_archive_dir, dir);
				}
				break;
		}
	}
}

// A new user question's setting: No, Required or Optional ('ask' is whether
// it's asked at all, which for the e-mail address is the inverse of its bit)
static const char* uq_state(int bit, bool ask)
{
	if (!ask)
		return "No";
	return (cfg.uq_optional & bit) ? "Optional" : "Required";
}

// Choose a new user question's setting: No, Required or Optional
static void uq_state_cfg(const char* name, int bit, bool inverse)
{
	char* opts[] = { "No", "Required", "Optional", NULL };
	bool  ask = inverse ? !(cfg.uq & bit) : (cfg.uq & bit);
	int   cur = !ask ? 0 : (cfg.uq_optional & bit) ? 2 : 1;

	uifc.helpbuf =
		"`New User Question:`\n"
		"\n"
		"`No`: the question is not asked.\n"
		"\n"
		"`Required`: the question is asked and must be answered.\n"
		"\n"
		"`Optional`: the question is asked, but the user may leave it blank.  An\n"
		"unanswered optional question is not asked again at logon.\n"
	;
	cur = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &cur, NULL, name, opts);
	if (cur < 0)
		return;
	if ((cur != 0) != inverse)
		cfg.uq |= bit;
	else
		cfg.uq &= ~bit;
	if (cur == 2)
		cfg.uq_optional |= bit;
	else
		cfg.uq_optional &= ~bit;
}

static const char* birthdate_precision_labels[] = { "Full Date", "Year and Month", "Year Only", NULL };

// Choose how much of a birth date new users are asked for
static void birthdate_precision_cfg(void)
{
	int cur = cfg.birthdate_precision;

	uifc.helpbuf =
		"`Birth Date Precision:`\n"
		"\n"
		"How much of a birth date users are asked for.  Asking for less is more\n"
		"private for users; their ages are still known, rounded down when the day\n"
		"or month is unknown.\n"
		"\n"
		"`Full Date`: month, day and year.\n"
		"\n"
		"`Year and Month`: month and year only.\n"
		"\n"
		"`Year Only`: the year alone.\n"
		"\n"
		"Birthday greetings and birthday events need a full date.  When the Birth\n"
		"Date question is required and this is raised, a user whose stored birth\n"
		"date is less precise is asked for it again at logon.\n"
	;
	if (uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &cur, NULL, "Birth Date Precision"
	              , (char**)birthdate_precision_labels) >= 0)
		cfg.birthdate_precision = cur;
}

void sys_cfg(void)
{
	static int sys_dflt, adv_dflt, tog_dflt, new_dflt;
	static int tog_bar;
	static int adv_bar;
	static int mod_dflt, mod_bar;
	static int uq_cur, uq_bar;
	static int newtog_cur, newtog_bar;
	char       str[81], done = 0;
	char       dir[LEN_SYSDIR + 2]; /* + backslash() */
	char       dstr[9];
	int        i, j;
	scfg_t     saved_cfg = cfg;
	bool       mods_changed = false;
	bool       logs_changed = false;
	char       sys_pass[sizeof(cfg.sys_pass)];
	SAFECOPY(sys_pass, cfg.sys_pass);
	while (1) {
		i = 0;
		snprintf(opt[i++], MAX_OPLN, "%-20s%s", "BBS Name", cfg.sys_name);
		snprintf(opt[i++], MAX_OPLN, "%-20s%s", "Location", cfg.sys_location);
		snprintf(opt[i++], MAX_OPLN, "%-20s%s%s %s", "Local Time Zone"
		         , cfg.sys_timezone == SYS_TIMEZONE_AUTO ? "Auto: " : ""
		         , smb_zonestr(sys_timezone(&cfg), NULL)
		         , SMB_TZ_HAS_DST(cfg.sys_timezone) && cfg.sys_misc & SM_AUTO_DST ? "(Auto-DST)" : "");
		snprintf(opt[i++], MAX_OPLN, "%-20s%s, display: %s", "Short Date Format"
		         , date_format(&cfg, str, sizeof str, false)
		         , datestr(&cfg, time(NULL), dstr));
		snprintf(opt[i++], MAX_OPLN, "%-20s%s", "Operator", cfg.sys_op);

		strcpy(opt[i++], "Log Files...");
		strcpy(opt[i++], "Notifications...");
		strcpy(opt[i++], "Toggle Options...");
		strcpy(opt[i++], "New User Values...");
		strcpy(opt[i++], "New User Prompts...");
		strcpy(opt[i++], "Security Options...");
		strcpy(opt[i++], "Advanced Options...");
		strcpy(opt[i++], "Loadable Modules...");
		strcpy(opt[i++], "Extra Attribute Codes...");
		opt[i][0] = 0;
		uifc.helpbuf =
			"`System Configuration:`\n"
			"\n"
			"System-wide identity, time/date defaults, and entry points to most\n"
			"other BBS-wide settings.  Changes take effect immediately on save (no\n"
			"server recycle needed for these), though running sessions may still\n"
			"display the old values until the user logs off.\n"
			"\n"
			"`BBS Name`: name displayed at logon, in welcome banners, headers, and\n"
			"most other places that identify \"your\" system.\n"
			"\n"
			"`Location`: free-form text shown in the BBS name banner and user lists\n"
			"(e.g. `Seattle, WA`).  Used for display only.\n"
			"\n"
			"`Local Time Zone`: the system's time zone, used to convert UTC timestamps\n"
			"for display, schedule timed events, and stamp outgoing messages.\n"
			"`Auto` follows the host OS's local zone (with auto-DST when applicable).\n"
			"\n"
			"`Short Date Format`: how dates are rendered to users in compact form\n"
			"(menus, headers).  The \"display\" preview shows the current date in\n"
			"the selected format.\n"
			"\n"
			"`Operator`: the sysop's display name (the person notified about pages,\n"
			"new-user signups, etc.).  Often the same as user #1's alias.\n"
			"\n"
			"`Log Files...`: where log files are written, the rotation of undated\n"
			"log files (e.g. `error.log`) by size, and the archiving and removal of\n"
			"dated log files by age.\n"
			"\n"
			"`Notifications...`: which sysop activities (new users, file uploads,\n"
			"pages, etc.) generate notifications, and how they're delivered.\n"
			"\n"
			"`Toggle Options...`: a list of yes/no BBS-wide behaviors (aliases,\n"
			"time-banking, credit conversions, military time, etc.).\n"
			"\n"
			"`New User Values...`: defaults applied to fresh user accounts (initial\n"
			"security level, credits, time, etc.).\n"
			"\n"
			"`New User Prompts...`: which fields a new user is asked to fill in\n"
			"during account creation, and whether each is required.\n"
			"\n"
			"`Security Options...`: password requirements, expiration policy, user\n"
			"expiration, and other account-security knobs.\n"
			"\n"
			"`Advanced Options...`: less-commonly-changed settings (directories,\n"
			"inactivity timeouts, sound, MQTT, etc.).\n"
			"\n"
			"`Loadable Modules...`: per-event JavaScript modules invoked at logon,\n"
			"logoff, new-user creation, and other lifecycle points.\n"
			"\n"
			"`Extra Attribute Codes...`: enable support for other BBS programs'\n"
			"color-code syntaxes (WWIV, PCBoard, Wildcat, Celerity, Renegade) in\n"
			"display files, so menus authored for those systems render correctly.\n"
		;
		uifc.changes = mods_changed || logs_changed || memcmp(&saved_cfg, &cfg, sizeof(saved_cfg)) != 0;
		switch (uifc.list(WIN_ORG | WIN_ACT | WIN_CHE, 0, 0, 0, &sys_dflt, 0
		                  , "System Configuration", opt)) {
			case -1:
				i = save_changes(WIN_MID);
				if (i == -1)
					break;
				if (!i) {
					cfg.new_install = new_install;
					if (strcmp(sys_pass, cfg.sys_pass) != 0) {
						char error[256];
						if (!change_system_password(&cfg, sys_pass, error, sizeof(error))) {
							uifc.msg(error);
							break;
						}
						SAFECOPY(sys_pass, cfg.sys_pass);
					} else if (!save_main_cfg(&cfg))
						break;
					refresh_cfg(&cfg);
				}
				return;
			case 0:
				edit_sys_name(false, false);
				break;
			case 1:
				edit_sys_location(false, false);
				break;
			case 2:
				edit_sys_timezone(false, false);
				break;
			case 3:
				if (edit_sys_datefmt(false, false) < 0)
					break;
				if (edit_sys_date_sep(false, 0) < 0)
					break;
				if (edit_sys_date_verbal(false, false) < 0)
					break;
				if (cfg.sys_date_verbal)
					edit_sys_vdate_sep(false, 0);
				break;
			case 4:
				edit_sys_operator(false, false);
				break;
			case 5:
				logs_changed |= log_cfg();
				break;
			case 6:
				cfg_notify();
				break;
			case 7:    /* Toggle Options */
				done = 0;
				while (!done) {
					i = 0;
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Allow User Aliases"
					         , cfg.uq & UQ_ALIASES ? "Yes" : "No");
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Allow Time Banking"
					         , cfg.sys_misc & SM_TIMEBANK ? "Yes" : "No");
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Allow Credit Conversions"
					         , cfg.sys_misc & SM_NOCDTCVT ? "No" : "Yes");
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Short Sysop Page"
					         , cfg.sys_misc & SM_SHRTPAGE ? "Yes" : "No");
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Include Sysop in Statistics"
					         , cfg.sys_misc & SM_SYSSTAT ? "Yes" : "No");
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Use Location in User Lists"
					         , cfg.sys_misc & SM_LISTLOC ? "Yes" : "No");
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Military (24 hour) Time Format"
					         , cfg.sys_misc & SM_MILITARY ? "Yes" : "No");
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Display Sys Info During Logon"
					         , cfg.sys_misc & SM_NOSYSINFO ? "No" : "Yes");
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Display Node List During Logon"
					         , cfg.sys_misc & SM_NONODELIST ? "No" : "Yes");
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Mouse Hot-spots in Menus/Prompts"
					         , cfg.sys_misc & SM_MOUSE_HOT ? "Yes" : "No");
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Terminal Animations"
					         , cfg.animation ? "Yes" : "No");
					snprintf(opt[i++], MAX_OPLN, "%-35s%s", "Terminal Lightbar Sounds"
					         , cfg.lightbar_sounds ? "Yes" : "No");
					opt[i][0] = 0;
					uifc.helpbuf =
						"`System Toggle Options:`\n"
						"\n"
						"This is a menu of system related options that can be toggled between\n"
						"two or more states, such as `Yes` and `No`.\n"
					;
					switch (uifc.list(WIN_ACT | WIN_BOT | WIN_RHT, 0, 0, 43, &tog_dflt, &tog_bar
					                  , "Toggle Options", opt)) {
						case -1:
							done = 1;
							break;
						case 0:
							edit_sys_alias_policy(false, false);
							break;
						case 1:
							i = cfg.sys_misc & SM_TIMEBANK ? 0:1;
							uifc.helpbuf =
								"`Allow Time Banking:`\n"
								"\n"
								"If you want the users of your system to be allowed to deposit\n"
								"any extra time they may have left during a call into their minute bank,\n"
								"set this option to `Yes`.  If this option is set to `No`, then the only\n"
								"way a user may get minutes in their minute bank is to purchase them\n"
								"with credits.\n"
							;
							i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
							              , "Allow Users to Deposit Time in Minute Bank", uifcYesNoOpts);
							if (!i && !(cfg.sys_misc & SM_TIMEBANK)) {
								cfg.sys_misc |= SM_TIMEBANK;
							}
							else if (i == 1 && cfg.sys_misc & SM_TIMEBANK) {
								cfg.sys_misc &= ~SM_TIMEBANK;
							}
							break;
						case 2:
							i = cfg.sys_misc & SM_NOCDTCVT ? 1:0;
							uifc.helpbuf =
								"`Allow Credits to be Converted into Minutes:`\n"
								"\n"
								"If you want the users of your system to be allowed to convert any\n"
								"credits they may have into minutes for their minute bank, set this\n"
								"option to `Yes`.\n"
							;
							i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
							              , "Allow Users to Convert Credits into Minutes"
							              , uifcYesNoOpts);
							if (!i && cfg.sys_misc & SM_NOCDTCVT) {
								cfg.sys_misc &= ~SM_NOCDTCVT;
							}
							else if (i == 1 && !(cfg.sys_misc & SM_NOCDTCVT)) {
								cfg.sys_misc |= SM_NOCDTCVT;
							}
							break;
						case 3:
							i = cfg.sys_misc & SM_SHRTPAGE ? 0:1;
							uifc.helpbuf =
								"`Short Sysop Page:`\n"
								"\n"
								"If you would like the sysop page to be a short series of beeps rather\n"
								"than continuous random tones, set this option to `Yes`.\n"
							;
							i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0, "Short Sysop Page"
							              , uifcYesNoOpts);
							if (i == 1 && cfg.sys_misc & SM_SHRTPAGE) {
								cfg.sys_misc &= ~SM_SHRTPAGE;
							}
							else if (!i && !(cfg.sys_misc & SM_SHRTPAGE)) {
								cfg.sys_misc |= SM_SHRTPAGE;
							}
							break;
						case 4:
							i = cfg.sys_misc & SM_SYSSTAT ? 0:1;
							uifc.helpbuf =
								"`Include Sysop Activity in System Statistics:`\n"
								"\n"
								"If you want sysops to be included in the statistical data of the BBS,\n"
								"set this option to `Yes`.  The suggested setting for this option is\n"
								"`No` so that statistical data will only reflect user usage and not\n"
								"include sysop maintenance activity.\n"
							;
							i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
							              , "Include Sysop Activity in System Statistics"
							              , uifcYesNoOpts);
							if (!i && !(cfg.sys_misc & SM_SYSSTAT)) {
								cfg.sys_misc |= SM_SYSSTAT;
							}
							else if (i == 1 && cfg.sys_misc & SM_SYSSTAT) {
								cfg.sys_misc &= ~SM_SYSSTAT;
							}
							break;
						case 5:
							i = cfg.sys_misc & SM_LISTLOC ? 0:1;
							uifc.helpbuf =
								"`User Location in User Lists:`\n"
								"\n"
								"If you want user locations (city, state) displayed in the user lists,\n"
								"set this option to `Yes`.  If this option is set to `No`, the user notes\n"
								"(if they exist) are displayed in the user lists.\n"
							;
							i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
							              , "User Location (Instead of Note) in User Lists"
							              , uifcYesNoOpts);
							if (!i && !(cfg.sys_misc & SM_LISTLOC)) {
								cfg.sys_misc |= SM_LISTLOC;
							}
							else if (i == 1 && cfg.sys_misc & SM_LISTLOC) {
								cfg.sys_misc &= ~SM_LISTLOC;
							}
							break;
						case 6:
							edit_sys_timefmt(false, false);
							break;
						case 7:
							i = cfg.sys_misc & SM_NOSYSINFO ? 1:0;
							uifc.helpbuf =
								"`Display System Information During Logon:`\n"
								"\n"
								"If you want system information displayed during logon, set this option\n"
								"to `Yes`.\n"
							;
							i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
							              , "Display System Information During Logon", uifcYesNoOpts);
							if (!i && cfg.sys_misc & SM_NOSYSINFO) {
								cfg.sys_misc &= ~SM_NOSYSINFO;
							}
							else if (i == 1 && !(cfg.sys_misc & SM_NOSYSINFO)) {
								cfg.sys_misc |= SM_NOSYSINFO;
							}
							break;
						case 8:
							i = cfg.sys_misc & SM_NONODELIST ? 1:0;
							uifc.helpbuf =
								"`Display Active Node List During Logon:`\n"
								"\n"
								"If you want the active nodes displayed during logon, set this option\n"
								"to `Yes`.\n"
							;
							i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
							              , "Display Active Node List During Logon", uifcYesNoOpts);
							if (!i && cfg.sys_misc & SM_NONODELIST) {
								cfg.sys_misc &= ~SM_NONODELIST;
							}
							else if (i == 1 && !(cfg.sys_misc & SM_NONODELIST)) {
								cfg.sys_misc |= SM_NONODELIST;
							}
							break;
						case 9:
							i = cfg.sys_misc & SM_MOUSE_HOT ? 0:1;
							uifc.helpbuf =
								"`Mouse Hot-spots in Menus and Prompts:`\n"
								"\n"
								"If you want to disable all mouse `Hot-spots` in the BBS menus and prompts,\n"
								"set this option to `No`.\n"
							;
							i = uifc.list(WIN_MID | WIN_SAV, 0, 0, 0, &i, 0
							              , "Mouse Hot-spots in Menus and Prompts", uifcYesNoOpts);
							if (i == 1 && cfg.sys_misc & SM_MOUSE_HOT) {
								cfg.sys_misc &= ~SM_MOUSE_HOT;
							}
							else if (i == 0 && !(cfg.sys_misc & SM_MOUSE_HOT)) {
								cfg.sys_misc |= SM_MOUSE_HOT;
							}
							break;
						case 10:
							i = cfg.animation ? 0:1;
							uifc.helpbuf =
								"`Terminal Animations:`\n"
								"\n"
								"Set this option to `No` to turn off animations on users' terminals:\n"
								"spinning cursors, and text that scrolls, fades, pulses or glints.\n"
								"When set to `Yes`, each user chooses with their own Animation setting.\n"
							;
							i = uifc.list(WIN_MID | WIN_SAV, 0, 10, 0, &i, 0
							              , "Terminal Animations", uifcYesNoOpts);
							if (i >= 0)
								cfg.animation = !cfg.animation;
							break;
						case 11:
							i = cfg.lightbar_sounds ? 0:1;
							uifc.helpbuf =
								"`Terminal Lightbar Sounds:`\n"
								"\n"
								"Set this option to `Yes` to play sounds on users' terminals that can\n"
								"play audio files (e.g. SyncTERM) when a lightbar's highlight moves and\n"
								"when an item is chosen, unless the user has turned sound off.\n"
								"\n"
								"The sounds are the `LightbarMoveSound`, `LightbarHoverSound`,\n"
								"`LightbarChooseSound` and `LightbarHotKeySound` text strings, which play\n"
								"files in `text/sound` and can be changed in `ctrl/text.ini`.\n"
								"\n"
								"The `InputAcceptedSound` text string, empty by default, is played the same\n"
								"way when the user ends a line of input with `Enter` (not in the message\n"
								"editor).\n"
							;
							i = uifc.list(WIN_MID | WIN_SAV, 0, 10, 0, &i, 0
							              , "Terminal Lightbar Sounds", uifcYesNoOpts);
							if (i == 0)
								cfg.lightbar_sounds = true;
							else if (i == 1)
								cfg.lightbar_sounds = false;
							break;

					}
				}
				break;
			case 8:    /* New User Values */
				done = 0;
				while (!done) {
					i = 0;
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%u", "Level", cfg.new_level);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Flag Set #1"
					         , u32toaf(cfg.new_flags1, str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Flag Set #2"
					         , u32toaf(cfg.new_flags2, str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Flag Set #3"
					         , u32toaf(cfg.new_flags3, str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Flag Set #4"
					         , u32toaf(cfg.new_flags4, str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Exemptions"
					         , u32toaf(cfg.new_exempt, str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Restrictions"
					         , u32toaf(cfg.new_rest, str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Expiration Days"
					         , ultoa(cfg.new_expire, str, 10));

					u32toac(cfg.new_cdt, str, ',');
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Credits", str);
					u32toac(cfg.new_min, str, ',');
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Minutes", str);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Editor"
					         , cfg.new_xedit);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Command Shell"
					         , cfg.new_shell >= cfg.total_shells ? "<invalid>" : cfg.shell[cfg.new_shell]->code);
					if (cfg.new_prot != ' ')
						sprintf(str, "%c", cfg.new_prot);
					else
						strcpy(str, "None");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Download Protocol", str);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%hu", "Days of New Messages", cfg.new_msgscan_init);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Gender Options", cfg.new_genders);
					strcpy(opt[i++], "Default Toggles...");
					strcpy(opt[i++], "QWK Packet Settings...");
					opt[i][0] = 0;
					uifc.helpbuf =
						"`New User Values:`\n"
						"\n"
						"Defaults applied to every fresh user account at registration.  Each\n"
						"value can be edited later via UEDIT for individual users; this menu\n"
						"sets the starting state for everyone.  Also applied automatically to\n"
						"`Guest` (G-restricted) account logons.\n"
						"\n"
						"`Level`: starting security level (0-99).  Recommended `50` or less;\n"
						"levels 90-99 are reserved for sysops and co-sysops.\n"
						"\n"
						"`Flag Set #1` to `#4`: starting security flags from each of the four\n"
						"flag sets, granting access to flag-gated sub-boards, dirs, externals,\n"
						"etc.  Blank = no flags granted.\n"
						"\n"
						"`Exemptions`: starting exemptions (single letters like `T`, `M`, `D`,\n"
						"...) that override per-level limits (time, mail, downloads, ...).\n"
						"Blank = no exemptions.\n"
						"\n"
						"`Restrictions`: starting restrictions (single letters) that block\n"
						"specific abilities (`C` = no chat, `M` = no mail, etc.).\n"
						"Blank = no restrictions.\n"
						"\n"
						"`Expiration Days`: number of days until a new account expires.  `0`\n"
						"disables expiration (account is permanent unless deleted).\n"
						"\n"
						"`Credits`: starting credit balance.  Default `10,485,760` (10 MiB /\n"
						"$5 at default rate) gives a new user a comfortable starting download\n"
						"budget.\n"
						"\n"
						"`Minutes`: starting minutes in the user's minute bank.  Per-session\n"
						"time comes from the security level's `Time Per Call`, not from this.\n"
						"\n"
						"`Editor`: default external full-screen message editor (must be one of\n"
						"the editors configured under `External Programs > External Editors`).\n"
						"Blank = use the built-in line editor.\n"
						"\n"
						"`Command Shell`: default command shell for new users -- Baja or\n"
						"JavaScript; must be one configured under `Command Shells`.\n"
						"\n"
						"`Download Protocol`: single-letter key of the default transfer\n"
						"protocol (e.g. `Z` for ZMODEM).  Blank = no default; user chooses\n"
						"each transfer.\n"
						"\n"
						"`Days of New Messages`: how many days of message history to include\n"
						"in a new user's first new-message scan.  `0` = no backfill.\n"
						"\n"
						"`Gender Options`: single-character codes the new-user gender prompt\n"
						"accepts (e.g. `MFX`).  Add or remove letters to change the choices.\n"
						"\n"
						"`Default Toggles...`: per-feature on/off defaults applied to new\n"
						"users (screen pause, mouse, message scan options, etc.).\n"
						"\n"
						"`QWK Packet Settings...`: defaults for the QWK offline-reader packet\n"
						"format (Ctrl-A handling, attachments, kludges, etc.).\n"
					;
					switch (uifc.list(WIN_ACT | WIN_BOT | WIN_RHT | WIN_SAV, 0, 0, 0, &new_dflt, 0
					                  , "New User Values", opt)) {
						case -1:
							done = 1;
							break;
						case 0:
							ultoa(cfg.new_level, str, 10);
							uifc.helpbuf =
								"`New User Security Level:`\n"
								"\n"
								"This is the security level automatically given to new users.\n"
								"\n"
								"Recommended setting: `50` or less.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Security Level"
							           , str, 2, K_EDIT | K_NUMBER);
							cfg.new_level = atoi(str);
							break;
						case 1:
							truncsp(u32toaf(cfg.new_flags1, str));
							uifc.helpbuf =
								"`New User Security Flags:`\n"
								"\n"
								"These are the security flags automatically given to new users.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Flag Set #1"
							           , str, 26, K_EDIT | K_UPPER | K_ALPHA);
							cfg.new_flags1 = aftou32(str);
							break;
						case 2:
							truncsp(u32toaf(cfg.new_flags2, str));
							uifc.helpbuf =
								"`New User Security Flags:`\n"
								"\n"
								"These are the security flags automatically given to new users.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Flag Set #2"
							           , str, 26, K_EDIT | K_UPPER | K_ALPHA);
							cfg.new_flags2 = aftou32(str);
							break;
						case 3:
							truncsp(u32toaf(cfg.new_flags3, str));
							uifc.helpbuf =
								"`New User Security Flags:`\n"
								"\n"
								"These are the security flags automatically given to new users.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Flag Set #3"
							           , str, 26, K_EDIT | K_UPPER | K_ALPHA);
							cfg.new_flags3 = aftou32(str);
							break;
						case 4:
							truncsp(u32toaf(cfg.new_flags4, str));
							uifc.helpbuf =
								"`New User Security Flags:`\n"
								"\n"
								"These are the security flags automatically given to new users.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Flag Set #4"
							           , str, 26, K_EDIT | K_UPPER | K_ALPHA);
							cfg.new_flags4 = aftou32(str);
							break;
						case 5:
							truncsp(u32toaf(cfg.new_exempt, str));
							uifc.helpbuf =
								"`New User Exemption Flags:`\n"
								"\n"
								"These are the exemptions that are automatically given to new users.\n"
								"\n"
								"See `http://wiki.synchro.net/access:exemptions` for details.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Exemption Flags", str, 26
							           , K_EDIT | K_UPPER | K_ALPHA);
							cfg.new_exempt = aftou32(str);
							break;
						case 6:
							truncsp(u32toaf(cfg.new_rest, str));
							uifc.helpbuf =
								"`New User Restriction Flags:`\n"
								"\n"
								"These are the restrictions that are automatically given to new users.\n"
								"\n"
								"See `http://wiki.synchro.net/access:restrictions` for details.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Restriction Flags", str, 26
							           , K_EDIT | K_UPPER | K_ALPHA);
							cfg.new_rest = aftou32(str);
							break;
						case 7:
							ultoa(cfg.new_expire, str, 10);
							uifc.helpbuf =
								"`New User Expiration Days:`\n"
								"\n"
								"If you wish new users to have an automatic expiration date, set this\n"
								"value to the number of days before the user will expire. To disable\n"
								"New User expiration, set this value to `0`.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Expiration Days", str, 4
							           , K_EDIT | K_NUMBER);
							cfg.new_expire = atoi(str);
							break;
						case 8:
							ultoa(cfg.new_cdt, str, 10);
							uifc.helpbuf =
								"`New User Credits:`\n"
								"\n"
								"This is the amount of credits that are automatically given to new users.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Credits", str, 10
							           , K_EDIT | K_NUMBER);
							cfg.new_cdt = atol(str);
							break;
						case 9:
							ultoa(cfg.new_min, str, 10);
							uifc.helpbuf =
								"`New User Minutes:`\n"
								"\n"
								"This is the number of extra minutes automatically given to new users.\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Minutes (Time Credit)"
							           , str, 10, K_EDIT | K_NUMBER);
							cfg.new_min = atol(str);
							break;
						case 10:
							if (!cfg.total_xedits) {
								uifc.msg("No External Editors Configured");
								break;
							}
							strcpy(opt[0], "Internal");
							for (i = 1; i <= cfg.total_xedits; i++)
								strcpy(opt[i], cfg.xedit[i - 1]->code);
							opt[i][0] = 0;
							i = 0;
							uifc.helpbuf =
								"`New User Editor:`\n"
								"\n"
								"You can use this option to select the default editor for new users\n"
								"and 'Guest' (G-restricted) account logons.\n"
							;
							i = uifc.list(WIN_SAV | WIN_RHT, 2, 1, 13, &i, 0, "Editors", opt);
							if (i == -1)
								break;
							if (i && i <= cfg.total_xedits)
								SAFECOPY(cfg.new_xedit, cfg.xedit[i - 1]->code);
							else
								cfg.new_xedit[0] = 0;
							break;
						case 11:
							for (i = 0; i < cfg.total_shells && i < MAX_OPTS; i++)
								snprintf(opt[i], MAX_OPLN, "%-*s %s", LEN_CODE, cfg.shell[i]->code, cfg.shell[i]->name);
							opt[i][0] = 0;
							i = cfg.new_shell;
							uifc.helpbuf =
								"`New User Command Shell:`\n"
								"\n"
								"You can use this option to select the default command shell for new\n"
								"users or 'Guest' (G-restricted) account logons.\n"
							;
							i = uifc.list(WIN_SAV | WIN_RHT, 2, 1, 13, &i, 0
							              , "Command Shells", opt);
							if (i == -1)
								break;
							cfg.new_shell = i;
							break;
						case 12:
							uifc.helpbuf =
								"`New User Default Download Protocol:`\n"
								"\n"
								"This option allows you to set the default download protocol of new users\n"
								"or 'Guest' (G-restricted) account logons.\n"
								"\n"
								"Set this to the desired protocol command key or `BLANK` for no default.\n"
							;
							sprintf(str, "%c", cfg.new_prot);
							uifc.input(WIN_SAV | WIN_MID, 0, 0
							           , "Default Download Protocol (SPACE=Disabled)"
							           , str, 1, K_EDIT | K_UPPER);
							cfg.new_prot = str[0];
							if (cfg.new_prot < ' ')
								cfg.new_prot = ' ';
							break;
						case 13:
							uifc.helpbuf =
								"`New User Days of New Messages:`\n"
								"\n"
								"This option allows you to set the number of days worth of messages\n"
								"which will be included in the new user's first `new message scan`.\n"
								"\n"
								"The value `0` means there will be `no` new messages for the new user.\n"
							;
							sprintf(str, "%hu", cfg.new_msgscan_init);
							uifc.input(WIN_SAV | WIN_MID, 0, 0
							           , "Days of New Messages for New User's first new message scan"
							           , str, 4, K_EDIT | K_NUMBER);
							cfg.new_msgscan_init = atoi(str);
							break;
						case 14:
							uifc.helpbuf =
								"`New User Gender Options:`\n"
								"\n"
								"This is a list of single-character gender options for new users to\n"
								"choose from.\n"
								"\n"
								"Default: `MFX`\n"
							;
							uifc.input(WIN_SAV | WIN_MID, 0, 0, "Gender Options"
							           , cfg.new_genders, sizeof(cfg.new_genders) - 1, K_EDIT | K_UPPER);
							break;
						case 15:
							uifc.helpbuf =
								"`New User Default Toggle Options:`\n"
								"\n"
								"This menu contains the default state of new user toggle options.  All\n"
								"new users on your system will have their defaults set according to the\n"
								"settings on this menu.  The user can then change them to their liking.\n"
								"\n"
								"`Animation` is the user's Animation setting: text that scrolls, fades,\n"
								"pulses or glints, and a spinning cursor at pause prompts.  `Spinning\n"
								"Cursor` adds a spinning cursor at every key prompt, when Animation is\n"
								"on.\n"
								"\n"
								"See the Synchronet User Manual (`http://synchro.net/docs/user.html`)\n"
								"for more information on the individual options available.\n"
							;
							j = 0;
							while (1) {
								i = 0;
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Expert Menu Mode"
								         , cfg.new_misc & EXPERT ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Screen Pause"
								         , cfg.new_misc & UPAUSE ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Animation"
								         , cfg.new_misc & NOPAUSESPIN ? "No":"Yes");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Spinning Cursor"
								         , cfg.new_misc & SPIN ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Clear Screen Between Messages"
								         , cfg.new_misc & CLRSCRN ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Ask For New Scan"
								         , cfg.new_misc & ASK_NSCAN ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Ask For Your Msg Scan"
								         , cfg.new_misc & ASK_SSCAN ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Automatic New File Scan"
								         , cfg.new_misc & ANFSCAN ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Remember Current Sub-board"
								         , cfg.new_misc & CURSUB ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Batch Download File Flagging"
								         , cfg.new_misc & BATCHFLAG ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Extended File Descriptions"
								         , cfg.new_misc & EXTDESC ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Mouse-enabled Terminal"
								         , cfg.new_misc & MOUSE ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Auto Hang-up After Xfer"
								         , cfg.new_misc & AUTOHANG ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Multinode Chat Echo"
								         , cfg.new_chat & CHAT_ECHO ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Multinode Chat Actions"
								         , cfg.new_chat & CHAT_ACTION ? "Yes":"No");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Pageable for Chat"
								         , cfg.new_chat & CHAT_NOPAGE ? "No":"Yes");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Node Activity Messages"
								         , cfg.new_chat & CHAT_NOACT ? "No":"Yes");
								snprintf(opt[i++], MAX_OPLN, "%-32.32s %-3.3s"
								         , "Split-Screen Private Chat"
								         , cfg.new_chat & CHAT_SPLITP ? "Yes":"No");
								opt[i][0] = 0;
								j = uifc.list(WIN_BOT | WIN_SAV, 0, 0, 0, &newtog_cur, &newtog_bar
								              , "Default Toggle Options", opt);
								if (j == -1)
									break;
								switch (j) {
									case 0:
										cfg.new_misc ^= EXPERT;
										break;
									case 1:
										cfg.new_misc ^= UPAUSE;
										break;
									case 2:
										cfg.new_misc ^= NOPAUSESPIN;
										break;
									case 3:
										cfg.new_misc ^= SPIN;
										break;
									case 4:
										cfg.new_misc ^= CLRSCRN;
										break;
									case 5:
										cfg.new_misc ^= ASK_NSCAN;
										break;
									case 6:
										cfg.new_misc ^= ASK_SSCAN;
										break;
									case 7:
										cfg.new_misc ^= ANFSCAN;
										break;
									case 8:
										cfg.new_misc ^= CURSUB;
										break;
									case 9:
										cfg.new_misc ^= BATCHFLAG;
										break;
									case 10:
										cfg.new_misc ^= EXTDESC;
										break;
									case 11:
										cfg.new_misc ^= MOUSE;
										break;
									case 12:
										cfg.new_misc ^= AUTOHANG;
										break;
									case 13:
										cfg.new_chat ^= CHAT_ECHO;
										break;
									case 14:
										cfg.new_chat ^= CHAT_ACTION;
										break;
									case 15:
										cfg.new_chat ^= CHAT_NOPAGE;
										break;
									case 16:
										cfg.new_chat ^= CHAT_NOACT;
										break;
									case 17:
										cfg.new_chat ^= CHAT_SPLITP;
										break;
								}
							}
							break;
						case 16:
							newuser_qwk_opts();
							break;
					}
				}
				break;
			case 9:
				uifc.helpbuf =
					"`New User Questions/Prompts:`\n"
					"\n"
					"This menu allows you to decide which questions will be asked of a new\n"
					"user.\n"
					"\n"
					"The personal information questions (`Real Name`, `Email/NetMail Address`,\n"
					"`Gender`, `Birth Date`, `Address and Zip Code`, `Location` and `Phone Number`)\n"
					"may each be set to `No` (not asked), `Required` (asked, and an answer is\n"
					"required) or `Optional` (asked, but may be left blank).  A required\n"
					"question left blank by an existing user is asked again at logon.\n"
					"\n"
					"`Birth Date Precision`: whether the Birth Date question asks for a full\n"
					"date, the year and month, or the year only.\n"
					"\n"
					"The `Real Name` question is only asked when user aliases are allowed;\n"
					"otherwise the user's name on the system is their real name, and it is\n"
					"always required.\n"
				;
				j = 0;
				while (1) {
					i = 0;
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Real Name"
					         , uq_state(UQ_REALNAME, cfg.uq & UQ_REALNAME));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Force Multi-word Real Name"
					         , cfg.uq & UQ_NOSPACEREQ ? "No":"Yes");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Force Unique Real Name"
					         , cfg.uq & UQ_DUPREAL ? "Yes":"No");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Force Upper/Lower Case"
					         , cfg.uq & UQ_NOUPRLWR ? "No":"Yes");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Company Name"
					         , cfg.uq & UQ_COMPANY ? "Yes":"No");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Chat Handle / Call Sign"
					         , cfg.uq & UQ_HANDLE ? "Yes":"No");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Force Unique Handle / Call Sign"
					         , cfg.uq & UQ_DUPHAND ? "Yes":"No");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Email/NetMail Address"
					         , uq_state(UQ_NONETMAIL, !(cfg.uq & UQ_NONETMAIL)));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Force Unique Email/NetMail Address"
					         , cfg.uq & UQ_DUPNETMAIL ? "Yes":"No");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Gender"
					         , uq_state(UQ_SEX, cfg.uq & UQ_SEX));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Birth Date"
					         , uq_state(UQ_BIRTH, cfg.uq & UQ_BIRTH));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %s"
					         , "Birth Date Precision"
					         , !(cfg.uq & UQ_BIRTH) ? "N/A"
					         : cfg.birthdate_precision <= BIRTHDATE_YEAR_ONLY
					         ? birthdate_precision_labels[cfg.birthdate_precision] : "?");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Address and Zip Code"
					         , uq_state(UQ_ADDRESS, cfg.uq & UQ_ADDRESS));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Location"
					         , uq_state(UQ_LOCATION, cfg.uq & UQ_LOCATION));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Require Comma in Location"
					         , cfg.uq & UQ_NOCOMMAS ? "No":"Yes");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Phone Number"
					         , uq_state(UQ_PHONE, cfg.uq & UQ_PHONE));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Allow EX-ASCII in Answers"
					         , cfg.uq & UQ_NOEXASC ? "No":"Yes");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "External Editor"
					         , cfg.uq & UQ_XEDIT ? "Yes":"No");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Command Shell"
					         , cfg.uq & UQ_CMDSHELL ? "Yes":"No");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Default Settings"
					         , cfg.uq & UQ_NODEF ? "No":"Yes");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s %-8.8s"
					         , "Color Terminal"
					         , cfg.uq & UQ_COLORTERM ? "Yes":"No");
					opt[i][0] = 0;
					j = uifc.list(WIN_BOT | WIN_RHT | WIN_ACT | WIN_SAV, 0, 0, 0, &uq_cur, &uq_bar
					              , "New User Questions/Prompts", opt);
					if (j == -1)
						break;
					switch (j) {
						case 0:
							uq_state_cfg("Real Name", UQ_REALNAME, false);
							break;
						case 1:
							cfg.uq ^= UQ_NOSPACEREQ;
							break;
						case 2:
							cfg.uq ^= UQ_DUPREAL;
							break;
						case 3:
							cfg.uq ^= UQ_NOUPRLWR;
							break;
						case 4:
							cfg.uq ^= UQ_COMPANY;
							break;
						case 5:
							cfg.uq ^= UQ_HANDLE;
							break;
						case 6:
							cfg.uq ^= UQ_DUPHAND;
							break;
						case 7:
							uq_state_cfg("Email/NetMail Address", UQ_NONETMAIL, true);
							break;
						case 8:
							cfg.uq ^= UQ_DUPNETMAIL;
							break;
						case 9:
							uq_state_cfg("Gender", UQ_SEX, false);
							break;
						case 10:
							uq_state_cfg("Birth Date", UQ_BIRTH, false);
							break;
						case 11:
							if (!(cfg.uq & UQ_BIRTH))
								break;
							birthdate_precision_cfg();
							break;
						case 12:
							uq_state_cfg("Address and Zip Code", UQ_ADDRESS, false);
							break;
						case 13:
							uq_state_cfg("Location", UQ_LOCATION, false);
							break;
						case 14:
							cfg.uq ^= UQ_NOCOMMAS;
							break;
						case 15:
							uq_state_cfg("Phone Number", UQ_PHONE, false);
							break;
						case 16:
							cfg.uq ^= UQ_NOEXASC;
							break;
						case 17:
							cfg.uq ^= UQ_XEDIT;
							break;
						case 18:
							cfg.uq ^= UQ_CMDSHELL;
							break;
						case 19:
							cfg.uq ^= UQ_NODEF;
							break;
						case 20:
							cfg.uq ^= UQ_COLORTERM;
							break;
					}
				}
				break;
			case 10:
				security_cfg();
				break;
			case 11:    /* Advanced Options */
				done = 0;
				while (!done) {
					i = 0;
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "New User Magic Word", cfg.new_magic);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Data Directory"
					         , cfg.data_dir);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Exec Directory"
					         , cfg.exec_dir);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Mods Directory"
					         , cfg.mods_dir);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Text Directory"
					         , cfg.text_dir);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Input SIF Questionnaire"
					         , cfg.new_sif);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Output SIF Questionnaire"
					         , cfg.new_sof);
					u32toac(cfg.cdt_per_dollar, str, ',');
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Credits Per Dollar", str);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%u", "Minutes Per 100K Credits"
					         , cfg.cdt_min_value);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Maximum Number of Minutes"
					         , cfg.max_minutes ? ultoa(cfg.max_minutes, tmp, 10) : "Unlimited");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%u", "Warning Days Till Expire"
					         , cfg.sys_exp_warn);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%u", "Last Displayable Node"
					         , cfg.sys_lastnode);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Phone Number Format"
					         , cfg.sys_phonefmt);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Sysop Chat Override"
					         , cfg.sys_chat_arstr);
					if (cfg.user_backup_level)
						sprintf(str, "%u", cfg.user_backup_level);
					else
						strcpy(str, "None");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "User Database Backups", str);
					if (cfg.mail_backup_level)
						sprintf(str, "%u", cfg.mail_backup_level);
					else
						strcpy(str, "None");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Mail Database Backups", str);
					if (cfg.config_backup_level)
						sprintf(str, "%u", cfg.config_backup_level);
					else
						strcpy(str, "None");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Configuration Backups", str);
					duration_to_vstr(cfg.max_getkey_inactivity, str, sizeof(str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Maximum User Inactivity", str);
					if (cfg.inactivity_warn)
						SAFEPRINTF(str, "%u percent", cfg.inactivity_warn);
					else
						SAFECOPY(str, "Disabled");
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "User Inactivity Warning", str);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%" PRIX32, "Control Key Pass-through"
					         , cfg.ctrlkey_passthru);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Statistics Interval"
						, duration_to_vstr(cfg.stats_interval, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Cache Filter Files"
						, cfg.cache_filter_files > 0 ? duration_to_vstr(cfg.cache_filter_files, str, sizeof str) : strDisabled);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Msg/File Total Interval"
						, cfg.totals_interval > 0 ? duration_to_vstr(cfg.totals_interval, str, sizeof str) : strDisabled);
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Maximum Sound File Size"
						, byte_count_to_str(cfg.max_sound_file_size, tmp, sizeof tmp));
					snprintf(opt[i++], MAX_OPLN, "%-27.27s%s", "Maximum Cached File Size"
						, byte_count_to_str(cfg.max_cache_file_size, tmp, sizeof tmp));
					opt[i][0] = 0;
					uifc.helpbuf =
						"`System Advanced Options:`\n"
						"\n"
						"Less-commonly-changed knobs for the BBS as a whole: directory paths,\n"
						"log-file rotation, inactivity timeouts, statistic-cache intervals, etc.\n"
						"Most defaults are sensible; press F1 on an individual option for full\n"
						"detail.  Changes save immediately but some take effect only after a\n"
						"Terminal Server recycle (paths and timeouts in particular).\n"
						"\n"
						"`New User Magic Word`: secret word a new user must echo back after\n"
						"registration; placed in `text/newuser.msg` to verify they read it.\n"
						"\n"
						"`Data Directory`, `Exec Directory`, `Mods Directory`, `Text Directory`:\n"
						"filesystem paths for the canonical Synchronet directories.  Data must\n"
						"be on shared, non-volatile storage accessible to all nodes.  Mods\n"
						"overlays Exec and Text for sysop customizations that survive upgrades.\n"
						"\n"
						"`Input SIF Questionnaire` / `Output SIF Questionnaire`: optional SIF\n"
						"files (in `text/`) presenting questions to new users and to the sysop\n"
						"during user-edit review.\n"
						"\n"
						"`Credits Per Dollar`: how many bytes of credit one dollar represents.\n"
					"Credits are a byte-denominated download budget.  Accepts byte\n"
					"suffixes (`K`/`M`/`G`); default `2M` (2 MiB / dollar) is conventional.\n"
						"\n"
						"`Minutes Per 100K Credits`: how many minutes of time a user gets when\n"
						"converting a 100 KiB block of credits to time.\n"
						"\n"
						"`Maximum Number of Minutes`: cap on the total minutes any user may\n"
						"hold in their minute bank.  `0` = unlimited.\n"
						"\n"
						"`Warning Days Till Expire`: how many days before account expiration to\n"
						"start warning the user at logon.  `0` disables the warning.\n"
						"\n"
						"`Last Displayable Node`: highest node number shown to users in node\n"
						"lists; higher nodes are hidden.\n"
						"\n"
						"`Phone Number Format`: template for new-user phone-number entry\n"
						"(`N` = digit, `A` = alpha, `!` = any; other chars are literal).\n"
						"\n"
						"`Sysop Chat Override`: ARS describing which users may page the sysop\n"
						"regardless of sysop availability.\n"
						"\n"
						"`User Database Backups`, `Mail Database Backups`, `Configuration Backups`:\n"
						"number of daily backups to retain.  `0` = disabled; `5` is typical.\n"
						"\n"
						"`Maximum User Inactivity`: keyboard idle time at a prompt before a\n"
						"user is auto-disconnected (independent of the lower-level socket\n"
						"timeouts under `Terminal Server`).\n"
						"\n"
						"`User Inactivity Warning`: percent of the inactivity limit elapsed\n"
						"before the user is warned of imminent disconnect.  `0` suppresses all\n"
						"warnings.\n"
						"\n"
						"`Control Key Pass-through`: 32-bit mask of Ctrl-letter keys that\n"
						"Synchronet should ignore (pass through to running programs).  Bit n\n"
						"corresponds to Ctrl-key with ASCII value n; e.g. `8` ignores Ctrl-C.\n"
						"\n"
						"`Statistics Interval`: how often statistics files are re-read for\n"
						"display to users.  Lower = fresher numbers, more disk I/O.\n"
						"\n"
						"`Cache Filter Files`: how often `text/*.can` filter files are checked\n"
						"for changes; in-memory cache between checks reduces I/O on hot paths.\n"
						"`0` disables caching.\n"
					;
					switch (uifc.list(WIN_ACT | WIN_BOT | WIN_RHT | WIN_SAV, 0, 0, 0, &adv_dflt, &adv_bar
					                  , "Advanced Options", opt)) {
						case -1:
							done = 1;
							break;

						case 0:
							uifc.helpbuf =
								"`New User Magic Word:`\n"
								"\n"
								"If this field has a value, it is assumed the sysop has placed some\n"
								"reference to this `magic word` in `text/newuser.msg` and new users\n"
								"will be prompted for the magic word after they enter their password.\n"
								"If they do not enter it correctly, it is assumed they didn't read the\n"
								"new user information displayed to them and they are disconnected.\n"
								"\n"
								"Think of it as a password to guarantee that new users read the text\n"
								"displayed to them.\n"
							;
							uifc.input(WIN_MID | WIN_SAV, 0, 0, "New User Magic Word", cfg.new_magic, sizeof(cfg.new_magic) - 1
							           , K_EDIT | K_UPPER);
							break;
						case 1:
							uifc.helpbuf =
								"`Data File Directory:`\n"
								"\n"
								"The Synchronet data directory contains almost all the data for your BBS.\n"
								"This directory must be located where `ALL` nodes can access it and\n"
								"`MUST NOT` be placed on a RAM disk or other volatile media.\n"
								"\n"
								"See `http://wiki.synchro.net/dir:data` for details.\n"
								"\n"
								"This option allows you to change the location of your data directory.\n"
							;
							strcpy(dir, cfg.data_dir);
							if (uifc.input(WIN_MID | WIN_SAV, 0, 9, "Data Directory"
							               , dir, sizeof(cfg.data_dir) - 1, K_EDIT) > 0) {
								backslash(dir);
								SAFECOPY(cfg.data_dir, dir);
							}
							break;
						case 2:
							uifc.helpbuf =
								"`Executable/Module File Directory:`\n"
								"\n"
								"The Synchronet exec directory contains program and script files that the\n"
								"BBS executes. This directory does `not` need to be in your OS search path.\n"
								"\n"
								"If you place programs in this directory for the BBS to execute, you\n"
								"should place the `%!` specifier for the `exec` directory at the\n"
								"beginning of the configured command-lines.\n"
								"\n"
								"See `http://wiki.synchro.net/dir:exec` for details.\n"
								"\n"
								"This option allows you to change the location of your exec directory.\n"
							;
							strcpy(dir, cfg.exec_dir);
							if (uifc.input(WIN_MID | WIN_SAV, 0, 9, "Exec Directory"
							               , dir, sizeof(cfg.exec_dir) - 1, K_EDIT) > 0) {
								backslash(dir);
								SAFECOPY(cfg.exec_dir, dir);
							}
							break;
						case 3:
							uifc.helpbuf =
								"`Modified Modules Directory:`\n"
								"\n"
								"This optional directory can be used to specify a location where modified\n"
								"module files are stored. These modified modules will take precedence\n"
								"over modules with the same filename (in the `exec` directory) and will\n"
								"`not be overwritten` by future updates/upgrades.\n"
								"\n"
								"Sub-directory searches of this directory also take precedence\n"
								"(e.g. `mods/load/*` overrides `exec/load/*`).\n"
								"\n"
								"If this directory is `blank`, then this feature is not used and all\n"
								"modules are assumed to be located in the `exec` directory.\n"
								"\n"
								"See `http://wiki.synchro.net/dir:mods` for details.\n"
							;
							strcpy(dir, cfg.mods_dir);
							if (uifc.input(WIN_MID | WIN_SAV, 0, 9, "Mods Directory"
							               , dir, sizeof(cfg.mods_dir) - 1, K_EDIT) > 0) {
								backslash(dir);
								SAFECOPY(cfg.mods_dir, dir);
							}
							break;
						case 4:
							uifc.helpbuf =
								"`Text Directory:`\n"
								"\n"
								"The Synchronet text directory contains the menus, display files and\n"
								"other text files shown to users.  Every node and server uses this one\n"
								"directory.  If you change its location, copy or move its files and\n"
								"sub-directories to the new location first.\n"
								"\n"
								"Modified copies of text and menu files can be placed in the `text`\n"
								"sub-directory of the `Mods Directory` instead, where they take\n"
								"precedence and are not overwritten by future updates.\n"
								"\n"
								"See `http://wiki.synchro.net/dir:text` for details.\n"
							;
							strcpy(dir, cfg.text_dir);
							if (uifc.input(WIN_MID | WIN_SAV, 0, 9, "Text Directory"
							               , dir, sizeof(cfg.text_dir) - 1, K_EDIT) > 0) {
								backslash(dir);
								SAFECOPY(cfg.text_dir, dir);
							}
							break;
						case 5:
							strcpy(str, cfg.new_sif);
							uifc.helpbuf =
								"`SIF Questionnaire for User Input:`\n"
								"\n"
								"This is the name of a SIF questionnaire file that resides your text\n"
								"directory that all users will be prompted to answer.\n"
							;
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "SIF Questionnaire for User Input"
							           , str, LEN_CODE, K_UPPER | K_EDIT | K_NOSPACE);
							if (!str[0] || code_ok(str))
								strcpy(cfg.new_sif, str);
							else
								uifc.msg("Invalid SIF Name");
							break;
						case 6:
							strcpy(str, cfg.new_sof);
							uifc.helpbuf =
								"`SIF Questionnaire for Reviewing User Input:`\n"
								"\n"
								"This is the SIF file used to review the input of users from the user\n"
								"edit function.\n"
							;
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "SIF Questionnaire for Reviewing User Input"
							           , str, LEN_CODE, K_UPPER | K_EDIT | K_NOSPACE);
							if (!str[0] || code_ok(str))
								strcpy(cfg.new_sof, str);
							else
								uifc.msg("Invalid SIF Name");
							break;
						case 7:
							uifc.helpbuf =
								"`Credits Per Dollar:`\n"
								"\n"
								"This is the monetary value of a credit (How many credits per dollar).\n"
								"This value should be a power of 2 (1, 2, 4, 8, 16, 32, 64, 128, etc.)\n"
								"since credits are usually converted in 100 kibibyte (102400) blocks.\n"
								"To make a dollar worth two mebibytes of credits, set this value to\n"
								"2,097,152 (a mebibyte is 1024*1024 or 1048576).\n"
							;
							ultoa(cfg.cdt_per_dollar, str, 10);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Credits Per Dollar", str, 10, K_NUMBER | K_EDIT);
							cfg.cdt_per_dollar = atol(str);
							break;
						case 8:
							uifc.helpbuf =
								"`Minutes Per 100K Credits:`\n"
								"\n"
								"This is the value of a minute of time online. This field is the number\n"
								"of minutes to give the user in exchange for each 100K credit block.\n"
							;
							sprintf(str, "%u", cfg.cdt_min_value);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Minutes Per 100K Credits", str, 5, K_NUMBER | K_EDIT);
							cfg.cdt_min_value = atoi(str);
							break;
						case 9:
							uifc.helpbuf =
								"`Maximum Number of Minutes User Can Have:`\n"
								"\n"
								"This value is the maximum total number of minutes a user can have. If a\n"
								"user has this number of minutes or more, they will not be allowed to\n"
								"convert credits into minutes. A sysop can add minutes to a user's\n"
								"account regardless of this maximum. If this value is set to `0`, users\n"
								"will have no limit on the total number of minutes they can have.\n"
							;
							sprintf(str, "%" PRIu32, cfg.max_minutes);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Maximum Number of Minutes a User Can Have "
							           "(0=No Limit)"
							           , str, 10, K_NUMBER | K_EDIT);
							cfg.max_minutes = atol(str);
							break;
						case 10:
							uifc.helpbuf =
								"`Warning Days Till Expire:`\n"
								"\n"
								"If a user's account will expire in this many days or less, the user will\n"
								"be notified at logon. Setting this value to `0` disables the warning\n"
								"completely.\n"
							;
							sprintf(str, "%u", cfg.sys_exp_warn);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Warning Days Till Expire", str, 5, K_NUMBER | K_EDIT);
							cfg.sys_exp_warn = atoi(str);
							break;
						case 11:
							uifc.helpbuf =
								"`Last Displayed Node:`\n"
								"\n"
								"This is the number of the last node to display to users in node lists.\n"
								"This allows the sysop to define the higher numbered nodes as `invisible`\n"
								"to users.\n"
							;
							sprintf(str, "%u", cfg.sys_lastnode);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Last Displayed Node", str, 5, K_NUMBER | K_EDIT);
							cfg.sys_lastnode = atoi(str);
							break;
						case 12:
							uifc.helpbuf =
								"`Phone Number Format:`\n"
								"\n"
								"This is the format used for phone numbers in your local calling\n"
								"area. Use `N` for number positions, `A` for alphabetic, or `!` for any\n"
								"character. All other characters will be static in the phone number\n"
								"format. An example for North American phone numbers is `NNN-NNN-NNNN`.\n"
							;
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Phone Number Format", cfg.sys_phonefmt
							           , LEN_PHONE, K_UPPER | K_EDIT);
							break;
						case 13:
							getar("Sysop Chat Override", cfg.sys_chat_arstr, /* helpbuf: */ NULL);
							break;
						case 14:
							uifc.helpbuf =
								"`User Database Backups:`\n"
								"\n"
								"Setting this option to anything but 0 will enable automatic daily\n"
								"backups of the user database.  This number determines how many backups\n"
								"to keep on disk.\n"
							;
							sprintf(str, "%u", cfg.user_backup_level);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Number of Daily User Database Backups to Keep"
							           , str, 4, K_NUMBER | K_EDIT);
							cfg.user_backup_level = atoi(str);
							break;
						case 15:
							uifc.helpbuf =
								"`Mail Database Backups:`\n"
								"\n"
								"Setting this option to anything but 0 will enable automatic daily\n"
								"backups of the mail database.  This number determines how many backups\n"
								"to keep on disk.\n"
							;
							sprintf(str, "%u", cfg.mail_backup_level);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Number of Daily Mail Database Backups to Keep"
							           , str, 4, K_NUMBER | K_EDIT);
							cfg.mail_backup_level = atoi(str);
							break;
						case 16:
							uifc.helpbuf =
								"`Configuration Backups:`\n"
								"\n"
								"Setting this option to anything but 0 will enable automatic backups of\n"
								"your configuration files when saving changes.\n"
							;
							sprintf(str, "%u", cfg.config_backup_level);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Number of Configuration File Backups to Keep"
							           , str, 4, K_NUMBER | K_EDIT);
							cfg.config_backup_level = atoi(str);
							break;
						case 17:
							duration_to_str(cfg.max_getkey_inactivity, str, sizeof(str));
							uifc.helpbuf =
								"`Duration Before Inactive-User Disconnection:`\n"
								"\n"
								"This is the duration of time the user must be inactive while the BBS\n"
								"is waiting for keyboard input (via `getkey()`) before the user will be\n"
								"automatically disconnected.  Default is `5 minutes`.\n"
								"\n"
								"For lower-level inactive socket detection/disconnection, see the\n"
								"`Max*Inactivity` settings in `Servers->Terminal Server`. \n"
								"\n"
								"`H`-exempt users will not be disconnected due to inactivity."
							;
							uifc.input(WIN_MID | WIN_SAV, 0, 14
							           , "Duration Before Inactive-User Disconnection"
							           , str, 10, K_EDIT);
							cfg.max_getkey_inactivity = (uint)parse_duration(str);
							break;
						case 18:
							ultoa(cfg.inactivity_warn, str, 10);
							uifc.helpbuf =
								"`Percentage of Maximum Inactivity Before Warning:`\n"
								"\n"
								"This is the percentage of the maximum inactivity duration that must\n"
								"elapse before a warning of detected user inactivity will be given.\n"
								"A setting of `0` will disable all inactivity warnings (including socket\n"
								"inactivity warnings).  Default is `75` percent.\n"
							;
							uifc.input(WIN_MID | WIN_SAV, 0, 14
							           , "Percentage of Maximum Inactivity Before Warning"
							           , str, 4, K_NUMBER | K_EDIT);
							cfg.inactivity_warn = atoi(str);
							break;
						case 19:
							uifc.helpbuf =
								"`Control Key Pass-through:`\n"
								"\n"
								"This value is a 32-bit hexadecimal number. Each set bit represents a\n"
								"control key combination that will `not` be handled internally by\n"
								"Synchronet or by a Global Hot Key Event.\n"
								"\n"
								"To disable internal handling of the `Ctrl-C` key combination (for example)\n"
								"set this value to `8`. The value is determined by taking 2 to the power of\n"
								"the ASCII value of the control character (Ctrl-A is 1, Ctrl-B is 2, \n"
								"etc.). In the case of Ctrl-C, taking 2 to the power of 3 equals 8.\n"
								"\n"
								"To pass-through multiple control key combinations, multiple bits must be\n"
								"set (or'd together) to create the necessary value, which may require the\n"
								"use of a hexadecimal calculator.\n"
								"\n"
								"If unsure, leave this value set to `0`, the default.\n"
							;
							sprintf(str, "%" PRIX32, cfg.ctrlkey_passthru);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Control Key Pass-through"
							           , str, 8, K_UPPER | K_EDIT);
							cfg.ctrlkey_passthru = strtoul(str, NULL, 16);
							break;
						case 20:
							uifc.helpbuf =
								"`Statistics Interval:`\n"
								"\n"
								"This value is the interval, in seconds, between reads of statistics\n"
								"files for the purposes of displaying system and node statistics to\n"
								"users and caching the results for performance.\n"
								"\n"
								"A lower value means more current statistics, but more disk I/O.\n"
								"A higher value means less current statistics, but less disk I/O.\n"
								"\n"
								"If unsure, leave this value set to `5s`, the default.\n"
							;
							duration_to_str(cfg.stats_interval, str, sizeof str);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Statistics Interval (cache duration)"
							           , str, 10, K_UPPER | K_EDIT);
							cfg.stats_interval = (uint)parse_duration(str);
							break;
						case 21:
							uifc.helpbuf =
								"`Cache Filter Files:`\n"
								"\n"
								"Some filter files (e.g. `text/*.can`) are frequently checked (e.g. upon\n"
								"every incoming TCP connection) and these files can become quite large.\n"
								"Caching these file contents in memory may dramatically speed up these\n"
								"checks and reduce redundant disk I/O.\n"
								"\n"
								"This value determines the interval, in seconds, between checks for\n"
								"changes to filter files.  If a change is detected, the file's cache will\n"
								"be refreshed.  Setting this value to a lower value means changes to\n"
								"filter files will be detected and applied more quickly, but with more\n"
								"disk I/O.  Setting this value to a higher value means changes to filter\n"
								"files will be detected and applied less quickly, but with less disk I/O.\n"
								"\n"
								"Setting this value to `0` disables caching of filter files entirely,\n"
								"using less memory, but increasing disk I/O operations.\n"
								"\n"
								"If unsure, leave this value set to `5s`, the default.\n"
							;
							duration_to_str(cfg.cache_filter_files, str, sizeof str);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Filter File Cache Duration"
							           , str, 10, K_UPPER | K_EDIT);
							cfg.cache_filter_files = (uint)parse_duration(str);
							break;
						case 22:
							uifc.helpbuf =
								"`Message/File Total Interval:`\n"
								"\n"
								"The total number of messages and files on the system (displayed by\n"
								"the web interface and the `@`-codes of the same names) cannot be kept\n"
								"as a running count: messages and files are added and removed by too\n"
								"many independent paths for such a count to stay accurate.  They are\n"
								"instead obtained by examining every message base and file directory,\n"
								"one file operation each.\n"
								"\n"
								"This value determines how long those two totals are re-used before\n"
								"being counted again.  On a system with many sub-boards or directories\n"
								"- particularly one whose data directory is on a network share, where\n"
								"each check is a separate round-trip - counting them for every request\n"
								"can take seconds, so a longer interval here can make a dramatic\n"
								"difference to web page load times.\n"
								"\n"
								"Posts and file additions or removals made by this instance discard\n"
								"the affected total immediately, so your own changes are reflected\n"
								"right away regardless of this setting.  Only changes made by another\n"
								"program (e.g. `smbutil`) or another BBS sharing this data directory\n"
								"wait for the interval to expire.\n"
								"\n"
								"A lower value means more current totals, but more disk I/O.\n"
								"A higher value means less current totals, but less disk I/O.\n"
								"\n"
								"Setting this value to `0` disables re-use entirely, counting the\n"
								"totals fresh for every request.\n"
								"\n"
								"If unsure, leave this value set to `10m`, the default.\n"
							;
							duration_to_str(cfg.totals_interval, str, sizeof str);
							uifc.input(WIN_MID | WIN_SAV, 0, 0
							           , "Message/File Total Interval (cache duration)"
							           , str, 10, K_UPPER | K_EDIT);
							cfg.totals_interval = (uint)parse_duration(str);
							break;
						case 23:
							uifc.helpbuf =
								"`Maximum Sound File Size:`\n"
								"\n"
								"The largest sound file the `@SOUND:` and `@MUSIC:` @-codes will send\n"
								"to a user's terminal.  A larger file plays only if `@CACHE_AUDIO:`\n"
								"has already sent it; otherwise it is skipped and the reason logged\n"
								"once per file.\n"
								"\n"
								"These two @-codes send the file while a display file is being drawn,\n"
								"so the user waits for it.  The file is sent once per terminal and\n"
								"cached there, not once per call, so the wait falls on a user's first\n"
								"visit only.\n"
								"\n"
								"`Maximum Cached File Size` governs `@CACHE_AUDIO:`, which sends a\n"
								"file without playing it and is meant to be placed where a pause is\n"
								"expected, such as the logon sequence.  That limit is higher for\n"
								"exactly that reason.\n"
								"\n"
								"Sound files are read from the `sound` sub-directory of your `text`\n"
								"directory.  Terminals that cannot play audio are detected when the\n"
								"user connects and are sent nothing at all.\n"
								"\n"
								"This setting takes effect after the terminal server is recycled.\n"
								"\n"
								"If unsure, leave this value set to `256K`, the default.\n"
							;
							byte_count_to_str(cfg.max_sound_file_size, str, sizeof(str));
							if (uifc.input(WIN_MID | WIN_SAV, 0, 0
							               , "Maximum Sound File Size (in bytes)"
							               , str, 10, K_EDIT | K_UPPER) > 0)
								cfg.max_sound_file_size = (uint32_t)parse_byte_count(str, 1);
							break;
						case 24:
							uifc.helpbuf =
								"`Maximum Cached File Size:`\n"
								"\n"
								"The largest sound file the `@CACHE_AUDIO:` @-code will send to a\n"
								"user's terminal.  A larger file is not sent, and the reason is\n"
								"logged once per file.\n"
								"\n"
								"`@CACHE_AUDIO:` sends a file without playing it, so that a later\n"
								"`@MUSIC:` or `@SOUND:` naming the same file starts immediately.\n"
								"Place it where a pause is already expected, such as the logon\n"
								"sequence, and this limit can be generous.\n"
								"\n"
								"The file is sent once per terminal and kept there between calls, so\n"
								"a large piece of background music costs a user only their first\n"
								"visit.\n"
								"\n"
								"This setting takes effect after the terminal server is recycled.\n"
								"\n"
								"If unsure, leave this value set to `4M`, the default.\n"
							;
							byte_count_to_str(cfg.max_cache_file_size, str, sizeof(str));
							if (uifc.input(WIN_MID | WIN_SAV, 0, 0
							               , "Maximum Cached File Size (in bytes)"
							               , str, 10, K_EDIT | K_UPPER) > 0)
								cfg.max_cache_file_size = (uint32_t)parse_byte_count(str, 1);
							break;
					}
				}
				break;
			case 12: /* Loadable Modules */
				done = 0;
				while (!done) {
					i = 0;
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Login", loadable_module_summary(&cfg.login_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Logon", loadable_module_summary(&cfg.logon_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Logoff", loadable_module_summary(&cfg.logoff_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Logout", loadable_module_summary(&cfg.logout_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "New User Prompts", loadable_module_summary(&cfg.newuser_prompts_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "New User Info", loadable_module_summary(&cfg.newuser_info_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Set Password", loadable_module_summary(&cfg.setpassword_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "New User Created", loadable_module_summary(&cfg.newuser_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "User Config", loadable_module_summary(&cfg.usercfg_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Expired User", loadable_module_summary(&cfg.expire_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Auto Message", loadable_module_summary(&cfg.automsg_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Send Feedback", loadable_module_summary(&cfg.feedback_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Email Section", loadable_module_summary(&cfg.emailsec_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Chat Section", loadable_module_summary(&cfg.chatsec_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Text Section", loadable_module_summary(&cfg.textsec_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Xtrn Section", loadable_module_summary(&cfg.xtrnsec_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Pre Xtrn", loadable_module_summary(&cfg.prextrn_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Post Xtrn", loadable_module_summary(&cfg.postxtrn_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Read Mail", loadable_module_summary(&cfg.readmail_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Scan Msgs", loadable_module_summary(&cfg.scanposts_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Scan Subs", loadable_module_summary(&cfg.scansubs_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Scan Config", loadable_module_summary(&cfg.scancfg_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "List Msgs", loadable_module_summary(&cfg.listmsgs_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "List Logons", loadable_module_summary(&cfg.logonlist_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "List Users", loadable_module_summary(&cfg.userlist_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "List Nodes", loadable_module_summary(&cfg.nodelist_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Who's Online", loadable_module_summary(&cfg.whosonline_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Private Msg", loadable_module_summary(&cfg.privatemsg_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Scan Dirs", loadable_module_summary(&cfg.scandirs_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "List Files", loadable_module_summary(&cfg.listfiles_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "View File Info", loadable_module_summary(&cfg.fileinfo_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Ext File Info", loadable_module_summary(&cfg.extfileinfo_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Batch Transfer", loadable_module_summary(&cfg.batxfer_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Temp Transfer", loadable_module_summary(&cfg.tempxfer_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "QWK Section", loadable_module_summary(&cfg.qwksec_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Select Item", loadable_module_summary(&cfg.uselect_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Cast Ballot", loadable_module_summary(&cfg.ballot_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Confirm Prompt", loadable_module_summary(&cfg.confirm_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Deny Prompt", loadable_module_summary(&cfg.deny_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Message Avatar", loadable_module_summary(&cfg.msgavatar_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "File Avatar", loadable_module_summary(&cfg.fileavatar_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Show Telegrams", loadable_module_summary(&cfg.showimsgs_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Show Node Msgs", loadable_module_summary(&cfg.shownodemsgs_mod, str, sizeof str));
					snprintf(opt[i++], MAX_OPLN, "%-18.18s%s", "Sync", loadable_module_summary(&cfg.sync_mod, str, sizeof str));
					opt[i][0] = 0;
					uifc.helpbuf =
						"`Loadable Modules:`\n"
						"\n"
						"Baja modules (`.bin` files) or JavaScript modules (`.js` files) can be\n"
						"automatically loaded and executed during certain Terminal Server\n"
						"operations.  Command-line arguments may be included for all.\n"
						"\n"
						"`Login`            Required module for interactive terminal logins (auth)\n"
						"`Logon`            Terminal logon procedure (post login/authentication)\n"
						"`Logoff`           Terminal logoff procedure, potentially user-interactive\n"
						"`Logout`           Terminal logout procedure, off-line, post-logoff\n"
						"`New User Prompts` New user registration prompts\n"
						"`New user Info`    New user information/help\n"
						"`Set Password`     Password for a new user, or to replace an expired one\n"
						"`New User Created` End of new user registration/creation process\n"
						"`User Config`      User (e.g. terminal) settings configuration menu\n"
						"`Expired User`     User account expires (off-line)\n"
						"`Auto Message`     User chooses to re-read or edit the auto-message\n"
						"`Send Feedback`    User sending email to a sysop (return error to cancel)\n"
						"`Email Section`    User email section/menu\n"
						"`Chat Section`     User chat section/menu\n"
						"`Text Section`     General text file (add/remove/viewing) section\n"
						"`Xtrn Section`     External programs (doors) section\n"
						"`Pre Xtrn`         Executed before external programs (doors) run\n"
						"`Post Xtrn`        Executed after external programs (doors) run\n"
						"`Read Mail`        User reads email/netmail\n"
						"`Scan Msgs`        User reads or scans a message sub-board\n"
						"`Scan Subs`        User scans one or more sub-boards for msgs\n"
						"`Scan Config`      User configures msg scans or new-scan pointers\n"
						"`List Msgs`        User lists msgs from the msg read prompt\n"
						"`List Logons`      User lists logons ('-y' for yesterday)\n"
						"`List Users`       User lists the users of the system\n"
						"`List Nodes`       User lists all nodes\n"
						"`Who's Online`     User lists the nodes in-use (e.g. `^U` key-press)\n"
						"`Private Msg`      User sends a private node msg (e.g. `^P` key-press)\n"
						"`Scan Dirs`        User scans one or more directories for files\n"
						"`List Files`       User lists files within a file directory\n"
						"`View File Info`   User views information on files matching a file spec\n"
						"`Ext File Info`    User views one file's extended info (display only)\n"
						"`Batch Transfer`   Batch file transfer menu\n"
						"`Temp Transfer`    Temporary/archive file transfer menu\n"
						"`QWK Section`      QWK message packet menu\n"
						"`Select Item`      User selects a numbered item from a list of options\n"
						"`Cast Ballot`      User votes in a poll (chooses one or more answers)\n"
						"`Confirm Prompt`   User answers a Yes/No question (Yes is the default)\n"
						"`Deny Prompt`      User answers a No/Yes question (No is the default)\n"
						"`Message Avatar`   Avatar is shown between a message header and body\n"
						"`File Avatar`      Avatar is shown between a file header and description\n"
						"`Show Telegrams`   User's waiting telegrams and notices are displayed\n"
						"`Show Node Msgs`   Messages received from other nodes are displayed\n"
						"`Sync`             Node is periodically synchronized (comm/disk I/O flush)\n"
						"\n"
						"When multiple loadable modules are configured for the same operation,\n"
						"the `first` module with Access Requirements that the user meets will be\n"
						"executed.  If the user does not meet the Access Requirements for any of\n"
						"the configured modules, then no module will be executed for that\n"
						"operation and either an error message will be displayed/logged or a\n"
						"built-in/fallback function will be executed instead.\n"
						"\n"
						"When all of an operation's loadable modules are removed, its built-in\n"
						"function is used if it has one (shown as `<built-in>`, e.g. `Set\n"
						"Password`, `List Nodes`), otherwise nothing is run (shown as `<none>`,\n"
						"e.g. `Logoff`, `Chat Section`).  `Login`, `Logon`, `New User Prompts`,\n"
						"`Email Section` and `User Configuration` require at least one module.\n"
						"\n"
						"`Confirm Prompt` and `Deny Prompt` modules are passed the default answer\n"
						"and the display mode, display the question (`console.question`), then\n"
						"exit with the answer: `1` for Yes or `2` for No (`CONFIRM_YES` and\n"
						"`CONFIRM_NO` in `sbbsdefs.js`), so one module can serve both prompts.\n"
						"\n"
						"A `Cast Ballot` module is passed the sub-board code, the poll's message\n"
						"number and the most answers allowed.  It exits with the answers chosen,\n"
						"added together (`1` for the first answer, `2` for the second, `4` for the\n"
						"third, and so on), or `0` to not vote.\n"
						"\n"
						"A `Show Telegrams` module is passed the user number and whether to clear\n"
						"the current line first (`1` or `0`).  It reads the messages with\n"
						"`system.get_telegram()`.  A `Show Node Msgs` module is passed the node\n"
						"number instead and uses `system.get_node_message()`.  If either exits\n"
						"without reading the messages, the built-in display is used.\n"
						"\n"
						"`Message Avatar` and `File Avatar` modules are run by the `@MOD:msgavatar@`\n"
						"and `@MOD:fileavatar@` codes in the header separator text strings.  Any\n"
						"module can be run from a text string or display file with `@MOD:<key>@`,\n"
						"where `<key>` is shown in parentheses in the title of the module's\n"
						"list (e.g. `@MOD:logon@` would run the `Logon (logon)` modules).\n"
						"\n"
						"`Note:` JavaScript (.js) modules take precedence over Baja (.bin) modules\n"
						"      if both exist in your `exec` or `mods` directories.\n"
					;
					switch (uifc.list(WIN_ACT | WIN_BOT | WIN_RHT | WIN_SAV, 0, 0, 0, &mod_dflt, &mod_bar
					                  , "Loadable Modules", opt)) {

						case -1:
							done = 1;
							break;

						case 0:
							mods_changed |= cfg_loadable_modules("Login", &cfg.login_mod, mod_bar, 1);
							break;
						case 1:
							mods_changed |= cfg_loadable_modules("Logon", &cfg.logon_mod, mod_bar, 1);
							break;
						case 2:
							mods_changed |= cfg_loadable_modules("Logoff", &cfg.logoff_mod, mod_bar, 0);
							break;
						case 3:
							mods_changed |= cfg_loadable_modules("Logout", &cfg.logout_mod, mod_bar, 0);
							break;
						case 4:
							mods_changed |= cfg_loadable_modules("New User Prompts", &cfg.newuser_prompts_mod, mod_bar, 1);
							break;
						case 5:
							mods_changed |= cfg_loadable_modules("New User Information", &cfg.newuser_info_mod, mod_bar, 0);
							break;
						case 6:
							mods_changed |= cfg_loadable_modules("Set Password", &cfg.setpassword_mod, mod_bar, 0);
							break;
						case 7:
							mods_changed |= cfg_loadable_modules("New User Created", &cfg.newuser_mod, mod_bar, 0);
							break;
						case 8:
							mods_changed |= cfg_loadable_modules("User Configuration", &cfg.usercfg_mod, mod_bar, 1);
							break;
						case 9:
							mods_changed |= cfg_loadable_modules("Expired User", &cfg.expire_mod, mod_bar, 0);
							break;
						case 10:
							mods_changed |= cfg_loadable_modules("Auto Message", &cfg.automsg_mod, mod_bar, 0);
							break;
						case 11:
							mods_changed |= cfg_loadable_modules("Send Feedback", &cfg.feedback_mod, mod_bar, 0);
							break;
						case 12:
							mods_changed |= cfg_loadable_modules("Email Section", &cfg.emailsec_mod, mod_bar, 1);
							break;
						case 13:
							mods_changed |= cfg_loadable_modules("Chat Section", &cfg.chatsec_mod, mod_bar, 0);
							break;
						case 14:
							mods_changed |= cfg_loadable_modules("Text File Section", &cfg.textsec_mod, mod_bar, 0);
							break;
						case 15:
							mods_changed |= cfg_loadable_modules("External Program Section", &cfg.xtrnsec_mod, mod_bar, 0);
							break;
						case 16:
							mods_changed |= cfg_loadable_modules("Pre External Program", &cfg.prextrn_mod, mod_bar, 0);
							break;
						case 17:
							mods_changed |= cfg_loadable_modules("Post External Program", &cfg.postxtrn_mod, mod_bar, 0);
							break;
						case 18:
							mods_changed |= cfg_loadable_modules("Read Mail", &cfg.readmail_mod, mod_bar, 0);
							break;
						case 19:
							mods_changed |= cfg_loadable_modules("Scan Msgs", &cfg.scanposts_mod, mod_bar, 0);
							break;
						case 20:
							mods_changed |= cfg_loadable_modules("Scan Subs", &cfg.scansubs_mod, mod_bar, 0);
							break;
						case 21:
							mods_changed |= cfg_loadable_modules("Scan Config", &cfg.scancfg_mod, mod_bar, 0);
							break;
						case 22:
							mods_changed |= cfg_loadable_modules("List Msgs", &cfg.listmsgs_mod, mod_bar, 0);
							break;
						case 23:
							mods_changed |= cfg_loadable_modules("List Logons", &cfg.logonlist_mod, mod_bar, 0);
							break;
						case 24:
							mods_changed |= cfg_loadable_modules("List Users", &cfg.userlist_mod, mod_bar, 0);
							break;
						case 25:
							mods_changed |= cfg_loadable_modules("List Nodes", &cfg.nodelist_mod, mod_bar, 0);
							break;
						case 26:
							mods_changed |= cfg_loadable_modules("Who's Online", &cfg.whosonline_mod, mod_bar, 0);
							break;
						case 27:
							mods_changed |= cfg_loadable_modules("Private Message", &cfg.privatemsg_mod, mod_bar, 0);
							break;
						case 28:
							mods_changed |= cfg_loadable_modules("Scan Dirs", &cfg.scandirs_mod, mod_bar, 0);
							break;
						case 29:
							mods_changed |= cfg_loadable_modules("List Files", &cfg.listfiles_mod, mod_bar, 0);
							break;
						case 30:
							mods_changed |= cfg_loadable_modules("View File Information", &cfg.fileinfo_mod, mod_bar, 0);
							break;
						case 31:
							mods_changed |= cfg_loadable_modules("Extended File Information", &cfg.extfileinfo_mod, mod_bar, 0);
							break;
						case 32:
							mods_changed |= cfg_loadable_modules("Batch File Transfer", &cfg.batxfer_mod, mod_bar, 0);
							break;
						case 33:
							mods_changed |= cfg_loadable_modules("Temporary File Transfer", &cfg.tempxfer_mod, mod_bar, 0);
							break;
						case 34:
							mods_changed |= cfg_loadable_modules("QWK Section", &cfg.qwksec_mod, mod_bar, 0);
							break;
						case 35:
							mods_changed |= cfg_loadable_modules("Select Item", &cfg.uselect_mod, mod_bar, 0);
							break;
						case 36:
							mods_changed |= cfg_loadable_modules("Cast Ballot", &cfg.ballot_mod, mod_bar, 0);
							break;
						case 37:
							mods_changed |= cfg_loadable_modules("Confirm Prompt", &cfg.confirm_mod, mod_bar, 0);
							break;
						case 38:
							mods_changed |= cfg_loadable_modules("Deny Prompt", &cfg.deny_mod, mod_bar, 0);
							break;
						case 39:
							mods_changed |= cfg_loadable_modules("Message Avatar", &cfg.msgavatar_mod, mod_bar, 0);
							break;
						case 40:
							mods_changed |= cfg_loadable_modules("File Avatar", &cfg.fileavatar_mod, mod_bar, 0);
							break;
						case 41:
							mods_changed |= cfg_loadable_modules("Show Telegrams", &cfg.showimsgs_mod, mod_bar, 0);
							break;
						case 42:
							mods_changed |= cfg_loadable_modules("Show Node Msgs", &cfg.shownodemsgs_mod, mod_bar, 0);
							break;
						case 43:
							mods_changed |= cfg_loadable_modules("Synchronize", &cfg.sync_mod, mod_bar, 0);
							break;
					}
				}
				break;
			case 13:
				toggle_xattr_support("Extra Attribute Codes in Display Files", &cfg.sys_misc, /* shift: */0);
				break;
		}
	}
}
