/* Synchronet JavaScript "User" Object */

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

#include "sbbs_api.h"
#include "jsdocreg.h"

#ifdef BUILD_JSDOCS
static const char js_user_desc[] = "Class used to represent a user of the system.  See also the [global `user` "
                                   "object](#global-properties), representing current user online.";
static const char js_user_desc_ctor[] = "To create a new user object: `var u = new User;` or: `var u = new User(`*`number`*`);`";
static const char js_user_stats_desc[] = "User statistics (all READ ONLY)";
static const char js_user_security_desc[] = "User security settings";
static const char js_user_limits_desc[] = "User limitations based on security level (all READ ONLY)";
#endif
#include "filedat.h"
#include "js_request.h"
#include "cached_mail_count.h"


#ifdef JAVASCRIPT

struct user_private_t
{
	user_t* user {&storage}; // must be first member for compatibility with js_msgbase.cpp
	user_t storage {};
	JSBool cached {false};
	client_t* client {nullptr};
	struct mqtt* mqtt {nullptr};
	scfg_t* cfg;

	// Don't keep the user base open between reads: over SMB, a shared record
	// lock can outlive its unlock until the file is closed
	void getuserdat(void)
	{
		if (user->number != 0 && !cached) {
			int usernumber = user->number;
			if (::getuserdat(cfg, user) == 0)
				cached = true;
			user->number = usernumber; // Can be zeroed by getuserdat() failure
		}
	}

	cached_mail_count mail_waiting{cfg, user, false, 0};
	cached_mail_count mail_read{cfg, user, false, MSG_READ};
	cached_mail_count mail_unread{cfg, user, false, ~MSG_READ};
	cached_mail_count mail_pending{cfg, user, true, 0};
	cached_mail_count spam_waiting{cfg, user, false, MSG_SPAM};

	user_private_t(scfg_t* cfg)
		: cfg(cfg)
	{}
	user_private_t(scfg_t* cfg, user_t user)
		: storage(user)
		, cached(user.number == 0 ? false : true)
		, cfg(cfg)
	{}
};

/* User Object Properties */
enum {
	USER_PROP_NUMBER
	, USER_PROP_ALIAS
	, USER_PROP_NAME
	, USER_PROP_HANDLE
	, USER_PROP_LANG
	, USER_PROP_NOTE
	, USER_PROP_IPADDR
	, USER_PROP_HOST
	, USER_PROP_COMMENT
	, USER_PROP_NETMAIL
	, USER_PROP_EMAIL    /* READ ONLY */
	, USER_PROP_ADDRESS
	, USER_PROP_LOCATION
	, USER_PROP_ZIPCODE
	, USER_PROP_PASS
	, USER_PROP_PHONE
	, USER_PROP_BIRTH
	, USER_PROP_BIRTHYEAR
	, USER_PROP_BIRTHMONTH
	, USER_PROP_BIRTHDAY
	, USER_PROP_AGE      /* READ ONLY */
	, USER_PROP_MODEM
	, USER_PROP_LASTON
	, USER_PROP_FIRSTON
	, USER_PROP_EXPIRE
	, USER_PROP_PWMOD
	, USER_PROP_DELDATE
	, USER_PROP_LOGONS
	, USER_PROP_LTODAY
	, USER_PROP_TIMEON
	, USER_PROP_TEXTRA
	, USER_PROP_TTODAY
	, USER_PROP_TLAST
	, USER_PROP_POSTS
	, USER_PROP_EMAILS
	, USER_PROP_FBACKS
	, USER_PROP_ETODAY
	, USER_PROP_PTODAY
	, USER_PROP_MAIL_WAITING
	, USER_PROP_READ_WAITING
	, USER_PROP_UNREAD_WAITING
	, USER_PROP_SPAM_WAITING
	, USER_PROP_MAIL_PENDING
	, USER_PROP_BTODAY
	, USER_PROP_DTODAY
	, USER_PROP_ULB
	, USER_PROP_ULS
	, USER_PROP_DLB
	, USER_PROP_DLS
	, USER_PROP_DLCPS
	, USER_PROP_CDT
	, USER_PROP_MIN
	, USER_PROP_LEVEL
	, USER_PROP_FLAGS1
	, USER_PROP_FLAGS2
	, USER_PROP_FLAGS3
	, USER_PROP_FLAGS4
	, USER_PROP_EXEMPT
	, USER_PROP_REST
	, USER_PROP_ROWS
	, USER_PROP_COLS
	, USER_PROP_GENDER
	, USER_PROP_MISC
	, USER_PROP_LEECH
	, USER_PROP_CURSUB
	, USER_PROP_CURDIR
	, USER_PROP_CURXTRN
	, USER_PROP_FREECDT
	, USER_PROP_XEDIT
	, USER_PROP_SHELL
	, USER_PROP_QWK
	, USER_PROP_TMPEXT
	, USER_PROP_CHAT
	, USER_PROP_MAIL
	, USER_PROP_NS_TIME
	, USER_PROP_PROT
	, USER_PROP_LOGONTIME
	, USER_PROP_TIMEPERCALL
	, USER_PROP_TIMEPERDAY
	, USER_PROP_CALLSPERDAY
	, USER_PROP_LINESPERMSG
	, USER_PROP_EMAILPERDAY
	, USER_PROP_POSTSPERDAY
	, USER_PROP_FREECDTPERDAY
	, USER_PROP_DOWNLOADSPERDAY
	, USER_PROP_CACHED
	, USER_PROP_IS_SYSOP
	, USER_PROP_IS_GUEST
	, USER_PROP_IS_ACTIVE
	, USER_PROP_BATUPLST
	, USER_PROP_BATDNLST
};

