/* FidoNet packet parsing helpers (shared by SBBSecho and pktdump) */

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

#ifndef FIDOPKT_H_
#define FIDOPKT_H_

#include <stddef.h>   /* offsetof() */
#include <string.h>
#include "genwrap.h"    /* strnicmp() */
#include "xpendian.h"   /* BYTE_SWAP_16() */
#include "fidodefs.h"

/****************************************************************************/
/* Month (0-11) of a 3-letter abbreviated month name, or -1 if not one		*/
/****************************************************************************/
static inline int fidomonth(const char* str)
{
	static const char* months[] = {
		"Jan", "Feb", "Mar", "Apr", "May", "Jun",
		"Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
	};
	int i;

	for (i = 0; i < 12; i++) {
		if (strnicmp(str, months[i], 3) == 0)
			return i;
	}
	return -1;
}

/****************************************************************************/
/* Does the (not necessarily NUL-terminated) DateTime look like a date?	*/
/****************************************************************************/
static inline bool fpkdmsg_time_plausible(const char* time, size_t len)
{
	char   str[FIDO_TIME_LEN + 1];
	size_t i;

	if (len > FIDO_TIME_LEN)
		return false;
	for (i = 0; i < len && time[i] != '\0'; i++) {
		if (time[i] < ' ' || time[i] > '~')
			return false;
		str[i] = time[i];
	}
	str[i] = '\0';
	if (strchr(str, ':') == NULL)
		return false;
	for (i = 0; str[i] != '\0'; i++) {
		if (fidomonth(str + i) >= 0)
			return true;
	}
	return false;
}

/****************************************************************************/
/* FTS-0001 defines the packed message DateTime as a 20-byte NUL-terminated	*/
/* field, but not all software writes it that way:							*/
/* - Fido (and ifmail, CrashMail) treat it as a variable-length string		*/
/*   that ends at the NUL, so a shorter date is followed directly by the	*/
/*   toUserName field.														*/
/* - Some software (e.g. CNet, PyGate) writes 20 characters and no NUL.		*/
/* Given the fixed FIDO_TIME_LEN bytes already read into pkdmsg->time,		*/
/* returns how many of those bytes belong to the DateTime field (the		*/
/* caller must seek back over the rest), or 0 if the DateTime is empty or	*/
/* is non-standard and doesn't look like a date (a corrupted header).		*/
/* A field whose last byte is NUL is always treated as fixed length. #1431	*/
/* 20 characters followed by a NUL are read as an unterminated DateTime		*/
/* and an empty toUserName, not as a 21-byte variable-length DateTime: no	*/
/* software is known to write the latter.									*/
/****************************************************************************/
static inline size_t fpkdmsg_timelen(const fpkdmsg_t* pkdmsg)
{
	const char* nul;
	size_t      len;

	if (pkdmsg->time[0] == '\0')
		return 0;
	if (pkdmsg->time[FIDO_TIME_LEN - 1] == '\0')
		return FIDO_TIME_LEN;
	nul = memchr(pkdmsg->time, '\0', FIDO_TIME_LEN);
	if (nul == NULL)
		len = FIDO_TIME_LEN;   /* 20 characters, no NUL terminator */
	else
		len = (nul - pkdmsg->time) + 1;
	if (!fpkdmsg_time_plausible(pkdmsg->time, len))
		return 0;
	return len;
}

/****************************************************************************/
/* Copy the first 'len' bytes of a DateTime (from fpkdmsg_timelen()) to		*/
/* 'dest' (FIDO_TIME_LEN bytes) as a NUL-terminated, NUL-padded string.		*/
/* A 20-character DateTime doesn't fit, so it is rewritten in the standard	*/
/* "DD Mon YY  HH:MM:SS" form when it parses as that (e.g. CNet's			*/
/* "15 Dec 125  18:01:00"), else trailing spaces are removed and the rest	*/
/* truncated. 'dest' may be 'time'.											*/
/****************************************************************************/
static inline void fpkdmsg_time_normalize(const char* time, size_t len, char* dest)
{
	char   str[FIDO_TIME_LEN + 1];
	char   month[4] = "";
	int    day, year, hour, min, sec;
	size_t i;

	if (len > FIDO_TIME_LEN)
		len = FIDO_TIME_LEN;
	memcpy(str, time, len);
	str[len] = '\0';
	memset(dest, 0, FIDO_TIME_LEN);
	if (strlen(str) >= FIDO_TIME_LEN
	    && sscanf(str, "%d %3s %d %d:%d:%d", &day, month, &year, &hour, &min, &sec) == 6
	    && fidomonth(month) >= 0
	    && day >= 1 && day <= 31 && year >= 0
	    && hour >= 0 && hour <= 23 && min >= 0 && min <= 59 && sec >= 0 && sec <= 59) {
		snprintf(dest, FIDO_TIME_LEN, "%02u %.3s %02u  %02u:%02u:%02u"
		         , (unsigned)day % 100, month, (unsigned)year % 100
		         , (unsigned)hour % 100, (unsigned)min % 100, (unsigned)sec % 100);
		return;
	}
	i = strlen(str);
	while (i > 0 && str[i - 1] == ' ')
		str[--i] = '\0';
	memcpy(dest, str, i < FIDO_TIME_LEN ? i : FIDO_TIME_LEN - 1);
}

/****************************************************************************/
/* Does the packet header have a valid FSC-0039 capability word that		*/
/* indicates Type-2+ support?  Bit 15 (RFC-822 bundles) is not compared,	*/
/* per FSC-0039.004. #1434													*/
/****************************************************************************/
static inline bool fpkthdr_cw_type2plus(const fpkthdr_t* hdr)
{
	return (hdr->type2plus.cword & 0x7fff) == (BYTE_SWAP_16(hdr->type2plus.cwcopy) & 0x7fff)
	       && (hdr->type2plus.cword & 1);
}

/* FSC-0045 stores the origin domain over both Type-2+ capability words.
 * Check its subversion and zero-filled reserved bytes first. These bytes
 * include the day of the month (1-31) in the other Type-2 formats. */
static inline enum pkt_type fpkthdr_type(const fpkthdr_t* hdr)
{
	static const uint8_t zeros[sizeof(hdr->type2_2.reserved)] = {0};

	if (hdr->type2.pkttype != 2)
		return PKT_TYPES_SUPPORTED;
	if (hdr->type2_2.subversion == 2 && memcmp(hdr->type2_2.reserved, zeros, sizeof zeros) == 0)
		return PKT_TYPE_2_2;
	if (fpkthdr_cw_type2plus(hdr))
		return hdr->type2plus.auxnet ? PKT_TYPE_2_PLUS : PKT_TYPE_2_EXT;
	return PKT_TYPE_2;
}

#endif  /* Don't add anything after this line */
