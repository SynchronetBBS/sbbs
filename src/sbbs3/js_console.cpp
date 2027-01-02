/* Synchronet JavaScript "Console" Object */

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
#include "atcode_format.h"
#include "jsdocreg.h"

#ifdef BUILD_JSDOCS
static const char js_console_desc[] = "Controls the remote terminal";
#endif
#include "js_request.h"
#include "termaudio.h"
#include "str_util.h"  /* utf8_to_cp437_inplace, for js_simulate_type */


#ifdef JAVASCRIPT

/*****************************/
/* Console Object Properites */
/*****************************/
enum {
	CON_PROP_STATUS
	, CON_PROP_MOUSE_MODE
	, CON_PROP_LNCNTR
	, CON_PROP_COLUMN
	, CON_PROP_LASTLINELEN
	, CON_PROP_LINE_DELAY
	, CON_PROP_ATTR
	, CON_PROP_TOS
	, CON_PROP_ROW
	, CON_PROP_ROWS
	, CON_PROP_COLUMNS
	, CON_PROP_TABSTOP
	, CON_PROP_AUTOTERM
	, CON_PROP_TERMINAL
	, CON_PROP_TERM_TYPE
	, CON_PROP_CHARSET
	, CON_PROP_UNICODE_ZEROWIDTH
	, CON_PROP_CTERM_VERSION
	, CON_PROP_CTERM_FORK
	, CON_PROP_AUDIO_FILES
	, CON_PROP_SIXEL
	, CON_PROP_MOUSE_DETECTED
	, CON_PROP_LOGIN_MOUSE
	, CON_PROP_COLORS
	, CON_PROP_PALETTE
	, CON_PROP_SCREEN_COLORS
	, CON_PROP_KEY_CLICKED
	, CON_PROP_PPM
	, CON_PROP_JXL
	, CON_PROP_MIDI
	, CON_PROP_CAN_MOVE
	, CON_PROP_WORDWRAP
	, CON_PROP_QUESTION
	, CON_PROP_MAX_GETKEY_INACTIVITY
	, CON_PROP_GETKEY_INACTIVITY_WARN
	, CON_PROP_LAST_GETKEY_ACTIVITY          /* User inactivity timeout reference */
	, CON_PROP_MAX_SOCKET_INACTIVITY
	, CON_PROP_TIMELEFT_WARN     /* low timeleft warning counter */
	, CON_PROP_ABORTED
	, CON_PROP_ABORTABLE
	, CON_PROP_TELNET_MODE
	, CON_PROP_GETSTR_OFFSET
	, CON_PROP_CTRLKEY_PASSTHRU
	, CON_PROP_OPTIMIZE_GOTOXY
	, CON_PROP_USELECT_TITLE
	, CON_PROP_USELECT_COUNT
	/* read only */
	, CON_PROP_INBUF_LEVEL
	, CON_PROP_INBUF_SPACE
	, CON_PROP_OUTBUF_LEVEL
	, CON_PROP_OUTBUF_SPACE
	, CON_PROP_KEYBUF_LEVEL
	, CON_PROP_KEYBUF_SPACE
	, CON_PROP_YES_KEY
	, CON_PROP_NO_KEY
	, CON_PROP_QUIT_KEY
	, CON_PROP_ALL_KEY
	, CON_PROP_LIST_KEY
	, CON_PROP_NEXT_KEY
	, CON_PROP_PREV_KEY
	, CON_PROP_UPLOAD_KEY
	, CON_PROP_DOWNLOAD_KEY
	, CON_PROP_CONFIGURE_KEY
	, CON_PROP_SELECT_KEY
	, CON_PROP_POINTERS_KEY
	, CON_PROP_CMD_KEYS
	, CON_PROP_BAR_ATTR
	, CON_PROP_BAR_HOT_ATTR
	, CON_PROP_BAR_DEFAULT
	, CON_PROP_GLINT_ATTR

	, CON_PROP_OUTPUT_RATE
};

extern JSClass js_console_class;
static JSString* js_key_str(JSContext* cx, char key)
{
	return JS_NewStringCopyN(cx, &key, key == 0 ? 0 : 1);
}