static JSBool js_user_get(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	jsval      idval;
	const char* s = nullptr;
	char       tmp[128];
	int64_t    val = 0;
	jsint      tiny;
	JSString*  js_str;
	user_private_t* p;
	jsrefcount rc;

	if ((p = (user_private_t*)JS_GetPrivate(cx, obj)) == nullptr)
		return JS_TRUE;

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();
	JS_IdToValue(cx, id, &idval);
	tiny = JSVAL_TO_INT(idval);

	switch (tiny) {
		case USER_PROP_NUMBER:
			val = p->user->number;
			break;
		case USER_PROP_ALIAS:
			s = p->user->alias;
			break;
		case USER_PROP_NAME:
			s = p->user->name;
			break;
		case USER_PROP_HANDLE:
			s = p->user->handle;
			break;
		case USER_PROP_LANG:
			s = p->user->lang;
			break;
		case USER_PROP_NOTE:
			s = p->user->note;
			break;
		case USER_PROP_IPADDR:
			s = p->user->ipaddr;
			break;
		case USER_PROP_HOST:
			s = p->user->host;
			break;
		case USER_PROP_COMMENT:
			s = p->user->comment;
			break;
		case USER_PROP_NETMAIL:
			s = p->user->netmail;
			break;
		case USER_PROP_EMAIL:
			s = usermailaddr(p->cfg, tmp
			                 , (p->cfg->inetmail_misc & NMAIL_ALIAS) || (p->user->rest & UREST_REAL_NAME) ? p->user->alias : p->user->name);
			break;
		case USER_PROP_ADDRESS:
			s = p->user->address;
			break;
		case USER_PROP_LOCATION:
			s = p->user->location;
			break;
		case USER_PROP_ZIPCODE:
			s = p->user->zipcode;
			break;
		case USER_PROP_PASS:
			s = p->user->pass;
			break;
		case USER_PROP_PHONE:
			s = p->user->phone;
			break;
		case USER_PROP_BIRTH:
			s = p->user->birth;
			break;
		case USER_PROP_BIRTHYEAR:
		case USER_PROP_BIRTHMONTH:
		case USER_PROP_BIRTHDAY:
			if (tiny == USER_PROP_BIRTHYEAR)
				val = p->user->birth[0] == '\0' ? 0 : getbirthyear(p->cfg, p->user->birth);
			else if (tiny == USER_PROP_BIRTHMONTH)
				val = getbirthmonth(p->cfg, p->user->birth);
			else
				val = getbirthday(p->cfg, p->user->birth);
			JS_RESUMEREQUEST(cx, rc);
			*vp = val ? DOUBLE_TO_JSVAL((double)val) : JSVAL_VOID; // An unknown part is undefined
			return JS_TRUE;
		case USER_PROP_AGE:
			val = getage(p->cfg, p->user->birth);
			break;
		case USER_PROP_MODEM:
			s = p->user->connection;
			break;
		case USER_PROP_LASTON:
			val = p->user->laston;
			break;
		case USER_PROP_FIRSTON:
			val = p->user->firston;
			break;
		case USER_PROP_EXPIRE:
			val = p->user->expire;
			break;
		case USER_PROP_PWMOD:
			val = p->user->pwmod;
			break;
		case USER_PROP_DELDATE:
			val = p->user->deldate;
			break;
		case USER_PROP_LOGONS:
			val = p->user->logons;
			break;
		case USER_PROP_LTODAY:
			val = p->user->ltoday;
			break;
		case USER_PROP_TIMEON:
			val = p->user->timeon;
			break;
		case USER_PROP_TEXTRA:
			val = p->user->textra;
			break;
		case USER_PROP_TTODAY:
			val = p->user->ttoday;
			break;
		case USER_PROP_TLAST:
			val = p->user->tlast;
			break;
		case USER_PROP_POSTS:
			val = p->user->posts;
			break;
		case USER_PROP_EMAILS:
			val = p->user->emails;
			break;
		case USER_PROP_FBACKS:
			val = p->user->fbacks;
			break;
		case USER_PROP_ETODAY:
			val = p->user->etoday;
			break;
		case USER_PROP_PTODAY:
			val = p->user->ptoday;
			break;
		case USER_PROP_ULB:
			*vp = DOUBLE_TO_JSVAL((jsdouble)p->user->ulb);
			JS_RESUMEREQUEST(cx, rc);
			return JS_TRUE; /* intentional early return */
			break;
		case USER_PROP_ULS:
			val = p->user->uls;
			break;
		case USER_PROP_DLB:
			*vp = DOUBLE_TO_JSVAL((jsdouble)p->user->dlb);
			JS_RESUMEREQUEST(cx, rc);
			return JS_TRUE; /* intentional early return */
			break;
		case USER_PROP_DLS:
			val = p->user->dls;
			break;
		case USER_PROP_DLCPS:
			val = p->user->dlcps;
			break;
		case USER_PROP_BTODAY:
			val = p->user->btoday;
			break;
		case USER_PROP_DTODAY:
			val = p->user->dtoday;
			break;
		case USER_PROP_CDT:
			*vp = DOUBLE_TO_JSVAL((jsdouble)p->user->cdt);
			JS_RESUMEREQUEST(cx, rc);
			return JS_TRUE; /* intentional early return */
		case USER_PROP_MIN:
			val = p->user->min;
			break;
		case USER_PROP_LEVEL:
			val = p->user->level;
			break;
		case USER_PROP_FLAGS1:
			val = p->user->flags1;
			break;
		case USER_PROP_FLAGS2:
			val = p->user->flags2;
			break;
		case USER_PROP_FLAGS3:
			val = p->user->flags3;
			break;
		case USER_PROP_FLAGS4:
			val = p->user->flags4;
			break;
		case USER_PROP_EXEMPT:
			val = p->user->exempt;
			break;
		case USER_PROP_REST:
			val = p->user->rest;
			break;
		case USER_PROP_ROWS:
			val = p->user->rows;
			break;
		case USER_PROP_COLS:
			val = p->user->cols;
			break;
		case USER_PROP_GENDER:
			snprintf(tmp, sizeof(tmp), "%c", p->user->gender);
			s = tmp;
			break;
		case USER_PROP_MISC:
			val = p->user->misc;
			break;
		case USER_PROP_LEECH:
			val = p->user->leech;
			break;
		case USER_PROP_CURSUB:
			s = p->user->cursub;
			break;
		case USER_PROP_CURDIR:
			s = p->user->curdir;
			break;
		case USER_PROP_CURXTRN:
			s = p->user->curxtrn;
			break;

		case USER_PROP_FREECDT:
			*vp = DOUBLE_TO_JSVAL((jsdouble)p->user->freecdt);
			JS_RESUMEREQUEST(cx, rc);
			return JS_TRUE; /* intentional early return */
		case USER_PROP_XEDIT:
			if (p->user->xedit > 0 && p->user->xedit <= p->cfg->total_xedits)
				s = p->cfg->xedit[p->user->xedit - 1]->code;
			else
				s = ""; /* internal editor */
			break;
		case USER_PROP_SHELL:
			s = p->cfg->shell[p->user->shell]->code;
			break;
		case USER_PROP_QWK:
			val = p->user->qwk;
			break;
		case USER_PROP_TMPEXT:
			s = p->user->tmpext;
			break;
		case USER_PROP_CHAT:
			val = p->user->chat;
			break;
		case USER_PROP_MAIL:
			val = p->user->mail;
			break;
		case USER_PROP_NS_TIME:
			val = p->user->ns_time;
			break;
		case USER_PROP_PROT:
			snprintf(tmp, sizeof(tmp), "%c", p->user->prot);
			s = tmp;
			break;
		case USER_PROP_LOGONTIME:
			val = p->user->logontime;
			break;
		case USER_PROP_TIMEPERCALL:
			val = p->cfg->level_timepercall[p->user->level];
			break;
		case USER_PROP_TIMEPERDAY:
			val = p->cfg->level_timeperday[p->user->level];
			break;
		case USER_PROP_CALLSPERDAY:
			val = p->cfg->level_callsperday[p->user->level];
			break;
		case USER_PROP_LINESPERMSG:
			val = p->cfg->level_linespermsg[p->user->level];
			break;
		case USER_PROP_POSTSPERDAY:
			val = p->cfg->level_postsperday[p->user->level];
			break;
		case USER_PROP_EMAILPERDAY:
			val = p->cfg->level_emailperday[p->user->level];
			break;
		case USER_PROP_FREECDTPERDAY:
			val = p->cfg->level_freecdtperday[p->user->level];
			break;
		case USER_PROP_DOWNLOADSPERDAY:
			val = p->cfg->level_downloadsperday[p->user->level];
			break;
		case USER_PROP_MAIL_WAITING:
			val = p->mail_waiting.get();
			break;
		case USER_PROP_READ_WAITING:
			val = p->mail_read.get();
			break;
		case USER_PROP_UNREAD_WAITING:
			val = p->mail_unread.get();
			break;
		case USER_PROP_SPAM_WAITING:
			val = p->spam_waiting.get();
			break;
		case USER_PROP_MAIL_PENDING:
			val = p->mail_pending.get();
			break;

		case USER_PROP_CACHED:
			*vp = BOOLEAN_TO_JSVAL(p->cached);
			JS_RESUMEREQUEST(cx, rc);
			return JS_TRUE;    /* intentional early return */

		case USER_PROP_IS_SYSOP:
			*vp = BOOLEAN_TO_JSVAL(user_is_sysop(p->user));
			JS_RESUMEREQUEST(cx, rc);
			return JS_TRUE;    /* intentional early return */

		case USER_PROP_IS_GUEST:
			*vp = BOOLEAN_TO_JSVAL(user_is_guest(p->user));
			JS_RESUMEREQUEST(cx, rc);
			return JS_TRUE;    /* intentional early return */

		case USER_PROP_IS_ACTIVE:
			*vp = BOOLEAN_TO_JSVAL(user_is_active(p->user));
			JS_RESUMEREQUEST(cx, rc);
			return JS_TRUE;    /* intentional early return */

		case USER_PROP_BATUPLST:
			s = batch_list_name(p->cfg, p->user->number, XFER_BATCH_UPLOAD, tmp, sizeof tmp);
			break;
		case USER_PROP_BATDNLST:
			s = batch_list_name(p->cfg, p->user->number, XFER_BATCH_DOWNLOAD, tmp, sizeof tmp);
			break;

		default:
			/* This must not set vp in order for child objects to work (stats and security) */
			JS_RESUMEREQUEST(cx, rc);
			return JS_TRUE;
	}
	JS_RESUMEREQUEST(cx, rc);
	if (s != nullptr) {
		if ((js_str = JS_NewStringCopyZ(cx, s)) == nullptr)
			return JS_FALSE;
		*vp = STRING_TO_JSVAL(js_str);
	} else
		*vp = DOUBLE_TO_JSVAL((double)val);

	return JS_TRUE;
}

