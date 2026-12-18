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
// Returns the display width of the @-code at 'str' (setting *bytes to its length), or -1 if it isn't one
typedef int (*wordwrap_atcode_width_t)(void* cbdata, const char* str, size_t* bytes);
// The same, measuring each @-code by what it prints (with 'atcode_width')
char* wordwrap_atcodes(char* inbuf, int len, int oldlen, bool handle_quotes, int mode, int indent
                       , wordwrap_atcode_width_t atcode_width, void* cbdata);
bool  ansi_is_wrappable(const char* text);
// The length (in bytes) of the ANSI CSI sequence at the start of 'buf', or 0
size_t ansi_csi_len(const char* buf);

#ifdef __cplusplus
}
#endif

#endif /* Don't add anything after this line */
