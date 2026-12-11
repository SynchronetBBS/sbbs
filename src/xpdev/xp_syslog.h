/* Remote syslog (UDP) client */

/****************************************************************************
 * @format.tab-size 4		(Plain Text/Source Code File Header)			*
 * @format.use-tabs true	(see http://www.synchro.net/ptsc_hdr.html)		*
 *																			*
 * Copyright Rob Swindell - http://www.synchro.net/copyright.html			*
 *																			*
 * This library is free software; you can redistribute it and/or			*
 * modify it under the terms of the GNU Lesser General Public License		*
 * as published by the Free Software Foundation; either version 2			*
 * of the License, or (at your option) any later version.					*
 * See the GNU Lesser General Public License for more details: lgpl.txt or	*
 * http://www.fsf.org/copyleft/lesser.html									*
 *																			*
 * For Synchronet coding style and modification guidelines, see				*
 * http://www.synchro.net/source.html										*
 *																			*
 * Note: If this box doesn't appear square, then you need to fix your tabs.	*
 ****************************************************************************/

#ifndef XP_SYSLOG_H_
#define XP_SYSLOG_H_

#include "gen_defs.h"       /* LOG_* priorities (or <syslog.h>) */
#include "sockwrap.h"       /* SOCKET, union xp_sockaddr */
#include "threadwrap.h"     /* pthread_mutex_t */
#include "wrapdll.h"        /* DLLEXPORT */

/* Facility codes (RFC 5424, section 6.2.1), for systems without <syslog.h> */
#ifndef LOG_KERN
#define LOG_KERN        (0 << 3)
#endif
#ifndef LOG_USER
#define LOG_USER        (1 << 3)
#endif
#ifndef LOG_MAIL
#define LOG_MAIL        (2 << 3)
#endif
#ifndef LOG_DAEMON
#define LOG_DAEMON      (3 << 3)
#endif
#ifndef LOG_AUTH
#define LOG_AUTH        (4 << 3)
#endif
#ifndef LOG_CRON
#define LOG_CRON        (9 << 3)
#endif
#ifndef LOG_FTP
#define LOG_FTP         (11 << 3)
#endif
#ifndef LOG_LOCAL0
#define LOG_LOCAL0      (16 << 3)
#endif
#ifndef LOG_LOCAL1
#define LOG_LOCAL1      (17 << 3)
#endif
#ifndef LOG_LOCAL2
#define LOG_LOCAL2      (18 << 3)
#endif
#ifndef LOG_LOCAL3
#define LOG_LOCAL3      (19 << 3)
#endif
#ifndef LOG_LOCAL4
#define LOG_LOCAL4      (20 << 3)
#endif
#ifndef LOG_LOCAL5
#define LOG_LOCAL5      (21 << 3)
#endif
#ifndef LOG_LOCAL6
#define LOG_LOCAL6      (22 << 3)
#endif
#ifndef LOG_LOCAL7
#define LOG_LOCAL7      (23 << 3)
#endif
#ifndef LOG_PRIMASK
#define LOG_PRIMASK     0x07
#endif
#ifndef LOG_FACMASK
#define LOG_FACMASK     0x03f8
#endif

#define XP_SYSLOG_PORT  514

enum xp_syslog_format {
	XP_SYSLOG_RFC3164,      /* BSD: <PRI>Mmm dd hh:mm:ss HOST TAG: MSG */
	XP_SYSLOG_RFC5424       /* IETF: <PRI>1 TIMESTAMP HOST APP - - - MSG */
};

typedef struct {
	pthread_mutex_t mutex;
	SOCKET sock;
	bool winsock;           /* holds a WSAStartup() reference while open */
	union xp_sockaddr addr;
	int facility;           /* used when a priority has no facility bits */
	enum xp_syslog_format format;
	char ident[49];         /* RFC 5424 APP-NAME max length is 48 */
	char hostname[256];
} xp_syslog_t;

#if defined(__cplusplus)
extern "C" {
#endif

/* Call once before any other use, and xp_syslog_destroy() once after the last */
DLLEXPORT void xp_syslog_init(xp_syslog_t*);
DLLEXPORT void xp_syslog_destroy(xp_syslog_t*);
/* Resolve host and create the socket; closes any previously opened socket */
DLLEXPORT bool xp_syslog_open(xp_syslog_t*, const char* host, uint16_t port
                              , const char* ident, int facility, enum xp_syslog_format
                              , char* err, size_t errlen);
DLLEXPORT void xp_syslog_close(xp_syslog_t*);
DLLEXPORT bool xp_syslog_is_open(xp_syslog_t*);
/* Priority is a LOG_* severity, optionally OR'd with a LOG_* facility */
DLLEXPORT bool xp_syslog_send(xp_syslog_t*, int priority, const char* msg);

#if defined(__cplusplus)
}
#endif

#endif  /* Don't add anything after this line */