static JSBool js_user_set(JSContext *cx, JSObject *obj, jsid id, JSBool strict, jsval *vp)
{
	jsval      idval;
	char*      str = nullptr;
	uint32     val;
	ulong      usermisc;
	jsint      tiny;
	user_private_t* p;
	int32      usernumber;
	jsrefcount rc;

	if ((p = (user_private_t*)JS_GetPrivate(cx, obj)) == nullptr)
		return JS_TRUE;

	JSVALUE_TO_MSTRING(cx, *vp, str, nullptr);
	HANDLE_PENDING(cx, str);
	if (str == nullptr)
		return JS_FALSE;

	JS_IdToValue(cx, id, &idval);
	tiny = JSVAL_TO_INT(idval);

	rc = JS_SUSPENDREQUEST(cx);
	switch (tiny) {
		case USER_PROP_NUMBER:
			JS_RESUMEREQUEST(cx, rc);
			if (!JS_ValueToInt32(cx, *vp, &usernumber)) {
				free(str);
				return JS_FALSE;
			}
			rc = JS_SUSPENDREQUEST(cx);
			if (usernumber != p->user->number) {
				p->user->number = usernumber;
				p->cached = false;
				p->mail_waiting.reset();
				p->mail_read.reset();
				p->mail_unread.reset();
				p->mail_pending.reset();
				p->spam_waiting.reset();
			}
			break;
		case USER_PROP_ALIAS:
			SAFECOPY(p->user->alias, str);
			/* update user.tab */
			if (putuserstr(p->cfg, p->user->number, USER_ALIAS, p->user->alias) != USER_SUCCESS)
				break;

			/* update name.dat */
			usermisc = getusermisc(p->cfg, p->user->number);
			if (!(usermisc & DELETED))
				putusername(p->cfg, p->user->number, p->user->alias);
			break;
		case USER_PROP_NAME:
			SAFECOPY(p->user->name, str);
			putuserstr(p->cfg, p->user->number, USER_NAME, p->user->name);
			break;
		case USER_PROP_HANDLE:
			SAFECOPY(p->user->handle, str);
			putuserstr(p->cfg, p->user->number, USER_HANDLE, p->user->handle);
			break;
		case USER_PROP_LANG:
			SAFECOPY(p->user->lang, str);
			putuserstr(p->cfg, p->user->number, USER_LANG, p->user->lang);
			break;
		case USER_PROP_NOTE:
			SAFECOPY(p->user->note, str);
			putuserstr(p->cfg, p->user->number, USER_NOTE, p->user->note);
			break;
		case USER_PROP_IPADDR:
			SAFECOPY(p->user->ipaddr, str);
			putuserstr(p->cfg, p->user->number, USER_IPADDR, p->user->ipaddr);
			break;
		case USER_PROP_HOST:
			SAFECOPY(p->user->host, str);
			putuserstr(p->cfg, p->user->number, USER_HOST, p->user->host);
			break;
		case USER_PROP_COMMENT:
			SAFECOPY(p->user->comment, str);
			putuserstr(p->cfg, p->user->number, USER_COMMENT, p->user->comment);
			break;
		case USER_PROP_NETMAIL:
			SAFECOPY(p->user->netmail, str);
			putuserstr(p->cfg, p->user->number, USER_NETMAIL, p->user->netmail);
			break;
		case USER_PROP_ADDRESS:
			SAFECOPY(p->user->address, str);
			putuserstr(p->cfg, p->user->number, USER_ADDRESS, p->user->address);
			break;
		case USER_PROP_LOCATION:
			SAFECOPY(p->user->location, str);
			putuserstr(p->cfg, p->user->number, USER_LOCATION, p->user->location);
			break;
		case USER_PROP_ZIPCODE:
			SAFECOPY(p->user->zipcode, str);
			putuserstr(p->cfg, p->user->number, USER_ZIPCODE, p->user->zipcode);
			break;
		case USER_PROP_PHONE:
			SAFECOPY(p->user->phone, str);
			putuserstr(p->cfg, p->user->number, USER_PHONE, p->user->phone);
			break;
		case USER_PROP_BIRTH:
			parse_birthdate(p->cfg, str, p->user->birth, sizeof p->user->birth);
			putuserstr(p->cfg, p->user->number, USER_BIRTH, p->user->birth);
			break;
		case USER_PROP_BIRTHYEAR:
			if (JS_ValueToECMAUint32(cx, *vp, &val))
				putuserdec32(p->cfg, p->user->number, USER_BIRTH, isoDate_create(val, getbirthmonth(p->cfg, p->user->birth), getbirthday(p->cfg, p->user->birth)));
			break;
		case USER_PROP_BIRTHMONTH:
			if (JS_ValueToECMAUint32(cx, *vp, &val))
				putuserdec32(p->cfg, p->user->number, USER_BIRTH, isoDate_create(getbirthyear(p->cfg, p->user->birth), val, getbirthday(p->cfg, p->user->birth)));
			break;
		case USER_PROP_BIRTHDAY:
			if (JS_ValueToECMAUint32(cx, *vp, &val))
				putuserdec32(p->cfg, p->user->number, USER_BIRTH, isoDate_create(getbirthyear(p->cfg, p->user->birth), getbirthmonth(p->cfg, p->user->birth), val));
			break;
		case USER_PROP_MODEM:
			SAFECOPY(p->user->connection, str);
			putuserstr(p->cfg, p->user->number, USER_CONNECTION, p->user->connection);
			break;
		case USER_PROP_ROWS:
			p->user->rows = atoi(str);
			putuserdec32(p->cfg, p->user->number, USER_ROWS, p->user->rows);
			break;
		case USER_PROP_COLS:
			p->user->cols = atoi(str);
			putuserdec32(p->cfg, p->user->number, USER_COLS, p->user->cols);
			break;
		case USER_PROP_GENDER:
			p->user->gender = TO_UPPERCASE(str[0]);
			if (str[0] != '\0')
				str[1] = '\0';
			putuserstr(p->cfg, p->user->number, USER_GENDER, strupr(str));    /* single char */
			break;
		case USER_PROP_CURSUB:
			SAFECOPY(p->user->cursub, str);
			putuserstr(p->cfg, p->user->number, USER_CURSUB, p->user->cursub);
			break;
		case USER_PROP_CURDIR:
			SAFECOPY(p->user->curdir, str);
			putuserstr(p->cfg, p->user->number, USER_CURDIR, p->user->curdir);
			break;
		case USER_PROP_CURXTRN:
			SAFECOPY(p->user->curxtrn, str);
			putuserstr(p->cfg, p->user->number, USER_CURXTRN, p->user->curxtrn);
			break;
		case USER_PROP_XEDIT:
			p->user->xedit = getxeditnum(p->cfg, str);
			if (strlen(str) > LEN_CODE)
				str[LEN_CODE] = '\0';
			putuserstr(p->cfg, p->user->number, USER_XEDIT, str);
			break;
		case USER_PROP_SHELL:
			p->user->shell = getshellnum(p->cfg, str, 0);
			if (strlen(str) > LEN_CODE)
				str[LEN_CODE] = '\0';
			putuserstr(p->cfg, p->user->number, USER_SHELL, str);
			break;
		case USER_PROP_MISC:
		{
			JS_RESUMEREQUEST(cx, rc);
			if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
				free(str);
				return JS_FALSE;
			}
			rc = JS_SUSPENDREQUEST(cx);
			uint32_t org_misc = p->user->misc;
			putusermisc(p->cfg, p->user->number, p->user->misc = val);
			if ((org_misc ^ val) & TERM_FLAGS) { // One or more terminal flags changed
				/*
				 * Get sbbs_t pointer.
				 * If the global has a "bbs" property that is a BBS class object, then the context
				 * private will be an sbbs_t (ie: running in terminal server), except in a
				 * background script (load(true)): its private is a background_data_t, while
				 * its "bbs" object's is the parent's sbbs_t (which is in use by another thread).
				 */
				jsval jsv;
				JSObject* glob = JS_GetGlobalObject(cx);
				if (JS_GetProperty(cx, glob, "bbs", &jsv)) {
					if (JSVAL_IS_OBJECT(jsv)) {
						extern JSClass js_bbs_class;
						if (JS_InstanceOf(cx, JSVAL_TO_OBJECT(jsv), &js_bbs_class, nullptr)
						    && JS_GetPrivate(cx, JSVAL_TO_OBJECT(jsv)) == JS_GetContextPrivate(cx)) {
							update_terminal(JS_GetContextPrivate(cx), p->user);
						}
					}
				}
			}
			break;
		}
		case USER_PROP_QWK:
			JS_RESUMEREQUEST(cx, rc);
			if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
				free(str);
				return JS_FALSE;
			}
			putuserqwk(p->cfg, p->user->number, p->user->qwk = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;
		case USER_PROP_CHAT:
			JS_RESUMEREQUEST(cx, rc);
			if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
				free(str);
				return JS_FALSE;
			}
			putuserchat(p->cfg, p->user->number, p->user->chat = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;
		case USER_PROP_MAIL:
			JS_RESUMEREQUEST(cx, rc);
			if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
				free(str);
				return JS_FALSE;
			}
			putusermail(p->cfg, p->user->number, p->user->mail = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;
		case USER_PROP_TMPEXT:
			SAFECOPY(p->user->tmpext, str);
			putuserstr(p->cfg, p->user->number, USER_TMPEXT, p->user->tmpext);
			break;
		case USER_PROP_NS_TIME:
			JS_RESUMEREQUEST(cx, rc);
			if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
				free(str);
				return JS_FALSE;
			}
			putuserdatetime(p->cfg, p->user->number, USER_NS_TIME, p->user->ns_time = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;
		case USER_PROP_PROT:
			p->user->prot = TO_UPPERCASE(str[0]);
			if (str[0] != '\0')
				str[1] = '\0';
			putuserstr(p->cfg, p->user->number, USER_PROT, strupr(str)); /* single char */
			break;
		case USER_PROP_LOGONTIME:
			JS_RESUMEREQUEST(cx, rc);
			if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
				free(str);
				return JS_FALSE;
			}
			putuserdatetime(p->cfg, p->user->number, USER_LOGONTIME, p->user->logontime = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;

		/* security properties*/
		case USER_PROP_PASS:
			SAFECOPY(p->user->pass, str);
			putuserstr(p->cfg, p->user->number, USER_PASS, strupr(p->user->pass));
			break;
		case USER_PROP_PWMOD:
			JS_RESUMEREQUEST(cx, rc);
			if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
				free(str);
				return JS_FALSE;
			}
			putuserdatetime(p->cfg, p->user->number, USER_PWMOD, p->user->pwmod = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;
		case USER_PROP_LEVEL:
			p->user->level = atoi(str);
			putuserdec32(p->cfg, p->user->number, USER_LEVEL, p->user->level);
			break;
		case USER_PROP_FLAGS1:
			JS_RESUMEREQUEST(cx, rc);
			if (JSVAL_IS_STRING(*vp)) {
				val = str_to_bits(p->user->flags1 << 1, str) >> 1;
			}
			else {
				if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
					free(str);
					return JS_FALSE;
				}
			}
			putuserflags(p->cfg, p->user->number, USER_FLAGS1, p->user->flags1 = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;
		case USER_PROP_FLAGS2:
			JS_RESUMEREQUEST(cx, rc);
			if (JSVAL_IS_STRING(*vp)) {
				val = str_to_bits(p->user->flags2 << 1, str) >> 1;
			}
			else {
				if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
					free(str);
					return JS_FALSE;
				}
			}
			putuserflags(p->cfg, p->user->number, USER_FLAGS2, p->user->flags2 = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;
		case USER_PROP_FLAGS3:
			JS_RESUMEREQUEST(cx, rc);
			if (JSVAL_IS_STRING(*vp)) {
				val = str_to_bits(p->user->flags3 << 1, str) >> 1;
			}
			else {
				if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
					free(str);
					return JS_FALSE;
				}
			}
			putuserflags(p->cfg, p->user->number, USER_FLAGS3, p->user->flags3 = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;
		case USER_PROP_FLAGS4:
			JS_RESUMEREQUEST(cx, rc);
			if (JSVAL_IS_STRING(*vp)) {
				val = str_to_bits(p->user->flags4 << 1, str) >> 1;
			}
			else {
				if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
					free(str);
					return JS_FALSE;
				}
			}
			putuserflags(p->cfg, p->user->number, USER_FLAGS4, p->user->flags4 = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;
		case USER_PROP_EXEMPT:
			JS_RESUMEREQUEST(cx, rc);
			if (JSVAL_IS_STRING(*vp)) {
				val = str_to_bits(p->user->exempt << 1, str) >> 1;
			}
			else {
				if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
					free(str);
					return JS_FALSE;
				}
			}
			putuserflags(p->cfg, p->user->number, USER_EXEMPT, p->user->exempt = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;
		case USER_PROP_REST:
			JS_RESUMEREQUEST(cx, rc);
			if (JSVAL_IS_STRING(*vp)) {
				val = str_to_bits(p->user->rest << 1, str) >> 1;
			}
			else {
				if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
					free(str);
					return JS_FALSE;
				}
			}
			putuserflags(p->cfg, p->user->number, USER_REST, p->user->rest = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;
		case USER_PROP_CDT:
			p->user->cdt = strtoull(str, nullptr, 0);
			putuserdec64(p->cfg, p->user->number, USER_CDT, p->user->cdt);
			break;
		case USER_PROP_FREECDT:
			p->user->freecdt = strtoull(str, nullptr, 0);
			putuserdec64(p->cfg, p->user->number, USER_FREECDT, p->user->freecdt);
			break;
		case USER_PROP_MIN:
			p->user->min = strtoul(str, nullptr, 0);
			putuserdec32(p->cfg, p->user->number, USER_MIN, p->user->min);
			break;
		case USER_PROP_TEXTRA:
			p->user->textra = (ushort)strtoul(str, nullptr, 0);
			putuserdec32(p->cfg, p->user->number, USER_TEXTRA, p->user->textra);
			break;
		case USER_PROP_EXPIRE:
			JS_RESUMEREQUEST(cx, rc);
			if (!JS_ValueToECMAUint32(cx, *vp, &val)) {
				free(str);
				return JS_FALSE;
			}
			putuserdatetime(p->cfg, p->user->number, USER_EXPIRE, p->user->expire = val);
			rc = JS_SUSPENDREQUEST(cx);
			break;

		case USER_PROP_CACHED:
			JS_ValueToBoolean(cx, *vp, &p->cached);
			JS_RESUMEREQUEST(cx, rc);
			free(str);
			return JS_TRUE;    /* intentional early return */

	}
	free(str);
	if (!user_is_guest(p->user))
		p->cached = false;

	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

