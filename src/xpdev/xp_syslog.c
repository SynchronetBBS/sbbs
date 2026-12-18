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

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "xp_syslog.h"
#include "genwrap.h"    /* strlcpy */
#include "datewrap.h"   /* localtime_r, gmtime_r */

void xp_syslog_init(xp_syslog_t* log)
{
	memset(log, 0, sizeof *log);
	log->sock = INVALID_SOCKET;
	log->facility = LOG_USER;
	pthread_mutex_init(&log->mutex, NULL);
}

void xp_syslog_destroy(xp_syslog_t* log)
{
	xp_syslog_close(log);
	pthread_mutex_destroy(&log->mutex);
}

bool xp_syslog_open(xp_syslog_t* log, const char* host, uint16_t port
                    , const char* ident, int facility, enum xp_syslog_format format
                    , char* err, size_t errlen)
{
	struct addrinfo  hints;
	struct addrinfo* res = NULL;
	char             portstr[16];
	char*            p;
	SOCKET           sock;
	int              result;
#ifdef _WIN32
	WSADATA          wsa;
#endif

	xp_syslog_close(log);

#ifdef _WIN32
	/* Keeps the socket usable after the caller's own WSACleanup() */
	if ((result = WSAStartup(MAKEWORD(2, 2), &wsa)) != 0) {
		if (err != NULL)
			snprintf(err, errlen, "WSAStartup error %d", result);
		return false;
	}
#endif
	memset(&hints, 0, sizeof hints);
	hints.ai_family = PF_UNSPEC;
	hints.ai_socktype = SOCK_DGRAM;
	hints.ai_protocol = IPPROTO_UDP;
	snprintf(portstr, sizeof portstr, "%u", port == 0 ? XP_SYSLOG_PORT : port);
	result = getaddrinfo(host, portstr, &hints, &res);
	if (result != 0 || res == NULL) {
		if (err != NULL)
			snprintf(err, errlen, "error %d resolving syslog host '%s'", result, host);
#ifdef _WIN32
		WSACleanup();
#endif
		return false;
	}
	sock = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
	if (sock == INVALID_SOCKET) {
		if (err != NULL)
			snprintf(err, errlen, "error %d creating syslog socket", SOCKET_ERRNO);
		freeaddrinfo(res);
#ifdef _WIN32
		WSACleanup();
#endif
		return false;
	}

	pthread_mutex_lock(&log->mutex);
	log->sock = sock;
#ifdef _WIN32
	log->winsock = true;
#endif
	memset(&log->addr, 0, sizeof log->addr);
	memcpy(&log->addr, res->ai_addr, res->ai_addrlen);
	log->facility = facility & LOG_FACMASK;
	log->format = format;
	strlcpy(log->ident, ident == NULL || *ident == '\0' ? "-" : ident, sizeof log->ident);
	/* RFC 5424 APP-NAME is printable US-ASCII without spaces */
	for (p = log->ident; *p != '\0'; p++) {
		if ((uchar)*p <= ' ' || (uchar)*p > '~')
			*p = '_';
	}
	if (gethostname(log->hostname, sizeof log->hostname) != 0 || log->hostname[0] == '\0')
		strlcpy(log->hostname, "-", sizeof log->hostname);
	log->hostname[sizeof log->hostname - 1] = '\0';
	/* RFC 3164 HOSTNAME may not contain a domain name */
	if (format == XP_SYSLOG_RFC3164 && (p = strchr(log->hostname, '.')) != NULL)
		*p = '\0';
	pthread_mutex_unlock(&log->mutex);

	freeaddrinfo(res);
	return true;
}

void xp_syslog_close(xp_syslog_t* log)
{
	pthread_mutex_lock(&log->mutex);
	if (log->sock != INVALID_SOCKET) {
		closesocket(log->sock);
		log->sock = INVALID_SOCKET;
	}
#ifdef _WIN32
	if (log->winsock) {
		WSACleanup();
		log->winsock = false;
	}
#endif
	pthread_mutex_unlock(&log->mutex);
}

bool xp_syslog_is_open(xp_syslog_t* log)
{
	bool open;

	pthread_mutex_lock(&log->mutex);
	open = log->sock != INVALID_SOCKET;
	pthread_mutex_unlock(&log->mutex);
	return open;
}

bool xp_syslog_send(xp_syslog_t* log, int priority, const char* msg)
{
	static const char* mon[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun"
		                        , "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
	char               buf[2048];
	size_t             len;
	size_t             max;
	time_t             now;
	struct tm          tm;
	char*              p;
	bool               result;

	if (msg == NULL)
		return false;
	now = time(NULL);

	pthread_mutex_lock(&log->mutex);
	if (log->sock == INVALID_SOCKET) {
		pthread_mutex_unlock(&log->mutex);
		return false;
	}
	if ((priority & LOG_FACMASK) == 0)
		priority |= log->facility;
	priority &= (LOG_FACMASK | LOG_PRIMASK);
	if (log->format == XP_SYSLOG_RFC5424) {
		max = sizeof buf;
		if (gmtime_r(&now, &tm) == NULL)
			memset(&tm, 0, sizeof tm);
		snprintf(buf, sizeof buf, "<%d>1 %04d-%02d-%02dT%02d:%02d:%02dZ %s %s - - - "
		         , priority
		         , tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday
		         , tm.tm_hour, tm.tm_min, tm.tm_sec
		         , log->hostname, log->ident);
	} else {
		max = 1024; /* RFC 3164, section 4.1 */
		if (localtime_r(&now, &tm) == NULL)
			memset(&tm, 0, sizeof tm);
		snprintf(buf, sizeof buf, "<%d>%s %2d %02d:%02d:%02d %s %.32s: "
		         , priority
		         , mon[tm.tm_mon % 12], tm.tm_mday
		         , tm.tm_hour, tm.tm_min, tm.tm_sec
		         , log->hostname, log->ident);
	}
	len = strlen(buf);
	if (len < max - 1) {
		strlcpy(buf + len, msg, max - len);
		for (p = buf + len; *p != '\0'; p++) {
			if ((uchar)*p < ' ')
				*p = ' ';
		}
	}
	len = strlen(buf);
	result = sendto(log->sock, buf, (int)len, 0, &log->addr.addr, xp_sockaddr_len(&log->addr)) == (int)len;
	pthread_mutex_unlock(&log->mutex);
	return result;
}
