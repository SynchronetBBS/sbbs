/* Synchronet JavaScript "Client" Object */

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
static const char js_client_desc[] = "Represents a TCP/IP client session";
#endif


#ifdef JAVASCRIPT

/* Client Object Properites */
enum {
	CLIENT_PROP_ADDR        /* IP address */
	, CLIENT_PROP_HOST       /* host name */
	, CLIENT_PROP_PORT       /* TCP port number */
	, CLIENT_PROP_TIME       /* connect time */
	, CLIENT_PROP_PROTOCOL   /* protocol description */
	, CLIENT_PROP_USER       /* user name */
	, CLIENT_PROP_USERNUM    /* user number */
};

#ifdef BUILD_JSDOCS
static jsSyncPropertySpec js_client_doc_properties[] = {
/*		 name,				tinyid,	flags,					ver	*/
	{   "socket",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	310
	    , JSDOCSTR("Instance of [Socket class](#Socket) representing client's TCP/IP connection") JSDOCTYPE(JSDOC_TYPE_OBJECT)},
	{0}
};
#endif

static JSBool js_client_set(JSContext *cx, JSObject *obj, jsid id, JSBool strict, jsval *vp)
{
	return JS_FALSE;
}

static JSBool js_client_get(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	jsval       idval;
	const char* p = NULL;
	int32       val = 0;
	jsint       tiny;
	JSString*   js_str;
	client_t*   client;

	if ((client = (client_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	JS_IdToValue(cx, id, &idval);
	tiny = JSVAL_TO_INT(idval);

	switch (tiny) {
		case CLIENT_PROP_ADDR:
			p = client->addr;
			break;
		case CLIENT_PROP_HOST:
			p = client->host;
			break;
		case CLIENT_PROP_PORT:
			val = client->port;
			break;
		case CLIENT_PROP_TIME:
			val = (int32)client->time;
			break;
		case CLIENT_PROP_PROTOCOL:
			p = (char*)client->protocol;
			break;
		case CLIENT_PROP_USER:
			p = client->user;
			break;
		case CLIENT_PROP_USERNUM:
			val = client->usernum;
			break;
		default:
			return JS_TRUE;
	}
	if (p != NULL) {
		if ((js_str = JS_NewStringCopyZ(cx, p)) == NULL)
			return JS_FALSE;
		*vp = STRING_TO_JSVAL(js_str);
	} else
		*vp = INT_TO_JSVAL(val);

	return JS_TRUE;
}

#define CLIENT_PROP_FLAGS JSPROP_ENUMERATE | JSPROP_READONLY

static jsSyncPropertySpec js_client_properties[] = {
/*		 name				,tinyid					,flags,					ver	*/

	{   "ip_address", CLIENT_PROP_ADDR, CLIENT_PROP_FLAGS,     310
		, JSDOCSTR("Client's IPv4 or IPv6 address") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "host_name", CLIENT_PROP_HOST, CLIENT_PROP_FLAGS,     310
		, JSDOCSTR("Client's host name (up to 64 characters)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "port", CLIENT_PROP_PORT, CLIENT_PROP_FLAGS,     310
		, JSDOCSTR("Client's TCP or UDP port number") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "connect_time", CLIENT_PROP_TIME, CLIENT_PROP_FLAGS,     310
		, JSDOCSTR("Date/time of initial connection (in time_t format)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "protocol", CLIENT_PROP_PROTOCOL, CLIENT_PROP_FLAGS,     310
		, JSDOCSTR("Protocol/service name: 'Telnet', 'RLogin', 'SSH' or 'Raw' in a terminal session, or the name of another service (e.g. 'FTP')") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "user_name", CLIENT_PROP_USER, CLIENT_PROP_FLAGS,     310
		, JSDOCSTR("User's name/alias") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "user_number", CLIENT_PROP_USERNUM, CLIENT_PROP_FLAGS,     31702
		, JSDOCSTR("User's number (non-zero if logged in)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};

static JSBool js_client_resolve(JSContext *cx, JSObject *obj, jsid id)
{
	char*  name = NULL;
	JSBool ret;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval)) {
			JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(idval), name, NULL);
			if (name == NULL)
				return JS_FALSE;
		}
	}

	ret = js_SyncResolve(cx, obj, name, js_client_properties, NULL, NULL, 0);
	if (name)
		free(name);
	return ret;
}

static JSBool js_client_enumerate(JSContext *cx, JSObject *obj)
{
	return js_client_resolve(cx, obj, JSID_VOID);
}

static JSClass js_client_class = {
	"Client"                /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_client_get          /* getProperty	*/
	, js_client_set          /* setProperty	*/
	, js_client_enumerate    /* enumerate	*/
	, js_client_resolve      /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, JS_FinalizeStub        /* finalize		*/
};

JSObject* js_CreateClientObject(JSContext* cx, JSObject* parent
                                , const char* name, client_t* client, SOCKET sock, struct xp_tls_ctx* session)
{
	JSObject* obj;

	obj = JS_DefineObject(cx, parent, name, &js_client_class, NULL
	                      , JSPROP_ENUMERATE | JSPROP_READONLY);

	if (obj == NULL)
		return NULL;

	JS_SetPrivate(cx, obj, client); /* Store a pointer to client_t */


	if (!js_CreateSocketObject(cx, obj, "socket", sock, session))
		return NULL;

	return obj;
}

#ifdef BUILD_JSDOCS
void js_register_client_docs(jsdoc_registry_t* reg)
{
	{
		jsdoc_object_t obj = {"client", js_client_desc, 310, js_client_properties, NULL, NULL, NULL, NULL, 0, js_client_doc_properties};

		jsdoc_registry_add(reg, &obj);
	}
}
#endif

#endif  /* JAVSCRIPT */