#define USER_PROP_FLAGS_A     JSPROP_PERMANENT
#define USER_PROP_FLAGS_RW    JSPROP_PERMANENT | JSPROP_ENUMERATE
#define USER_PROP_FLAGS_RO    JSPROP_PERMANENT | JSPROP_ENUMERATE

static jsSyncPropertySpec js_user_properties[] = {
	//  "name"               , tinyid               , flags              , ver
	{   "number"             , USER_PROP_NUMBER     , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Record number (1-based)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "alias"              , USER_PROP_ALIAS      , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Alias/name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "name"               , USER_PROP_NAME       , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Real name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "handle"             , USER_PROP_HANDLE     , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Chat handle") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "lang"               , USER_PROP_LANG       , USER_PROP_FLAGS_RW , 320
		, JSDOCSTR("Language code (blank, if default, e.g. English)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "note"               , USER_PROP_NOTE       , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Sysop note") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "ip_address"         , USER_PROP_IPADDR     , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("IP address last logged-in from") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "host_name"          , USER_PROP_HOST       , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Host name last logged-in from (AKA `computer`)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "computer"           , USER_PROP_HOST       , USER_PROP_FLAGS_A  , 310 , NULL JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "comment"            , USER_PROP_COMMENT    , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Sysop's comment") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "netmail"            , USER_PROP_NETMAIL    , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("External e-mail address") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "email"              , USER_PROP_EMAIL      , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Local Internet e-mail address\t- READ ONLY") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "address"            , USER_PROP_ADDRESS    , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Street address") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "location"           , USER_PROP_LOCATION   , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Location (e.g. city, state)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "zipcode"            , USER_PROP_ZIPCODE    , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Zip/postal code") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "phone"              , USER_PROP_PHONE      , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Phone number") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "birthdate"          , USER_PROP_BIRTH      , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Birth date in 'YYYYMMDD' format (with `00` for an unknown month or day) or legacy format: 'MM/DD/YY' or 'DD/MM/YY', depending on system configuration") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "birthyear"          , USER_PROP_BIRTHYEAR  , USER_PROP_FLAGS_RW , 31802
		, JSDOCSTR("Birth year, `undefined` if no birth date is set") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "birthmonth"         , USER_PROP_BIRTHMONTH , USER_PROP_FLAGS_RW , 31802
		, JSDOCSTR("Birth month (1-12), `undefined` if unknown") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "birthday"           , USER_PROP_BIRTHDAY   , USER_PROP_FLAGS_RW , 31802
		, JSDOCSTR("Birth day of month (1-31), `undefined` if unknown") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "age"                , USER_PROP_AGE        , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Calculated age in years - READ ONLY") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "connection"         , USER_PROP_MODEM      , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Connection type (protocol, AKA `modem`)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "modem"              , USER_PROP_MODEM      , USER_PROP_FLAGS_A  , 310 , NULL JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "screen_rows"        , USER_PROP_ROWS       , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Terminal rows (0 = auto-detect)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "screen_columns"     , USER_PROP_COLS       , USER_PROP_FLAGS_RW , 31802
		, JSDOCSTR("Terminal columns (0 = auto-detect)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "gender"             , USER_PROP_GENDER     , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Gender type (e.g. M or F or any single-character)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "cursub"             , USER_PROP_CURSUB     , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Current/last message sub-board (internal code)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "curdir"             , USER_PROP_CURDIR     , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Current/last file directory (internal code)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "curxtrn"            , USER_PROP_CURXTRN    , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Current/last external program (internal code) run") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "editor"             , USER_PROP_XEDIT      , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("External message editor (internal code) or *blank* if none") JSDOCTYPE(JSDOC_TYPE_STRING)} ,
	{   "command_shell"      , USER_PROP_SHELL      , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Command shell (internal code)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "settings"           , USER_PROP_MISC       , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Settings bit-flags - see `USER_*` in `sbbsdefs.js` for bit definitions") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "qwk_settings"       , USER_PROP_QWK        , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("QWK packet settings bit-flags - see `QWK_*` in `sbbsdefs.js` for bit definitions") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "chat_settings"      , USER_PROP_CHAT       , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Chat settings bit-flags - see `CHAT_*` in `sbbsdefs.js` for bit definitions") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "mail_settings"      , USER_PROP_MAIL       , USER_PROP_FLAGS_RW , 320
		, JSDOCSTR("Mail settings bit-flags - see `MAIL_*` in `sbbsdefs.js` for bit definitions") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "temp_file_ext"      , USER_PROP_TMPEXT     , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Temporary file type (extension)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "new_file_time"      , USER_PROP_NS_TIME    , USER_PROP_FLAGS_RW , 311
		, JSDOCSTR("New file scan date/time (time_t format)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "newscan_date"       , USER_PROP_NS_TIME    , USER_PROP_FLAGS_A  , 310 , NULL JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "download_protocol"  , USER_PROP_PROT       , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("File transfer protocol (command key)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "logontime"          , USER_PROP_LOGONTIME  , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Logon time (time_t format)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "cached"             , USER_PROP_CACHED     , USER_PROP_FLAGS_RW , 314
		, JSDOCSTR("Record is currently cached in memory") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "is_sysop"           , USER_PROP_IS_SYSOP   , USER_PROP_FLAGS_RO , 315
		, JSDOCSTR("User has a System Operator's security level") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "is_guest"           , USER_PROP_IS_GUEST   , USER_PROP_FLAGS_RO , 321
		, JSDOCSTR("User has the 'Guest' restriction or is not logged-in (user number 0)") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "is_active"          , USER_PROP_IS_ACTIVE  , USER_PROP_FLAGS_RO , 321
		, JSDOCSTR("User account is active, not deleted or marked inactive") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "batch_upload_list"  , USER_PROP_BATUPLST   , USER_PROP_FLAGS_RO , 320
		, JSDOCSTR("Batch upload list file path/name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "batch_download_list", USER_PROP_BATDNLST   , USER_PROP_FLAGS_RO , 320
		, JSDOCSTR("Batch download list file path/name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{0}
};



/* user.security */
static jsSyncPropertySpec js_user_security_properties[] = {
	//  "name"            , tinyid            , flags              , ver
	{   "password"        , USER_PROP_PASS    , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Password") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "password_date"   , USER_PROP_PWMOD   , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Date password last modified (time_t format)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "level"           , USER_PROP_LEVEL   , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Security level (0-99)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "flags1"          , USER_PROP_FLAGS1  , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Flag set #1 (bit-flags) can use +/-[A-?] notation") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "flags2"          , USER_PROP_FLAGS2  , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Flag set #2 (bit-flags) can use +/-[A-?] notation") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "flags3"          , USER_PROP_FLAGS3  , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Flag set #3 (bit-flags) can use +/-[A-?] notation") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "flags4"          , USER_PROP_FLAGS4  , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Flag set #4 (bit-flags) can use +/-[A-?] notation") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "exemptions"      , USER_PROP_EXEMPT  , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Exemption flags (bit-flags) can use +/-[A-?] notation") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "restrictions"    , USER_PROP_REST    , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Restriction flags (bit-flags) can use +/-[A-?] notation") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "credits"         , USER_PROP_CDT     , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Credits") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "free_credits"    , USER_PROP_FREECDT , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Free credits (for today only)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "minutes"         , USER_PROP_MIN     , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Extra minutes (time bank)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "extra_time"      , USER_PROP_TEXTRA  , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Extra minutes (for today only)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "expiration_date" , USER_PROP_EXPIRE  , USER_PROP_FLAGS_RW , 310
		, JSDOCSTR("Expiration date/time (time_t format)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "deletion_date"   , USER_PROP_DELDATE , USER_PROP_FLAGS_RO , 32002
		, JSDOCSTR("Deletion date/time (time_t format) - READ ONLY") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};


/* user.limits: These should be READ ONLY by nature */
static jsSyncPropertySpec js_user_limits_properties[] = {
	//  "name"                   , tinyid                    , flags              , ver
	{   "time_per_logon"         , USER_PROP_TIMEPERCALL     , USER_PROP_FLAGS_RO , 311
		, JSDOCSTR("Time (in minutes) per logon") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "time_per_day"           , USER_PROP_TIMEPERDAY      , USER_PROP_FLAGS_RO , 311
		, JSDOCSTR("Time (in minutes) per day") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "logons_per_day"         , USER_PROP_CALLSPERDAY     , USER_PROP_FLAGS_RO , 311
		, JSDOCSTR("Logons per day") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "lines_per_message"      , USER_PROP_LINESPERMSG     , USER_PROP_FLAGS_RO , 311
		, JSDOCSTR("Lines per message (post or email)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "email_per_day"          , USER_PROP_EMAILPERDAY     , USER_PROP_FLAGS_RO , 311
		, JSDOCSTR("Email sent per day") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "posts_per_day"          , USER_PROP_POSTSPERDAY     , USER_PROP_FLAGS_RO , 311
		, JSDOCSTR("Messages posted per day") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "free_credits_per_day"   , USER_PROP_FREECDTPERDAY   , USER_PROP_FLAGS_RO , 311
		, JSDOCSTR("Free credits given per day") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "file_downloads_per_day" , USER_PROP_DOWNLOADSPERDAY , USER_PROP_FLAGS_RO , 321
		, JSDOCSTR("File downloads per day (0=Unlimited)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};


/* user.stats: These should be READ ONLY by nature */
static jsSyncPropertySpec js_user_stats_properties[] = {
	//  "name"                   , tinyid                   , flags              , ver
	{   "laston_date"            , USER_PROP_LASTON         , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Date of previous logon (time_t format)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "firston_date"           , USER_PROP_FIRSTON        , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Date of first logon (time_t format)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "total_logons"           , USER_PROP_LOGONS         , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Total number of logons") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "logons_today"           , USER_PROP_LTODAY         , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Total logons today") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "total_timeon"           , USER_PROP_TIMEON         , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Total time used (in minutes)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "timeon_today"           , USER_PROP_TTODAY         , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Time used today (in minutes)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "timeon_last_logon"      , USER_PROP_TLAST          , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Time used last session (in minutes)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "total_posts"            , USER_PROP_POSTS          , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Total messages posted") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "total_emails"           , USER_PROP_EMAILS         , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Total e-mails sent") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "total_feedbacks"        , USER_PROP_FBACKS         , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Total feedback messages sent") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "email_today"            , USER_PROP_ETODAY         , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("E-mail sent today") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "posts_today"            , USER_PROP_PTODAY         , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Messages posted today") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "bytes_downloaded_today" , USER_PROP_BTODAY         , USER_PROP_FLAGS_RO , 321
		, JSDOCSTR("Bytes downloaded today") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "files_downloaded_today" , USER_PROP_DTODAY         , USER_PROP_FLAGS_RO , 321
		, JSDOCSTR("Files downloaded today") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "bytes_uploaded"         , USER_PROP_ULB            , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Total bytes uploaded") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "files_uploaded"         , USER_PROP_ULS            , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Total files uploaded") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "bytes_downloaded"       , USER_PROP_DLB            , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Total bytes downloaded") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "files_downloaded"       , USER_PROP_DLS            , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Total files downloaded") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "download_cps"           , USER_PROP_DLCPS          , USER_PROP_FLAGS_RO , 320
		, JSDOCSTR("Latest average download rate, in characters (bytes) per second") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "leech_attempts"         , USER_PROP_LEECH          , USER_PROP_FLAGS_RO , 310
		, JSDOCSTR("Suspected leech downloads") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "mail_waiting"           , USER_PROP_MAIL_WAITING   , USER_PROP_FLAGS_RO , 312
		, JSDOCSTR("Total number of e-mail messages currently waiting in inbox") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "read_mail_waiting"      , USER_PROP_READ_WAITING   , USER_PROP_FLAGS_RO , 31802
		, JSDOCSTR("Number of read e-mail messages currently waiting in inbox") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "unread_mail_waiting"    , USER_PROP_UNREAD_WAITING , USER_PROP_FLAGS_RO , 31802
		, JSDOCSTR("Number of unread e-mail messages currently waiting in inbox") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "spam_waiting"           , USER_PROP_SPAM_WAITING   , USER_PROP_FLAGS_RO , 31802
		, JSDOCSTR("Number of SPAM e-mail messages currently waiting in inbox") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "mail_pending"           , USER_PROP_MAIL_PENDING   , USER_PROP_FLAGS_RO , 312
		, JSDOCSTR("Number of e-mail messages sent, currently pending deletion") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};



static void js_user_finalize(JSContext *cx, JSObject *obj)
{
	user_private_t* p = (user_private_t*)JS_GetPrivate(cx, obj);

	delete p;

	JS_SetPrivate(cx, obj, nullptr);
}

/* Utility functions */
static int get_subnum(JSContext* cx, scfg_t* cfg, jsval *argv, int argc)
{
	int subnum = INVALID_SUB;

	if (argc > 0 && JSVAL_IS_STRING(argv[0])) {
		char * p;
		JSSTRING_TO_ASTRING(cx, JSVAL_TO_STRING(argv[0]), p, LEN_EXTCODE + 2, nullptr);
		subnum = getsubnum(cfg, p);
	} else if (argc > 0 && JSVAL_IS_NUMBER(argv[0])) {
		uint32 i;
		if (!JS_ValueToECMAUint32(cx, argv[0], &i))
			return JS_FALSE;
		subnum = i;
	}
	return subnum;
}

static int get_dirnum(JSContext* cx, scfg_t* cfg, jsval *argv, int argc)
{
	int dirnum = INVALID_DIR;

	if (argc > 0 && JSVAL_IS_STRING(argv[0])) {
		char *p;
		JSSTRING_TO_ASTRING(cx, JSVAL_TO_STRING(argv[0]), p, LEN_EXTCODE + 2, nullptr);
		dirnum = getdirnum(cfg, p);
	} else if (argc > 0 && JSVAL_IS_NUMBER(argv[0])) {
		uint32 i;
		if (!JS_ValueToECMAUint32(cx, argv[0], &i))
			return JS_FALSE;
		dirnum = i;
	}
	return dirnum;
}

extern JSClass js_user_class;

static JSBool
js_chk_ar(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	jsval *    argv = JS_ARGV(cx, arglist);
	uchar*     ar;
	user_private_t* p;
	jsrefcount rc;
	char *     ars = nullptr;
	scfg_t*    scfg;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;
	if (JSVAL_NULL_OR_VOID(argv[0])) {
		JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
		return JS_TRUE;
	}

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	JSVALUE_TO_MSTRING(cx, argv[0], ars, nullptr);
	HANDLE_PENDING(cx, ars);
	if (ars == nullptr)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	ar = arstr(nullptr, ars, scfg, nullptr);
	free(ars);

	p->getuserdat();

	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(chk_ar(scfg, ar, p->user, p->client)));

	if (ar != nullptr)
		free(ar);
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_posted_msg(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	jsval *    argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	uint32     count = 1;
	jsrefcount rc;
	scfg_t*    scfg;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	if (argc) {
		if (js_argvIsNullOrVoid(cx, argv, 0))
			return JS_FALSE;
		if (!JS_ValueToECMAUint32(cx, argv[0], &count))
			return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();

	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(user_posted_msg(scfg, p->user, count)));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_sent_email(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	jsval *    argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	uint32     count = 1;
	JSBool     feedback = false;
	jsrefcount rc;
	scfg_t*    scfg;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	if (argc) {
		if (js_argvIsNullOrVoid(cx, argv, 0))
			return JS_FALSE;
		if (!JS_ValueToECMAUint32(cx, argv[0], &count))
			return JS_FALSE;
	}
	if (argc > 1)
		JS_ValueToBoolean(cx, argv[1], &feedback);

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();

	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(user_sent_email(scfg, p->user, count, feedback)));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_downloaded_file(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	jsval *    argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	uint32     files = 1;
	uint32     bytes = 0;
	jsrefcount rc;
	scfg_t*    scfg;
	int        dirnum = INVALID_DIR;
	char*      fname = nullptr;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	if (argc > 0 && js_argvIsNullOrVoid(cx, argv, 0))
		return JS_FALSE;

	uintN argn = 0;
	if (argc > argn && JSVAL_IS_STRING(argv[argn])) {
		char *p = nullptr;
		JSSTRING_TO_ASTRING(cx, JSVAL_TO_STRING(argv[argn]), p, LEN_EXTCODE + 2, nullptr);
		if (p != nullptr) {
			for (dirnum = 0; dirnum < scfg->total_dirs; dirnum++)
				if (!stricmp(scfg->dir[dirnum]->code, p))
					break;
		}
		argn++;
	}
	if (argc > argn && JSVAL_IS_STRING(argv[argn])) {
		JSSTRING_TO_ASTRING(cx, JSVAL_TO_STRING(argv[argn]), fname, MAX_PATH + 1, nullptr);
		argn++;
	}
	if (argc > argn && JSVAL_IS_NUMBER(argv[argn])) {
		if (!JS_ValueToECMAUint32(cx, argv[argn], &bytes))
			return JS_FALSE;
		argn++;
	}
	if (argc > argn && JSVAL_IS_NUMBER(argv[argn])) {
		if (!JS_ValueToECMAUint32(cx, argv[argn], &files))
			return JS_FALSE;
		argn++;
	}

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();
	if (fname != nullptr && dirnum_is_valid(scfg, dirnum)) {
		JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(user_downloaded_file(scfg, p->user, p->client, dirnum, fname, bytes)));
		mqtt_file_download(p->mqtt, p->user, dirnum, fname, bytes, p->client);
	} else {
		JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(user_downloaded(scfg, p->user, files, bytes)));
	}
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_uploaded_file(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	jsval *    argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	uint32     files = 1;
	uint32     bytes = 0;
	jsrefcount rc;
	scfg_t*    scfg;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	if (argc) {
		if (js_argvIsNullOrVoid(cx, argv, 0))
			return JS_FALSE;
		if (!JS_ValueToECMAUint32(cx, argv[0], &bytes))
			return JS_FALSE;
	}
	if (argc > 1) {
		if (js_argvIsNullOrVoid(cx, argv, 1))
			return JS_FALSE;
		if (!JS_ValueToECMAUint32(cx, argv[1], &files))
			return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();

	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(user_uploaded(scfg, p->user, files, bytes)));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_adjust_credits(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	jsval *    argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	int32      count = 0;
	jsrefcount rc;
	scfg_t*    scfg;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;
	if (js_argvIsNullOrVoid(cx, argv, 0))
		return JS_FALSE;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	if (!JS_ValueToECMAInt32(cx, argv[0], &count))
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();

	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(user_adjust_credits(scfg, p->user, count)));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_adjust_minutes(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	jsval *    argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	int32      count = 0;
	jsrefcount rc;
	scfg_t*    scfg;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;
	if (js_argvIsNullOrVoid(cx, argv, 0))
		return JS_FALSE;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	if (!JS_ValueToECMAInt32(cx, argv[0], &count))
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();

	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(user_adjust_minutes(scfg, p->user, count)));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_get_time_left(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	jsval *    argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	uint32     start_time = 0;
	jsrefcount rc;
	scfg_t*    scfg;
	time_t     tl;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;
	if (js_argvIsNullOrVoid(cx, argv, 0))
		return JS_FALSE;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	if (!JS_ValueToECMAUint32(cx, argv[0], &start_time))
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();

	tl = gettimeleft(scfg, p->user, start_time);
	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(tl > INT32_MAX ? INT32_MAX : (int32) tl));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_can_send_mail(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	jsval *    argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	int32      net_type = 0;
	int32      to_usernum = 0;
	int32      count = 1;
	jsrefcount rc;
	scfg_t*    scfg;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;
	if (js_argvIsNullOrVoid(cx, argv, 0))
		return JS_FALSE;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	if (!JS_ValueToECMAInt32(cx, argv[0], &net_type))
		return JS_FALSE;
	if (argc > 1) {
		if (js_argvIsNullOrVoid(cx, argv, 1))
			return JS_FALSE;
		if (!JS_ValueToECMAInt32(cx, argv[1], &to_usernum))
			return JS_FALSE;
	}
	if (argc > 2) {
		if (js_argvIsNullOrVoid(cx, argv, 2))
			return JS_FALSE;
		if (!JS_ValueToECMAInt32(cx, argv[2], &count))
			return JS_FALSE;
		if (count < 1)
			count = 1;
	}

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();
	bool result = user_can_send_mail(scfg, static_cast<enum smb_net_type>(net_type), to_usernum, static_cast<uint>(count), p->user, /* flags: */ 0
	                                 , nullptr);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_mailbox_full(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *      obj = JS_THIS_OBJECT(cx, arglist);
	jsval *         argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	JSBool          system_sender = JS_FALSE;
	jsrefcount      rc;
	scfg_t*         scfg;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	if (argc > 0 && !JS_ValueToBoolean(cx, argv[0], &system_sender))
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();
	int result = user_mailbox_full(scfg, p->user, system_sender == JS_TRUE, nullptr);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(result));

	return JS_TRUE;
}

static JSBool
js_mailbox_bytes(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *      obj = JS_THIS_OBJECT(cx, arglist);
	user_private_t* p;
	jsrefcount      rc;
	scfg_t*         scfg;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	uint64_t bytes = user_mailbox_bytes(scfg, p->user->number);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, DOUBLE_TO_JSVAL((jsdouble)bytes));

	return JS_TRUE;
}

static JSBool
js_can_send_from_domain(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *      obj = JS_THIS_OBJECT(cx, arglist);
	jsval *         argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	char*           domain = nullptr;
	jsrefcount      rc;
	scfg_t*         scfg;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;
	if (js_argvIsNullOrVoid(cx, argv, 0))
		return JS_FALSE;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	JSVALUE_TO_MSTRING(cx, argv[0], domain, NULL);
	HANDLE_PENDING(cx, domain);
	if (domain == nullptr)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();
	bool result = user_can_send_from_inet_domain(scfg, p->user, domain);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	JS_RESUMEREQUEST(cx, rc);
	free(domain);

	return JS_TRUE;
}

static JSBool
js_can_access_sub(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	jsval *    argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	jsrefcount rc;
	char* access = nullptr;
	scfg_t*    scfg;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;
	if (js_argvIsNullOrVoid(cx, argv, 0))
		return JS_FALSE;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	if (argc > 1 && JSVAL_IS_STRING(argv[1])) {
		JSSTRING_TO_ASTRING(cx, JSVAL_TO_STRING(argv[1]), access, 32, nullptr);
	}

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();
	int subnum = get_subnum(cx, scfg, argv, argc);
	bool result = false;
	if (access == nullptr)
		result = user_can_access_sub(scfg, subnum, p->user, nullptr);
	else if (stricmp(access, "READ") == 0)
		result = user_can_read_sub(scfg, subnum, p->user, nullptr);
	else if (stricmp(access, "POST") == 0)
		result = user_can_post(scfg, subnum, p->user, nullptr, nullptr);
	else if (stricmp(access, "OPERATOR") == 0)
		result = user_is_subop(scfg, subnum, p->user, nullptr);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_can_access_dir(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	jsval *    argv = JS_ARGV(cx, arglist);
	user_private_t* p;
	jsrefcount rc;
	char* access = nullptr;
	scfg_t*    scfg;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;
	if (js_argvIsNullOrVoid(cx, argv, 0))
		return JS_FALSE;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	if (argc > 1 && JSVAL_IS_STRING(argv[1])) {
		JSSTRING_TO_ASTRING(cx, JSVAL_TO_STRING(argv[1]), access, 32, nullptr);
	}

	rc = JS_SUSPENDREQUEST(cx);
	p->getuserdat();
	int dirnum = get_dirnum(cx, scfg, argv, argc);
	bool result = false;
	if (access == nullptr)
		result = user_can_access_dir(scfg, dirnum, p->user, nullptr);
	else if (stricmp(access, "DOWNLOAD") == 0)
		result = user_can_download(scfg, dirnum, p->user, nullptr, nullptr);
	else if (stricmp(access, "UPLOAD") == 0)
		result = user_can_upload(scfg, dirnum, p->user, nullptr, nullptr);
	else if (stricmp(access, "OPERATOR") == 0)
		result = user_is_dirop(scfg, dirnum, p->user, nullptr);
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(result));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}


static JSBool
js_user_close(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj = JS_THIS_OBJECT(cx, arglist);
	user_private_t* p;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (user_private_t*)js_GetClassPrivate(cx, obj, &js_user_class)) == nullptr)
		return JS_FALSE;

	return JS_TRUE;
}

static jsSyncMethodSpec js_user_functions[] = {
	{"compare_ars",     js_chk_ar,          1,  JSTYPE_BOOLEAN, JSDOCSTR("string requirements")
	 , JSDOCSTR("Verify and return `true` if user meets the specified access requirements string.\\\n"
				"Always "
				"returns `true` when passed `nullptr`, `undefined`, or an empty string.\\\n"
				"Note: For the current user of the terminal server, use `bbs.compare_ars()` instead.")
	 , 310},
	{"adjust_credits",  js_adjust_credits,  1,  JSTYPE_BOOLEAN, JSDOCSTR("number count")
	 , JSDOCSTR("Adjust user's credits by *count* (negative to subtract).")
	 , 314},
	{"adjust_minutes",  js_adjust_minutes,  1,  JSTYPE_BOOLEAN, JSDOCSTR("number count")
	 , JSDOCSTR("Adjust user's extra minutes *count* (negative to subtract).")
	 , 314},
	{"posted_message",  js_posted_msg,      1,  JSTYPE_BOOLEAN, JSDOCSTR("[number count]")
	 , JSDOCSTR("Adjust user's posted-messages statistics by *count* (default: 1) (negative to subtract).")
	 , 314},
	{"sent_email",      js_sent_email,      1,  JSTYPE_BOOLEAN, JSDOCSTR("[number count] [,bool feedback]")
	 , JSDOCSTR("Adjust user's email/feedback-sent statistics by *count* (default: 1) (negative to "
	            "subtract).")
	 , 314},
	{"uploaded_file",   js_uploaded_file,   1,  JSTYPE_BOOLEAN, JSDOCSTR("[number bytes] [,number files]")
	 , JSDOCSTR("Adjust user's files/bytes-uploaded statistics.")
	 , 314},
	{"downloaded_file", js_downloaded_file, 1,  JSTYPE_BOOLEAN, JSDOCSTR("[string dir-code] [string path_or_name] [number bytes] [,number file-count]")
	 , JSDOCSTR("Handle the full or partial successful download of a file.\\\n"
		        "Adjust user's files/bytes-downloaded statistics and credits, file's stats, system's "
		        "stats, and uploader's stats and credits."
		        "\\\nOptional arguments are matched by type, in the order shown: any may be left out if the "
		        "argument given in its place has a different type, but don't "
		        "pass `undefined` or `null` for one: the arguments after it would be ignored.")
	 , 31800},
	{"get_time_left",   js_get_time_left,   1,  JSTYPE_NUMBER,  JSDOCSTR("number start_time")
	 , JSDOCSTR("Return the user's available remaining time online, in seconds, based on the passed "
		        "*start_time* value (in time_t format).\\\n"
		        "Note: this method does not account for pending forced timed events.\\\n"
		        "Note: for the pre-defined user object on the BBS, you almost certainly want "
		        "bbs.get_time_left() instead.")
	 , 31401},
	{"can_send_mail",   js_can_send_mail,   1,  JSTYPE_BOOLEAN,  JSDOCSTR("number net_type [,number to_usernum=0] [,number count=1]")
	 , JSDOCSTR("Return `true` if the user is currently allowed to send mail of the specified type "
		        "(`NET_NONE` for local e-mail, `NET_FIDO` or `NET_INTERNET` for netmail), applying the "
		        "same rules the terminal server does: the user's restriction flags, whether FidoNet or "
		        "Internet mail is allowed at all, and the e-mail-per-day limit (unless the user is exempt "
		        "from it).\\\nSysops are exempt from the per-day limit and from the netmail-allowed "
		        "settings, but FidoNet netmail needs a configured FidoNet address, for sysops too.\\\n"
		        "*to_usernum* is the recipient's user number for local e-mail: the `E` restriction applies "
		        "when that user is not a sysop (by security level) and the `S` restriction when it is, "
		        "except for a first message to the new user validation user.\\\n"
		        "*count* is the number of recipients (default: 1, minimum: 1); the per-day limit is "
		        "checked against the user's e-mails sent today plus *count*.")
	 , 322},
	{"mailbox_full",    js_mailbox_full,    0,  JSTYPE_NUMBER,   JSDOCSTR("[bool system_sender=false]")
	 , JSDOCSTR("Return non-zero if new mail for the user is to be refused, as the mail server and the "
		        "terminal server decide it: `1` when the user's Inbox holds more than "
		        "`system.max_msgs_waiting` messages (`User.stats.mail_waiting`, spam included); else `2` "
		        "when the user's mail (the Inbox, spam included, plus the folders, Sent copies and Trash "
		        "kept by the mailbox library) has reached `system.mailbox_quota` bytes; `0` otherwise, and "
		        "always for a user with the `W` exemption (other non-zero values are reserved for other "
		        "reasons).\\\nMail from the system itself (*system_sender* = `true`) is never refused.\\\n"
		        "`MsgBase.save_msg()` does not make this check: a script that delivers a user's mail calls "
		        "this first.")
	 , 322},
	{"mailbox_bytes",   js_mailbox_bytes,   0,  JSTYPE_NUMBER,   JSDOCSTR("")
	 , JSDOCSTR("Return the size, in bytes, of the user's mail as counted against `system.mailbox_quota`: "
		        "the Inbox (spam included) plus the folders, Sent copies and Trash kept by the mailbox "
		        "library (files attached to Inbox mail are not counted).\\\n"
		        "This reads a message header for every message in the user's Inbox, so it is much slower "
		        "than `User.stats.mail_waiting`: avoid calling it for many users in a loop.")
	 , 322},
	{"can_send_from_domain", js_can_send_from_domain, 1,  JSTYPE_BOOLEAN,  JSDOCSTR("string domain")
	 , JSDOCSTR("Return `true` if the user may send e-mail from an address in *domain*. The user must be "
		        "an active, non-guest account allowed to send Internet e-mail. The system's own Internet "
		        "address (`system.inet_addr`) is then always allowed; any other domain must be one of the "
		        "additional Internet domains (see `system.inet_domain_list`) whose entry is a plain host "
		        "name with *send_from* enabled and whose *send_ars* the user meets (blank = any such user).")
	 , 322},
	{"can_access_sub",  js_can_access_sub,  1,  JSTYPE_BOOLEAN,  JSDOCSTR("string|number sub_code_or_num [,string access]")
	 , JSDOCSTR("Return `true` if the user has the specified access to the specified message sub-board. If "
	            "no *access* string (second argument) is specified, *any access* is checked. "
	            "Valid *access* values are `'read'`, `'post'` and `'operator'`.")
	 , 321},
	{"can_access_dir",  js_can_access_dir,  1,  JSTYPE_BOOLEAN,  JSDOCSTR("string|number dir_code_or_num [,string access]")
	 , JSDOCSTR("Return `true` if the user has the specified access to the specified file directory. If no "
	            "*access* string (second argument) is specified, *any access* is checked. "
	            "Valid *access* values are `'download'`, `'upload'` and `'operator'`.")
	 , 321},
	{"close",           js_user_close,      0,  JSTYPE_VOID,    JSDOCSTR("")
	 , JSDOCSTR("Does nothing; retained for backward compatibility. As of v3.22, the `user.tab` file is no "
		        "longer held open by a User object, so there is nothing to close.")
	 , 32200},
	{0}
};

static JSBool js_user_stats_resolve(JSContext *cx, JSObject *obj, jsid id)
{
	char*  name = nullptr;
	JSBool ret;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval)) {
			JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(idval), name, nullptr);
			HANDLE_PENDING(cx, name);
		}
	}

	ret = js_SyncResolve(cx, obj, name, js_user_stats_properties, nullptr, nullptr, 0);
	if (name)
		free(name);
	return ret;
}

