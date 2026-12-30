/* Syslog forwarding settings in .ini files */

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

#ifndef SYSLOG_INI_H_
#define SYSLOG_INI_H_

#include "genwrap.h"    /* strnicmp */
#include "str_list.h"

static const char* strSyslogHost = "SyslogHost";
static const char* strSyslogPort = "SyslogPort";
static const char* strSyslogFacility = "SyslogFacility";
static const char* strSyslogIdent = "SyslogIdent";
static const char* strSyslogFormat = "SyslogFormat";

/* In the order of enum xp_syslog_format */
static str_list_t syslog_format_names(void)
{
	static char* names[] = {(char*)"RFC3164", (char*)"RFC5424", NULL};
	return names;
}

/* Returns a startup_syslog_settings.facility value */
static char parse_syslog_facility(const char* value)
{
	if (strnicmp(value, "local", 5) == 0)
		return value[5];
	return TO_UPPERCASE(value[0]);
}

#endif  /* Don't add anything after this line */
