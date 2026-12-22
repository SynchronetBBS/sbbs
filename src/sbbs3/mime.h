/* Synchronet MIME functions, originally written/submitted by Marc Lanctot */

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

#ifndef _MIME_H_
#define _MIME_H_

#include "xp_tls.h"

#if defined(__cplusplus)
extern "C" {
#endif

int sockprintf(SOCKET sock, const char* prot, xp_tls_t sess, const char *fmt, ...)
#if defined(__GNUC__)   // Catch printf-format errors
__attribute__ ((format (printf, 4, 5)))
#endif
;

/* mime.c */
char *  mimegetboundary(unsigned seed);  /* seed!=0 => deterministic boundary */
void    mimeheaders(SOCKET socket, const char* prot, xp_tls_t sess, char * boundary);
void    mimeblurb(SOCKET socket, const char* prot, xp_tls_t sess, char * boundary);
void    mimetextpartheader(SOCKET socket, const char* prot, xp_tls_t sess, char * boundary, const char* text_subtype, const char* charset);
bool    mimeattach(SOCKET socket, const char* prot, xp_tls_t sess, char * boundary, char * pathfile);
void    endmime(SOCKET socket, const char* prot, xp_tls_t sess, char * boundary);

#if defined(__cplusplus)
}
#endif

#endif  /* Don't add anything after this line */