static JSBool js_user_stats_enumerate(JSContext *cx, JSObject *obj)
{
	return js_user_stats_resolve(cx, obj, JSID_VOID);
}

static JSBool js_user_security_resolve(JSContext *cx, JSObject *obj, jsid id)
{
	char*  name = nullptr;
	JSBool ret;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval)) {
			JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(idval), name, nullptr);
			HANDLE_PENDING(cx, name);
		}
	}

	ret = js_SyncResolve(cx, obj, name, js_user_security_properties, nullptr, nullptr, 0);
	if (name)
		free(name);
	return ret;
}

static JSBool js_user_security_enumerate(JSContext *cx, JSObject *obj)
{
	return js_user_security_resolve(cx, obj, JSID_VOID);
}

static JSBool js_user_limits_resolve(JSContext *cx, JSObject *obj, jsid id)
{
	char*  name = nullptr;
	JSBool ret;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval)) {
			JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(idval), name, nullptr);
			HANDLE_PENDING(cx, name);
		}
	}

	ret = js_SyncResolve(cx, obj, name, js_user_limits_properties, nullptr, nullptr, 0);
	if (name)
		free(name);
	return ret;
}

static JSBool js_user_limits_enumerate(JSContext *cx, JSObject *obj)
{
	return js_user_limits_resolve(cx, obj, JSID_VOID);
}

