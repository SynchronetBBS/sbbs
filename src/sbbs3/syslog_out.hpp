/* Forwarding of server log messages to a remote syslog host */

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

#ifndef SYSLOG_OUT_HPP_
#define SYSLOG_OUT_HPP_

#include "xp_syslog.h"
#include "startup.h"

// Static state: one of these exists per server module, not per process
struct syslog_out {
	xp_syslog_t log;
	bool init;
	bool std_facilities;
};

// Facility and prefix mapping matches sbbscon's (LogFacility in [UNIX])
static inline bool syslog_out_open(struct syslog_out* out, const struct startup_syslog_settings* settings
                                   , char* err, size_t errlen)
{
	int facility = LOG_USER;

	if (!out->init) {
		xp_syslog_init(&out->log);
		out->init = true;
	}
	if (settings->host[0] == '\0') {
		xp_syslog_close(&out->log);
		return true;
	}
	out->std_facilities = (settings->facility == 'S');
	if (settings->facility >= '0' && settings->facility <= '7')
		facility = LOG_LOCAL0 + ((settings->facility - '0') << 3);
	return xp_syslog_open(&out->log, settings->host, settings->port, settings->ident, facility
	                      , settings->format == XP_SYSLOG_RFC5424 ? XP_SYSLOG_RFC5424 : XP_SYSLOG_RFC3164
	                      , err, errlen);
}

static inline void syslog_out_close(struct syslog_out* out)
{
	if (out->init)
		xp_syslog_close(&out->log);
}

// std_facility is used only when the sysop configured the standard facilities,
// prefix only when they did not
static inline void syslog_out_send(struct syslog_out* out, int std_facility, const char* prefix
                                   , int level, const char* str)
{
	char buf[2048];

	if (!out->init || str == NULL || !xp_syslog_is_open(&out->log))
		return;
	if (out->std_facilities) {
		xp_syslog_send(&out->log, (level & LOG_PRIMASK) | std_facility, str);
		return;
	}
	snprintf(buf, sizeof buf, "%s%s", prefix, str);
	xp_syslog_send(&out->log, level & LOG_PRIMASK, buf);
}

#endif
