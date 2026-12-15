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

#ifndef WORDWRAP_H_
#define WORDWRAP_H_

#ifdef __cplusplus
extern "C" {
#endif

char* wordwrap(char* inbuf, int len, int oldlen, bool handle_quotes, int mode);
// The same, with each paragraph's wrapped (continuation) lines indented
char* wordwrap_indent(char* inbuf, int len, int oldlen, bool handle_quotes, int mode, int indent);
bool  ansi_is_wrappable(const char* text);

#ifdef __cplusplus
}
#endif

#endif /* Don't add anything after this line */