static JSClass js_user_stats_class = {
	"UserStats"             /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_user_get            /* getProperty	*/
	, js_user_set            /* setProperty	*/
	, js_user_stats_enumerate        /* enumerate	*/
	, js_user_stats_resolve  /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, JS_FinalizeStub        /* finalize		*/
};

static JSClass js_user_security_class = {
	"UserSecurity"          /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_user_get            /* getProperty	*/
	, js_user_set            /* setProperty	*/
	, js_user_security_enumerate     /* enumerate	*/
	, js_user_security_resolve       /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, JS_FinalizeStub        /* finalize		*/
};

static JSClass js_user_limits_class = {
	"UserLimits"            /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_user_get            /* getProperty	*/
	, js_user_set            /* setProperty	*/
	, js_user_limits_enumerate       /* enumerate	*/
	, js_user_limits_resolve         /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, JS_FinalizeStub        /* finalize		*/
};

static JSBool js_user_resolve(JSContext *cx, JSObject *obj, jsid id)
{
	char*      name = nullptr;
	JSObject*  newobj;
	user_private_t* p;
	JSBool     ret;

	if ((p = (user_private_t*)JS_GetPrivate(cx, obj)) == nullptr)
		return JS_TRUE;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval)) {
			JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(idval), name, nullptr);
			HANDLE_PENDING(cx, name);
		}
	}

	if (name == nullptr || strcmp(name, "stats") == 0) {
		if (name)
			free(name);
		/* user.stats */
		if ((newobj = JS_DefineObject(cx, obj, "stats"
		                              , &js_user_stats_class, nullptr, USER_PROP_FLAGS_RO)) == nullptr)
			return JS_FALSE;
		JS_SetPrivate(cx, newobj, p);
		if (name)
			return JS_TRUE;

	}

	if (name == nullptr || strcmp(name, "security") == 0) {
		if (name)
			free(name);
		/* user.security */
		if ((newobj = JS_DefineObject(cx, obj, "security"
		                              , &js_user_security_class, nullptr, USER_PROP_FLAGS_RO)) == nullptr)
			return JS_FALSE;
		JS_SetPrivate(cx, newobj, p);
		if (name)
			return JS_TRUE;
	}

	if (name == nullptr || strcmp(name, "limits") == 0) {
		if (name)
			free(name);
		/* user.limits */
		if ((newobj = JS_DefineObject(cx, obj, "limits"
		                              , &js_user_limits_class, nullptr, USER_PROP_FLAGS_RO)) == nullptr)
			return JS_FALSE;
		JS_SetPrivate(cx, newobj, p);
		if (name)
			return JS_TRUE;
	}

	ret = js_SyncResolve(cx, obj, name, js_user_properties, js_user_functions, nullptr, 0);
	if (name)
		free(name);
	return ret;
}

