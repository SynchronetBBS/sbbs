/* Synchronet JavaScript "External Program Area" Object */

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
static const char js_xtrn_event_desc[] = "Associative array of all timed events (use internal code as index)";
#endif

#ifdef JAVASCRIPT

/* Event Object Properties */
enum {
	EVENT_PROP_CMD,
	EVENT_PROP_STARTUP_DIR,
	EVENT_PROP_NODE_NUM,
	EVENT_PROP_TIME,
	EVENT_PROP_FREQ,
	EVENT_PROP_DAYS,
	EVENT_PROP_MDAYS,
	EVENT_PROP_MONTHS,
	EVENT_PROP_LAST_RUN,
	EVENT_PROP_NEXT_RUN,
	EVENT_PROP_ERRLEVEL,
	EVENT_PROP_MISC
};

static jsSyncPropertySpec js_event_properties[] = {
/*		 name				,tinyid					,flags								,ver	*/

	{   "cmd", EVENT_PROP_CMD, JSPROP_ENUMERATE | JSPROP_READONLY, 311
		, JSDOCSTR("Command-line") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "startup_dir", EVENT_PROP_STARTUP_DIR, JSPROP_ENUMERATE | JSPROP_READONLY, 311
		, JSDOCSTR("Startup directory") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "node_num", EVENT_PROP_NODE_NUM, JSPROP_ENUMERATE | JSPROP_READONLY, 311
		, JSDOCSTR("Node number") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "time", EVENT_PROP_TIME, JSPROP_ENUMERATE | JSPROP_READONLY, 311
		, JSDOCSTR("Time to execute (minutes since midnight)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "freq", EVENT_PROP_FREQ, JSPROP_ENUMERATE | JSPROP_READONLY, 311
		, JSDOCSTR("Frequency to execute") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "days", EVENT_PROP_DAYS, JSPROP_ENUMERATE | JSPROP_READONLY, 311
		, JSDOCSTR("Days of week to execute (bit-flags)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "mdays", EVENT_PROP_MDAYS, JSPROP_ENUMERATE | JSPROP_READONLY, 311
		, JSDOCSTR("Days of month to execute (bit-flags)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "months", EVENT_PROP_MONTHS, JSPROP_ENUMERATE | JSPROP_READONLY, 311
		, JSDOCSTR("Months of year to execute (bit-flags)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "last_run", EVENT_PROP_LAST_RUN, JSPROP_ENUMERATE | JSPROP_READONLY, 311
		, JSDOCSTR("Date/time of last run (in time_t format)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "next_run", EVENT_PROP_NEXT_RUN, JSPROP_ENUMERATE | JSPROP_READONLY, 31802
		, JSDOCSTR("Date/time of next run (in time_t format)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "error_level", EVENT_PROP_ERRLEVEL, JSPROP_ENUMERATE | JSPROP_READONLY, 31802
		, JSDOCSTR("Error log level") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "settings", EVENT_PROP_MISC, JSPROP_ENUMERATE | JSPROP_READONLY, 311
		, JSDOCSTR("Toggle options (bit-flags)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{ NULL }
};

BOOL js_CreateXtrnProgProperties(JSContext* cx, JSObject* obj, xtrn_t* xtrn)
{
	JSString* js_str;

	if ((js_str = JS_NewStringCopyZ(cx, xtrn->code)) == NULL)
		return FALSE;
	if (!JS_DefineProperty(cx, obj, "code", STRING_TO_JSVAL(js_str)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if ((js_str = JS_NewStringCopyZ(cx, xtrn->name)) == NULL)
		return FALSE;
	if (!JS_DefineProperty(cx, obj, "name", STRING_TO_JSVAL(js_str)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if ((js_str = JS_NewStringCopyZ(cx, xtrn->cmd)) == NULL)
		return FALSE;
	if (!JS_DefineProperty(cx, obj, "cmd", STRING_TO_JSVAL(js_str)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if ((js_str = JS_NewStringCopyZ(cx, xtrn->clean)) == NULL)
		return FALSE;
	if (!JS_DefineProperty(cx, obj, "clean_cmd", STRING_TO_JSVAL(js_str)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if ((js_str = JS_NewStringCopyZ(cx, xtrn->path)) == NULL)
		return FALSE;
	if (!JS_DefineProperty(cx, obj, "startup_dir", STRING_TO_JSVAL(js_str)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if ((js_str = JS_NewStringCopyZ(cx, xtrn->arstr)) == NULL)
		return FALSE;
	if (!JS_DefineProperty(cx, obj, "ars", STRING_TO_JSVAL(js_str)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if ((js_str = JS_NewStringCopyZ(cx, xtrn->run_arstr)) == NULL)
		return FALSE;
	if (!JS_DefineProperty(cx, obj, "execution_ars", STRING_TO_JSVAL(js_str)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if (!JS_DefineProperty(cx, obj, "settings", INT_TO_JSVAL(xtrn->misc)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if (!JS_DefineProperty(cx, obj, "type", INT_TO_JSVAL(xtrn->type)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if (!JS_DefineProperty(cx, obj, "event", INT_TO_JSVAL(xtrn->event)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if (!JS_DefineProperty(cx, obj, "textra", INT_TO_JSVAL(xtrn->textra)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if (!JS_DefineProperty(cx, obj, "max_time", INT_TO_JSVAL(xtrn->maxtime)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	if (!JS_DefineProperty(cx, obj, "cost", INT_TO_JSVAL(xtrn->cost)
	                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return FALSE;

	return TRUE;
}

static JSBool js_event_get(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	const char* p = NULL;
	JSString*   js_str;
	jsval       idval;
	jsint       tiny;
	event_t*    event;

	if ((event = static_cast<event_t *>(JS_GetPrivate(cx, obj))) == NULL)
		return JS_FALSE;

	JS_IdToValue(cx, id, &idval);
	tiny = JSVAL_TO_INT(idval);

	switch (tiny) {
		case EVENT_PROP_CMD:
			p = event->cmd;
			break;
		case EVENT_PROP_STARTUP_DIR:
			p = event->dir;
			break;
		case EVENT_PROP_NODE_NUM:
			*vp = UINT_TO_JSVAL(event->node);
			break;
		case EVENT_PROP_TIME:
			*vp = UINT_TO_JSVAL(event->time);
			break;
		case EVENT_PROP_FREQ:
			*vp = UINT_TO_JSVAL(event->freq);
			break;
		case EVENT_PROP_DAYS:
			*vp = UINT_TO_JSVAL(event->days);
			break;
		case EVENT_PROP_MDAYS:
			*vp = UINT_TO_JSVAL(event->mdays);
			break;
		case EVENT_PROP_MONTHS:
			*vp = UINT_TO_JSVAL(event->months);
			break;
		case EVENT_PROP_LAST_RUN:
			*vp = UINT_TO_JSVAL(event->last);
			break;
		case EVENT_PROP_NEXT_RUN:
			*vp = UINT_TO_JSVAL((uint32)getnexteventtime(event));
			break;
		case EVENT_PROP_ERRLEVEL:
			*vp = UINT_TO_JSVAL(event->errlevel);
			break;
		case EVENT_PROP_MISC:
			*vp = UINT_TO_JSVAL(event->misc);
			break;
	}

	if (p != NULL) { /* string property */
		if ((js_str = JS_NewStringCopyZ(cx, p)) == NULL)
			return JS_FALSE;
		*vp = STRING_TO_JSVAL(js_str);
	}
	return JS_TRUE;
}

static JSClass js_event_class = {
	"Event"                 /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_event_get           /* getProperty	*/
	, JS_StrictPropertyStub  /* setProperty	*/
	, JS_EnumerateStub       /* enumerate	*/
	, JS_ResolveStub         /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, JS_FinalizeStub        /* finalize		*/
};

struct js_xtrn_area_priv {
	scfg_t *cfg;
	user_t *user;
	client_t *client;
};

JSBool js_xtrn_area_resolve(JSContext* cx, JSObject* areaobj, jsid id)
{
	JSObject*                 allsec;
	JSObject*                 allprog;
	JSObject*                 secobj;
	JSObject*                 progobj;
	JSObject*                 eventobj;
	JSObject*                 event_array;
	JSObject*                 xeditobj;
	JSObject*                 xedit_array;
	JSObject*                 sec_list;
	JSObject*                 prog_list;
	JSString*                 js_str;
	jsval                     val;
	jsuint                    sec_index;
	jsuint                    prog_index;
	int                       l, d;
	char*                     name = NULL;
	struct js_xtrn_area_priv *p;

	if ((p = (struct js_xtrn_area_priv*)JS_GetPrivate(cx, areaobj)) == NULL)
		return JS_FALSE;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval))
			JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(idval), name, NULL);
	}

	if (name == NULL || strcmp(name, "sec") == 0 || strcmp(name, "prog") == 0 || strcmp(name, "sec_list") == 0 || strcmp(name, "event") == 0  || strcmp(name, "editor") == 0) {
		FREE_AND_NULL(name);

		/* xtrn_area.sec[] */
		if ((allsec = JS_NewObject(cx, NULL, NULL, areaobj)) == NULL)
			return JS_FALSE;

		val = OBJECT_TO_JSVAL(allsec);
		if (!JS_SetProperty(cx, areaobj, "sec", &val))
			return JS_FALSE;

		/* xtrn_area.prog[] */
		if ((allprog = JS_NewObject(cx, NULL, NULL, areaobj)) == NULL)
			return JS_FALSE;

		val = OBJECT_TO_JSVAL(allprog);
		if (!JS_SetProperty(cx, areaobj, "prog", &val))
			return JS_FALSE;

		/* xtrn_area.sec_list[] */
		if ((sec_list = JS_NewArrayObject(cx, 0, NULL)) == NULL)
			return JS_FALSE;

		val = OBJECT_TO_JSVAL(sec_list);
		if (!JS_SetProperty(cx, areaobj, "sec_list", &val))
			return JS_FALSE;

		for (l = 0; l < p->cfg->total_xtrnsecs; l++) {

			if ((secobj = JS_NewObject(cx, NULL, NULL, NULL)) == NULL)
				return JS_FALSE;

			val = OBJECT_TO_JSVAL(secobj);
			sec_index = -1;
			if (p->user == NULL || chk_ar(p->cfg, p->cfg->xtrnsec[l]->ar, p->user, p->client)) {

				if (!JS_GetArrayLength(cx, sec_list, &sec_index))
					return JS_FALSE;

				if (!JS_SetElement(cx, sec_list, sec_index, &val))
					return JS_FALSE;
			}

			/* Add as property (associative array element) */
			if (!JS_DefineProperty(cx, allsec, p->cfg->xtrnsec[l]->code, val
			                       , NULL, NULL, JSPROP_READONLY | JSPROP_ENUMERATE))
				return JS_FALSE;

			val = INT_TO_JSVAL(sec_index);
			if (!JS_SetProperty(cx, secobj, "index", &val))
				return JS_FALSE;

			val = INT_TO_JSVAL(l);
			if (!JS_SetProperty(cx, secobj, "number", &val))
				return JS_FALSE;

			if ((js_str = JS_NewStringCopyZ(cx, p->cfg->xtrnsec[l]->code)) == NULL)
				return JS_FALSE;
			val = STRING_TO_JSVAL(js_str);
			if (!JS_SetProperty(cx, secobj, "code", &val))
				return JS_FALSE;

			if ((js_str = JS_NewStringCopyZ(cx, p->cfg->xtrnsec[l]->name)) == NULL)
				return JS_FALSE;
			val = STRING_TO_JSVAL(js_str);
			if (!JS_SetProperty(cx, secobj, "name", &val))
				return JS_FALSE;

			if ((js_str = JS_NewStringCopyZ(cx, p->cfg->xtrnsec[l]->arstr)) == NULL)
				return JS_FALSE;
			val = STRING_TO_JSVAL(js_str);
			if (!JS_SetProperty(cx, secobj, "ars", &val))
				return JS_FALSE;

			if (p->user == NULL || chk_ar(p->cfg, p->cfg->xtrnsec[l]->ar, p->user, p->client))
				val = JSVAL_TRUE;
			else
				val = JSVAL_FALSE;
			if (!JS_SetProperty(cx, secobj, "can_access", &val))
				return JS_FALSE;

			/* prog_list[] */
			if ((prog_list = JS_NewArrayObject(cx, 0, NULL)) == NULL)
				return JS_FALSE;

			val = OBJECT_TO_JSVAL(prog_list);
			if (!JS_SetProperty(cx, secobj, "prog_list", &val))
				return JS_FALSE;


			for (d = 0; d < p->cfg->total_xtrns; d++) {
				if (p->cfg->xtrn[d]->sec != l)
					continue;

				if ((progobj = JS_NewObject(cx, NULL, NULL, NULL)) == NULL)
					return JS_FALSE;

				val = OBJECT_TO_JSVAL(progobj);
				prog_index = -1;
				if ((p->user == NULL || chk_ar(p->cfg, p->cfg->xtrn[d]->ar, p->user, p->client))
				    && !(p->cfg->xtrn[d]->event && p->cfg->xtrn[d]->misc & XTRN_EVENTONLY)) {

					if (!JS_GetArrayLength(cx, prog_list, &prog_index))
						return JS_FALSE;

					if (!JS_SetElement(cx, prog_list, prog_index, &val))
						return JS_FALSE;
				}

				/* Add as property (associative array element) */
				if (!JS_DefineProperty(cx, allprog, p->cfg->xtrn[d]->code, val
				                       , NULL, NULL, JSPROP_READONLY | JSPROP_ENUMERATE))
					return JS_FALSE;

				val = INT_TO_JSVAL(prog_index);
				if (!JS_SetProperty(cx, progobj, "index", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(d);
				if (!JS_SetProperty(cx, progobj, "number", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(sec_index);
				if (!JS_SetProperty(cx, progobj, "sec_index", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(l);
				if (!JS_SetProperty(cx, progobj, "sec_number", &val))
					return JS_FALSE;

				val = STRING_TO_JSVAL(JS_NewStringCopyZ(cx, p->cfg->xtrnsec[l]->code));
				if (!JS_SetProperty(cx, progobj, "sec_code", &val))
					return JS_FALSE;

				if (!js_CreateXtrnProgProperties(cx, progobj, p->cfg->xtrn[d]))
					return JS_FALSE;

				if (p->user == NULL || chk_ar(p->cfg, p->cfg->xtrn[d]->ar, p->user, p->client))
					val = JSVAL_TRUE;
				else
					val = JSVAL_FALSE;
				if (!JS_SetProperty(cx, progobj, "can_access", &val))
					return JS_FALSE;

				if (p->user == NULL || chk_ar(p->cfg, p->cfg->xtrn[d]->run_ar, p->user, p->client))
					val = JSVAL_TRUE;
				else
					val = JSVAL_FALSE;
				if (!JS_SetProperty(cx, progobj, "can_run", &val))
					return JS_FALSE;

			}

		}


		/* Create event property */
		if ((event_array = JS_NewObject(cx, NULL, NULL, areaobj)) == NULL)
			return JS_FALSE;

		val = OBJECT_TO_JSVAL(event_array);
		if (!JS_SetProperty(cx, areaobj, "event", &val))
			return JS_FALSE;

		for (l = 0; l < p->cfg->total_events; l++) {

			if ((eventobj = JS_NewObject(cx, &js_event_class, NULL, NULL)) == NULL)
				return JS_FALSE;

			JS_SetPrivate(cx, eventobj, p->cfg->event[l]);

			if (!js_DefineSyncProperties(cx, eventobj, js_event_properties))
				return JS_FALSE;

			if (!JS_DefineProperty(cx, event_array, p->cfg->event[l]->code, OBJECT_TO_JSVAL(eventobj)
			                       , NULL, NULL, JSPROP_READONLY | JSPROP_ENUMERATE))
				return JS_FALSE;

		}


		/* Create editor property */
		if ((xedit_array = JS_NewObject(cx, NULL, NULL, areaobj)) == NULL)
			return JS_FALSE;

		val = OBJECT_TO_JSVAL(xedit_array);
		if (!JS_SetProperty(cx, areaobj, "editor", &val))
			return JS_FALSE;

		for (l = 0; l < p->cfg->total_xedits; l++) {

			if (p->user != NULL && !chk_ar(p->cfg, p->cfg->xedit[l]->ar, p->user, p->client))
				continue;

			if ((xeditobj = JS_NewObject(cx, NULL, NULL, NULL)) == NULL)
				return JS_FALSE;

			if (!JS_DefineProperty(cx, xedit_array, p->cfg->xedit[l]->code, OBJECT_TO_JSVAL(xeditobj)
			                       , NULL, NULL, JSPROP_READONLY | JSPROP_ENUMERATE))
				return JS_FALSE;

			if ((js_str = JS_NewStringCopyZ(cx, p->cfg->xedit[l]->name)) == NULL)
				return JS_FALSE;
			if (!JS_DefineProperty(cx, xeditobj, "name", STRING_TO_JSVAL(js_str)
			                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
				return JS_FALSE;

			if ((js_str = JS_NewStringCopyZ(cx, p->cfg->xedit[l]->rcmd)) == NULL)
				return JS_FALSE;
			if (!JS_DefineProperty(cx, xeditobj, "cmd", STRING_TO_JSVAL(js_str)
			                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
				return JS_FALSE;

			if ((js_str = JS_NewStringCopyZ(cx, p->cfg->xedit[l]->arstr)) == NULL)
				return JS_FALSE;
			if (!JS_DefineProperty(cx, xeditobj, "ars", STRING_TO_JSVAL(js_str)
			                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
				return JS_FALSE;

			if (!JS_DefineProperty(cx, xeditobj, "settings", INT_TO_JSVAL(p->cfg->xedit[l]->misc)
			                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
				return JS_FALSE;

			if (!JS_DefineProperty(cx, xeditobj, "type", INT_TO_JSVAL(p->cfg->xedit[l]->type)
			                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
				return JS_FALSE;

		}

	}
	if (name)
		free(name);

	return JS_TRUE;
}

static JSBool js_xtrn_area_enumerate(JSContext *cx, JSObject *obj)
{
	return js_xtrn_area_resolve(cx, obj, JSID_VOID);
}

static void
js_xtrn_area_finalize(JSContext *cx, JSObject *obj)
{
	struct js_xtrn_area_priv *p;

	if ((p = (struct js_xtrn_area_priv*)JS_GetPrivate(cx, obj)) == NULL)
		return;

	free(p);
	JS_SetPrivate(cx, obj, NULL);
}


static JSClass js_xtrn_area_class = {
	"XtrnArea"              /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, JS_PropertyStub        /* getProperty	*/
	, JS_StrictPropertyStub      /* setProperty	*/
	, js_xtrn_area_enumerate /* enumerate	*/
	, js_xtrn_area_resolve   /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, js_xtrn_area_finalize  /* finalize		*/
};

JSObject* js_CreateXtrnAreaObject(JSContext* cx, JSObject* parent, scfg_t* cfg
                                  , user_t* user, client_t* client)
{
	JSObject*                 obj;
	struct js_xtrn_area_priv *p;

	obj = JS_DefineObject(cx, parent, "xtrn_area", &js_xtrn_area_class, NULL
	                      , JSPROP_ENUMERATE | JSPROP_READONLY);

	if (obj == NULL)
		return NULL;

	p = (struct js_xtrn_area_priv *)malloc(sizeof(struct js_xtrn_area_priv));
	if (p == NULL)
		return NULL;

	memset(p, 0, sizeof(*p));
	p->cfg = cfg;
	p->user = user;
	p->client = client;

	if (!JS_SetPrivate(cx, obj, p)) {
		free(p);
		return NULL;
	}

#ifdef BUILD_JSDOCS
	// Ensure they're all created for JSDOCS
	js_xtrn_area_enumerate(cx, obj);
#endif

	return obj;
}

#ifdef BUILD_JSDOCS
static jsSyncPropertySpec js_xtrn_area_sec_list_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "index",	0,	JSPROP_ENUMERATE,	312
	    , JSDOCSTR("Index into sec_list array (or -1 if not in index)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "number",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Unique number for this external program section") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "code",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("External program section internal code") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "name",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("External program section name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "ars",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("External program section access requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "can_access",	0,	JSPROP_ENUMERATE,	315
	    , JSDOCSTR("User has sufficient access to enter this section") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{0}
};

static jsSyncPropertySpec js_xtrn_area_sec_list_prog_list_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "index",	0,	JSPROP_ENUMERATE,	312
	    , JSDOCSTR("Index into prog_list array (or -1 if not in index)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "number",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Program number") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "sec_index",	0,	JSPROP_ENUMERATE,	312
	    , JSDOCSTR("Program section index") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "sec_number",	0,	JSPROP_ENUMERATE,	31012
	    , JSDOCSTR("Program section number") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "sec_code",	0,	JSPROP_ENUMERATE,	312
	    , JSDOCSTR("Program section internal code") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "code",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Internal code") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "name",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "cmd",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Command-line") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "clean_cmd",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Clean-up command-line") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "startup_dir",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Startup directory") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "ars",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Access requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "execution_ars",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Execution requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "settings",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Toggle options (bit-flags)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "type",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Drop file type") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "event",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Event type (0=none)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "textra",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Extra time given to users running this program") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "max_time",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Maximum time allowed in program") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "cost",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("Execution cost (credits to run this program)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "can_access",	0,	JSPROP_ENUMERATE,	315
	    , JSDOCSTR("User has sufficient access to see this program") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "can_run",	0,	JSPROP_ENUMERATE,	31009
	    , JSDOCSTR("User has sufficient access to run this program") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{0}
};

static jsSyncPropertySpec js_xtrn_area_editor_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "name",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "cmd",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Command-line") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "ars",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Access requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "settings",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Toggle options (bit-flags)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "type",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Drop file type") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};

void js_register_xtrn_area_docs(jsdoc_registry_t* reg)
{
	{
		jsdoc_object_t obj = {"xtrn_area", "External Program Areas", 31000, NULL, NULL, NULL, NULL, NULL, 0, NULL};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"xtrn_area.sec", "Associative array of all external program sections (use internal code as index)", 31200, NULL, NULL, NULL, NULL, NULL, 0, NULL};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"xtrn_area.prog", "Associative array of all external programs (use internal code as index)", 31100, NULL, NULL, NULL, NULL, NULL, 0, NULL};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"xtrn_area.sec_list", "Online Program (door) Sections (current user has access to)", 31000, NULL, NULL, NULL, NULL, NULL, 0, js_xtrn_area_sec_list_doc_properties};
		obj.kind = JSDOC_KIND_ARRAY;

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"xtrn_area.sec_list.prog_list", "Online External Programs (doors) (current user has access to)", 31000, NULL, NULL, NULL, NULL, NULL, 0, js_xtrn_area_sec_list_prog_list_doc_properties};
		obj.kind = JSDOC_KIND_ARRAY;

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"xtrn_area.event", js_xtrn_event_desc, 311, js_event_properties, NULL, NULL, NULL, NULL, 0, NULL};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"xtrn_area.editor", "Associative array of all external editors (use internal code as index)", 31100, NULL, NULL, NULL, NULL, NULL, 0, js_xtrn_area_editor_doc_properties};

		jsdoc_registry_add(reg, &obj);
	}
}
#endif

#endif  /* JAVSCRIPT */