static JSBool js_console_get(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	jsval     idval;
	int32     val;
	jsint     tiny;
	JSString* js_str = NULL;
	sbbs_t*   sbbs;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, obj, &js_console_class)) == NULL)
		return JS_FALSE;

	JS_IdToValue(cx, id, &idval);
	tiny = JSVAL_TO_INT(idval);

	switch (tiny) {
		case CON_PROP_STATUS:
			val = sbbs->console;
			break;
		case CON_PROP_MOUSE_MODE:
			val = sbbs->term->mouse_mode;
			break;
		case CON_PROP_LNCNTR:
			val = sbbs->term->lncntr;
			break;
		case CON_PROP_COLUMN:
			val = sbbs->term->column;
			break;
		case CON_PROP_LASTLINELEN:
			val = sbbs->term->lastcrcol;
			break;
		case CON_PROP_LINE_DELAY:
			val = sbbs->line_delay;
			break;
		case CON_PROP_ATTR:
			val = sbbs->curatr;
			break;
		case CON_PROP_TOS:
			val = sbbs->term->row == 0;
			break;
		case CON_PROP_ROW:
			val = sbbs->term->row;
			break;
		case CON_PROP_ROWS:
			val = sbbs->term->rows;
			break;
		case CON_PROP_COLUMNS:
			val = sbbs->term->cols;
			break;
		case CON_PROP_TABSTOP:
			val = sbbs->term->tabstop;
			break;
		case CON_PROP_AUTOTERM:
			val = sbbs->autoterm;
			break;
		case CON_PROP_TERMINAL:
			if ((js_str = JS_NewStringCopyZ(cx, sbbs->terminal)) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_TERM_TYPE:
			if ((js_str = JS_NewStringCopyZ(cx, sbbs->term_type())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_CHARSET:
			if ((js_str = JS_NewStringCopyZ(cx, sbbs->term->charset_str())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_UNICODE_ZEROWIDTH:
			val = sbbs->unicode_zerowidth;
			break;
		case CON_PROP_CTERM_VERSION:
			val = sbbs->term->cterm_version;
			break;
		case CON_PROP_CTERM_FORK:
			val = sbbs->term->cterm_fork;
			break;
		case CON_PROP_AUDIO_FILES:
			*vp = BOOLEAN_TO_JSVAL(sbbs->term->audio_files);
			return JS_TRUE;
		case CON_PROP_KEY_CLICKED:
			*vp = BOOLEAN_TO_JSVAL(sbbs->term->click_sounded);
			return JS_TRUE;
		case CON_PROP_PALETTE:
			*vp = BOOLEAN_TO_JSVAL(sbbs->term->palette);
			return JS_TRUE;
		case CON_PROP_SCREEN_COLORS:
			*vp = UINT_TO_JSVAL(sbbs->term->colors_used());
			return JS_TRUE;
		case CON_PROP_COLORS:
			*vp = UINT_TO_JSVAL(sbbs->term->colors);
			return JS_TRUE;
		case CON_PROP_MOUSE_DETECTED:
			*vp = INT_TO_JSVAL(sbbs->mouse_detected);
			return JS_TRUE;
		case CON_PROP_LOGIN_MOUSE:
			*vp = BOOLEAN_TO_JSVAL(sbbs->login_mouse);
			return JS_TRUE;
		case CON_PROP_SIXEL:
			*vp = BOOLEAN_TO_JSVAL(sbbs->term->sixel);
			return JS_TRUE;
		case CON_PROP_PPM:
			*vp = BOOLEAN_TO_JSVAL(sbbs->term->ppm);
			return JS_TRUE;
		case CON_PROP_JXL:
			*vp = BOOLEAN_TO_JSVAL(sbbs->term->jxl);
			return JS_TRUE;
		case CON_PROP_MIDI:
			*vp = BOOLEAN_TO_JSVAL(sbbs->term_midi());
			return JS_TRUE;
		case CON_PROP_CAN_MOVE:
			*vp = BOOLEAN_TO_JSVAL(sbbs->term->can_move());
			return JS_TRUE;
		case CON_PROP_MAX_GETKEY_INACTIVITY:
			val = sbbs->cfg.max_getkey_inactivity;
			break;
		case CON_PROP_GETKEY_INACTIVITY_WARN:
			val = (int32)(sbbs->cfg.max_getkey_inactivity * (sbbs->cfg.inactivity_warn / 100.0));
			break;
		case CON_PROP_LAST_GETKEY_ACTIVITY:
			val = (int32)sbbs->getkey_last_activity;
			break;
		case CON_PROP_MAX_SOCKET_INACTIVITY:
			val = sbbs->max_socket_inactivity;
			break;
		case CON_PROP_TIMELEFT_WARN:
			val = sbbs->timeleft_warn;
			break;
		case CON_PROP_ABORTED:
			*vp = BOOLEAN_TO_JSVAL(INT_TO_BOOL(sbbs->sys_status & SS_ABORT));
			return JS_TRUE;
		case CON_PROP_ABORTABLE:
			*vp = BOOLEAN_TO_JSVAL(INT_TO_BOOL(sbbs->rio_abortable));
			return JS_TRUE;
		case CON_PROP_TELNET_MODE:
			val = sbbs->telnet_mode();
			break;
		case CON_PROP_GETSTR_OFFSET:
			val = sbbs->getstr_offset;
			break;
		case CON_PROP_WORDWRAP:
			if ((js_str = JS_NewStringCopyZ(cx, sbbs->wordwrap)) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_QUESTION:
			if ((js_str = JS_NewStringCopyZ(cx, sbbs->question)) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_CTRLKEY_PASSTHRU:
			val = sbbs->cfg.ctrlkey_passthru;
			break;
		case CON_PROP_INBUF_LEVEL:
			val = RingBufFull(&sbbs->inbuf);
			break;
		case CON_PROP_INBUF_SPACE:
			val = RingBufFree(&sbbs->inbuf);
			break;
		case CON_PROP_OUTBUF_LEVEL:
			val = RingBufFull(&sbbs->outbuf);
			break;
		case CON_PROP_OUTBUF_SPACE:
			val = RingBufFree(&sbbs->outbuf);
			break;
		case CON_PROP_OUTPUT_RATE:
			val = sbbs->term->cur_output_rate;
			break;
		case CON_PROP_BAR_ATTR:
			val = sbbs->term->bar_attr;
			break;
		case CON_PROP_BAR_HOT_ATTR:
			val = sbbs->term->bar_hot_attr;
			break;
		case CON_PROP_BAR_DEFAULT:
			if ((js_str = JS_NewStringCopyZ(cx, sbbs->term->bar_default.c_str())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_GLINT_ATTR:
			val = sbbs->cfg.color[clr_glint];
			break;
		case CON_PROP_KEYBUF_LEVEL:
			val = sbbs->keybuf_level();
			break;
		case CON_PROP_KEYBUF_SPACE:
			val = sbbs->keybuf_space();
			break;
		case CON_PROP_OPTIMIZE_GOTOXY:
			val = sbbs->term->optimize_gotoxy;
			break;
		case CON_PROP_USELECT_TITLE:
			if ((js_str = JS_NewStringCopyZ(cx, sbbs->uselect_title.c_str())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_USELECT_COUNT:
			val = sbbs->uselect_items.size();
			break;

		case CON_PROP_YES_KEY:
			if ((js_str = js_key_str(cx, sbbs->yes_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_NO_KEY:
			if ((js_str = js_key_str(cx, sbbs->no_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_QUIT_KEY:
			if ((js_str = js_key_str(cx, sbbs->quit_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_ALL_KEY:
			if ((js_str = js_key_str(cx, sbbs->all_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_LIST_KEY:
			if ((js_str = js_key_str(cx, sbbs->list_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_NEXT_KEY:
			if ((js_str = js_key_str(cx, sbbs->next_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_PREV_KEY:
			if ((js_str = js_key_str(cx, sbbs->prev_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_UPLOAD_KEY:
			if ((js_str = js_key_str(cx, sbbs->upload_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_DOWNLOAD_KEY:
			if ((js_str = js_key_str(cx, sbbs->download_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_CONFIGURE_KEY:
			if ((js_str = js_key_str(cx, sbbs->configure_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_SELECT_KEY:
			if ((js_str = js_key_str(cx, sbbs->select_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_POINTERS_KEY:
			if ((js_str = js_key_str(cx, sbbs->pointers_key())) == NULL)
				return JS_FALSE;
			break;
		case CON_PROP_CMD_KEYS:
			if ((js_str = JS_NewStringCopyZ(cx, sbbs->cmd_keys())) == NULL)
				return JS_FALSE;
			break;

		default:
			return JS_TRUE;
	}

	if (js_str != NULL)
		*vp = STRING_TO_JSVAL(js_str);
	else
		*vp = INT_TO_JSVAL(val);

	return JS_TRUE;
}

static JSBool js_console_set(JSContext *cx, JSObject *obj, jsid id, JSBool strict, jsval *vp)
{
	jsval      idval;
	int32      val = 0;
	jsint      tiny;
	sbbs_t*    sbbs;
	JSString*  str;
	jsrefcount rc;
	char *     sval;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, obj, &js_console_class)) == NULL)
		return JS_FALSE;

	JS_IdToValue(cx, id, &idval);
	tiny = JSVAL_TO_INT(idval);

	if (JSVAL_IS_NUMBER(*vp) || JSVAL_IS_BOOLEAN(*vp)) {
		if (!JS_ValueToInt32(cx, *vp, &val))
			return JS_FALSE;
	}

	switch (tiny) {
		case CON_PROP_STATUS:
			sbbs->console = val;
			break;
		case CON_PROP_MOUSE_MODE:
			if (*vp == JSVAL_TRUE)
				val = MOUSE_MODE_ON;
			sbbs->term->set_mouse(val);
			break;
		case CON_PROP_LOGIN_MOUSE:
			sbbs->login_mouse = val != 0;
			sbbs->term->update_mouse_support();
			break;
		case CON_PROP_LNCNTR:
			sbbs->term->lncntr = val;
			break;
		case CON_PROP_COLUMN:
			sbbs->term->gotox(val);
			break;
		case CON_PROP_LASTLINELEN:
			sbbs->term->lastcrcol = val;
			break;
		case CON_PROP_LINE_DELAY:
			sbbs->line_delay = val;
			break;
		case CON_PROP_ATTR:
			if (JSVAL_IS_STRING(*vp)) {
				JSVALUE_TO_MSTRING(cx, *vp, sval, NULL);
				if (sval == NULL)
					break;
				val = strtoattr(&sbbs->cfg, sval, /* endptr: */ NULL);
				free(sval);
			}
			rc = JS_SUSPENDREQUEST(cx);
			sbbs->attr(val);
			JS_RESUMEREQUEST(cx, rc);
			break;
		case CON_PROP_ROW:
			if (val >= 0 && val < TERM_ROWS_MAX)
				sbbs->term->gotoy(val);
			break;
		case CON_PROP_ROWS:
			if (val >= TERM_ROWS_MIN && val <= TERM_ROWS_MAX)
				sbbs->term->rows = val;
			break;
		case CON_PROP_COLUMNS:
			if (val >= TERM_COLS_MIN && val <= TERM_COLS_MAX)
				sbbs->term->cols = val;
			break;
		case CON_PROP_TABSTOP:
			sbbs->term->tabstop = val;
			break;
		case CON_PROP_AUTOTERM:
			sbbs->autoterm = val;
			update_terminal(sbbs);
			break;
		case CON_PROP_UNICODE_ZEROWIDTH:
			sbbs->unicode_zerowidth = val;
			break;
		case CON_PROP_TERMINAL:
			JSVALUE_TO_MSTRING(cx, *vp, sval, NULL);
			if (sval == NULL)
				break;
			SAFECOPY(sbbs->terminal, sval);
			free(sval);
			break;
		case CON_PROP_CTERM_VERSION:
			sbbs->term->cterm_version = val;
			break;
		case CON_PROP_CTERM_FORK:
			sbbs->term->cterm_fork = val;
			break;
		case CON_PROP_MAX_GETKEY_INACTIVITY:
			sbbs->cfg.max_getkey_inactivity = (uint16_t)val;
			break;
		case CON_PROP_LAST_GETKEY_ACTIVITY:
			sbbs->getkey_last_activity = val;
			break;
		case CON_PROP_MAX_SOCKET_INACTIVITY:
			sbbs->max_socket_inactivity = val;
			break;
		case CON_PROP_TIMELEFT_WARN:
			sbbs->timeleft_warn = val;
			break;
		case CON_PROP_ABORTED:
			if (val)
				sbbs->sys_status |= SS_ABORT;
			else
				sbbs->clearabort();
			break;
		case CON_PROP_ABORTABLE:
			sbbs->rio_abortable = val
			    ? true:false; // This is a dumb bool conversion to make BC++ happy
			break;
		case CON_PROP_GETSTR_OFFSET:
			sbbs->getstr_offset = val;
			break;
		case CON_PROP_CMD_KEYS:
			JSVALUE_TO_MSTRING(cx, *vp, sval, NULL);
			if (sval == NULL)
				break;
			sbbs->set_cmd_keys(sval);
			free(sval);
			break;
		case CON_PROP_QUESTION:
			JSVALUE_TO_MSTRING(cx, *vp, sval, NULL);
			if (sval == NULL)
				break;
			SAFECOPY(sbbs->question, sval);
			free(sval);
			break;
		case CON_PROP_CTRLKEY_PASSTHRU:
			if (JSVAL_IS_STRING(*vp)) {
				char *s;

				if ((str = JS_ValueToString(cx, *vp)) == NULL)
					break;
				JSSTRING_TO_MSTRING(cx, str, s, NULL);
				if (s == NULL)
					break;
				val = str_to_bits(sbbs->cfg.ctrlkey_passthru, s);
				free(s);
			}
			sbbs->cfg.ctrlkey_passthru = val;
			break;
		case CON_PROP_OUTPUT_RATE:
			sbbs->term->set_output_rate((enum output_rate)val);
			break;
		case CON_PROP_OPTIMIZE_GOTOXY:
			sbbs->term->optimize_gotoxy = val;
			break;
		case CON_PROP_USELECT_TITLE:
			JSVALUE_TO_MSTRING(cx, *vp, sval, NULL);
			if (sval == NULL)
				break;
			sbbs->uselect_title = sval;
			free(sval);
			break;
		case CON_PROP_USELECT_COUNT:
			if ((unsigned)val < sbbs->uselect_items.size())
				sbbs->uselect_items.resize(val);
			break;

		default:
			return JS_TRUE;
	}

	return JS_TRUE;
}

#define CON_PROP_FLAGS JSPROP_ENUMERATE

static jsSyncPropertySpec js_console_properties[] = {
/*		 name				,tinyid						,flags			,ver	*/

	{   "status", CON_PROP_STATUS, CON_PROP_FLAGS, 310
		, JSDOCSTR("Status bit-field (see `CON_*` in `sbbsdefs.js` for bit definitions)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "mouse_mode", CON_PROP_MOUSE_MODE, CON_PROP_FLAGS, 31800
		, JSDOCSTR("Mouse mode bit-field (see `MOUSE_MODE_*` in `sbbsdefs.js` for bit definitions, set to "
		    "`true` for default enabled mode, `false` to disable)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "line_counter", CON_PROP_LNCNTR, CON_PROP_FLAGS, 310
		, JSDOCSTR("Current 0-based line counter (used for automatic screen pause)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "current_row", CON_PROP_ROW, CON_PROP_FLAGS, 31800
		, JSDOCSTR("Current 0-based row position, set to move cursor") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "current_column", CON_PROP_COLUMN, CON_PROP_FLAGS, 315
		, JSDOCSTR("Current 0-based column position, set to move cursor") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "last_line_length", CON_PROP_LASTLINELEN, CON_PROP_FLAGS, 317
		, JSDOCSTR("Column the cursor was on when last CR was sent to terminal or the line wrapped") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "line_delay", CON_PROP_LINE_DELAY, CON_PROP_FLAGS, 320
		, JSDOCSTR("Duration of delay (in milliseconds) before each line-feed character is sent to the terminal") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "attributes", CON_PROP_ATTR, CON_PROP_FLAGS, 310
		, JSDOCSTR("Current display attributes (set with number or string value)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "top_of_screen", CON_PROP_TOS, JSPROP_ENUMERATE | JSPROP_READONLY, 310
		, JSDOCSTR("`true` if the terminal cursor is already at the top of the screen") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "screen_rows", CON_PROP_ROWS, CON_PROP_FLAGS, 310
		, JSDOCSTR("Number of remote terminal screen rows (in lines)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "screen_columns", CON_PROP_COLUMNS, CON_PROP_FLAGS, 311
		, JSDOCSTR("Number of remote terminal screen columns (in character cells)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "tabstop", CON_PROP_TABSTOP, CON_PROP_FLAGS, 31700
		, JSDOCSTR("Current tab stop interval (tab size), in columns") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "autoterm", CON_PROP_AUTOTERM, CON_PROP_FLAGS, 310
		, JSDOCSTR("Bit-field of automatically detected terminal settings (see `USER_*` in `sbbsdefs.js` for "
		    "bit definitions)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "terminal", CON_PROP_TERMINAL, CON_PROP_FLAGS, 311
		, JSDOCSTR("Terminal type description, possibly supplied by client (e.g. 'ANSI')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "type", CON_PROP_TERM_TYPE, JSPROP_ENUMERATE | JSPROP_READONLY, 31702
		, JSDOCSTR("Terminal type (i.e. 'ANSI', 'RIP', 'PETSCII', or 'DUMB')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "charset", CON_PROP_CHARSET, JSPROP_ENUMERATE | JSPROP_READONLY, 31702
		, JSDOCSTR("Terminal character set (i.e. 'UTF-8', 'CP437', 'CBM-ASCII', or 'US-ASCII')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "unicode_zerowidth", CON_PROP_UNICODE_ZEROWIDTH, CON_PROP_FLAGS, 320
		, JSDOCSTR("Detected width of 'ZERO-WIDTH' UNICODE characters, in columns (either 0 or 1)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "cterm_version", CON_PROP_CTERM_VERSION, CON_PROP_FLAGS, 317
		, JSDOCSTR("Detected CTerm (SyncTERM) version as an integer > 1000 where major version is "
		    "cterm_version / 1000 and minor version is cterm_version % 1000 (for a forked CTerm, this "
		    "is the version of CTerm it was forked from; see `cterm_fork`)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "cterm_fork", CON_PROP_CTERM_FORK, CON_PROP_FLAGS, 322
		, JSDOCSTR("Detected CTerm fork revision: the third component of a forked CTerm's version report (e.g. 4 for a reported version of 1.332.4), or 0 if the terminal is not a CTerm fork") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "audio_files", CON_PROP_AUDIO_FILES, JSPROP_ENUMERATE | JSPROP_READONLY, 322
		, JSDOCSTR("Terminal can decode audio files (libsndfile present in the client)") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "key_clicked", CON_PROP_KEY_CLICKED, JSPROP_ENUMERATE | JSPROP_READONLY, 322
		, JSDOCSTR("The last key read was input by a mouse click on a hot-spot (which played the `LightbarChooseSound` text string's sound)") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "colors", CON_PROP_COLORS, JSPROP_ENUMERATE | JSPROP_READONLY, 322
		, JSDOCSTR("Number of colors the terminal was detected, during logon terminal detection, to support: "
		    "`16` (the default, not detected), `256` (SGR `38;5` and `48;5`) or `16777216` (24-bit color: SGR `38;2` and `48;2` too)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "palette", CON_PROP_PALETTE, JSPROP_ENUMERATE | JSPROP_READONLY, 322
		, JSDOCSTR("The terminal's palette of 16 colors can be changed, for `fade_in()` and `fade_out()`") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "screen_colors", CON_PROP_SCREEN_COLORS, JSPROP_ENUMERATE | JSPROP_READONLY, 322
		, JSDOCSTR("The colors on the screen: bit *N* is set when attribute color *N* (0-15, e.g. `YELLOW`) has been "
		           "displayed, as a foreground or background color, on a row that hasn't since been cleared "
		           "or scrolled off the screen") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "mouse_detected", CON_PROP_MOUSE_DETECTED, JSPROP_ENUMERATE | JSPROP_READONLY, 322
		, JSDOCSTR("Terminal's reply, during logon terminal detection, to a query of its mouse tracking mode support: "
		    "`1` (supported), `0` (not supported) or `-1` (no reply). With auto-detection, mouse reporting is used "
		    "only if the user allows it (`USER_MOUSE`) and this isn't `0`") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "login_mouse", CON_PROP_LOGIN_MOUSE, CON_PROP_FLAGS, 322
		, JSDOCSTR("Use the mouse before a user has logged in, if the terminal reported support for it (`mouse_detected` is `1`). "
		    "`true` at the start of each call; set to `false` (as the `@MOUSE:OFF@` code does before login) to turn it off until login, "
		    "when the user's own setting (`USER_MOUSE`) applies") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "sixel", CON_PROP_SIXEL, JSPROP_ENUMERATE | JSPROP_READONLY, 322
		, JSDOCSTR("Terminal reported Sixel graphics support (attribute 4 in its device attributes or CTerm device attributes reply) during logon terminal detection") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "ppm", CON_PROP_PPM, JSPROP_ENUMERATE | JSPROP_READONLY, 322
		, JSDOCSTR("Terminal can display PPM images using SyncTERM's APC commands (CTerm 1.316 or later with pixel operations)") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "jxl", CON_PROP_JXL, JSPROP_ENUMERATE | JSPROP_READONLY, 322
		, JSDOCSTR("Terminal can display JPEG XL images using SyncTERM's APC commands, as reported during logon terminal detection") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "midi", CON_PROP_MIDI, JSPROP_ENUMERATE | JSPROP_READONLY, 322
		, JSDOCSTR("Terminal can play MIDI files using SyncTERM's APC audio commands (a MIDI backend is selected in the terminal). The terminal (CTerm 1.333 or later) is asked the first time this is read, or the `MIDI` ARS keyword is checked, in a session") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "can_move", CON_PROP_CAN_MOVE, JSPROP_ENUMERATE | JSPROP_READONLY, 322
		, JSDOCSTR("Terminal can position the cursor (e.g. an ANSI or PETSCII terminal), so a script can redraw "
		    "part of the screen in place. Check this, rather than the `USER_ANSI` and `USER_PETSCII` bits, before "
		    "moving the cursor") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "max_getkey_inactivity", CON_PROP_MAX_GETKEY_INACTIVITY, CON_PROP_FLAGS, 320
		, JSDOCSTR("Number of seconds before disconnection due to user/keyboard inactivity (in getkey/getstr)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "inactivity_hangup", CON_PROP_MAX_GETKEY_INACTIVITY, 0, 31401, NULL JSDOCTYPE(JSDOC_TYPE_NUMBER)},                  // alias
	{   "getkey_inactivity_warning", CON_PROP_GETKEY_INACTIVITY_WARN, JSPROP_ENUMERATE | JSPROP_READONLY, 32002
		, JSDOCSTR("Number of seconds before warning the user of pending disconnection due to user/keyboard inactivity (or 0 if disabled)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "inactivity_warning", CON_PROP_GETKEY_INACTIVITY_WARN, 0, 32002, NULL JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "last_getkey_activity", CON_PROP_LAST_GETKEY_ACTIVITY, CON_PROP_FLAGS, 320
		, JSDOCSTR("User/keyboard inactivity timeout reference value (time_t format)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "timeout", CON_PROP_LAST_GETKEY_ACTIVITY, 0, 310, NULL JSDOCTYPE(JSDOC_TYPE_NUMBER)},                               // alias
	{   "max_socket_inactivity", CON_PROP_MAX_SOCKET_INACTIVITY, CON_PROP_FLAGS, 320
		, JSDOCSTR("Number of seconds before disconnection due to socket inactivity (in input_thread)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "timeleft_warning", CON_PROP_TIMELEFT_WARN, CON_PROP_FLAGS, 310
		, JSDOCSTR("Number of low time-left (5 or fewer minutes remaining) warnings displayed to user") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "aborted", CON_PROP_ABORTED, CON_PROP_FLAGS, 310
		, JSDOCSTR("Input/output has been aborted") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "abortable", CON_PROP_ABORTABLE, CON_PROP_FLAGS, 310
		, JSDOCSTR("Remote output can be asynchronously aborted with Ctrl-C") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "telnet_mode", CON_PROP_TELNET_MODE, CON_PROP_FLAGS | JSPROP_READONLY, 310
		, JSDOCSTR("Current Telnet mode bit-field (see `TELNET_MODE_*` in `sbbsdefs.js` for bit definitions)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "wordwrap", CON_PROP_WORDWRAP, JSPROP_ENUMERATE | JSPROP_READONLY, 310
		, JSDOCSTR("Word-wrap buffer (used by getstr)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "question", CON_PROP_QUESTION, CON_PROP_FLAGS, 310
		, JSDOCSTR("Current yes/no question (set by yesno and noyes)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "getstr_offset", CON_PROP_GETSTR_OFFSET, CON_PROP_FLAGS, 311
		, JSDOCSTR("Cursor position offset for use with `getstr(K_USEOFFSET)`") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "ctrlkey_passthru", CON_PROP_CTRLKEY_PASSTHRU, CON_PROP_FLAGS, 310
		, JSDOCSTR("Control key pass-through bit-mask, set bits represent control key combinations *not* "
		    "handled by `inkey()` method.\\\n This may optionally be specified as a string of "
		    "characters. The format of this string is [+-][@-_].\\\n"
		    "If neither plus nor minus is the first character, the value will be replaced by one "
		    "constructed from the string.\\\nA + indicates that characters following will be added to "
		    "the set, and a - indicates they should be removed.\\\n"
		    "ex: `console.ctrlkey_passthru=\"-UP+AB\"` will clear CTRL-U and CTRL-P and set CTRL-A and "
		    "CTRL-B.") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "optimize_gotoxy", CON_PROP_OPTIMIZE_GOTOXY, CON_PROP_FLAGS, 321
		, JSDOCSTR("Set to `true` to avoid sending redundant cursor position changes to the terminal") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "uselect_title", CON_PROP_USELECT_TITLE, CON_PROP_FLAGS, 321
		, JSDOCSTR("Title to display in user selection prompts (via `uselect()`)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "uselect_count", CON_PROP_USELECT_COUNT, CON_PROP_FLAGS, 321
		, JSDOCSTR("Number of items currently enqueued for a user selection prompt (via `uselect()`) - Can be "
		           "decreased only") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "input_buffer_level", CON_PROP_INBUF_LEVEL, JSPROP_ENUMERATE | JSPROP_READONLY, 312
		, JSDOCSTR("Number of bytes currently in the input buffer (from the remote client)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "input_buffer_space", CON_PROP_INBUF_SPACE, JSPROP_ENUMERATE | JSPROP_READONLY, 312
		, JSDOCSTR("Number of bytes available in the input buffer") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "output_buffer_level", CON_PROP_OUTBUF_LEVEL, JSPROP_ENUMERATE | JSPROP_READONLY, 312
		, JSDOCSTR("Number of bytes currently in the output buffer (from the local server)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "output_buffer_space", CON_PROP_OUTBUF_SPACE, JSPROP_ENUMERATE | JSPROP_READONLY, 312
		, JSDOCSTR("Number of bytes available in the output buffer") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "output_rate", CON_PROP_OUTPUT_RATE, JSPROP_ENUMERATE, 31702
		, JSDOCSTR("Emulated serial data output rate, in bits-per-second (0 = unlimited)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "keyboard_buffer_level", CON_PROP_KEYBUF_LEVEL, JSPROP_ENUMERATE | JSPROP_READONLY, 31800
		, JSDOCSTR("Number of characters currently in the keyboard input buffer (from `ungetkeys`)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "keyboard_buffer_space", CON_PROP_KEYBUF_SPACE, JSPROP_ENUMERATE | JSPROP_READONLY, 31800
		, JSDOCSTR("Number of character spaces available in the keyboard input buffer") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "yes_key", CON_PROP_YES_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32000
		, JSDOCSTR("Key associated with a positive acknowledgment (e.g. 'Y')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "no_key", CON_PROP_NO_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32000
		, JSDOCSTR("Key associated with a negative acknowledgment (e.g. 'N')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "quit_key", CON_PROP_QUIT_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32000
		, JSDOCSTR("Key associated with a exiting a menu (e.g. 'Q', or an empty string when `cmd_keys` leaves "
		           "none)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "all_key", CON_PROP_ALL_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32000
		, JSDOCSTR("Key associated with selecting all available options (e.g. 'A')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "list_key", CON_PROP_LIST_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32000
		, JSDOCSTR("Key associated with listing all available options (e.g. 'L')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "next_key", CON_PROP_NEXT_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32000
		, JSDOCSTR("Key associated with selecting next available option (e.g. 'N')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "prev_key", CON_PROP_PREV_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32000
		, JSDOCSTR("Key associated with selecting previous available option (e.g. 'P')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "upload_key", CON_PROP_UPLOAD_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32200
		, JSDOCSTR("Key associated with uploading (e.g. 'U')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "download_key", CON_PROP_DOWNLOAD_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32200
		, JSDOCSTR("Key associated with downloading (e.g. 'D')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "configure_key", CON_PROP_CONFIGURE_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32200
		, JSDOCSTR("Key associated with configuring (e.g. 'C')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "select_key", CON_PROP_SELECT_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32200
		, JSDOCSTR("Key associated with selecting (e.g. 'S')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "pointers_key", CON_PROP_POINTERS_KEY, JSPROP_ENUMERATE | JSPROP_READONLY, 32200
		, JSDOCSTR("Key associated with (message) pointers (e.g. 'P')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "cmd_keys", CON_PROP_CMD_KEYS, JSPROP_ENUMERATE, 32200
		, JSDOCSTR("Command keys of the current prompt or menu: while set, `quit_key` (and the `QUITCHAR` "
		    "@-code and `~@Quit@` mnemonic) is the first letter of the Quit text unless that is one of "
		    "these keys, then 'Q', then an empty string when 'Q' is also one. Set to an empty string "
		    "when done.") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "bar_attr", CON_PROP_BAR_ATTR, JSPROP_ENUMERATE | JSPROP_READONLY, 32200
		, JSDOCSTR("Attribute for the selected lightbar, as set by an `@BARATTR@` code in the last-displayed "
		    "file (0 = not specified)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "bar_hot_attr", CON_PROP_BAR_HOT_ATTR, JSPROP_ENUMERATE | JSPROP_READONLY, 32200
		, JSDOCSTR("Attribute (foreground) for the command key of each lightbar, as set by an "
		    "`@BARATTR:attr:key-attr@` code in the last-displayed file (0 = not specified)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "bar_default", CON_PROP_BAR_DEFAULT, JSPROP_ENUMERATE | JSPROP_READONLY, 32200
		, JSDOCSTR("Command of the lightbar to select first, as set by an `@BARDEFAULT:cmd@` code in the "
		    "last-displayed file (empty = not specified)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "glint_attr", CON_PROP_GLINT_ATTR, JSPROP_ENUMERATE | JSPROP_READONLY, 32200
		, JSDOCSTR("Color of the glint on a selected lightbar, the `glint` value in `attr.ini` "
		    "(0 = no glint on lightbars)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};

#ifdef BUILD_JSDOCS
static jsSyncPropertySpec js_console_doc_properties[] = {
/*		 name,				tinyid,	flags,					ver	*/
	{   "color_list",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	31011
	    , JSDOCSTR("Array of text colors (in IBM CGA attribute format), as configured in the `attr.ini` file") JSDOCTYPE(JSDOC_TYPE_ARRAY)},
	{   "box_styles",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	32200
	    , JSDOCSTR("Array of the names of the box styles that `@BOX:RANDOM@` chooses from, for an `@BOX:style@` "
		    "code or `putmsg_boxed()`") JSDOCTYPE(JSDOC_TYPE_ARRAY)},
	{   "uselect_items",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	32101
	    , JSDOCSTR("Array of items (each with a `name` and `num` property) enqueued via the `uselect()` "
	               "method for user selection") JSDOCTYPE(JSDOC_TYPE_ARRAY)},
	{   "bars",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	322
	    , JSDOCSTR("Array of lightbar regions marked with `@BAR:cmd@` ... `@BAR@` codes in the displayed "
		    "file(s), each with `cmd`, `x`, `y` (1-based), `width`, `attr` and `text` properties, "
		    "and a `hint` property when the command has a hint; "
		    "emptied when the screen is cleared") JSDOCTYPE(JSDOC_TYPE_ARRAY)},
	{   "hints",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	32200
	    , JSDOCSTR("Object of lightbar hints, by command, set by `@HINT:cmd@text` lines in the displayed "
		    "file(s) or `add_hint()` (raw text: Ctrl-A and @-codes not expanded); "
		    "emptied when the screen is cleared") JSDOCTYPE(JSDOC_TYPE_OBJECT)},
	{   "hint_field",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	32200
	    , JSDOCSTR("Where lightbar hints are drawn, as set by an `@HINTHERE@` code in the displayed file(s): "
		    "an object with `x`, `y` (1-based), `width`, `align` and `attr` properties, or *undefined* "
		    "(none, or the terminal can't move the cursor); cleared when the screen is cleared") JSDOCTYPE(JSDOC_TYPE_OBJECT)},
	{0}
};
#endif

/**************************/
/* Console Object Methods */
/**************************/

static JSBool
js_inkey(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	char       key[2];
	int        ch;
	int32      mode = 0;
	uint32     timeout = 0;
	sbbs_t*    sbbs;
	JSString*  js_str;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_NULL);

	if (argc) {
		if (!JS_ValueToInt32(cx, argv[0], &mode))
			return JS_FALSE;
	}
	if (argc > 1) {
		if (!JS_ValueToECMAUint32(cx, argv[1], &timeout))
			return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	ch = sbbs->inkey(mode, timeout);
	if (ch != NOINP) {
		key[0] = ch;
		key[1] = 0;
		if ((js_str = JS_NewStringCopyZ(cx, key)) == NULL)
			return JS_FALSE;
		JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));
	}
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_getkey(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	char       key[2];
	int32      mode = 0;
	sbbs_t*    sbbs;
	JSString*  js_str;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc) {
		if (!JS_ValueToInt32(cx, argv[0], &mode))
			return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	key[0] = sbbs->getkey(mode);
	JS_RESUMEREQUEST(cx, rc);
	key[1] = 0;

	if ((js_str = JS_NewStringCopyZ(cx, key)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));
	return JS_TRUE;
}

static JSBool
js_getbyte(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	int32      timeout = 0;
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_NULL);

	if (argc) {
		if (!JS_ValueToInt32(cx, argv[0], &timeout))
			return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	int32 byte = sbbs->incom(timeout);
	JS_RESUMEREQUEST(cx, rc);

	if (byte != NOINP)
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(byte));
	return JS_TRUE;
}

static JSBool
js_putbyte(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	int32      byte = 0;
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if (argc) {
		if (!JS_ValueToInt32(cx, argv[0], &byte))
			return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	int result = sbbs->outcom(byte);
	JS_RESUMEREQUEST(cx, rc);

	JS_SET_RVAL(cx, arglist, result == 0 ? JSVAL_TRUE : JSVAL_FALSE);
	return JS_TRUE;
}

static JSBool
js_add_hotspot(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval * argv = JS_ARGV(cx, arglist);
	sbbs_t* sbbs;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if (argc < 1) {
		JS_ReportError(cx, "Invalid number of arguments to function");
		return JS_FALSE;
	}

	JSString* js_str = JS_ValueToString(cx, argv[0]);
	if (js_str == NULL)
		return JS_FALSE;
	bool      hungry = true;
	int32     min_x = -1;
	int32     max_x = -1;
	int32     y = -1;
	uintN     argn = 1;
	if (argc > argn && JSVAL_IS_BOOLEAN(argv[argn])) {
		hungry = JSVAL_TO_BOOLEAN(argv[argn]);
		argn++;
	} else if (argc > argn && JSVAL_NULL_OR_VOID(argv[argn])) {
		argn++;
	}
	if (argc > argn) {
		if (!JSVAL_NULL_OR_VOID(argv[argn]) && !JS_ValueToInt32(cx, argv[argn], &min_x))
			return JS_FALSE;
		argn++;
	}
	if (argc > argn) {
		if (!JSVAL_NULL_OR_VOID(argv[argn]) && !JS_ValueToInt32(cx, argv[argn], &max_x))
			return JS_FALSE;
		argn++;
	}
	if (argc > argn) {
		if (!JSVAL_NULL_OR_VOID(argv[argn]) && !JS_ValueToInt32(cx, argv[argn], &y))
			return JS_FALSE;
		argn++;
	}
	char* p = NULL;
	JSSTRING_TO_MSTRING(cx, js_str, p, NULL);
	if (p == NULL)
		return JS_FALSE;
	sbbs->term->add_hotspot(p, hungry, min_x, max_x, y);
	free(p);
	return JS_TRUE;
}

static JSBool
js_add_hint(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval * argv = JS_ARGV(cx, arglist);
	sbbs_t* sbbs;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if (argc < 2) {
		JS_ReportError(cx, "Invalid number of arguments to function");
		return JS_FALSE;
	}
	if (!sbbs->term->can_move())
		return JS_TRUE;

	char* cmd = NULL;
	JSVALUE_TO_MSTRING(cx, argv[0], cmd, NULL);
	if (cmd == NULL)
		return JS_FALSE;
	char* text = NULL;
	JSVALUE_TO_MSTRING(cx, argv[1], text, NULL);
	if (text == NULL) {
		free(cmd);
		return JS_FALSE;
	}
	sbbs->term->hints[cmd] = text;
	free(cmd);
	free(text);
	JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
	return JS_TRUE;
}

static JSBool
js_get_hover(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval * argv = JS_ARGV(cx, arglist);
	sbbs_t* sbbs;
	bool    peek = argc > 0 && argv[0] == JSVAL_TRUE;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JSString* js_str = JS_NewStringCopyN(cx, sbbs->term->hover_cmd.c_str(), sbbs->term->hover_cmd.length());
	if (js_str == NULL)
		return JS_FALSE;
	if (!peek)
		sbbs->term->hover_cmd.clear();
	JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));
	return JS_TRUE;
}

static const char* hint_align_name(int align)
{
	if (align == atcode_format::right)
		return "right";
	if (align == atcode_format::center)
		return "center";
	return "left";
}

static JSBool
js_show_hint(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	hint_field field{};
	bool       have_field = false;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	char* cmd = NULL;
	if (argc > 0 && !JSVAL_NULL_OR_VOID(argv[0])) {
		JSVALUE_TO_MSTRING(cx, argv[0], cmd, NULL);
		if (cmd == NULL)
			return JS_FALSE;
	}
	if (argc > 1 && JSVAL_IS_OBJECT(argv[1]) && !JSVAL_IS_NULL(argv[1])) {
		JSObject* obj = JSVAL_TO_OBJECT(argv[1]);
		jsval     val;
		int32     i;
		field.attr = sbbs->curatr;
		if (JS_GetProperty(cx, obj, "x", &val) && JS_ValueToInt32(cx, val, &i) && i > 0)
			field.x = i - 1;
		if (JS_GetProperty(cx, obj, "y", &val) && JS_ValueToInt32(cx, val, &i) && i > 0)
			field.y = i - 1;
		if (JS_GetProperty(cx, obj, "width", &val) && JS_ValueToInt32(cx, val, &i) && i > 0)
			field.width = i;
		if (JS_GetProperty(cx, obj, "attr", &val) && JSVAL_IS_NUMBER(val) && JS_ValueToInt32(cx, val, &i))
			field.attr = i;
		if (JS_GetProperty(cx, obj, "align", &val) && JSVAL_IS_STRING(val)) {
			char* align = NULL;
			JSVALUE_TO_MSTRING(cx, val, align, NULL);
			if (align != NULL) {
				if (strcmp(align, "right") == 0)
					field.align = atcode_format::right;
				else if (strcmp(align, "center") == 0)
					field.align = atcode_format::center;
				free(align);
			}
		}
		have_field = true;
	}
	jsrefcount rc = JS_SUSPENDREQUEST(cx);
	bool       result = sbbs->show_hint(cmd, have_field ? &field : nullptr);
	JS_RESUMEREQUEST(cx, rc);
	free(cmd);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	return JS_TRUE;
}

static JSBool js_scroll_hotspots(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval * argv = JS_ARGV(cx, arglist);
	sbbs_t* sbbs;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	int32 rows = 1;
	if (argc > 0 && !JSVAL_NULL_OR_VOID(argv[0]) && !JS_ValueToInt32(cx, argv[0], &rows))
		return JS_FALSE;
	sbbs->term->scroll_hotspots(rows);
	return JS_TRUE;
}

static JSBool js_clear_hotspots(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t* sbbs;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	sbbs->term->clear_hotspots();
	return JS_TRUE;
}

static JSBool
js_handle_ctrlkey(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	char       key;
	int32      mode = 0;
	sbbs_t*    sbbs;
	jsrefcount rc;
	char *     keystr;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	if (JSVAL_IS_INT(argv[0]))
		key = (char)JSVAL_TO_INT(argv[0]);
	else {
		JSVALUE_TO_ASTRING(cx, argv[0], keystr, 8, NULL);
		if (keystr == NULL)
			return JS_FALSE;
		key = keystr[0];
	}

	if (argc > 1) {
		if (!JS_ValueToInt32(cx, argv[1], &mode))
			return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->handle_ctrlkey(key, mode) == 0));
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_getstr(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	char *     p, *p2;
	int32      mode = 0;
	uintN      i;
	int32      maxlen = 0;
	int32      fieldlen = 0;
	int        numbers = 0;
	sbbs_t*    sbbs;
	JSString*  js_str = NULL;
	jsrefcount rc;
	str_list_t history = NULL;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	for (i = 0; i < argc; i++) {
		if (JSVAL_IS_NUMBER(argv[i])) {
			if (numbers == 0) {
				if (!JS_ValueToInt32(cx, argv[i], &maxlen)) {
					strListFree(&history);
					return JS_FALSE;
				}
			}
			else if (numbers == 1) {
				if (!JS_ValueToInt32(cx, argv[i], &mode)) {
					strListFree(&history);
					return JS_FALSE;
				}
			}
			else if (numbers == 2) {
				if (!JS_ValueToInt32(cx, argv[i], &fieldlen)) {
					strListFree(&history);
					return JS_FALSE;
				}
			}
			numbers++;
		}
		else if (JSVAL_IS_STRING(argv[i])) {
			js_str = JS_ValueToString(cx, argv[i]);
			if (!js_str) {
				strListFree(&history);
				return JS_FALSE;
			}
		}
		else if (JSVAL_IS_OBJECT(argv[i])) {
			JSObject* array = JSVAL_TO_OBJECT(argv[i]);
			jsuint    len = 0;
			strListFree(&history);
			if (array == NULL || !JS_GetArrayLength(cx, array, &len))
				return JS_FALSE;
			if ((size_t)len >= SIZE_MAX / sizeof(char*)
			    || (history = (str_list_t)calloc(len + 1, sizeof(char*))) == NULL) {
				JS_ReportError(cx, "Error allocating history of %u entries", (unsigned)len);
				return JS_FALSE;
			}
			size_t histmax = (maxlen > 0) ? maxlen : 80;
			for (jsuint j = 0; j < len; j++) {
				jsval     val;
				if (!JS_GetElement(cx, array, j, &val))
					break;
				JSString* hist = JS_ValueToString(cx, val);
				if (hist == NULL) {
					strListFree(&history);
					return JS_FALSE;
				}
				char*     cstr = NULL;
				size_t    cstr_len = 0;
				JSSTRING_TO_MSTRING(cx, hist, cstr, &cstr_len);
				if (cstr == NULL) {
					strListFree(&history);
					return JS_FALSE;
				}
				if (cstr_len >= histmax)
					cstr[histmax - 1] = '\0';
				history[j] = cstr;
			}
		}
	}

	if (maxlen < 1)
		maxlen = 128;

	if ((p = (char *)calloc(1, maxlen + 1)) == NULL) {
		strListFree(&history);
		return JS_FALSE;
	}

	if (js_str != NULL) {
		JSSTRING_TO_MSTRING(cx, js_str, p2, NULL);
		if (p2 == NULL) {
			free(p);
			strListFree(&history);
			return JS_FALSE;
		}
		strlcpy(p, p2, maxlen + 1);
		free(p2);
	}

	rc = JS_SUSPENDREQUEST(cx);
	sbbs->getstr(p, maxlen, mode, history, fieldlen > 0 ? fieldlen : 0);
	JS_RESUMEREQUEST(cx, rc);
	strListFree(&history);

	js_str = JS_NewStringCopyZ(cx, p);

	free(p);

	if (js_str == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));
	return JS_TRUE;
}

static JSBool
js_getnum(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	uint32_t   maxnum = ~0;
	int32      dflt = 0;
	bool       navkeys = false;
	char       navkey = 0;
	int        result;
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc && JSVAL_IS_NUMBER(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], (int32*)&maxnum))
			return JS_FALSE;
	}
	if (argc > 1 && JSVAL_IS_NUMBER(argv[1])) {
		if (!JS_ValueToInt32(cx, argv[1], &dflt))
			return JS_FALSE;
	}
	if (argc > 2 && JSVAL_IS_BOOLEAN(argv[2]))
		navkeys = JSVAL_TO_BOOLEAN(argv[2]);

	rc = JS_SUSPENDREQUEST(cx);
	result = sbbs->getnum(maxnum, dflt, navkeys ? &navkey : nullptr);
	JS_RESUMEREQUEST(cx, rc);
	if (result == GETNUM_NAVKEY) {
		JSString* js_str = js_key_str(cx, navkey);
		if (js_str == NULL)
			return JS_FALSE;
		JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));
	} else
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(result));
	return JS_TRUE;
}

static JSBool
js_getkeys(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	char       key[2];
	uintN      i;
	int32      val;
	uint32     maxnum = ~0;
	bool       maxnum_specified = false;
	long       mode = K_UPPER;
	sbbs_t*    sbbs;
	JSString*  js_str = NULL;
	char*      cstr = NULL;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	for (i = 0; i < argc; i++) {
		if (JSVAL_IS_NUMBER(argv[i])) {
			if (!JS_ValueToInt32(cx, argv[i], &val)) {
				free(cstr);
				return JS_FALSE;
			}
			if (!maxnum_specified) {
				maxnum_specified = true;
				maxnum = val;
			} else
				mode = val;
			continue;
		}
		if (JSVAL_IS_STRING(argv[i])) {
			js_str = JS_ValueToString(cx, argv[i]);
			free(cstr);
			JSSTRING_TO_MSTRING(cx, js_str, cstr, NULL);
			if (cstr == NULL)
				return JS_FALSE;
		}
	}

	rc = JS_SUSPENDREQUEST(cx);
	val = sbbs->getkeys(cstr, maxnum, mode);
	free(cstr);
	JS_RESUMEREQUEST(cx, rc);

	if (val == -1) {           // abort
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(0));
	} else if (val < 0) {      // number
		val &= ~0x80000000;
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(val));
	} else {                // key
		key[0] = (uchar)val;
		key[1] = 0;
		if ((js_str = JS_NewStringCopyZ(cx, key)) == NULL)
			return JS_FALSE;
		JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));
	}

	return JS_TRUE;
}

static JSBool
js_gettemplate(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	char       str[128];
	int32      mode = 0;
	uintN      i;
	sbbs_t*    sbbs;
	JSString*  js_str = NULL;
	JSString*  js_fmt = NULL;
	jsrefcount rc;
	char*      cstr;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	for (i = 0; i < argc; i++) {
		if (JSVAL_IS_STRING(argv[i])) {
			if (js_fmt == NULL)
				js_fmt = JS_ValueToString(cx, argv[i]);
			else
				js_str = JS_ValueToString(cx, argv[i]);
		} else if (JSVAL_IS_NUMBER(argv[i])) {
			if (!JS_ValueToInt32(cx, argv[i], (int32*)&mode))
				return JS_FALSE;
		}
	}

	if (js_fmt == NULL)
		return JS_FALSE;

	if (js_str == NULL)
		str[0] = 0;
	else {
		JSSTRING_TO_STRBUF(cx, js_str, str, sizeof(str), NULL);
	}

	JSSTRING_TO_MSTRING(cx, js_fmt, cstr, NULL);
	if (cstr == NULL)
		return JS_FALSE;
	rc = JS_SUSPENDREQUEST(cx);
	sbbs->gettmplt(str, cstr, mode);
	free(cstr);
	JS_RESUMEREQUEST(cx, rc);

	if ((js_str = JS_NewStringCopyZ(cx, str)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));
	return JS_TRUE;
}

static JSBool
js_ungetkeys(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	char*      op;
	sbbs_t*    sbbs;
	JSString*  js_str;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if ((js_str = JS_ValueToString(cx, argv[0])) == NULL)
		return JS_FALSE;

	JSSTRING_TO_MSTRING(cx, js_str, op, NULL);
	if (op == NULL)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	bool result = sbbs->ungetkeys(op, argv[1] == JSVAL_TRUE);
	free(op);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	return JS_TRUE;
}

static JSBool
js_ungetstr(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	char*      op;
	sbbs_t*    sbbs;
	JSString*  js_str;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if ((js_str = JS_ValueToString(cx, argv[0])) == NULL)
		return JS_FALSE;

	JSSTRING_TO_MSTRING(cx, js_str, op, NULL);
	if (op == NULL)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	size_t len = strlen(op);
	DWORD  wrote = RingBufWrite(&sbbs->inbuf, (BYTE*)op, len);
	free(op);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(wrote == len));
	return JS_TRUE;
}

static JSBool
js_yesno(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	JSString*  js_str;
	char*      cstr;
	int32      mode = P_NONE;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((js_str = JS_ValueToString(cx, argv[0])) == NULL)
		return JS_FALSE;

	JSSTRING_TO_MSTRING(cx, js_str, cstr, NULL);
	if (cstr == NULL)
		return JS_FALSE;
	if (argc > 1 && JSVAL_IS_NUMBER(argv[1])) {
		if (!JS_ValueToInt32(cx, argv[1], &mode)) {
			free(cstr);
			return JS_FALSE;
		}
	}
	rc = JS_SUSPENDREQUEST(cx);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->yesno(cstr, mode)));
	free(cstr);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_noyes(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	JSString*  js_str;
	char*      cstr;
	int32      mode = P_NONE;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((js_str = JS_ValueToString(cx, argv[0])) == NULL)
		return JS_FALSE;

	JSSTRING_TO_MSTRING(cx, js_str, cstr, NULL);
	if (cstr == NULL)
		return JS_FALSE;
	if (argc > 1 && JSVAL_IS_NUMBER(argv[1])) {
		if (!JS_ValueToInt32(cx, argv[1], &mode)) {
			free(cstr);
			return JS_FALSE;
		}
	}
	rc = JS_SUSPENDREQUEST(cx);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->noyes(cstr, mode)));
	free(cstr);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_mnemonics(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	JSString*  js_str;
	char*      cstr;
	int        mode = K_NONE;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((js_str = JS_ValueToString(cx, argv[0])) == NULL)
		return JS_FALSE;
	JSSTRING_TO_MSTRING(cx, js_str, cstr, NULL);
	if (cstr == NULL)
		return JS_FALSE;
	if (argc > 1 && JSVAL_IS_NUMBER(argv[1])) {
		if (!JS_ValueToInt32(cx, argv[1], &mode)) {
			free(cstr);
			return JS_FALSE;
		}
	}
	rc = JS_SUSPENDREQUEST(cx);
	sbbs->mnemonics(cstr, mode);
	free(cstr);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_set_attr(JSContext* cx, sbbs_t* sbbs, jsval val)
{
	int32      attr;
	char *     as;
	jsrefcount rc;

	if (JSVAL_NULL_OR_VOID(val))  // omitted: attribute unchanged
		return JS_TRUE;
	if (JSVAL_IS_STRING(val)) {
		JSVALUE_TO_MSTRING(cx, val, as, NULL);
		if (as == NULL)
			return JS_FALSE;
		attr = strtoattr(&sbbs->cfg, as, /* endptr: */ NULL);
		free(as);
	}
	else {
		if (!JS_ValueToInt32(cx, val, &attr))
			return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	sbbs->attr(attr);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_clear(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	bool       autopause = true;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	uintN argn = 0;
	if (argc > argn && !JSVAL_IS_BOOLEAN(argv[argn])) {
		if (!js_set_attr(cx, sbbs, argv[argn]))
			return JS_FALSE;
		argn++;
	}
	if (argc > argn && JSVAL_IS_BOOLEAN(argv[argn])) {
		autopause = JSVAL_TO_BOOLEAN(argv[argn]);
		argn++;
	}
	rc = JS_SUSPENDREQUEST(cx);
	if (autopause)
		sbbs->cls();
	else
		sbbs->term->clearscreen();
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_clearline(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc) {
		if (!js_set_attr(cx, sbbs, argv[0]))
			return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	sbbs->term->clearline();
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_cleartoeol(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc) {
		if (!js_set_attr(cx, sbbs, argv[0]))
			return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	sbbs->term->cleartoeol();
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_cleartoeos(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc) {
		if (!js_set_attr(cx, sbbs, argv[0]))
			return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	sbbs->term->cleartoeos();
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_newline(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	jsrefcount rc;
	int32      count = 1;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &count))
			return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	if (count > 0)
		sbbs->term->newline(count);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_cond_newline(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	rc = JS_SUSPENDREQUEST(cx);
	sbbs->term->cond_newline();
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_cond_blankline(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	rc = JS_SUSPENDREQUEST(cx);
	sbbs->term->cond_blankline();
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_cond_contline(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	rc = JS_SUSPENDREQUEST(cx);
	sbbs->term->cond_contline();
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}


static JSBool
js_pause(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	bool       set_abort = true;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	uintN argn = 0;
	if (argc > argn && JSVAL_IS_BOOLEAN(argv[argn])) {
		set_abort = JSVAL_TO_BOOLEAN(argv[argn]);
		argn++;
	}

	rc = JS_SUSPENDREQUEST(cx);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->pause(set_abort)));
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_beep(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	int32      i;
	int32      count = 1;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &count))
			return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	for (i = 0; i < count; i++)
		sbbs->outchar('\a');
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

/* Volume argument: a percentage (number or string), or a string with a dB suffix */
static JSBool
js_audio_volume_arg(JSContext *cx, jsval val, float* db)
{
	char str[32];

	JSVALUE_TO_STRBUF(cx, val, str, sizeof(str), NULL);
	if (!termaudio_parse_volume(str, db)) {
		JS_ReportError(cx, "Invalid volume: %s", str);
		return JS_FALSE;
	}
	return JS_TRUE;
}

static JSBool
js_play_audio(JSContext *cx, uintN argc, jsval *arglist, bool music)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	char       fname[MAX_PATH + 1];
	float      db = TERMAUDIO_DB_UNITY;
	bool       result;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	if (argc < 1 || JSVAL_NULL_OR_VOID(argv[0]))
		return JS_TRUE;
	JSVALUE_TO_STRBUF(cx, argv[0], fname, sizeof(fname), NULL);
	if (argc > 1 && !JSVAL_NULL_OR_VOID(argv[1])
	    && !js_audio_volume_arg(cx, argv[1], &db))
		return JS_FALSE;
	rc = JS_SUSPENDREQUEST(cx);
	result = sbbs->play_sound(fname, music, db);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	return JS_TRUE;
}

static JSBool
js_play_sound(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_play_audio(cx, argc, arglist, /* music: */ false);
}

static JSBool
js_play_music(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_play_audio(cx, argc, arglist, /* music: */ true);
}

static JSBool
js_play_notes(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	char*      notes;
	bool       result;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	if (argc < 1 || JSVAL_NULL_OR_VOID(argv[0]))
		return JS_TRUE;
	JSVALUE_TO_MSTRING(cx, argv[0], notes, NULL);
	HANDLE_PENDING(cx, notes);
	if (notes == NULL)
		return JS_TRUE;
	rc = JS_SUSPENDREQUEST(cx);
	result = sbbs->play_notes(notes);
	free(notes);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	return JS_TRUE;
}

static JSBool
js_palette_fade(JSContext *cx, uintN argc, jsval *arglist, unsigned level)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	int32      ms = 500;
	bool       result;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if (argc > 0 && !JSVAL_NULL_OR_VOID(argv[0]) && !JS_ValueToInt32(cx, argv[0], &ms))
		return JS_FALSE;
	if (ms < 0)
		ms = 0;
	rc = JS_SUSPENDREQUEST(cx);
	sbbs->term->fade_in_ms = 0;
	if (sbbs->animation())
		result = sbbs->palette_fade(level, ms);
	else    // Animation off: no fade out, an immediate fade in
		result = level > 0 && sbbs->palette_fade(level, 0);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	return JS_TRUE;
}

static JSBool
js_fade_in(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_palette_fade(cx, argc, arglist, 256);
}

static JSBool
js_fade_out(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_palette_fade(cx, argc, arglist, 0);
}

static JSBool
js_pulse(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	int        color = -1;
	int32      ms = 1500;
	bool       result;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if (argc > 1 && !JSVAL_NULL_OR_VOID(argv[1]) && !JS_ValueToInt32(cx, argv[1], &ms))
		return JS_FALSE;
	if (ms <= 0)
		ms = 1500;
	char str[64] = "";
	if (argc > 0 && JSVAL_IS_STRING(argv[0]))
		JSVALUE_TO_STRBUF(cx, argv[0], str, sizeof str, NULL);
	bool next = stricmp(str, "next") == 0;
	bool unused = stricmp(str, "unused") == 0;
	if (argc < 1 || JSVAL_NULL_OR_VOID(argv[0]) || argv[0] == JSVAL_TRUE || next || unused) {
		rc = JS_SUSPENDREQUEST(cx);
		color = sbbs->pulse_unused_color(ms, next, /* current: */ !next && !unused);
		JS_RESUMEREQUEST(cx, rc);
		JS_SET_RVAL(cx, arglist, color < 0 ? JSVAL_FALSE : INT_TO_JSVAL(color));
		return JS_TRUE;
	}
	if (JSVAL_IS_STRING(argv[0])) {
		color = strtoattr(&sbbs->cfg, str, /* endptr: */ NULL) & 0x0f;
	} else if (JSVAL_IS_NUMBER(argv[0])) {
		int32 i;
		if (!JS_ValueToInt32(cx, argv[0], &i))
			return JS_FALSE;
		color = i & 0x0f;
	}
	rc = JS_SUSPENDREQUEST(cx);
	result = sbbs->palette_pulse(color, ms);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	return JS_TRUE;
}

static JSBool
js_glint_start(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t* sbbs;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->glint_start()));
	return JS_TRUE;
}

static JSBool
js_glint_end(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	int32      ms = 0;
	int32      hold = -1;
	int32      attr = 0;
	bool       result;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;
	if (argc > 0 && !JSVAL_IS_VOID(argv[0]) && !JSVAL_IS_NULL(argv[0]) && !JS_ValueToInt32(cx, argv[0], &ms))
		return JS_FALSE;
	if (argc > 1 && !JSVAL_IS_VOID(argv[1]) && !JSVAL_IS_NULL(argv[1]) && !JS_ValueToInt32(cx, argv[1], &hold))
		return JS_FALSE;
	if (argc > 2 && JSVAL_IS_STRING(argv[2])) {   // attribute letters, as in attr.ini
		char* str = NULL;
		JSVALUE_TO_MSTRING(cx, argv[2], str, NULL);
		HANDLE_PENDING(cx, str);
		if (str != NULL) {
			attr = strtoattr(&sbbs->cfg, str, /* endptr: */ NULL);
			free(str);
		}
	}
	else if (argc > 2 && !JSVAL_IS_VOID(argv[2]) && !JSVAL_IS_NULL(argv[2]) && !JS_ValueToInt32(cx, argv[2], &attr))
		return JS_FALSE;
	rc = JS_SUSPENDREQUEST(cx);
	result = sbbs->glint_end(attr ? (uint)attr : sbbs->glint_color(), ms < 0 ? 0 : ms, hold < 0 ? -1 : hold);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	return JS_TRUE;
}

static JSBool
js_marquee(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	char*      text = NULL;
	int32      width = 0;
	int32      ms = 0;
	int32      hold = -1;
	enum marquee_style style = MARQUEE_LOOP;
	bool       result;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if (argc < 1 || argv[0] == JSVAL_FALSE) {
		sbbs->term->marquees.clear();
		JS_SET_RVAL(cx, arglist, JSVAL_FALSE);
		return JS_TRUE;
	}
	// After the text: numbers are the width, milliseconds and hold, in that order;
	// a boolean is 'bounce', a string the style
	int32* nums[] = { &width, &ms, &hold };
	size_t num = 0;
	for (uintN i = 1; i < argc; ++i) {
		if (JSVAL_IS_BOOLEAN(argv[i]))
			style = JSVAL_TO_BOOLEAN(argv[i]) ? MARQUEE_BOUNCE : MARQUEE_LOOP;
		else if (JSVAL_IS_STRING(argv[i])) {
			char* name = NULL;
			JSVALUE_TO_MSTRING(cx, argv[i], name, NULL);
			HANDLE_PENDING(cx, name);
			if (name == NULL)
				return JS_TRUE;
			if (stricmp(name, "bounce") == 0)
				style = MARQUEE_BOUNCE;
			else if (stricmp(name, "ticker") == 0)
				style = MARQUEE_TICKER;
			else
				style = MARQUEE_LOOP;
			free(name);
		}
		else if (JSVAL_IS_VOID(argv[i]) || JSVAL_IS_NULL(argv[i]))
			++num;
		else if (num < sizeof nums / sizeof nums[0]) {
			if (!JS_ValueToInt32(cx, argv[i], nums[num++]))
				return JS_FALSE;
		}
	}
	JSVALUE_TO_MSTRING(cx, argv[0], text, NULL);
	HANDLE_PENDING(cx, text);
	if (text == NULL)
		return JS_TRUE;
	rc = JS_SUSPENDREQUEST(cx);
	if (width <= 0)
		width = sbbs->term->column < sbbs->term->cols - 1 ? (sbbs->term->cols - 1) - sbbs->term->column : 0;
	result = sbbs->marquee(text, width, ms < 0 ? 0 : ms, hold < 0 ? -1 : hold, style);
	JS_RESUMEREQUEST(cx, rc);
	free(text);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	return JS_TRUE;
}

static JSBool
js_cache_sound(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	char       fname[MAX_PATH + 1];
	bool       result;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	if (argc < 1 || JSVAL_NULL_OR_VOID(argv[0]))
		return JS_TRUE;
	JSVALUE_TO_STRBUF(cx, argv[0], fname, sizeof(fname), NULL);
	rc = JS_SUSPENDREQUEST(cx);
	result = sbbs->cache_sound(fname);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	return JS_TRUE;
}

static JSBool
js_music_volume(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	float      db;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc < 1)
		return JS_TRUE;
	if (!js_audio_volume_arg(cx, argv[0], &db))
		return JS_FALSE;
	if (!sbbs->audio_enabled())
		return JS_TRUE;
	rc = JS_SUSPENDREQUEST(cx);
	sbbs->audio_music_volume(db);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

/* Stopping sound is deliberately not gated on NO_SOUND: the flag can be
   set while a loop is already playing. */
static JSBool
js_stop_music(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	int32      fade = 0;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc > 0 && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &fade))
			return JS_FALSE;
	}
	if (!sbbs->term->audio_files)
		return JS_TRUE;
	rc = JS_SUSPENDREQUEST(cx);
	sbbs->audio_flush_music(fade > 0 ? (unsigned)fade : 0);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_stop_sound(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (!sbbs->term->audio_files)
		return JS_TRUE;
	rc = JS_SUSPENDREQUEST(cx);
	sbbs->audio_flush_all();
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_print(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	uintN      i;
	sbbs_t*    sbbs;
	char*      cstr = NULL;
	size_t     cstr_sz = 0;
	jsrefcount rc;
	int32      pmode = 0;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc == 2 && JSVAL_IS_STRING(argv[0])
	    && (JSVAL_IS_NUMBER(argv[1]) || JSVAL_NULL_OR_VOID(argv[1]))) {
		JSVALUE_TO_RASTRING(cx, argv[0], cstr, &cstr_sz, NULL);
		if (cstr == NULL)
			return JS_FALSE;
		if (JSVAL_IS_NUMBER(argv[1]) && !JS_ValueToInt32(cx, argv[1], &pmode)) {
			free(cstr);
			return JS_FALSE;
		}
		rc = JS_SUSPENDREQUEST(cx);
		sbbs->bputs(cstr, pmode);
		JS_RESUMEREQUEST(cx, rc);
	}
	else for (i = 0; i < argc; i++) {
			JSVALUE_TO_RASTRING(cx, argv[i], cstr, &cstr_sz, NULL);

			if (cstr == NULL)
				return JS_FALSE;
			rc = JS_SUSPENDREQUEST(cx);
			sbbs->bputs(cstr);
			JS_RESUMEREQUEST(cx, rc);
		}
	free(cstr);

	return JS_TRUE;
}

static JSBool
js_strlen(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	JSString*  str;
	char*      cstr;
	jsrefcount rc;
	int32      pmode = 0;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((str = JS_ValueToString(cx, argv[0])) == NULL)
		return JS_FALSE;

	if (argc > 1)
		(void)JS_ValueToInt32(cx, argv[1], &pmode);

	JSSTRING_TO_MSTRING(cx, str, cstr, NULL);
	if (cstr == NULL)
		return JS_FALSE;
	rc = JS_SUSPENDREQUEST(cx);
	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(sbbs->term->bstrlen(cstr, pmode)));
	free(cstr);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_write(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	uintN      i;
	char*      str = NULL;
	size_t     str_sz = 0;
	size_t     len;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	for (i = 0; i < argc; i++) {
		JSVALUE_TO_RASTRING(cx, argv[i], str, &str_sz, &len);
		if (str == NULL)
			return JS_FALSE;
		rc = JS_SUSPENDREQUEST(cx);
		sbbs->rputs(str, len);
		JS_RESUMEREQUEST(cx, rc);
	}
	free(str);

	return JS_TRUE;
}

static JSBool
js_writeln(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t* sbbs;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc) {
		if (!js_write(cx, argc, arglist))
			return JS_FALSE;
	}
	sbbs->rputs("\r\n");
	return JS_TRUE;
}

// Sets 'value' (and 'found') from the string (or number, etc.) property 'name' of 'obj', if it has one
static bool
js_get_string_option(JSContext *cx, JSObject* obj, const char* name, std::string* value, bool* found = nullptr)
{
	jsval val = JSVAL_VOID;
	if (!JS_GetProperty(cx, obj, name, &val))
		return false;
	if (JSVAL_IS_VOID(val) || JSVAL_IS_NULL(val))
		return true;
	JSString* str = JS_ValueToString(cx, val);
	char*     cp = NULL;
	if (str != NULL)
		JSSTRING_TO_MSTRING(cx, str, cp, NULL);
	if (cp == NULL)
		return false;
	*value = cp;
	free(cp);
	if (found != nullptr)
		*found = true;
	return true;
}

static bool
js_get_int_option(JSContext *cx, JSObject* obj, const char* name, int32* value)
{
	jsval val = JSVAL_VOID;
	if (!JS_GetProperty(cx, obj, name, &val))
		return false;
	return JSVAL_IS_VOID(val) || JSVAL_IS_NULL(val) || JS_ValueToInt32(cx, val, value);
}

static bool
js_get_bool_option(JSContext *cx, JSObject* obj, const char* name, JSBool* value)
{
	jsval val = JSVAL_VOID;
	if (!JS_GetProperty(cx, obj, name, &val))
		return false;
	return JSVAL_IS_VOID(val) || JSVAL_IS_NULL(val) || JS_ValueToBoolean(cx, val, value);
}

static JSBool
js_putmsg_boxed(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *     argv = JS_ARGV(cx, arglist);
	int32       padding = 1;
	int32       mode = 0;
	sbbs_t*     sbbs;
	char*       text = NULL;
	std::string style;
	std::string alignment[4];   // the box's, its text's, its head's and its foot's
	std::string head_ends;
	std::string foot_ends;
	JSBool      full = JS_FALSE;
	int32       head_margin = 1;
	int32       foot_margin = 1;
	sbbs_t::putmsg_box_labels labels;
	jsrefcount  rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	if (argc < 1)
		return JS_TRUE;
	JSString* str = JS_ValueToString(cx, argv[0]);
	if (str == NULL)
		return JS_FALSE;
	argv[0] = STRING_TO_JSVAL(str); // rooted

	uintN argn = 1;
	if (argc > argn && JSVAL_IS_OBJECT(argv[argn]) && !JSVAL_IS_NULL(argv[argn])) {
		JSObject* opts = JSVAL_TO_OBJECT(argv[argn]);
		if (!js_get_string_option(cx, opts, "style", &style)
		    || !js_get_int_option(cx, opts, "padding", &padding)
		    || !js_get_int_option(cx, opts, "mode", &mode)
		    || !js_get_bool_option(cx, opts, "full", &full)
		    || !js_get_string_option(cx, opts, "align", &alignment[0])
		    || !js_get_string_option(cx, opts, "text_align", &alignment[1])
		    || !js_get_string_option(cx, opts, "head", &labels.head.text)
		    || !js_get_string_option(cx, opts, "head_align", &alignment[2])
		    || !js_get_string_option(cx, opts, "head_ends", &head_ends, &labels.head.no_ends)
		    || !js_get_int_option(cx, opts, "head_margin", &head_margin)
		    || !js_get_string_option(cx, opts, "foot", &labels.foot.text)
		    || !js_get_string_option(cx, opts, "foot_align", &alignment[3])
		    || !js_get_string_option(cx, opts, "foot_ends", &foot_ends, &labels.foot.no_ends)
		    || !js_get_int_option(cx, opts, "foot_margin", &foot_margin))
			return JS_FALSE;
		labels.head.margin = head_margin < 0 ? 0 : (uint)head_margin;
		labels.foot.margin = foot_margin < 0 ? 0 : (uint)foot_margin;
	} else {
		char* cp = NULL;
		if (argc > argn && JSVAL_IS_STRING(argv[argn])) {
			JSVALUE_TO_MSTRING(cx, argv[argn], cp, NULL);
			if (cp == NULL)
				return JS_FALSE;
			style = cp;
			free(cp);
			argn++;
		}
		if (argc > argn && JSVAL_IS_NUMBER(argv[argn])) {
			if (!JS_ValueToInt32(cx, argv[argn], &padding))
				return JS_FALSE;
			argn++;
		}
		if (argc > argn && JSVAL_IS_NUMBER(argv[argn])) {
			if (!JS_ValueToInt32(cx, argv[argn], &mode))
				return JS_FALSE;
			argn++;
		}
		for (int n = 0; n < 2 && argc > argn && JSVAL_IS_STRING(argv[argn]); ++n, ++argn) {
			cp = NULL;
			JSVALUE_TO_MSTRING(cx, argv[argn], cp, NULL);
			if (cp == NULL)
				return JS_FALSE;
			alignment[n] = cp;
			free(cp);
		}
	}

	if (!style.empty() && sbbs_t::box_style_index(style.c_str()) == -1) {
		JS_ReportError(cx, "Unknown box style: %s", style.c_str());
		return JS_FALSE;
	}
	static const char* const aligned[] = { "box", "text", "head", "foot" };
	for (int n = 0; n < 4; ++n) {
		if (alignment[n].empty())
			continue;
		int align = sbbs_t::box_alignment(alignment[n].c_str());
		if (align < 0 || (n != 1 && align == sbbs_t::putmsg_layout::JUSTIFY)) {
			JS_ReportError(cx, "Unknown %s alignment: %s", aligned[n], alignment[n].c_str());
			return JS_FALSE;
		}
		if (n == 2)
			labels.head.align = align;
		else if (n == 3)
			labels.foot.align = align;
	}
	labels.head.no_ends = labels.head.no_ends && head_ends.empty();
	labels.foot.no_ends = labels.foot.no_ends && foot_ends.empty();
	if (!head_ends.empty() && !sbbs_t::box_label_ends(head_ends.c_str(), labels.head.ends)) {
		JS_ReportError(cx, "Box head ends must be two characters: %s", head_ends.c_str());
		return JS_FALSE;
	}
	if (!foot_ends.empty() && !sbbs_t::box_label_ends(foot_ends.c_str(), labels.foot.ends)) {
		JS_ReportError(cx, "Box foot ends must be two characters: %s", foot_ends.c_str());
		return JS_FALSE;
	}

	JSSTRING_TO_MSTRING(cx, str, text, NULL);
	if (text == NULL)
		return JS_FALSE;
	rc = JS_SUSPENDREQUEST(cx);
	bool boxed = sbbs->putmsg_boxed(text, style.c_str(), padding < 0 ? 0 : (uint)padding, mode
	                                , alignment[0].c_str(), alignment[1].c_str(), &labels, full != JS_FALSE);
	free(text);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(boxed));
	return JS_TRUE;
}

static JSBool
js_putmsg(JSContext *cx, uintN argc, jsval *arglist)
{
	uintN      argn;
	jsval *    argv = JS_ARGV(cx, arglist);
	int32      mode = 0;
	int32      columns = 0;
	JSString*  str;
	sbbs_t*    sbbs;
	char*      cstr;
	jsrefcount rc;
	JSObject*  obj = JS_GetScopeChain(cx);

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	str = JS_ValueToString(cx, argv[0]);
	if (!str)
		return JS_FALSE;

	argn = 1;
	if (argc > argn && (JSVAL_IS_NUMBER(argv[argn]) || JSVAL_NULL_OR_VOID(argv[argn]))) {
		if (JSVAL_IS_NUMBER(argv[argn]) && !JS_ValueToInt32(cx, argv[argn], &mode))
			return JS_FALSE;
		argn++;
	}
	if (argc > argn && (JSVAL_IS_NUMBER(argv[argn]) || JSVAL_NULL_OR_VOID(argv[argn]))) {
		if (JSVAL_IS_NUMBER(argv[argn]) && !JS_ValueToInt32(cx, argv[argn], &columns))
			return JS_FALSE;
		argn++;
	}
	if (argc > argn && JSVAL_IS_OBJECT(argv[argn]) && !JSVAL_IS_NULL(argv[argn])) {
		if ((obj = JSVAL_TO_OBJECT(argv[argn])) == NULL)
			return JS_FALSE;
		argn++;
	}

	JSSTRING_TO_MSTRING(cx, str, cstr, NULL);
	if (cstr == NULL)
		return JS_FALSE;
	rc = JS_SUSPENDREQUEST(cx);
	sbbs->putmsg(cstr, mode, columns, obj);
	free(cstr);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_printfile(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	int32      mode = 0;
	int32      columns = 0;
	JSString*  str;
	sbbs_t*    sbbs;
	char*      cstr;
	jsrefcount rc;
	JSObject*  obj = JS_GetScopeChain(cx);

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if (JSVAL_NULL_OR_VOID(argv[0])) {
		JS_ReportError(cx, "No filename specified");
		return JS_FALSE;
	}

	str = JS_ValueToString(cx, argv[0]);
	if (!str)
		return JS_FALSE;

	uintN argn = 1;
	if (argc > argn && (JSVAL_IS_NUMBER(argv[argn]) || JSVAL_NULL_OR_VOID(argv[argn]))) {
		if (JSVAL_IS_NUMBER(argv[argn]) && !JS_ValueToInt32(cx, argv[argn], &mode))
			return JS_FALSE;
		argn++;
	}
	if (argc > argn && (JSVAL_IS_NUMBER(argv[argn]) || JSVAL_NULL_OR_VOID(argv[argn]))) {
		if (JSVAL_IS_NUMBER(argv[argn]) && !JS_ValueToInt32(cx, argv[argn], &columns))
			return JS_FALSE;
		argn++;
	}
	if (argc > argn && JSVAL_IS_OBJECT(argv[argn]) && !JSVAL_IS_NULL(argv[argn])) {
		if ((obj = JSVAL_TO_OBJECT(argv[argn])) == NULL)
			return JS_FALSE;
		argn++;
	}

	JSSTRING_TO_MSTRING(cx, str, cstr, NULL);
	if (cstr == NULL)
		return JS_FALSE;
	rc = JS_SUSPENDREQUEST(cx);
	bool result = sbbs->printfile(cstr, mode, columns, obj);
	free(cstr);
	JS_RESUMEREQUEST(cx, rc);

	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));

	return JS_TRUE;
}

static JSBool
js_printtail(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	int32      lines = 0;
	int32      mode = 0;
	int32      columns = 0;
	uintN      i;
	int        numbers = 0;
	sbbs_t*    sbbs;
	JSString*  js_str = NULL;
	char*      cstr;
	jsrefcount rc;
	JSObject*  obj = JS_GetScopeChain(cx);

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	for (i = 0; i < argc; i++) {
		if (JSVAL_IS_NUMBER(argv[i])) {
			if (numbers == 0) {
				if (!JS_ValueToInt32(cx, argv[i], &lines))
					return JS_FALSE;
			}
			else if (numbers == 1) {
				if (!JS_ValueToInt32(cx, argv[i], &mode))
					return JS_FALSE;
			}
			else {
				if (!JS_ValueToInt32(cx, argv[i], &columns))
					return JS_FALSE;
			}
			numbers++;
		} else if (JSVAL_IS_STRING(argv[i])) {
			js_str = JS_ValueToString(cx, argv[i]);
		} else if (JSVAL_IS_OBJECT(argv[i]) && !JSVAL_IS_NULL(argv[i])) {
			if ((obj = JSVAL_TO_OBJECT(argv[i])) == NULL)
				return JS_FALSE;
		}
	}

	if (js_str == NULL) {
		JS_ReportError(cx, "No filename specified");
		return JS_FALSE;
	}

	if (!lines)
		lines = 5;

	JSSTRING_TO_MSTRING(cx, js_str, cstr, NULL);
	if (cstr == NULL)
		return JS_FALSE;
	rc = JS_SUSPENDREQUEST(cx);
	bool result = sbbs->printtail(cstr, lines, mode, columns, obj);
	free(cstr);
	JS_RESUMEREQUEST(cx, rc);

	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));

	return JS_TRUE;
}

static JSBool
js_editfile(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	JSString*  js_str;
	sbbs_t*    sbbs;
	char*      path{nullptr};
	char*      to{nullptr};
	char*      from{nullptr};
	char*      subj{nullptr};
	char*      msgarea{nullptr};
	int32      maxlines = 0;
	int32      mode = 0;
	int        numbers = 0;
	bool       clean_quotes = true;
	jsrefcount rc;
	JSBool     result = JS_TRUE;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	for (uintN i = 0; i < argc; ++i) {
		if (JSVAL_IS_NUMBER(argv[i])) {
			if (numbers == 0) {
				if (!JS_ValueToInt32(cx, argv[i], &maxlines)) {
					result = JS_FALSE;
					break;
				}
			} else {
				if (!JS_ValueToInt32(cx, argv[i], &mode)) {
					result = JS_FALSE;
					break;
				}
			}
			numbers++;
			continue;
		}
		if (JSVAL_IS_STRING(argv[i])) {
			if ((js_str = JS_ValueToString(cx, argv[i])) == NULL)
				continue;
			char* cstr;
			JSSTRING_TO_MSTRING(cx, js_str, cstr, NULL);
			if (cstr == nullptr)
				continue;
			if (path == nullptr)
				path = cstr;
			else if (to == nullptr)
				to = cstr;
			else if (from == nullptr)
				from = cstr;
			else if (subj == nullptr)
				subj = cstr;
			else if (msgarea == nullptr)
				msgarea = cstr;
			else {
				JS_ReportError(cx, "Unsupported argument");
				free(cstr);
				result = JS_FALSE;
			}
			continue;
		}
		if (JSVAL_IS_BOOLEAN(argv[i]))
			clean_quotes = JSVAL_TO_BOOLEAN(argv[i]);
	}

	if (path == nullptr) {
		JS_ReportError(cx, "No filename specified");
		result = JS_FALSE;
	}
	if (result == JS_TRUE) {
		if (maxlines < 1)
			maxlines = 10000;
		rc = JS_SUSPENDREQUEST(cx);
		JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->editfile(path, maxlines, mode, to, from, subj, msgarea, clean_quotes)));
		JS_RESUMEREQUEST(cx, rc);
	}
	free(path);
	free(to);
	free(from);
	free(subj);
	free(msgarea);
	return result;
}


static JSBool
js_uselect(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	uintN      i;
	int32      num = 0;
	char*      title = NULL;
	char*      item = NULL;
	uchar*     ar = NULL;
	sbbs_t*    sbbs;
	JSString*  js_str;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	for (i = 0; i < argc; i++) {
		if (JSVAL_NULL_OR_VOID(argv[i]))  // omitted
			continue;
		if (JSVAL_IS_NUMBER(argv[i])) {
			if (!JS_ValueToInt32(cx, argv[i], &num)) {
				FREE_AND_NULL(title);
				FREE_AND_NULL(item);
				return JS_FALSE;
			}
			continue;
		}
		if ((js_str = JS_ValueToString(cx, argv[i])) == NULL) {
			FREE_AND_NULL(title);
			FREE_AND_NULL(item);
			return JS_FALSE;
		}
		if (title == NULL) {
			JSSTRING_TO_MSTRING(cx, js_str, title, NULL)    // Magicsemicolon
			if (title == NULL) {
				FREE_AND_NULL(item);
				return JS_FALSE;
			}
		}
		else if (item == NULL) {
			JSSTRING_TO_MSTRING(cx, js_str, item, NULL) // Magicsemicolon
			if (item == NULL) {
				free(title);
				return JS_FALSE;
			}
		}
		else if (ar == NULL) {
			char* ar_str = NULL;
			JSSTRING_TO_MSTRING(cx, js_str, ar_str, NULL);
			if (ar_str == NULL) {
				free(item);
				free(title);
				return JS_FALSE;
			}
			ar = arstr(NULL, ar_str, &sbbs->cfg, NULL);
			free(ar_str);
		}
	}

	rc = JS_SUSPENDREQUEST(cx);
	if (title == NULL)
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(sbbs->uselect(false, num, title, item, ar)));
	else
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(sbbs->uselect(true, num, title, item, ar)));
	free(title);
	free(item);
	free(ar);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_center(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	JSString*  str;
	sbbs_t*    sbbs;
	char*      cstr;
	int32      cols = 0;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	str = JS_ValueToString(cx, argv[0]);
	if (!str)
		return JS_FALSE;

	if (argc > 1) {
		if (!JS_ValueToInt32(cx, argv[1], &cols))
			return JS_FALSE;
	}

	JSSTRING_TO_MSTRING(cx, str, cstr, NULL);
	if (cstr == NULL)
		return JS_FALSE;
	rc = JS_SUSPENDREQUEST(cx);
	sbbs->term->center(cstr, cols);
	free(cstr);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_wide(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	JSString*  str;
	sbbs_t*    sbbs;
	char*      cstr;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	str = JS_ValueToString(cx, argv[0]);
	if (str == NULL)
		return JS_FALSE;

	JSSTRING_TO_MSTRING(cx, str, cstr, NULL);
	if (cstr == NULL)
		return JS_FALSE;
	rc = JS_SUSPENDREQUEST(cx);
	sbbs->wide(cstr);
	free(cstr);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_saveline(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t* sbbs;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->term->saveline()));
	return JS_TRUE;
}

static JSBool
js_restoreline(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->term->restoreline()));
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_attrstr(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *   argv = JS_ARGV(cx, arglist);
	int32     attr = 0;
	JSString* js_str;
	sbbs_t*   sbbs;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &attr))
			return JS_FALSE;
	}
	if (argc > 1 && !JSVAL_NULL_OR_VOID(argv[1])) {
		int32 curattr = 0;
		char  buf[128];

		if (!JS_ValueToInt32(cx, argv[1], &curattr))
			return JS_FALSE;
		// TODO: A way to use term->curattr here...
		if ((js_str = JS_NewStringCopyZ(cx, sbbs->term->attrstr(attr, curattr, buf, sizeof(buf)))) == NULL)
			return JS_FALSE;
	} else {
		if ((js_str = JS_NewStringCopyZ(cx, sbbs->term->attrstr(attr))) == NULL)
			return JS_FALSE;
	}

	JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));
	return JS_TRUE;
}

static JSBool
js_pushxy(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->term->save_cursor_pos()));
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_popxy(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->term->restore_cursor_pos()));
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_gotoxy(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	int32      x = 1, y = 1;
	jsval      val;
	sbbs_t*    sbbs;
	jsrefcount rc;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (JSVAL_IS_OBJECT(argv[0])) {
		JSObject* obj = JSVAL_TO_OBJECT(argv[0]);
		if (obj == nullptr) {
			JS_ReportError(cx, "console.gotoxy: invalid object argument");
			return JS_FALSE;
		}
		if (!JS_GetProperty(cx, obj, "x", &val))
			return JS_FALSE;
		if (JSVAL_NULL_OR_VOID(val)) {
			JS_ReportError(cx, "console.gotoxy: object argument 'x' property is an unexpected 'null' or 'undefined' value");
			return JS_FALSE;
		}
		if (!JS_ValueToInt32(cx, val, &x))
			return JS_FALSE;
		if (!JS_GetProperty(cx, obj, "y", &val))
			return JS_FALSE;
		if (JSVAL_NULL_OR_VOID(val)) {
			JS_ReportError(cx, "console.gotoxy: object argument 'y' property is an unexpected 'null' or 'undefined' value");
			return JS_FALSE;
		}
		if (!JS_ValueToInt32(cx, val, &y))
			return JS_FALSE;
	} else if (JSVAL_IS_NUMBER(argv[0])) {
		if (js_argcIsInsufficient(cx, argc, 2))
			return JS_FALSE;
		if ((!JS_ValueToInt32(cx, argv[0], &x)) ||
		    (!JS_ValueToInt32(cx, argv[1], &y)))
			return JS_FALSE;
	} else {
		JS_ReportError(cx, "console.gotoxy: invalid argument type (expected object or number-pair)");
		return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->term->gotoxy(x, y)));
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}


static JSBool
js_getxy(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	sbbs_t*    sbbs;
	unsigned   x, y;
	JSObject*  screen;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, obj, &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	rc = JS_SUSPENDREQUEST(cx);
	bool result = sbbs->term->getxy(&x, &y);
	JS_RESUMEREQUEST(cx, rc);

	if (result == true) {
		if ((screen = JS_NewObject(cx, NULL, NULL, obj)) == NULL)
			return JS_TRUE;

		JS_DefineProperty(cx, screen, "x", INT_TO_JSVAL(x)
		                  , NULL, NULL, JSPROP_ENUMERATE);
		JS_DefineProperty(cx, screen, "y", INT_TO_JSVAL(y)
		                  , NULL, NULL, JSPROP_ENUMERATE);

		JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(screen));
	}
	return JS_TRUE;
}

static JSBool
js_cursor_home(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	rc = JS_SUSPENDREQUEST(cx);
	sbbs->term->cursor_home();
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_cursor_up(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	int32      val = 1;
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &val))
			return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	if (val > 0)
		sbbs->term->cursor_up(val);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_cursor_down(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	int32      val = 1;
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &val))
			return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	if (val > 0)
		sbbs->term->cursor_down(val);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_cursor_right(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	int32      val = 1;
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &val))
			return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	if (val > 0)
		sbbs->term->cursor_right(val);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_cursor_left(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	int32      val = 1;
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &val))
			return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	if (val > 0)
		sbbs->term->cursor_left(val);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_backspace(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	jsrefcount rc;
	int32      val = 1;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &val))
			return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	if (val > 0)
		sbbs->term->backspace(val);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_creturn(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	rc = JS_SUSPENDREQUEST(cx);
	sbbs->term->carriage_return();
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_linefeed(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	jsrefcount rc;
	int32      val = 1;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &val))
			return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	if (val > 0)
		sbbs->term->line_feed(val);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_clearkeybuf(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t* sbbs;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	sbbs->keybufbot = sbbs->keybuftop = 0;
	RingBufReInit(&sbbs->inbuf);
	return JS_TRUE;
}

static JSBool
js_ansi_getdims(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->term->getdims()));
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_getdims(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	rc = JS_SUSPENDREQUEST(cx);
	sbbs->getdimensions();
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

/* Asymmetric lock helper: callers (e.g., the JS console.lock_input(true|false)
 * binding, hotkey handlers) take the mutex on one call and release it on a
 * paired later call. The function intentionally leaves the mutex in either
 * the locked or the unlocked state depending on its argument. Coverity's lock
 * tracker can't model this contract, so it flags the lock=true path as
 * "returning without unlocking" and propagates the same complaint to every
 * indirect caller. */
void
js_do_lock_input(JSContext *cx, JSBool lock)
{
	sbbs_t* sbbs;

	if ((sbbs = (sbbs_t*)JS_GetContextPrivate(cx)) == NULL)
		return;

	if (lock) {
		// coverity[LOCK:SUPPRESS]
		pthread_mutex_lock(&sbbs->input_thread_mutex);
	} else {
		// coverity[LOCK:SUPPRESS]
		pthread_mutex_unlock(&sbbs->input_thread_mutex);
	}
}

static JSBool
js_lock_input(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	JSBool     lock = TRUE;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc && !JSVAL_NULL_OR_VOID(argv[0]))
		JS_ValueToBoolean(cx, argv[0], &lock);

	rc = JS_SUSPENDREQUEST(cx);
	if (lock) {
		pthread_mutex_lock(&sbbs->input_thread_mutex);
	} else {
		pthread_mutex_unlock(&sbbs->input_thread_mutex);
	}
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_telnet_cmd(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	int32      cmd, opt = 0;
	int32      wait = 0;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (!JS_ValueToInt32(cx, argv[0], &cmd))
		return JS_FALSE;
	if (argc > 1) {
		if (!JS_ValueToInt32(cx, argv[1], &opt))
			return JS_FALSE;
	}
	if (argc > 2) {
		if (!JS_ValueToInt32(cx, argv[2], &wait))
			return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	if (wait) {
		if (sbbs->request_telnet_opt((uchar)cmd, (uchar)opt, wait) == true) {
			JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
		} else {
			JS_SET_RVAL(cx, arglist, JSVAL_FALSE);
		}
	} else
		sbbs->send_telnet_cmd((uchar)cmd, (uchar)opt);
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_term_supports(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *    argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	int32      flags;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &flags))
			return JS_FALSE;
		rc = JS_SUSPENDREQUEST(cx);
		JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->term->supports(flags)));
		JS_RESUMEREQUEST(cx, rc);
	} else {
		rc = JS_SUSPENDREQUEST(cx);
		flags = sbbs->term->flags();
		JS_RESUMEREQUEST(cx, rc);
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(flags));
	}

	return JS_TRUE;
}

/* console.simulate_type(str [,with_typos=true] [,speed_factor=1.0])
 *
 * Output a string with per-character typing delays and optional
 * fat-finger / transposition typo simulation. Delegates to
 * sbbs_t::simulate_type (chat.cpp). Used by chat_llm.js's streaming
 * mode to emit tokens as they arrive over SSE.
 *
 * UTF-8 -> CP437 conversion: if the caller's terminal doesn't support
 * UTF-8, we transform the input string in place so smart-quotes, em
 * dashes, etc. become their CP437 equivalents (or "?" for unmappable
 * chars like emojis). Otherwise the bytes pass through unchanged.
 * Same safety net the C++ chat_llm_session applies to non-streamed
 * replies; without this, streaming bypasses the conversion and the
 * caller sees garbage like "ΓÇÖ" for a curly apostrophe.
 */
static JSBool
js_simulate_type(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval*     argv = JS_ARGV(cx, arglist);
	sbbs_t*    sbbs;
	char*      cstr = NULL;
	size_t     cstr_sz = 0;
	JSBool     with_typos = JS_TRUE;
	double     speed_factor = 1.0;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc < 1)
		return JS_TRUE;

	JSVALUE_TO_RASTRING(cx, argv[0], cstr, &cstr_sz, NULL);
	if (cstr == NULL)
		return JS_FALSE;

	if (argc >= 2 && !JSVAL_NULL_OR_VOID(argv[1]))
		JS_ValueToBoolean(cx, argv[1], &with_typos);
	if (argc >= 3 && !JSVAL_NULL_OR_VOID(argv[2])) {
		double n;
		if (JS_ValueToNumber(cx, argv[2], &n) && !isnan(n))
			speed_factor = n;
	}

	rc = JS_SUSPENDREQUEST(cx);
	if (!sbbs->term->supports(UTF8))
		utf8_to_cp437_inplace(cstr);
	sbbs->simulate_type(cstr, with_typos == JS_TRUE, speed_factor);
	JS_RESUMEREQUEST(cx, rc);

	free(cstr);
	return JS_TRUE;
}

static JSBool
js_term_updated(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(sbbs->update_nodeterm()));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

size_t
js_cx_input_pending(JSContext *cx)
{
	sbbs_t* sbbs;

	if ((sbbs = (sbbs_t*)JS_GetContextPrivate(cx)) == NULL)
		return 0;

	return sbbs->keybuf_level() + RingBufFull(&sbbs->inbuf);
}

static JSBool
js_install_event(JSContext *cx, uintN argc, jsval *arglist, BOOL once)
{
	jsval *               argv = JS_ARGV(cx, arglist);
	js_callback_t*        cb;
	JSObject *            obj = JS_THIS_OBJECT(cx, arglist);
	JSFunction *          ecb;
	char                  operation[16];
	enum js_event_type    et;
	size_t                slen;
	struct js_event_list *ev;
	sbbs_t *              sbbs;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if (argc != 2) {
		JS_ReportError(cx, "console.on() and console.once() require exactly two parameters");
		return JS_FALSE;
	}
	ecb = JS_ValueToFunction(cx, argv[1]);
	if (ecb == NULL) {
		return JS_FALSE;
	}
	JSVALUE_TO_STRBUF(cx, argv[0], operation, sizeof(operation), &slen);
	HANDLE_PENDING(cx, NULL);
	if (strcmp(operation, "read") == 0) {
		if (once)
			et = JS_EVENT_CONSOLE_INPUT_ONCE;
		else
			et = JS_EVENT_CONSOLE_INPUT;
	}
	else {
		JS_ReportError(cx, "event parameter must be 'read'");
		return JS_FALSE;
	}

	cb = &sbbs->js_callback;
	if (cb == NULL) {
		return JS_FALSE;
	}
	if (!cb->events_supported) {
		JS_ReportError(cx, "events not supported");
		return JS_FALSE;
	}

	ev = (struct js_event_list *)malloc(sizeof(*ev));
	if (ev == NULL) {
		JS_ReportError(cx, "error allocating %lu bytes", sizeof(*ev));
		return JS_FALSE;
	}
	ev->prev = NULL;
	ev->next = cb->events;
	if (ev->next)
		ev->next->prev = ev;
	ev->type = et;
	ev->cx = obj;
	JS_AddObjectRoot(cx, &ev->cx);
	ev->cb = ecb;
	ev->cbobj = JSVAL_TO_OBJECT(argv[1]);
	JS_AddObjectRoot(cx, &ev->cbobj);
	ev->id = cb->next_eid++;
	ev->data.sock = sbbs->client_socket;
	cb->events = ev;

	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(ev->id));
	return JS_TRUE;
}

static JSBool
js_clear_console_event(JSContext *cx, uintN argc, jsval *arglist, BOOL once)
{
	jsval *            argv = JS_ARGV(cx, arglist);
	enum js_event_type et;
	char               operation[16];
	size_t             slen;
	sbbs_t *           sbbs;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if (argc != 2) {
		JS_ReportError(cx, "console.clearOn() and console.clearOnce() require exactly two parameters");
		return JS_FALSE;
	}
	JSVALUE_TO_STRBUF(cx, argv[0], operation, sizeof(operation), &slen);
	HANDLE_PENDING(cx, NULL);
	if (strcmp(operation, "read") == 0) {
		if (once)
			et = JS_EVENT_CONSOLE_INPUT_ONCE;
		else
			et = JS_EVENT_CONSOLE_INPUT;
	}
	else {
		JS_SET_RVAL(cx, arglist, JSVAL_VOID);
		return JS_TRUE;
	}

	return js_clear_event(cx, arglist, &sbbs->js_callback, et, 1);
}

static JSBool
js_once(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_install_event(cx, argc, arglist, TRUE);
}

static JSBool
js_clearOnce(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_clear_console_event(cx, argc, arglist, TRUE);
}

static JSBool
js_on(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_install_event(cx, argc, arglist, FALSE);
}

static JSBool
js_clearOn(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_clear_console_event(cx, argc, arglist, FALSE);
}

static JSBool
js_progress(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval * argv = JS_ARGV(cx, arglist);
	sbbs_t* sbbs;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	if (argc < 3) {
		JS_ReportError(cx, "Invalid number of arguments to function");
		return JS_FALSE;
	}

	JSString* js_str = JS_ValueToString(cx, argv[0]);
	if (js_str == NULL)
		return JS_FALSE;
	int32     count = 0;
	int32     total = 1;
	int32     interval = 500;
	uintN     argn = 1;
	if (argc > argn) {
		if (!JS_ValueToInt32(cx, argv[argn], &count))
			return JS_FALSE;
		argn++;
	}
	if (argc > argn) {
		if (!JS_ValueToInt32(cx, argv[argn], &total))
			return JS_FALSE;
		argn++;
	}
	if (argc > argn) {
		if (!JSVAL_NULL_OR_VOID(argv[argn]) && !JS_ValueToInt32(cx, argv[argn], &interval))
			return JS_FALSE;
		argn++;
	}
	char* p = NULL;
	JSSTRING_TO_MSTRING(cx, js_str, p, NULL);
	if (p == NULL)
		return JS_FALSE;
	sbbs->progress(p, count, total, interval);
	free(p);
	return JS_TRUE;
}

static JSBool
js_flush(JSContext *cx, uintN argc, jsval *arglist)
{
	sbbs_t*    sbbs;
	jsrefcount rc;

	if ((sbbs = (sbbs_t*)js_GetClassPrivate(cx, JS_THIS_OBJECT(cx, arglist), &js_console_class)) == NULL)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	SetEvent(sbbs->outbuf.highwater_event);
	SetEvent(sbbs->outbuf.data_event);
	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static jsSyncMethodSpec js_console_functions[] = {
	{"inkey",           js_inkey,           0, JSTYPE_STRING,   JSDOCSTR("[number k_mode=K_NONE] [,number timeout=0]")
	 , JSDOCSTR("Get a single key with optional *timeout* in milliseconds (defaults to 0, for no wait).\\\n"
		        "Returns an empty string (or `null` when the `K_NUL` *k_mode* flag is used) if there is no "
		        "input (e.g. timeout occurs).\\\nSee `K_*` in `sbbsdefs.js` for *k_mode* flags.")
	 , 311
	},
	{"getkey",          js_getkey,          0, JSTYPE_STRING,   JSDOCSTR("[number k_mode=K_NONE]")
	 , JSDOCSTR("Get a single key, with wait.\\\nSee `K_*` in `sbbsdefs.js` for *k_mode* flags.")
	 , 310
	},
	{"getstr",          js_getstr,          0, JSTYPE_STRING,   JSDOCSTR("[string default_value] [,number maxlen=128] [,number k_mode=K_NONE] [,number width] [,array history]")
	 , JSDOCSTR("Get a text string from the user.\\\nSee `K_*` in `sbbsdefs.js` for *k_mode* flags.\\\n"
		        "*width* is the number of columns for the input, instead of the rest of the line. Longer input (up "
		        "to *maxlen*) scrolls within them, unless *k_mode* includes `K_WORDWRAP`, `K_CHAT`, `K_LINEWRAP` or "
		        "`K_NOECHO`.\\\n"
		        "*history[]* allows a command history (array of strings) to be recalled using the up/down "
		        "arrow keys."
		        "\\\nArguments are matched by type and may be given in any order; those of the same type, in the "
		        "order shown."
		        )
	 , 310
	},
	{"getnum",          js_getnum,          0, JSTYPE_NUMBER,   JSDOCSTR("[number maxnum [,number default] [,bool navkeys=false]]")
	 , JSDOCSTR("Get a number between 1 and *maxnum* from the user with a default value of *default*, "
		        "returns `-1` if the user hit the quit key or Ctrl-C. When *navkeys* is `true`, a "
		        "navigation key (`KEY_UP`, `KEY_DOWN`, `KEY_HOME`, `KEY_END`, `KEY_PAGEUP` or "
		        "`KEY_PAGEDN`) hit before any digits is returned as a *string* (*navkeys* argument added "
		        "in v3.22)")
	 , 310
	},
	{"getkeys",         js_getkeys,         1, JSTYPE_NUMBER,   JSDOCSTR("[string keys] [,number maxnum] [,number k_mode=K_UPPER]")
	 , JSDOCSTR("Get one key from of a list of valid command *keys* (any key, if not specified), or a "
		        "number between 1 and *maxnum*"
		        "\\\nArguments are matched by type and may be given in any order; those of the same type, in the "
		        "order shown.")
	 , 310
	},
	{"gettemplate",     js_gettemplate,     1, JSTYPE_STRING,   JSDOCSTR("string format [,string default_value] [,number k_mode=K_NONE]")
	 , JSDOCSTR("Get an input string based on specified template"
		        "\\\nArguments are matched by type and may be given in any order; those of the same type, in the "
		        "order shown.")
	 , 310
	},
	{"ungetstr",        js_ungetstr,        1, JSTYPE_BOOLEAN,  JSDOCSTR("string characters")
	 , JSDOCSTR("Append characters into the receive input buffer")
	 , 310
	},
	{"ungetkeys",       js_ungetkeys,       1, JSTYPE_BOOLEAN,  JSDOCSTR("string characters [,bool insert=false]")
	 , JSDOCSTR("Insert or append characters (i.e. keys) into the remote keyboard input buffer")
	 , 320
	},
	{"yesno",           js_yesno,           2, JSTYPE_BOOLEAN,  JSDOCSTR("string question [,number p_mode=P_NONE]")
	 , JSDOCSTR("YES/no question - returns `true` if 'yes' is selected")
	 , 310
	},
	{"noyes",           js_noyes,           2, JSTYPE_BOOLEAN,  JSDOCSTR("string question [,number p_mode=P_NONE]")
	 , JSDOCSTR("NO/yes question - returns `true` if 'no' is selected")
	 , 310
	},
	{"mnemonics",       js_mnemonics,       1, JSTYPE_VOID,     JSDOCSTR("string text [,number p_mode=P_NONE]")
	 , JSDOCSTR("Print a mnemonics string, command keys highlighted with tilde (~) characters")
	 , 310
	},
	{"clear",           js_clear,           0, JSTYPE_VOID,     JSDOCSTR("[string|number attribute] [,bool autopause=true]")
	 , JSDOCSTR("Clear screen and home cursor, "
		        "optionally setting current attribute first"
		        "\\\n*attribute* may be left out: a boolean given first is *autopause*.")
	 , 310
	},
	{"home",            js_cursor_home,     0, JSTYPE_VOID,     JSDOCSTR("")
	 , JSDOCSTR("Send cursor to home position (x,y:1,1)")
	 , 311
	},
	{"clearline",       js_clearline,       0, JSTYPE_VOID,     JSDOCSTR("[number|string attribute]")
	 , JSDOCSTR("Clear current line, "
		        "optionally setting current attribute first")
	 , 310
	},
	{"cleartoeol",      js_cleartoeol,      0, JSTYPE_VOID,     JSDOCSTR("[number|string attribute]")
	 , JSDOCSTR("Clear to end-of-line, "
		        "optionally setting current attribute first")
	 , 311
	},
	{"cleartoeos",      js_cleartoeos,      0, JSTYPE_VOID,     JSDOCSTR("[number|string attribute]")
	 , JSDOCSTR("Clear to end-of-screen, "
		        "optionally setting current attribute first")
	 , 32002
	},
	{"crlf",            js_newline,         0, JSTYPE_ALIAS , NULL, NULL, 310},
	{"newline",         js_newline,         0, JSTYPE_VOID,     JSDOCSTR("[number count=1]")
	 , JSDOCSTR("Output *count* number of new-line sequences (e.g. carriage-return/line-feed pairs), AKA "
	            "`crlf() does perform pause`")
	 , 310
	},
	{"cond_newline",    js_cond_newline,    0,  JSTYPE_VOID,    JSDOCSTR("")
	 , JSDOCSTR("Output a new-line sequence only if the current cursor position is beyond left-most column of the terminal screen")
	 , 320
	},
	{"cond_blankline",  js_cond_blankline,  0,  JSTYPE_VOID,    JSDOCSTR("")
	 , JSDOCSTR("Output a new-line sequence followed by a second new-line sequence only if necessary to create a visible blank link")
	 , 320
	},
	{"cond_contline",   js_cond_contline,   0,  JSTYPE_VOID,    JSDOCSTR("")
	 , JSDOCSTR("Output a text continuation line (i.e. the *LongLineContinuationPrefix* text string) only "
		        "if the current cursor position is beyond left-most column of a narrow (< 80 column) "
		        "terminal screen")
	 , 320
	},
	{"pause",           js_pause,           0, JSTYPE_BOOLEAN,  JSDOCSTR("[bool set_abort=true]")
	 , JSDOCSTR("Display pause prompt and wait for key hit, returns `false` if user responded with "
		        "Quit/Abort key.\\\nPassing `false` for the *set_abort* argument will prevent the "
		        "''console.aborted'' flag from being set by this method.")
	 , 310
	},
	{"beep",            js_beep,            1, JSTYPE_VOID,     JSDOCSTR("[number count=1]")
	 , JSDOCSTR("Beep for *count* number of times (default count is 1)")
	 , 311
	},
	{"fade_out",        js_fade_out,        0, JSTYPE_BOOLEAN,  JSDOCSTR("[number milliseconds=500]")
	 , JSDOCSTR("Fade the terminal's 16 colors to black, by changing its palette (see `palette`). "
		        "Draw the next screen and then call `fade_in()`; the colors are also restored before waiting for "
		        "a key.\\\n"
		        "Returns `false` if the terminal's palette cannot be changed, or the user has turned "
		        "Animation off.")
	 , 322
	},
	{"fade_in",         js_fade_in,         0, JSTYPE_BOOLEAN,  JSDOCSTR("[number milliseconds=500]")
	 , JSDOCSTR("Fade the terminal's 16 colors in from black (after `fade_out()`), to the colors the user's "
		        "terminal had at logon (at once if the user has turned Animation off).\\\n"
		        "Returns `false` if the terminal's palette cannot be changed.")
	 , 322
	},
	{"pulse",           js_pulse,           0, JSTYPE_BOOLEAN,  JSDOCSTR("[string|number|bool color] [,number milliseconds=1500]")
	 , JSDOCSTR("Pulse one of the terminal's 16 colors (see `palette`) while waiting for a key, from full "
		        "brightness to about a third and back, once every *milliseconds*. *color* is a foreground color "
		        "as an attribute string, as in `ctrl/attr.ini` (e.g. `\"HM\"` for bright magenta), or a "
		        "number (0-15). Every character on screen in that color pulses. A clear screen stops the "
		        "pulse, as does `pulse(false)`.\\\n"
		        "Without a *color* (or with `true`), pulses the text that follows in the current color, as "
		        "`@PULSE@` does, without pulsing anything else on the screen, and returns the color "
		        "(attribute number), or `false` if it can't. On a 256-color terminal, the text is drawn in a "
		        "spare palette entry that looks like the current color; otherwise the text switches to the "
		        "first color in `ctrl/attr.ini`'s `pulse` list that isn't on the screen (bright colors "
		        "first). With "
		        "`\"unused\"`, uses a color from that list (as `@PULSE:UNUSED@` does); with `\"next\"`, does "
		        "the same but starts after the color it picked last time, as `@PULSE:NEXT@` does, so "
		        "successive calls rotate through them. Nothing pulses if the user has turned Animation off.\\\n"
		        "Returns `false` if the terminal's palette cannot be changed.")
	 , 322
	},
	{"marquee",         js_marquee,         1, JSTYPE_BOOLEAN,  JSDOCSTR("string text [,number width] [,number milliseconds=150] [,number hold=1000] [,bool|string bounce_or_style=false]")
	 , JSDOCSTR("Display *text* (which may contain Ctrl-A attribute codes) in a field *width* columns wide "
		        "at the cursor (default: to the end of the line), scrolling it right to left, one column every "
		        "*milliseconds*, while waiting for a key, as the `@MARQ@` @-code does. Each time the start of "
		        "the text is at the left of the field, it stays there for *hold* milliseconds. With *bounce* "
		        "`true` (or *style* `\"bounce\"`), the text slides back and forth between its start and its end "
		        "instead, staying at each for *hold* milliseconds, as the `@BOUNCE@` @-code does. With *style* "
		        "`\"ticker\"`, the text scrolls out of the field before it comes back in at the right, as the "
		        "`@TICKER@` @-code does. *bounce* or *style* can be given in any position "
		        "after *text* (e.g. `marquee(text, true)` or `marquee(text, 40, \"ticker\")`). Text shorter than "
		        "the field scrolls through it the same way, followed by blanks to the field's width, or when "
		        "bouncing, slides back and forth between the field's edges, staying at each for *hold* "
		        "milliseconds. Text exactly as wide as the field never moves. "
		        "A clear screen ends the scrolling, as does scrolling the field off the "
		        "screen, printing over it, or `marquee(false)`.\\\n"
		        "Returns `true` if the text moves: it is not exactly as wide as the field, and the terminal can move "
		        "its cursor (ANSI or PETSCII) at 9600 bps or faster, and the user hasn't turned Animation off.")
	 , 322
	},
	{"glint_start",     js_glint_start,     0, JSTYPE_BOOLEAN,  JSDOCSTR("")
	 , JSDOCSTR("Start recording the characters printed at the cursor, to glint them with `glint_end()`, as "
		        "the `@GLINT@` @-code does.\\\n"
		        "Returns `false` if a recording is already under way.")
	 , 322
	},
	{"glint_end",       js_glint_end,       0, JSTYPE_BOOLEAN,  JSDOCSTR("[number milliseconds=60] [,number hold=3000] [,string|number attr]")
	 , JSDOCSTR("End the recording `glint_start()` began: while waiting for a key, a highlight in color *attr* "
		        "(a number, or attribute letters as in `attr.ini`, e.g. `\"YH\"`; default: `glint_attr`, "
		        "or bright white) then moves across the characters printed, one every "
		        "*milliseconds*, every *hold* milliseconds. The glint ends as a marquee does.\\\n"
		        "Returns `true` if the characters glint: they were printed on one row, a column each, and the "
		        "terminal can move its cursor (ANSI or PETSCII) at 9600 bps or faster, and the user hasn't turned "
		        "Animation off.")
	 , 322
	},
	{"play_sound",      js_play_sound,      1, JSTYPE_BOOLEAN,  JSDOCSTR("string filename [,number|string volume=100]")
	 , JSDOCSTR("Play a sound effect file (a bare filename in the `text/sound` directory, or a path) on the "
		        "user's terminal, uploading it to the terminal's audio file cache first, if necessary. *volume* "
		        "is a percentage or a string with a `dB` suffix (e.g. `\"-6dB\"`).\\\n"
		        "Returns `false` if the terminal cannot play audio files, the user has disabled sound or ANSI, "
		        "or the file is unusable.")
	 , 322
	},
	{"play_music",      js_play_music,      1, JSTYPE_BOOLEAN,  JSDOCSTR("string filename [,number|string volume=100]")
	 , JSDOCSTR("Play a music file (a bare filename in the `text/sound` directory, or a path) as looping "
		        "background music on the user's terminal, replacing any other music playing (music already playing "
		        "the same file is not restarted; only its volume is set). Arguments and return value as "
		        "for `play_sound()`")
	 , 322
	},
	{"play_notes",      js_play_notes,      1, JSTYPE_BOOLEAN,  JSDOCSTR("string notes")
	 , JSDOCSTR("Play a tune on the user's terminal as ANSI music, in the notation of the BASIC `PLAY` statement "
		        "(e.g. `\"MBT140O2L8CDEFG4\"`, where `MB` plays it in the background). Up to 1022 characters.\\\n"
		        "Returns `false`, having sent nothing, if the terminal isn't CTerm-based (e.g. SyncTERM), the user has "
		        "disabled sound or ANSI, or *notes* is too long or contains an invalid character.")
	 , 322
	},
	{"cache_sound",     js_cache_sound,     1, JSTYPE_BOOLEAN,  JSDOCSTR("string filename")
	 , JSDOCSTR("Upload a sound or music file (a bare filename in the `text/sound` directory, or a path) to "
		        "the user's terminal audio file cache without playing it, so a later `play_sound()` or "
		        "`play_music()` of a large file starts without delay")
	 , 322
	},
	{"music_volume",    js_music_volume,    1, JSTYPE_VOID,     JSDOCSTR("number|string volume")
	 , JSDOCSTR("Change the volume of the background music currently playing (a percentage or a string "
		        "with a `dB` suffix)")
	 , 322
	},
	{"stop_music",      js_stop_music,      0, JSTYPE_VOID,     JSDOCSTR("[number fade_ms=0]")
	 , JSDOCSTR("Stop the background music, optionally fading it out over *fade_ms* milliseconds")
	 , 322
	},
	{"stop_sound",      js_stop_sound,      0, JSTYPE_VOID,     JSDOCSTR("")
	 , JSDOCSTR("Stop all sound effects and background music")
	 , 322
	},
	{"print",           js_print,           1, JSTYPE_VOID,     JSDOCSTR("[any value...] or [string text [,number p_mode=P_NONE]]")
	 , JSDOCSTR("Display one or more values as strings (supports Ctrl-A codes, Telnet-escaping, "
		        "auto-screen pausing, etc.).\\\nSupports a limited set of `P_*` flags, e.g. `P_PETSCII` "
		        "and `P_UTF8`."
		        )
	 , 310
	},
	{"write",           js_write,           1, JSTYPE_VOID,     JSDOCSTR("any value [,any value]")
	 , JSDOCSTR("Display one or more values as raw strings (may include NULs)")
	 , 310
	},
	{"writeln",         js_writeln,         1, JSTYPE_VOID,     JSDOCSTR("any value [,any value]")
	 , JSDOCSTR("Display one or more values as raw strings followed by a single carriage-return/line-feed pair (new-line)")
	 , 315
	},
	{"putmsg",          js_putmsg,          1, JSTYPE_VOID,     JSDOCSTR("string text [,number p_mode=P_NONE] [,number orig_columns=0] [,object scope]")
	 , JSDOCSTR("Display message text (Ctrl-A codes, @-codes, pipe codes, etc.).\\\n"
		        " See `P_*` in `sbbsdefs.js` for *p_mode* flags.\\\n"
		        "When `P_WORDWRAP` p_mode flag is specified, *orig_columns* specifies the original text "
		        "column width, if known.\\\nWhen *scope* is specified, `@JS:property@` codes will expand "
		        "the referenced property names."
		        "\\\nOptional arguments are matched by type, in the order shown: any may be left out if the "
		        "argument given in its place has a different type, but don't "
		        "pass `undefined` or `null` for one: the arguments after it would be ignored.")
	 , 310
	},
	{"putmsg_boxed",    js_putmsg_boxed,    1, JSTYPE_BOOLEAN,  JSDOCSTR("string text [,string style=\"SINGLE\"] [,number padding=1] [,number p_mode=P_NONE] [,string alignment=\"CENTER\"] [,string text_alignment=\"LEFT\"]")
	 , JSDOCSTR("Display message text (as `putmsg()` does) in a box, as the `@BOX@` code draws it: "
		        "*style* is a `@BOX:style@` name (e.g. `\"DOUBLE\"`, `\"ORNATE\"` or `\"RANDOM\"`) "
		        "and *padding* the columns between each side and the text.\\\n"
		        "*alignment* (`\"LEFT\"`, `\"CENTER\"` or `\"RIGHT\"`) places the box, and *text_alignment* "
		        "(`\"LEFT\"`, `\"CENTER\"`, `\"RIGHT\"` or `\"JUSTIFY\"`) aligns the text in it.\\\n"
		        "The border is drawn in the current attribute, the inside in the one set by any Ctrl-A "
		        "attribute codes at the start of *text*.\\\n"
		        "Returns `false` if there was no room for the box (the text is then displayed without one, and "
		        "any head and foot in a bar the width of the terminal)."
		        "\\\nOptional arguments are matched by type, in the order shown: any may be left out if the "
		        "argument given in its place has a different type, but don't "
		        "pass `undefined` or `null` for one: the arguments after it would be ignored."
		        "\\\nThey may instead be the properties of one *object* argument: `style`, `padding`, `mode`, `align`, "
		        "`text_align`, `head` and `foot` (text displayed in the top and bottom borders), `head_align` and "
		        "`foot_align` (`\"LEFT\"`, `\"CENTER\"` or `\"RIGHT\"`; by default, `\"LEFT\"` for the head and "
		        "`\"RIGHT\"` for the foot), `head_ends` and `foot_ends` (the two characters drawn around the text, or `\"\"` for none), `head_margin` and `foot_margin` (the columns "
		        "of the border line between the text and the corner it's aligned to, 1 by default), and `full` (`true`: as wide as "
		        "there's room for, instead of sized to the text).")
	 , 322
	},
	{"center",          js_center,          1, JSTYPE_VOID,     JSDOCSTR("string text [,number width]")
	 , JSDOCSTR("Display a string centered on the screen, with an optionally-specified screen width (in columns)")
	 , 310
	},
	{"wide",            js_wide,            1, JSTYPE_VOID,     JSDOCSTR("string text")
	 , JSDOCSTR("Display a string double-wide on the screen (sending \"fullwidth\" Unicode characters when possible)")
	 , 31702
	},
	{"progress",        js_progress,        1, JSTYPE_VOID,     JSDOCSTR("string text, number count, number total [,number interval = 500]")
	 , JSDOCSTR("Display a progress indication bar, updated every *interval* milliseconds")
	 , 31902
	},
	{"strlen",          js_strlen,          1, JSTYPE_NUMBER,   JSDOCSTR("string text [,number p_mode=P_NONE]")
	 , JSDOCSTR("Returns the printed-length (number of columns) of the specified *text*, accounting for "
	            "Ctrl-A codes and UNICODE zero/half/full-width characters")
	 , 310
	},
	{"printfile",       js_printfile,       1, JSTYPE_BOOLEAN,      JSDOCSTR("string filename [,number p_mode=P_NONE] [,number orig_columns=0] [,object scope]")
	 , JSDOCSTR("Print a message text file with optional print mode.\\\n"
		        "When `P_WORDWRAP` p_mode flag is specified, *orig_columns* specifies the original text "
		        "column width, if known.\\\nWhen *scope* is specified, `@JS:property@` codes will expand "
		        "the referenced property names."
		        "\\\nOptional arguments are matched by type, in the order shown: any may be left out if the "
		        "argument given in its place has a different type, but don't "
		        "pass `undefined` or `null` for one: the arguments after it would be ignored.")
	 , 310
	},
	{"printtail",       js_printtail,       2, JSTYPE_BOOLEAN,      JSDOCSTR("string filename [,number lines=5] [,number p_mode=P_NONE] [,number orig_columns=0] [,object scope]")
	 , JSDOCSTR("Print the last *lines* lines of file with optional print mode, original column width, and "
	            "scope."
	            "\\\nArguments are matched by type and may be given in any order; those of the same type, in the "
	            "order shown.")
	 , 310
	},
	{"editfile",        js_editfile,        1, JSTYPE_BOOLEAN,      JSDOCSTR("string filename [,number maxlines=10000] [,number mode=WM_NONE] [,string to] [,string from] [,string subject] [,string msg_area] [,bool clean_quotes=true]")
	 , JSDOCSTR("Edit/create a text file using the user's preferred message editor with optional override "
		"values for the drop file created to communicate metadata to an external editor.\\\n"
		"See `sbbsdefs.js` for possible `WM_*` mode flags."
		"\\\nArguments are matched by type and may be given in any order; those of the same type, in the "
		"order shown.")
	 , 310
	},
	{"uselect",         js_uselect,         0, JSTYPE_NUMBER,   JSDOCSTR("[number index, string title, string item] [,string ars]")
	 , JSDOCSTR("User selection menu: first call for each item, then finally with no arguments (or just "
				"the default item index number) to display a numbered-item selection menu/prompt.\\\n"
				"Returns the index of the selected item or a negative number (e.g. when aborted).  See "
				"also the `uselect_count`, `uselect_title`, and `uselect_items` properties (new in v3.21)."
				"\\\nArguments are matched by type and may be given in any order; those of the same type, in the "
				"order shown.")
	 , 312
	},
	{"saveline",        js_saveline,        0, JSTYPE_BOOLEAN,  JSDOCSTR("")
	 , JSDOCSTR("Push the current console line of text and attributes to a (local) LIFO list of *saved "
	            "lines*")
	 , 310
	},
	{"restoreline",     js_restoreline,     0, JSTYPE_BOOLEAN,  JSDOCSTR("")
	 , JSDOCSTR("Pop the most recently *saved line* of text and attributes and display it on the remote "
	            "console")
	 , 310
	},
	{"ansi",            js_attrstr,         1, JSTYPE_ALIAS , NULL, NULL, 310},
	{"attrstr",         js_attrstr,         1, JSTYPE_STRING,   JSDOCSTR("number attribute [,number current_attribute]")
	 , JSDOCSTR("Returns the control sequence (e.g. ANSI or PETSCII) required to generate the specified "
		        "terminal *attribute* (e.g. `YELLOW|HIGH|BG_BLUE`) on the user's terminal (an empty string "
		        "if the terminal does not support attributes), if *current_attribute* is specified, an "
		        "optimized sequence may be returned")
	 , 322
	},
	{"ansi_save",       js_pushxy,          0, JSTYPE_ALIAS , NULL, NULL, 31001},
	{"ansi_pushxy",     js_pushxy,          0, JSTYPE_ALIAS , NULL, NULL, 310},
	{"pushxy",          js_pushxy,          0, JSTYPE_BOOLEAN,  JSDOCSTR("")
	 , JSDOCSTR("Save the current cursor position (x and y coordinates) in the remote terminal")
	 , 311
	},
	{"ansi_restore",    js_popxy,           0, JSTYPE_ALIAS , NULL, NULL, 31001},
	{"ansi_popxy",      js_popxy,           0, JSTYPE_ALIAS , NULL, NULL, 310},
	{"popxy",           js_popxy,           0, JSTYPE_BOOLEAN,  JSDOCSTR("")
	 , JSDOCSTR("Restore a saved cursor position to the remote terminal (requires terminal support, e.g. ANSI)")
	 , 311
	},
	{"ansi_gotoxy",     js_gotoxy,          1, JSTYPE_ALIAS , NULL, NULL, 310},
	{"gotoxy",          js_gotoxy,          1, JSTYPE_BOOLEAN,  JSDOCSTR("[number x, number y] or [object position]")
	 , JSDOCSTR("Move cursor to a specific screen coordinate (ANSI or PETSCII, 1-based values), arguments "
		        "can be separate x and y coordinates or an object with x and y properties (like that "
		        "returned from `console.getxy()`)")
	 , 311
	},
	{"ansi_up",         js_cursor_up,       0, JSTYPE_ALIAS , NULL, NULL, 310},
	{"up",              js_cursor_up,       0, JSTYPE_VOID,     JSDOCSTR("[number rows=1]")
	 , JSDOCSTR("Move cursor up one or more rows")
	 , 311
	},
	{"ansi_down",       js_cursor_down,     0, JSTYPE_ALIAS , NULL, NULL, 310},
	{"down",            js_cursor_down,     0, JSTYPE_VOID,     JSDOCSTR("[number rows=1]")
	 , JSDOCSTR("Move cursor down one or more rows")
	 , 311
	},
	{"ansi_right",      js_cursor_right,    0, JSTYPE_ALIAS , NULL, NULL, 310},
	{"right",           js_cursor_right,    0, JSTYPE_VOID,     JSDOCSTR("[number columns=1]")
	 , JSDOCSTR("Move cursor right one or more columns")
	 , 311
	},
	{"ansi_left",       js_cursor_left,     0, JSTYPE_ALIAS , NULL, NULL, 310},
	{"left",            js_cursor_left,     0, JSTYPE_VOID,     JSDOCSTR("[number columns=1]")
	 , JSDOCSTR("Move cursor left one or more columns")
	 , 311
	},
	{"ansi_getlines",   js_ansi_getdims,    0, JSTYPE_ALIAS , NULL, NULL, 310},
	{"ansi_getdims",    js_ansi_getdims,    0, JSTYPE_BOOLEAN,  JSDOCSTR("")
	 , JSDOCSTR("Query the dimensions (rows and columns) of the remote ANSI terminal")
	 , 320
	},

	{"getlines",        js_getdims,     0, JSTYPE_ALIAS , NULL, NULL, 31012},
	{"getdimensions",   js_getdims,     0, JSTYPE_VOID,     JSDOCSTR("")
	 , JSDOCSTR("Get the dimensions of user's terminal, querying the remote terminal if possible/appropriate")
	 , 320
	},
	{"ansi_getxy",      js_getxy,           0, JSTYPE_ALIAS , NULL, NULL, 31008},
	{"getxy",           js_getxy,           0, JSTYPE_OBJECT,   JSDOCSTR("")
	 , JSDOCSTR("Query the current cursor position on the remote (ANSI) terminal and returns the "
		        "coordinates as an object (with `x` and `y` properties) or `false` on failure")
	 , 311
	},
	{"lock_input",      js_lock_input,      1, JSTYPE_VOID,     JSDOCSTR("[bool lock=true]")
	 , JSDOCSTR("Lock the user input thread (allowing direct client socket access)")
	 , 310
	},
	{"telnet_cmd",      js_telnet_cmd,      3, JSTYPE_BOOLEAN,      JSDOCSTR("number command [,number option=0] [,number timeout=0]")
	 , JSDOCSTR("Send Telnet command (with optional command option) to remote client"
		        ", if the optional timeout is specified (in milliseconds), then an acknowledgment will be expected and"
		        " the return value will indicate whether or not the client agreed to the command in time")
	 , 317
	},
	{"handle_ctrlkey",  js_handle_ctrlkey,  1, JSTYPE_BOOLEAN,  JSDOCSTR("string|number key [,number k_mode=K_NONE]")
	 , JSDOCSTR("Call internal control key handler for specified control key, returns `true` if handled")
	 , 311
	},
	{"term_supports",   js_term_supports,   1, JSTYPE_BOOLEAN,  JSDOCSTR("[number terminal_flags]")
	 , JSDOCSTR("Either returns *bool*, indicating whether or not the current user/client supports all the "
		        "specified *terminal_flags*, or returns the current user/client's *terminal_flags* "
		        "(numeric bit-field) if no *terminal_flags* were specified (or they were `undefined` or `null`)")
	 , 314
	},
	{"simulate_type",   js_simulate_type,   1, JSTYPE_VOID,     JSDOCSTR("string text [,bool with_typos=true] [,number speed_factor=1.0]")
	 , JSDOCSTR("Output *text* with per-character typing delays and optional fat-finger and transposition "
		        "typo simulation. *speed_factor* multiplies the typing speed (1.0 = legacy guru speed, 2.0 "
		        "= 2x faster, 0 = instant). Used by chat_llm.js for token-by-token streaming output of LLM "
		        "responses.")
	 , 32200
	},
	{"term_updated",    js_term_updated,    1, JSTYPE_BOOLEAN,  JSDOCSTR("")
	 , JSDOCSTR("Update the node's `terminal.ini` file to match the current terminal settings")
	 , 31802
	},
	{"backspace",       js_backspace,       0, JSTYPE_VOID,     JSDOCSTR("[number count=1]")
	 , JSDOCSTR("Send a destructive backspace sequence")
	 , 315
	},
	{"creturn",         js_creturn,         0, JSTYPE_VOID,     JSDOCSTR("")
	 , JSDOCSTR("Send carriage-return (or equivalent) character(s) - moving the cursor to the left-most screen column")
	 , 31700
	},
	{"linefeed",        js_linefeed,        0, JSTYPE_VOID,     JSDOCSTR("[number count=1]")
	 , JSDOCSTR("Send line-feed (or equivalent) character(s) - moving the cursor down one or more screen rows, does not cause a pause")
	 , 320
	},
	{"clearkeybuffer",  js_clearkeybuf,     0, JSTYPE_VOID,     JSDOCSTR("")
	 , JSDOCSTR("Clear keyboard input buffer")
	 , 315
	},
	{"getbyte",         js_getbyte,         1, JSTYPE_NUMBER,   JSDOCSTR("[number timeout=0]")
	 , JSDOCSTR("Returns an unprocessed input byte from the remote terminal with optional *timeout* in "
		        "milliseconds (defaults to 0, for no wait), returns *null* on failure (timeout)")
	 , 31700
	},
	{"putbyte",         js_putbyte,         1, JSTYPE_BOOLEAN,  JSDOCSTR("number value")
	 , JSDOCSTR("Sends an unprocessed byte value to the remote terminal")
	 , 31700
	},
	{"add_hotspot",     js_add_hotspot,     1,  JSTYPE_VOID,    JSDOCSTR("string cmd [,bool hungry=true] [,number min_x] [,number max_x] [,number y]")
	 , JSDOCSTR("Adds a mouse hot-spot (a click-able screen area that generates keyboard input)"
		        "\\\n*hungry* is recognized by its type (a boolean), so it may be left out.")
	 , 31800
	},
	{"add_hint",        js_add_hint,        2,  JSTYPE_BOOLEAN, JSDOCSTR("string cmd, string text")
	 , JSDOCSTR("Sets the hint of the lightbar with the command *cmd*, as an `@HINT:cmd@text` line in a "
	            "displayed file does: *text* may contain Ctrl-A and @-codes, expanded when it is drawn. "
	            "Returns *false* (and sets nothing) when the terminal can't move the cursor")
	 , 32200
	},
	{"get_hover",       js_get_hover,       0,  JSTYPE_STRING, JSDOCSTR("[bool peek=false]")
	 , JSDOCSTR("Returns (and, unless *peek* is `true`, clears) the command of the mouse hot-spot "
	            "(or command word of a mnemonics prompt) the pointer last moved onto, "
	            "reported as the input key `KEY_HOVER` (Ctrl-_) while any-event mouse tracking "
	            "(`MOUSE_MODE_ANY` in `mouse_mode`) is enabled; an empty string when there is none "
	            "(e.g. Ctrl-_ was typed)")
	 , 32200
	},
	{"show_hint",       js_show_hint,       1,  JSTYPE_BOOLEAN, JSDOCSTR("string cmd [,object field]")
	 , JSDOCSTR("Draws the hint of the lightbar with the command *cmd* in the hint *field* (an object with "
	            "`x`, `y` (1-based), `width` and optional `align` (`\"left\"`, `\"right\"` or `\"center\"`) "
	            "and `attr` properties; default: `hint_field`), padded to its width, leaving the cursor and "
	            "attributes as they were. A command with no hint blanks the field. Returns *false* (and draws "
	            "nothing) with no field or when the terminal can't move the cursor")
	 , 32200
	},
	{"clear_hotspots",  js_clear_hotspots,      0,  JSTYPE_VOID,    JSDOCSTR("")
	 , JSDOCSTR("Clear all current mouse hot-spots")
	 , 31800
	},
	{"scroll_hotspots", js_scroll_hotspots,     0,  JSTYPE_VOID,    JSDOCSTR("[number rows=1]")
	 , JSDOCSTR("Scroll all current mouse hot-spots by the specific number of rows")
	 , 31800
	},
	{"on",          js_on,              2,  JSTYPE_NUMBER,  JSDOCSTR("string type, function callback")
	 , JSDOCSTR("Calls callback whenever the condition type specifies is possible.  Currently, only 'read' is supported for type.  Returns an id suitable for use with clearOn")
	 , 31900
	},
	{"once",        js_once,            2,  JSTYPE_NUMBER,  JSDOCSTR("string type, function callback")
	 , JSDOCSTR("Calls callback the first time the condition type specifies is possible.  Currently, only 'read' is supported for type.  Returns an id suitable for use with clearOnce")
	 , 31900
	},
	{"clearOn",     js_clearOn,         2,  JSTYPE_VOID,    JSDOCSTR("string type, number id")
	 , JSDOCSTR("Removes a callback installed by on")
	 , 31900
	},
	{"clearOnce",       js_clearOnce,           2,  JSTYPE_VOID,    JSDOCSTR("string type, number id")
	 , JSDOCSTR("Removes a callback installed by once")
	 , 31900
	},
	{"flush",       js_flush,           0,  JSTYPE_VOID,    JSDOCSTR("")
	 , JSDOCSTR("Flushes the output buffer")
	 , 31902
	},
	{0}
};


static JSBool js_console_resolve(JSContext *cx, JSObject *obj, jsid id)
{
	char*  name = NULL;
	JSBool ret;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval)) {
			JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(idval), name, NULL);
			HANDLE_PENDING(cx, name);
		}
	}

	ret = js_SyncResolve(cx, obj, name, js_console_properties, js_console_functions, NULL, 0);
	if (name)
		free(name);
	return ret;
}

static JSBool js_console_enumerate(JSContext *cx, JSObject *obj)
{
	return js_console_resolve(cx, obj, JSID_VOID);
}

static JSBool uselect_items_getter(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	sbbs_t*   sbbs;

	if ((sbbs = (sbbs_t*)JS_GetContextPrivate(cx)) == nullptr)
		return JS_FALSE;

	JSObject* array;
	if ((array = JS_NewArrayObject(cx, 0, NULL)) == nullptr)
		return JS_FALSE;
	for (size_t i = 0; i < sbbs->uselect_items.size(); ++i) {
		JSObject* item = JS_NewObject(cx, NULL, NULL, array);
		if (item == nullptr)
			return JS_FALSE;

		JSString* js_str = JS_NewStringCopyZ(cx, sbbs->uselect_items[i].name.c_str());
		if (js_str == nullptr)
			break;
		JS_DefineProperty(cx, item, "name", STRING_TO_JSVAL(js_str), NULL, NULL, JSPROP_ENUMERATE);
		JS_DefineProperty(cx, item, "num", INT_TO_JSVAL(sbbs->uselect_items[i].num), NULL, NULL, JSPROP_ENUMERATE);

		jsval val = OBJECT_TO_JSVAL(item);
		if (!JS_SetElement(cx, array, i, &val))
			return JS_FALSE;
	}
	*vp = OBJECT_TO_JSVAL(array);
	return JS_TRUE;
}

static JSBool bars_getter(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	sbbs_t*   sbbs;

	if ((sbbs = (sbbs_t*)JS_GetContextPrivate(cx)) == nullptr)
		return JS_FALSE;

	JSObject* array;
	if ((array = JS_NewArrayObject(cx, 0, NULL)) == nullptr)
		return JS_FALSE;
	*vp = OBJECT_TO_JSVAL(array);   // root the array while it's populated
	for (size_t i = 0; i < sbbs->term->bars.size(); ++i) {
		const struct lightbar& bar = sbbs->term->bars[i];
		JSObject*              item = JS_NewObject(cx, NULL, NULL, array);
		if (item == nullptr)
			return JS_FALSE;
		jsval                  val = OBJECT_TO_JSVAL(item);
		if (!JS_SetElement(cx, array, i, &val))
			return JS_FALSE;

		JSString* js_str = JS_NewStringCopyZ(cx, bar.cmd.c_str());
		if (js_str == nullptr)
			return JS_FALSE;
		JS_DefineProperty(cx, item, "cmd", STRING_TO_JSVAL(js_str), NULL, NULL, JSPROP_ENUMERATE);
		JS_DefineProperty(cx, item, "x", INT_TO_JSVAL(bar.x + 1), NULL, NULL, JSPROP_ENUMERATE);
		JS_DefineProperty(cx, item, "y", INT_TO_JSVAL(bar.y + 1), NULL, NULL, JSPROP_ENUMERATE);
		JS_DefineProperty(cx, item, "width", INT_TO_JSVAL(bar.width), NULL, NULL, JSPROP_ENUMERATE);
		JS_DefineProperty(cx, item, "attr", INT_TO_JSVAL(bar.attr), NULL, NULL, JSPROP_ENUMERATE);
		if ((js_str = JS_NewStringCopyN(cx, bar.text.c_str(), bar.text.length())) == nullptr)
			return JS_FALSE;
		JS_DefineProperty(cx, item, "text", STRING_TO_JSVAL(js_str), NULL, NULL, JSPROP_ENUMERATE);
		auto hint = sbbs->term->hints.find(bar.cmd);
		if (hint != sbbs->term->hints.end()) {
			if ((js_str = JS_NewStringCopyN(cx, hint->second.c_str(), hint->second.length())) == nullptr)
				return JS_FALSE;
			JS_DefineProperty(cx, item, "hint", STRING_TO_JSVAL(js_str), NULL, NULL, JSPROP_ENUMERATE);
		}
	}
	return JS_TRUE;
}

static JSBool hint_field_getter(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	sbbs_t* sbbs;

	if ((sbbs = (sbbs_t*)JS_GetContextPrivate(cx)) == nullptr)
		return JS_FALSE;

	*vp = JSVAL_VOID;
	if (!sbbs->term->hint_field_set)
		return JS_TRUE;
	const hint_field& field = sbbs->term->hintfield;
	JSObject*         fobj;
	if ((fobj = JS_NewObject(cx, NULL, NULL, obj)) == nullptr)
		return JS_FALSE;
	*vp = OBJECT_TO_JSVAL(fobj);    // root the object while it's populated
	JSString* js_str = JS_NewStringCopyZ(cx, hint_align_name(field.align));
	if (js_str == nullptr)
		return JS_FALSE;
	JS_DefineProperty(cx, fobj, "x", INT_TO_JSVAL(field.x + 1), NULL, NULL, JSPROP_ENUMERATE);
	JS_DefineProperty(cx, fobj, "y", INT_TO_JSVAL(field.y + 1), NULL, NULL, JSPROP_ENUMERATE);
	JS_DefineProperty(cx, fobj, "width", INT_TO_JSVAL(field.width), NULL, NULL, JSPROP_ENUMERATE);
	JS_DefineProperty(cx, fobj, "align", STRING_TO_JSVAL(js_str), NULL, NULL, JSPROP_ENUMERATE);
	JS_DefineProperty(cx, fobj, "attr", INT_TO_JSVAL(field.attr), NULL, NULL, JSPROP_ENUMERATE);
	return JS_TRUE;
}

static JSBool hints_getter(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	sbbs_t* sbbs;

	if ((sbbs = (sbbs_t*)JS_GetContextPrivate(cx)) == nullptr)
		return JS_FALSE;

	JSObject* hints;
	if ((hints = JS_NewObject(cx, NULL, NULL, obj)) == nullptr)
		return JS_FALSE;
	*vp = OBJECT_TO_JSVAL(hints);   // root the object while it's populated
	for (const auto& hint : sbbs->term->hints) {
		JSString* js_str = JS_NewStringCopyN(cx, hint.second.c_str(), hint.second.length());
		if (js_str == nullptr)
			return JS_FALSE;
		jsval val = STRING_TO_JSVAL(js_str);
		if (!JS_SetProperty(cx, hints, hint.first.c_str(), &val))
			return JS_FALSE;
	}
	return JS_TRUE;
}

JSClass js_console_class = {
	"Console"               /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_console_get         /* getProperty	*/
	, js_console_set         /* setProperty	*/
	, js_console_enumerate   /* enumerate	*/
	, js_console_resolve     /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, JS_FinalizeStub        /* finalize		*/
};

JSObject* js_CreateConsoleObject(JSContext* cx, JSObject* parent)
{
	JSObject* obj;
	sbbs_t*   sbbs;

	if ((sbbs = (sbbs_t*)JS_GetContextPrivate(cx)) == NULL)
		return NULL;

	if ((obj = JS_DefineObject(cx, parent, "console", &js_console_class, NULL
	                           , JSPROP_ENUMERATE | JSPROP_READONLY)) == NULL)
		return NULL;

	JS_SetPrivate(cx, obj, sbbs);

	/* Create an array of pre-defined colors */

	JSObject* color_list;

	if ((color_list = JS_NewArrayObject(cx, 0, NULL)) == NULL)
		return NULL;

	if (!JS_DefineProperty(cx, obj, "color_list", OBJECT_TO_JSVAL(color_list)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return NULL;

	for (uint i = 0; i < NUM_COLORS; i++) {

		jsval val = INT_TO_JSVAL(sbbs->cfg.color[i]);
		if (!JS_SetElement(cx, color_list, i, &val))
			return NULL;
	}

	JSObject* array;
	if ((array = JS_NewArrayObject(cx, 0, NULL)) == NULL)
		return NULL;
	if (!JS_DefineProperty(cx, obj, "box_styles", OBJECT_TO_JSVAL(array)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return NULL;
	const char* style;
	for (int i = 0; (style = sbbs_t::box_style_name(i)) != nullptr; i++) {
		JSString* js_str = JS_NewStringCopyZ(cx, style);
		if (js_str == NULL)
			return NULL;
		jsval     val = STRING_TO_JSVAL(js_str);
		if (!JS_SetElement(cx, array, i, &val))
			return NULL;
	}

	// Array to enable uselect loadable module functionality
	if ((array = JS_NewArrayObject(cx, 0, NULL)) == NULL)
		return NULL;
	if (!JS_DefineProperty(cx, obj, "uselect_items", OBJECT_TO_JSVAL(array)
	                       , uselect_items_getter, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return NULL;

	if ((array = JS_NewArrayObject(cx, 0, NULL)) == NULL)
		return NULL;
	if (!JS_DefineProperty(cx, obj, "bars", OBJECT_TO_JSVAL(array)
	                       , bars_getter, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return NULL;

	if (!JS_DefineProperty(cx, obj, "hints", JSVAL_VOID
	                       , hints_getter, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return NULL;

	if (!JS_DefineProperty(cx, obj, "hint_field", JSVAL_VOID
	                       , hint_field_getter, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return NULL;


	return obj;
}

#ifdef BUILD_JSDOCS
void js_register_console_docs(jsdoc_registry_t* reg)
{
	{
		jsdoc_object_t obj = {"console", js_console_desc, 310, js_console_properties, js_console_functions, NULL, NULL, NULL, 0, js_console_doc_properties};

		jsdoc_registry_add(reg, &obj);
	}
}
#endif

#endif  /* JAVSCRIPT */