static JSBool js_user_enumerate(JSContext *cx, JSObject *obj)
{
	return js_user_resolve(cx, obj, JSID_VOID);
}

JSClass js_user_class = {
	"User"                  /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_user_get            /* getProperty	*/
	, js_user_set            /* setProperty	*/
	, js_user_enumerate      /* enumerate	*/
	, js_user_resolve        /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, js_user_finalize       /* finalize		*/
};

// The user record of a User object (read from the user base if not yet),
// or nullptr when obj isn't a User object
user_t* js_GetUserRecord(JSContext* cx, JSObject* obj)
{
	user_private_t* p = (user_private_t*)JS_GetInstancePrivate(cx, obj, &js_user_class, NULL);

	if (p == nullptr)
		return nullptr;
	p->getuserdat();
	return p->user;
}

/* User Constructor (creates instance of user class) */

static JSBool
js_user_constructor(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj;
	jsval *    argv = JS_ARGV(cx, arglist);
	int        i;
	int32      val = 0;
	user_t     user;
	user_private_t* p;
	scfg_t*    scfg;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	obj = JS_NewObject(cx, &js_user_class, nullptr, nullptr);
	if (obj == nullptr)
		return JS_FALSE;
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(obj));

	if (argc && (!JS_ValueToInt32(cx, argv[0], &val)))
		return JS_FALSE;
	memset(&user, 0, sizeof(user));
	user.number = val;
	if (user.number != 0 && (i = getuserdat(scfg, &user)) != 0) {
		JS_ReportError(cx, "Error %d reading user number %d", i, val);
		return JS_FALSE;
	}

	p = new user_private_t(scfg, user);

	JS_SetPrivate(cx, obj, p);


	return JS_TRUE;
}

JSObject* js_CreateUserClass(JSContext* cx, JSObject* parent)
{
	JSObject* userclass;

	userclass = JS_InitClass(cx, parent, nullptr
	                         , &js_user_class
	                         , js_user_constructor
	                         , 1 /* number of constructor args */
	                         , nullptr /* props, defined in constructor */
	                         , nullptr /* funcs, defined in constructor */
	                         , nullptr, nullptr);

	return userclass;
}

JSObject* js_CreateUserObject(JSContext* cx, JSObject* parent, const char* name
                              , user_t* user, client_t* client, bool global_user, struct mqtt* mqtt)
{
	JSObject*  userobj;
	user_private_t* p;
	jsval      val;

	if (name == nullptr)
		userobj = JS_NewObject(cx, &js_user_class, nullptr, parent);
	else if (JS_GetProperty(cx, parent, name, &val) && val != JSVAL_VOID)
		userobj = JSVAL_TO_OBJECT(val); /* Return existing user object */
	else
		userobj = JS_DefineObject(cx, parent, name, &js_user_class
		                          , nullptr, USER_PROP_FLAGS_RO);
	if (userobj == nullptr)
		return nullptr;

	if ((p = static_cast<user_private_t *>(JS_GetPrivate(cx, userobj))) == nullptr) {    /* Uses existing private pointer: Fix memory leak? */
		p = new user_private_t(static_cast<scfg_t*>(JS_GetRuntimePrivate(JS_GetRuntime(cx))));
	}

	p->client = client;
	p->mqtt = mqtt;
	p->user = &p->storage;
	if (user != nullptr) {
		p->storage = *user;
		if (global_user)
			p->user = user;
		p->cached = true;
	} else { // An existing object may still hold the previous user's data
		p->storage = {};
		p->cached = false;
	}
	p->mail_waiting.reset();
	p->mail_read.reset();
	p->mail_pending.reset();
	p->spam_waiting.reset();

	JS_SetPrivate(cx, userobj, p);

	return userobj;
}

/****************************************************************************/
/* Creates all the user-specific objects: user, msg_area, file_area			*/
/****************************************************************************/
JSBool
js_CreateUserObjects(JSContext* cx, JSObject* parent, scfg_t* cfg, user_t* user, client_t* client
                     , const char* web_file_vpath_prefix, subscan_t* subscan, struct mqtt* mqtt)
{
	if (js_CreateUserObject(cx, parent, "user", user, client, /* global_user */ true, mqtt) == nullptr)
		return JS_FALSE;
	if (js_CreateFileAreaObject(cx, parent, cfg, user, client, web_file_vpath_prefix) == nullptr)
		return JS_FALSE;
	if (js_CreateMsgAreaObject(cx, parent, cfg, user, client, subscan) == nullptr)
		return JS_FALSE;
	if (js_CreateXtrnAreaObject(cx, parent, cfg, user, client) == nullptr)
		return JS_FALSE;

	return JS_TRUE;
}

#ifdef BUILD_JSDOCS
void js_register_user_docs(jsdoc_registry_t* reg)
{
	{
		jsdoc_object_t obj = {"User", js_user_desc, 310, js_user_properties, js_user_functions, NULL, js_user_desc_ctor, NULL, 0, NULL};
		obj.kind = JSDOC_KIND_CLASS;

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"User.stats", js_user_stats_desc, 310, js_user_stats_properties, NULL, NULL, NULL, NULL, 0, NULL};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"User.security", js_user_security_desc, 310, js_user_security_properties, NULL, NULL, NULL, NULL, 0, NULL};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"User.limits", js_user_limits_desc, 311, js_user_limits_properties, NULL, NULL, NULL, NULL, 0, NULL};

		jsdoc_registry_add(reg, &obj);
	}
}
#endif

#endif  /* JAVSCRIPT */
