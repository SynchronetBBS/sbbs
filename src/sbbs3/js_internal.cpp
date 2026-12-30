/* Synchronet "js" object, for internal JavaScript callback and GC control */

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
static const char js_internal_desc[] = "JavaScript engine internal control object";
#endif
#include "sockwrap.h"
#include "js_request.h"
#include "js_socket.h"
#include <math.h>	/* isnan() */

/* SpiderMonkey: */
#if TODO_DEBUG
#include <jsdbgapi.h>
#endif

#if defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__DragonFly__)
	#include <pthread_np.h>
#endif

enum {
	PROP_VERSION
	, PROP_TERMINATED
	, PROP_AUTO_TERMINATE
	, PROP_TERMINATE_ON_DISCONNECT
	, PROP_COUNTER
	, PROP_TIME_LIMIT
	, PROP_YIELD_INTERVAL
	, PROP_GC_INTERVAL
	, PROP_GC_ATTEMPTS
#ifdef jscntxt_h___
	, PROP_GC_COUNTER
	, PROP_GC_LASTBYTES
	, PROP_BYTES
	, PROP_MAXBYTES
#endif
	, PROP_GLOBAL
	, PROP_OPTIONS
	, PROP_KEEPGOING
};

JSBool js_IsTerminated(JSContext* cx, JSObject* scope)
{
	js_callback_t* cb;
	js_callback_t* top_cb;
	JSObject*      js_obj;
	jsval          val = JSVAL_VOID;

	// The passed object is the execution scope, not necessarily the internal
	// "js" object that carries the js_callback_t private data; walk the scope
	// chain to find it (mirrors the lookup in js_execfile).
	while (scope != NULL) {
		if (JS_GetProperty(cx, scope, "js", &val) && val != JSVAL_VOID
		    && JSVAL_IS_OBJECT(val) && JSVAL_TO_OBJECT(val) != NULL)
			break;
		scope = JS_GetParent(cx, scope);
	}
	if (scope == NULL)
		return JS_FALSE;
	js_obj = JSVAL_TO_OBJECT(val);
	if ((cb = (js_callback_t*)JS_GetPrivate(cx, js_obj)) == NULL)
		return JS_FALSE;
	for (top_cb = cb; top_cb->bg && top_cb->parent_cb; top_cb = top_cb->parent_cb) {
		if (top_cb->terminated && *top_cb->terminated)
			return JS_TRUE;
	}
	return top_cb->terminated && *top_cb->terminated;
}

static JSBool js_get(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	jsval          idval;
	jsint          tiny;
	js_callback_t* cb;
	js_callback_t* top_cb;

	if ((cb = (js_callback_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	JS_IdToValue(cx, id, &idval);
	tiny = JSVAL_TO_INT(idval);

	switch (tiny) {
		case PROP_VERSION:
			*vp = STRING_TO_JSVAL(JS_NewStringCopyZ(cx, (char *)JS_GetImplementationVersion()));
			break;
		case PROP_TERMINATED:
			for (top_cb = cb; top_cb->bg && top_cb->parent_cb; top_cb = top_cb->parent_cb) {
				if (top_cb->terminated && *top_cb->terminated) {
					*vp = BOOLEAN_TO_JSVAL(TRUE);
					return JS_TRUE;
				}
			}
			if (top_cb->terminated == NULL)
				*vp = JSVAL_FALSE;
			else
				*vp = BOOLEAN_TO_JSVAL(*top_cb->terminated);
			break;
		case PROP_AUTO_TERMINATE:
			*vp = BOOLEAN_TO_JSVAL(cb->auto_terminate);
			break;
		case PROP_TERMINATE_ON_DISCONNECT:
			*vp = BOOLEAN_TO_JSVAL(cb->terminate_on_disconnect);
			break;
		case PROP_COUNTER:
			*vp = DOUBLE_TO_JSVAL((double)cb->counter);
			break;
		case PROP_TIME_LIMIT:
			*vp = DOUBLE_TO_JSVAL(cb->limit);
			break;
		case PROP_YIELD_INTERVAL:
			*vp = DOUBLE_TO_JSVAL((double)cb->yield_interval);
			break;
		case PROP_GC_INTERVAL:
			*vp = DOUBLE_TO_JSVAL((double)cb->gc_interval);
			break;
		case PROP_GC_ATTEMPTS:
			*vp = DOUBLE_TO_JSVAL((double)cb->gc_attempts);
			break;
#ifdef jscntxt_h___
		case PROP_GC_COUNTER:
			*vp = UINT_TO_JSVAL(cx->runtime->gcNumber);
			break;
		case PROP_GC_LASTBYTES:
			*vp = DOUBLE_TO_JSVAL((double)cx->runtime->gcLastBytes);
			break;
		case PROP_BYTES:
			*vp = DOUBLE_TO_JSVAL((double)cx->runtime->gcBytes);
			break;
		case PROP_MAXBYTES:
			*vp = DOUBLE_TO_JSVAL((double)cx->runtime->gcMaxBytes);
			break;
#endif
		case PROP_GLOBAL:
			*vp = OBJECT_TO_JSVAL(JS_GetGlobalObject(cx));
			break;
		case PROP_OPTIONS:
			*vp = UINT_TO_JSVAL(JS_GetOptions(cx));
			break;
		case PROP_KEEPGOING:
			if (cb->events_supported)
				*vp = BOOLEAN_TO_JSVAL(cb->keepGoing);
			else
				*vp = JSVAL_FALSE;
			break;
	}

	return JS_TRUE;
}

static JSBool js_set(JSContext *cx, JSObject *obj, jsid id, JSBool strict, jsval *vp)
{
	jsval          idval;
	jsint          tiny;
	js_callback_t* cb;

	if ((cb = (js_callback_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	JS_IdToValue(cx, id, &idval);
	tiny = JSVAL_TO_INT(idval);

	switch (tiny) {
		case PROP_TERMINATED:
			if (cb->terminated != NULL) {
				// JSBool is an int; *cb->terminated is a 1-byte bool
				JSBool b;
				if (!JS_ValueToBoolean(cx, *vp, &b))
					return JS_FALSE;
				*cb->terminated = b;
			}
			break;
		case PROP_AUTO_TERMINATE:
			JS_ValueToBoolean(cx, *vp, &cb->auto_terminate);
			break;
		case PROP_TERMINATE_ON_DISCONNECT:
			JS_ValueToBoolean(cx, *vp, &cb->terminate_on_disconnect);
			break;
		case PROP_COUNTER:
			if (!JS_ValueToInt32(cx, *vp, (int32*)&cb->counter))
				return JS_FALSE;
			break;
		case PROP_TIME_LIMIT:
			if (!JS_ValueToInt32(cx, *vp, (int32*)&cb->limit))
				return JS_FALSE;
			break;
		case PROP_GC_INTERVAL:
			if (!JS_ValueToInt32(cx, *vp, (int32*)&cb->gc_interval))
				return JS_FALSE;
			break;
		case PROP_YIELD_INTERVAL:
			if (!JS_ValueToInt32(cx, *vp, (int32*)&cb->yield_interval))
				return JS_FALSE;
			break;
#ifdef jscntxt_h___
		case PROP_MAXBYTES:
			if (!JS_ValueToInt32(cx, *vp, (int32*)&cx->runtime->gcMaxBytes))
				return JS_FALSE;
			break;
#endif
		case PROP_KEEPGOING:
			if (cb->events_supported)
				JS_ValueToBoolean(cx, *vp, &cb->keepGoing);
			break;
	}

	return JS_TRUE;
}

#define PROP_FLAGS  JSPROP_ENUMERATE | JSPROP_READONLY

static jsSyncPropertySpec js_properties[] = {
/*		 name,				tinyid,						flags,		ver	*/

	{   "version",          PROP_VERSION,       PROP_FLAGS,         311
		, JSDOCSTR("JavaScript engine version information (AKA system.js_version)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "auto_terminate",   PROP_AUTO_TERMINATE, JSPROP_ENUMERATE,   311
		, JSDOCSTR("Set to *false* to disable the automatic termination of the script upon external request "
		           "or user disconnection") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "terminate_on_disconnect", PROP_TERMINATE_ON_DISCONNECT, JSPROP_ENUMERATE, 32200
		, JSDOCSTR("Set to *false* to disable the automatic termination of the script when its client "
		"disconnects (default: *true* in the Terminal, Web, and Services servers; not applicable "
		"elsewhere)") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "terminated",       PROP_TERMINATED,    JSPROP_ENUMERATE,   311
		, JSDOCSTR("Termination has been requested (stop execution as soon as possible)") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "branch_counter",   PROP_COUNTER,       0,                  311
		, JSDOCSTR("alias") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "counter",          PROP_COUNTER,       JSPROP_ENUMERATE,   316
		, JSDOCSTR("Number of operation callbacks performed in this runtime") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "branch_limit",     PROP_TIME_LIMIT,    0,                  311
		, JSDOCSTR("alias") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "time_limit",       PROP_TIME_LIMIT,    JSPROP_ENUMERATE,   316
		, JSDOCSTR("Maximum number of operation callbacks, used for infinite-loop detection (0=disabled)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "yield_interval",   PROP_YIELD_INTERVAL, JSPROP_ENUMERATE,   311
		, JSDOCSTR("Interval of periodic time-slice yields (lower number=higher frequency, 0=disabled)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "gc_interval",      PROP_GC_INTERVAL,   JSPROP_ENUMERATE,   311
		, JSDOCSTR("Interval of periodic garbage collection attempts (lower number=higher frequency, 0=disabled)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "gc_attempts",      PROP_GC_ATTEMPTS,   PROP_FLAGS,         311
		, JSDOCSTR("Number of garbage collections attempted in this runtime") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
#ifdef jscntxt_h___
	{   "gc_counter",       PROP_GC_COUNTER,    PROP_FLAGS,         311
		, JSDOCSTR("Number of garbage collections performed in this runtime - <small>READ ONLY</small>")},
	{   "gc_last_bytes",    PROP_GC_LASTBYTES,  PROP_FLAGS,         311
		, JSDOCSTR("Number of heap bytes in use after last garbage collection - <small>READ ONLY</small>")},
	{   "bytes",            PROP_BYTES,         PROP_FLAGS,         311
		, JSDOCSTR("Number of heap bytes currently in use - <small>READ ONLY</small>")},
	{   "max_bytes",        PROP_MAXBYTES,      JSPROP_ENUMERATE,   311
		, JSDOCSTR("Maximum number of bytes available for heap")},
#endif
	{   "global",           PROP_GLOBAL,        PROP_FLAGS,         314
		, JSDOCSTR("Global (top level) object") JSDOCTYPE(JSDOC_TYPE_OBJECT)},
	{   "options",          PROP_OPTIONS,       PROP_FLAGS,         31802
		, JSDOCSTR("Option flags") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "do_callbacks",     PROP_KEEPGOING,     JSPROP_ENUMERATE,   31900
		, JSDOCSTR("Do callbacks after script finishes running") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{0}
};

#ifdef BUILD_JSDOCS
static jsSyncPropertySpec js_doc_properties[] = {
/*		 name,				tinyid,	flags,					ver	*/
	{   "load_path_list",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	315
	    , JSDOCSTR("`load()` search path array.\\\nFor relative load paths (e.g. not beginning with '/' or "
		    "'\\\\'), the path is assumed to be a sub-directory of the (configurable) mods or exec "
		    "directories and is searched accordingly.\\\n"
		    "So, by default, `load(\"somefile.js\")` will search in this order:\n"
		    "\n- mods/load/somefile.js\n- exec/load/somefile.js\n"
		    "- mods/somefile.js\n- exec/somefile.js") JSDOCTYPE(JSDOC_TYPE_ARRAY)},
	{   "exec_path",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	315
	    , JSDOCSTR("Full path and filename of JS file executed") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "exec_file",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	315
	    , JSDOCSTR("JS filename executed (with no path)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "exec_dir",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	315
	    , JSDOCSTR("Directory containing the executed JS file, with a trailing slash (i.e. `exec_path` without the "
		    "filename). Use this to locate files installed alongside the script. Not to be confused with "
		    "`system.exec_dir`.") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "startup_dir",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	315
	    , JSDOCSTR("Directory the script was started *from* or *for*, which is not necessarily where the JS file is "
		    "located (see `exec_dir`):\n"
		    "\n- external programs and timed events: the *Start-up Directory* configured in SCFG (blank if not set)\n"
		    "- `jsexec`: the current working directory when `jsexec` was started\n"
		    "- `js.exec()` and `bbs.exec()`: the *startup_dir* argument (blank if not specified)\n"
		    "\nTypically blank for other scripts. This is not necessarily the current working directory: "
		    "running a script does not change to its `startup_dir`.") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "scope",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	316
	    , JSDOCSTR("Global scope for this script") JSDOCTYPE(JSDOC_TYPE_OBJECT)},
	{0}
};
#endif

JSBool
js_CommonOperationCallback(JSContext *cx, js_callback_t* cb)
{
	js_callback_t *top_cb;

	cb->counter++;

	/* Terminated? */
	if (cb->auto_terminate) {
		for (top_cb = cb; top_cb; top_cb = top_cb->parent_cb) {
			if (top_cb->terminated != NULL && *top_cb->terminated) {
				top_cb->auto_terminated = true;
				JS_ReportWarning(cx, "Terminated");
				cb->counter = 0;
				return JS_FALSE;
			}
		}
	}

	/* Infinite loop? */
	if (cb->limit && cb->counter > cb->limit) {
		JS_ReportError(cx, "Infinite loop (%u operation callbacks, limit %u%s) detected"
		               , cb->counter, cb->limit, cb->bg ? ", background" : "");
		cb->counter = 0;
		return JS_FALSE;
	}

	/* Give up timeslices every once in a while */
	if (cb->yield_interval && (cb->counter % cb->yield_interval) == 0) {
		jsrefcount rc;

		rc = JS_SUSPENDREQUEST(cx);
		YIELD();
		JS_RESUMEREQUEST(cx, rc);
	}

	/* Permit other contexts to run GC */
	JS_YieldRequest(cx);

	/* Periodic Garbage Collection */
	if (cb->gc_interval && (cb->counter % cb->gc_interval) == 0)
		JS_MaybeGC(cx), cb->gc_attempts++;

	return JS_TRUE;
}

// This is kind of halfway between js_execfile() in exec.cpp and js_load
extern JSClass js_global_class; // Hurr derr
static void eval_on_exit(JSContext *cx, JSObject *obj, js_callback_t* cb);
static int
js_execfile(JSContext *cx, uintN argc, jsval *arglist)
{
	char*           cmd = NULL;
	size_t          cmdlen;
	size_t          pathlen;
	char*           startup_dir = NULL;
	uintN           arg = 0;
	char            path[MAX_PATH + 1] = "";
	JSObject*       scope = JS_GetScopeChain(cx);
	JSObject*       js_scope = NULL;
	JSObject*       pscope;
	JSObject*       js_script = NULL;
	JSObject*       nargv;
	jsval           rval = JSVAL_VOID;
	jsrefcount      rc;
	uintN           i;
	jsval           val;
	JSObject *      js_obj;
	JSObject *      pjs_obj;
	js_callback_t * js_callback;
	global_private_t *gptp;

	if ((gptp = (global_private_t*)js_GetClassPrivate(cx, JS_GetGlobalObject(cx), &js_global_class)) == NULL)
		return -1;

	if (argc < 1) {
		JS_ReportError(cx, "No filename passed");
		return JS_FALSE;
	}

	jsval *argv = JS_ARGV(cx, arglist);

	if (!JSVAL_IS_STRING(argv[arg])) {
		JS_ReportError(cx, "Invalid script name");
		return JS_FALSE;
	}
	JSVALUE_TO_MSTRING(cx, argv[arg++], cmd, NULL);
	HANDLE_PENDING(cx, cmd);
	if (cmd == NULL) {
		JS_ReportError(cx, "Invalid NULL string");
		return JS_FALSE;
	}

	if (argc > arg) {
		if (JSVAL_IS_STRING(argv[arg])) {
			JSVALUE_TO_MSTRING(cx, argv[arg++], startup_dir, &cmdlen);
			HANDLE_PENDING(cx, cmd);
			if (startup_dir == NULL) {
				free(cmd);
				JS_ReportError(cx, "Invalid NULL string");
				return JS_FALSE;
			}
		}
	}

	if (argc > arg && JSVAL_IS_OBJECT(argv[arg])) {
		js_scope = JSVAL_TO_OBJECT(argv[arg++]);
		if (js_scope == scope) {
			free(cmd);
			free(startup_dir);
			JS_ReportError(cx, "Invalid Scope");
			return JS_FALSE;
		}
	}
	if (js_scope == NULL) {
		free(cmd);
		free(startup_dir);
		JS_ReportError(cx, "Invalid Scope");
		return JS_FALSE;
	}

	pscope = scope;
	while ((!JS_GetProperty(cx, pscope, "js", &val) || val == JSVAL_VOID || !JSVAL_IS_OBJECT(val)) && pscope != NULL) {
		pscope = JS_GetParent(cx, pscope);
		if (pscope == NULL) {
			free(cmd);
			free(startup_dir);
			JS_ReportError(cx, "Walked to global, no js object!");
			return JS_FALSE;
		}
	}
	pjs_obj = JSVAL_TO_OBJECT(val);
	if (pjs_obj == NULL) {
		free(cmd);
		free(startup_dir);
		JS_ReportError(cx, "Unable to get parent js object");
		return JS_FALSE;
	}
	js_callback = static_cast<js_callback_t *>(JS_GetPrivate(cx, pjs_obj));

	if (isfullpath(cmd))
		SAFECOPY(path, cmd);
	else {
		// If startup dir specified, check there first.
		if (startup_dir) {
			SAFECOPY(path, startup_dir);
			backslash(path);
			strncat(path, cmd, sizeof(path) - strlen(path) - 1);
			rc = JS_SUSPENDREQUEST(cx);
			if (!fexist(path))
				*path = 0;
			JS_RESUMEREQUEST(cx, rc);
		}
		// Then check js.exec_dir
		/* if js.exec_dir is defined (location of executed script), search there first */
		if (*path == 0) {
			if (JS_GetProperty(cx, pjs_obj, "exec_dir", &val) && val != JSVAL_VOID && JSVAL_IS_STRING(val)) {
				JSVALUE_TO_STRBUF(cx, val, path, sizeof(path), &pathlen);
				strncat(path, cmd, sizeof(path) - pathlen - 1);
				rc = JS_SUSPENDREQUEST(cx);
				if (!fexistcase(path))
					path[0] = 0;
				JS_RESUMEREQUEST(cx, rc);
			}
			if (*path == '\0') {
				if (gptp->cfg->mods_dir[0] != '\0') {
					snprintf(path, sizeof path, "%s%s", gptp->cfg->mods_dir, cmd);
					if (!fexistcase(path))
						*path = '\0';
				}
				if (*path == '\0') {
					snprintf(path, sizeof path, "%s%s", gptp->cfg->exec_dir, cmd);
					if (!fexistcase(path))
						SAFECOPY(path, cmd);
				}
			}
		}
	}
	free(cmd);

	if (!fexistcase(path)) {
		JS_ReportError(cx, "Script file (%s) does not exist", path);
		free(startup_dir);
		return JS_FALSE;
	}

	nargv = JS_NewArrayObject(cx, 0, NULL);

	JS_DefineProperty(cx, js_scope, "argv", OBJECT_TO_JSVAL(nargv)
	                  , NULL, NULL, JSPROP_READONLY | JSPROP_ENUMERATE);

	uintN nargc = 0;
	for (i = arg; i < argc; i++) {
		JS_SetElement(cx, nargv, nargc, &argv[i]);
		nargc++;
	}

	JS_DefineProperty(cx, js_scope, "argc", INT_TO_JSVAL(nargc)
	                  , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);

	js_obj = js_CreateInternalJsObject(cx, js_scope, js_callback, NULL);
	js_PrepareToExecute(cx, js_scope, path, startup_dir, js_scope);
	free(startup_dir);
	// Copy in the load_path_list...
	{
		JSObject* pload_path_list;
		JSObject* load_path_list;
		uint32_t  plen;
		uint32_t  pcnt;

		if (JS_GetProperty(cx, pjs_obj, JAVASCRIPT_LOAD_PATH_LIST, &val) && val != JSVAL_VOID && JSVAL_IS_OBJECT(val)) {
			pload_path_list = JSVAL_TO_OBJECT(val);
			if (pload_path_list == NULL || !JS_IsArrayObject(cx, pload_path_list)) {
				JS_ReportError(cx, "Weird js." JAVASCRIPT_LOAD_PATH_LIST " value");
				return JS_FALSE;
			}
			if ((load_path_list = JS_NewArrayObject(cx, 0, NULL)) == NULL) {
				JS_ReportError(cx, "Unable to create js." JAVASCRIPT_LOAD_PATH_LIST);
				return JS_FALSE;
			}
			val = OBJECT_TO_JSVAL(load_path_list);
			JS_SetProperty(cx, js_obj, JAVASCRIPT_LOAD_PATH_LIST, &val);
			if (JS_GetArrayLength(cx, pload_path_list, &plen))
				for (pcnt = 0; pcnt < plen; pcnt++) {
					if (JS_GetElement(cx, pload_path_list, pcnt, &val))
						JS_SetElement(cx, load_path_list, pcnt, &val);
				}
		}
		else {
			JS_ReportError(cx, "Unable to get parent js." JAVASCRIPT_LOAD_PATH_LIST " array.");
			return JS_FALSE;
		}
	}

	js_script = js_CompileFile(cx, js_scope, path);

	if (js_script == NULL) {
		/* If the script fails to compile, it's not a fatal error
		 * for the caller. */
		if (JS_IsExceptionPending(cx)) {
			JS_GetPendingException(cx, &rval);
			JS_SET_RVAL(cx, arglist, rval);
		}
		JS_ClearPendingException(cx);
		return JS_TRUE;
	}

	unsigned orig_bgcount = gptp->bg_count;
	JS_ExecuteScriptInScope(cx, js_scope, js_script, &rval);
	if (JS_IsExceptionPending(cx)) {
		JS_GetPendingException(cx, &rval);
	}
	else {
		jsval exit_code = JSVAL_VOID;
		if (JS_GetProperty(cx, js_scope, "exit_code", &exit_code) && exit_code != JSVAL_VOID)
			rval = exit_code;
	}
	JS_SET_RVAL(cx, arglist, rval);
	JS_ClearPendingException(cx);

	eval_on_exit(cx, js_scope, js_callback);
	JS_ReportPendingException(cx);
	JS_DestroyScript(cx, js_script);
	while (gptp->bg_count > orig_bgcount) {
		if (sem_wait(&gptp->bg_sem) == 0)
			gptp->bg_count--;
	}

	JS_GC(cx);

	return JS_TRUE;
}

static JSClass eval_class = {
	"Global",  /* name */
	JSCLASS_GLOBAL_FLAGS,  /* flags */
	JS_PropertyStub, JS_PropertyStub, JS_PropertyStub, JS_StrictPropertyStub,
	JS_EnumerateStub, JS_ResolveStub, JS_ConvertStub, JS_FinalizeStub,
	JSCLASS_NO_OPTIONAL_MEMBERS
};

/* Execute a string in its own context (away from Synchronet objects) */
static JSBool
js_eval(JSContext *parent_cx, uintN argc, jsval *arglist)
{
	jsval *         argv = JS_ARGV(parent_cx, arglist);
	char*           buf = NULL;
	size_t          buflen;
	JSString*       str;
	JSObject*       script;
	JSContext*      cx;
	JSObject*       obj;
	JSErrorReporter reporter;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc < 1)
		return JS_TRUE;

	if ((str = JS_ValueToString(parent_cx, argv[0])) == NULL)
		return JS_FALSE;
	JSSTRING_TO_MSTRING(parent_cx, str, buf, &buflen);
	HANDLE_PENDING(parent_cx, buf);
	if (buf == NULL)
		return JS_TRUE;

	if ((cx = JS_NewContext(JS_GetRuntime(parent_cx), JAVASCRIPT_CONTEXT_STACK)) == NULL) {
		free(buf);
		return JS_FALSE;
	}

	/* Use the error reporter from the parent context */
	reporter = JS_SetErrorReporter(parent_cx, NULL);
	JS_SetErrorReporter(parent_cx, reporter);
	JS_SetErrorReporter(cx, reporter);

	/* Use the operation callback from the parent context */
	JS_SetContextPrivate(cx, JS_GetContextPrivate(parent_cx));
	JS_SetOperationCallback(cx, JS_GetOperationCallback(parent_cx));
	js_SetStackQuota(cx);

	if ((obj = JS_NewCompartmentAndGlobalObject(cx, &eval_class, NULL)) == NULL
	    || !JS_InitStandardClasses(cx, obj)) {
		JS_DestroyContext(cx);
		free(buf);
		return JS_FALSE;
	}

	if ((script = JS_CompileScript(cx, obj, buf, buflen, NULL, 0)) != NULL) {
		jsval rval;

		JS_ExecuteScript(cx, obj, script, &rval);
		JS_SET_RVAL(cx, arglist, rval);
	}
	free(buf);

	JS_DestroyContext(cx);

	return JS_TRUE;
}

static JSBool
js_gc(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *     obj = JS_THIS_OBJECT(cx, arglist);
	jsval *        argv = JS_ARGV(cx, arglist);
	JSBool         forced = JS_TRUE;
	js_callback_t* cb;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((cb = (js_callback_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	if (argc && !JSVAL_NULL_OR_VOID(argv[0]))
		JS_ValueToBoolean(cx, argv[0], &forced);

	if (forced)
		JS_GC(cx);
	else
		JS_MaybeGC(cx);

	cb->gc_attempts++;

	return JS_TRUE;
}

static JSBool
js_report_error(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *argv = JS_ARGV(cx, arglist);
	char * p = NULL;

	JSVALUE_TO_MSTRING(cx, argv[0], p, NULL);
	HANDLE_PENDING(cx, p);
	if (p == NULL)
		JS_ReportError(cx, "NULL");
	else {
		JS_ReportError(cx, "%s", p);
		free(p);
	}

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc > 1 && argv[1] == JSVAL_TRUE)
		return JS_FALSE;  /* fatal */

	return JS_TRUE;
}

static JSBool
js_on_exit(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *              scope = JS_GetScopeChain(cx);
	JSObject *              glob = JS_GetGlobalObject(cx);
	jsval *                 argv = JS_ARGV(cx, arglist);
	global_private_t*       pd;
	struct js_onexit_scope *oes = NULL;
	str_list_t              oldlist;
	str_list_t              list;
	char *                  p = NULL;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((pd = (global_private_t*)JS_GetPrivate(cx, glob)) == NULL)
		return JS_FALSE;
	if (glob == scope) {
		if (pd->exit_func == NULL)
			pd->exit_func = strListInit();
		list = pd->exit_func;
	}
	else {
		/* First, look for an existing onexit scope for this scope */
		for (oes = pd->onexit; oes; oes = oes->next) {
			if (oes->scope == scope)
				break;
		}

		/* If one isn't found, insert it */
		if (oes == NULL) {
			oes = static_cast<js_onexit_scope *>(malloc(sizeof(*oes)));
			if (oes == NULL) {
				JS_ReportError(cx, "Unable to allocate memory for onexit scope");
				return JS_FALSE;
			}
			oes->next = pd->onexit;
			pd->onexit = oes;
			oes->scope = scope;
			oes->onexit = strListInit();
			JS_AddObjectRoot(cx, &oes->scope);
		}
		list = oes->onexit;
	}

	JSVALUE_TO_MSTRING(cx, argv[0], p, NULL);
	HANDLE_PENDING(cx, p);
	if (!p)
		return JS_TRUE;
	oldlist = list;
	strListPush(&list, p);
	free(p);
	if (oldlist != list) {
		if (glob == scope)
			pd->exit_func = list;
		else
			oes->onexit = list;
	}
	return JS_TRUE;
}

static JSBool js_flatten(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *argv = JS_ARGV(cx, arglist);

	if (!JSVAL_IS_STRING(argv[0])) {
		JS_ReportError(cx, "Parameter is not a string.");
		return JS_FALSE;
	}
	JS_FlattenString(cx, JSVAL_TO_STRING(argv[0]));
	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	return JS_TRUE;
}

// Convert a setTimeout()/setInterval() time argument to milliseconds.
// NaN is an error; negative values become 0 and huge (or infinite) values
// are capped, so the conversion to an integer type is always defined.
static JSBool
js_event_ms(JSContext *cx, jsval val, const char* func, uint64_t* ms)
{
	jsdouble d;

	if (!JS_ValueToNumber(cx, val, &d))
		return JS_FALSE;
	if (isnan(d)) {
		JS_ReportError(cx, "js.%s(): invalid time value", func);
		return JS_FALSE;
	}
	if (d < 0)
		d = 0;
	if (d > 1e15)	// about 31,700 years
		d = 1e15;
	*ms = (uint64_t)d;
	return JS_TRUE;
}

static JSBool
js_setTimeout(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *               argv = JS_ARGV(cx, arglist);
	struct js_event_list *ev;
	js_callback_t*        cb;
	JSObject *            obj = JS_THIS_OBJECT(cx, arglist);
	JSFunction *          ecb;
	uint64_t              now = (uint64_t)(xp_timer() * 1000);
	uint64_t              timeout;

	if ((cb = (js_callback_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	if (!cb->events_supported) {
		JS_ReportError(cx, "events not supported");
		return JS_FALSE;
	}

	if (argc < 2 || JSVAL_NULL_OR_VOID(argv[1])) {
		JS_ReportError(cx, "js.setTimeout() requires two parameters");
		return JS_FALSE;
	}
	ecb = JS_ValueToFunction(cx, argv[0]);
	if (ecb == NULL) {
		return JS_FALSE;
	}
	if (argc > 2 && !JSVAL_NULL_OR_VOID(argv[2])) {
		if (!JS_ValueToObject(cx, argv[2], &obj))
			return JS_FALSE;
	}
	if (!js_event_ms(cx, argv[1], "setTimeout", &timeout)) {
		return JS_FALSE;
	}
	ev = static_cast<js_event_list *>(malloc(sizeof(*ev)));
	if (ev == NULL) {
		JS_ReportError(cx, "error allocating %lu bytes", sizeof(*ev));
		return JS_FALSE;
	}
	ev->prev = NULL;
	ev->next = cb->events;
	if (ev->next)
		ev->next->prev = ev;
	ev->type = JS_EVENT_TIMEOUT;
	ev->cx = obj;
	JS_AddObjectRoot(cx, &ev->cx);
	ev->cb = ecb;
	ev->cbobj = JSVAL_TO_OBJECT(argv[0]);
	JS_AddObjectRoot(cx, &ev->cbobj);
	ev->data.timeout.end = now + timeout;
	ev->id = cb->next_eid++;
	cb->events = ev;

	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(ev->id));
	return JS_TRUE;
}

JSBool
js_clear_event(JSContext *cx, jsval *arglist, js_callback_t *cb, enum js_event_type et, int ididx)
{
	int32                 id;
	jsval *               argv = JS_ARGV(cx, arglist);
	struct js_event_list *ev;
	struct js_event_list *nev;

	if (!JS_ValueToInt32(cx, argv[ididx], &id)) {
		return JS_FALSE;
	}
	if (!cb->events_supported) {
		JS_ReportError(cx, "events not supported");
		return JS_FALSE;
	}

	for (ev = cb->events; ev; ev = nev) {
		nev = ev->next;
		if (ev->type == et && ev->id == id) {
			if (ev->next)
				ev->next->prev = ev->prev;
			if (ev->prev)
				ev->prev->next = ev->next;
			else
				cb->events = ev->next;
			JS_RemoveObjectRoot(cx, &ev->cx);
			JS_RemoveObjectRoot(cx, &ev->cbobj);
			free(ev);
		}
	}

	return JS_TRUE;
}

static JSBool
js_internal_clear_event(JSContext *cx, uintN argc, jsval *arglist, enum js_event_type et)
{
	js_callback_t* cb;
	JSObject *     obj = JS_THIS_OBJECT(cx, arglist);

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if (argc < 1) {
		JS_ReportError(cx, "js.clearTimeout() requires an id");
		return JS_FALSE;
	}
	if ((cb = (js_callback_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	return js_clear_event(cx, arglist, cb, et, 0);
}

static JSBool
js_clearTimeout(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_internal_clear_event(cx, argc, arglist, JS_EVENT_TIMEOUT);
}

static JSBool
js_clearInterval(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_internal_clear_event(cx, argc, arglist, JS_EVENT_INTERVAL);
}

static JSBool
js_setInterval(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *               argv = JS_ARGV(cx, arglist);
	struct js_event_list *ev;
	js_callback_t*        cb;
	JSObject *            obj = JS_THIS_OBJECT(cx, arglist);
	JSFunction *          ecb;
	uint64_t              now = (uint64_t)(xp_timer() * 1000);
	uint64_t              period;

	if ((cb = (js_callback_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	if (!cb->events_supported) {
		JS_ReportError(cx, "events not supported");
		return JS_FALSE;
	}

	if (argc < 2 || JSVAL_NULL_OR_VOID(argv[1])) {
		JS_ReportError(cx, "js.setInterval() requires two parameters");
		return JS_FALSE;
	}
	ecb = JS_ValueToFunction(cx, argv[0]);
	if (ecb == NULL) {
		return JS_FALSE;
	}
	if (!js_event_ms(cx, argv[1], "setInterval", &period)) {
		return JS_FALSE;
	}
	if (argc > 2 && !JSVAL_NULL_OR_VOID(argv[2])) {
		if (!JS_ValueToObject(cx, argv[2], &obj))
			return JS_FALSE;
	}
	ev = static_cast<js_event_list *>(malloc(sizeof(*ev)));
	if (ev == NULL) {
		JS_ReportError(cx, "error allocating %lu bytes", sizeof(*ev));
		return JS_FALSE;
	}
	ev->prev = NULL;
	ev->next = cb->events;
	if (ev->next)
		ev->next->prev = ev;
	ev->type = JS_EVENT_INTERVAL;
	ev->cx = obj;
	JS_AddObjectRoot(cx, &ev->cx);
	ev->cb = ecb;
	ev->cbobj = JSVAL_TO_OBJECT(argv[0]);
	JS_AddObjectRoot(cx, &ev->cbobj);
	ev->data.interval.last = now;
	ev->data.interval.period = period;
	ev->id = cb->next_eid++;
	cb->events = ev;

	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(ev->id));
	return JS_TRUE;
}

static JSBool
js_setImmediate(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *               argv = JS_ARGV(cx, arglist);
	JSFunction *          cbf;
	JSObject *            obj = JS_THIS_OBJECT(cx, arglist);
	js_callback_t *       cb;
	struct js_runq_entry *rqe;

	if ((cb = (js_callback_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	if (argc < 1) {
		JS_ReportError(cx, "js.setImmediate() requires a callback");
		return JS_FALSE;
	}

	cbf = JS_ValueToFunction(cx, argv[0]);
	if (cbf == NULL) {
		return JS_FALSE;
	}

	if (argc > 1 && !JSVAL_NULL_OR_VOID(argv[1])) {
		if (!JS_ValueToObject(cx, argv[1], &obj))
			return JS_FALSE;
	}

	rqe = static_cast<js_runq_entry *>(malloc(sizeof(*rqe)));
	if (rqe == NULL) {
		JS_ReportError(cx, "error allocating %ul bytes", sizeof(*rqe));
		return JS_FALSE;
	}
	rqe->func = cbf;
	rqe->funcobj = JSVAL_TO_OBJECT(argv[0]);
	JS_AddObjectRoot(cx, &rqe->funcobj);
	rqe->cx = obj;
	JS_AddObjectRoot(cx, &rqe->cx);
	rqe->next = NULL;
	if (cb->rq_tail != NULL)
		cb->rq_tail->next = rqe;
	cb->rq_tail = rqe;
	if (cb->rq_head == NULL)
		cb->rq_head = rqe;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	return JS_TRUE;
}

static JSBool
js_addEventListener(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *                   argv = JS_ARGV(cx, arglist);
	char *                    name;
	JSFunction *              cbf;
	struct js_listener_entry *listener;
	JSObject *                obj = JS_THIS_OBJECT(cx, arglist);
	js_callback_t *           cb;

	if ((cb = (js_callback_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	if (argc < 2) {
		JS_ReportError(cx, "js.addEventListener() requires exactly two parameters");
		return JS_FALSE;
	}

	cbf = JS_ValueToFunction(cx, argv[1]);
	if (cbf == NULL) {
		return JS_FALSE;
	}

	JSVALUE_TO_MSTRING(cx, argv[0], name, NULL);
	HANDLE_PENDING(cx, name);

	listener = static_cast<js_listener_entry *>(malloc(sizeof(*listener)));
	if (listener == NULL) {
		free(name);
		JS_ReportError(cx, "error allocating %ul bytes", sizeof(*listener));
		return JS_FALSE;
	}

	listener->func = cbf;
	listener->funcobj = JSVAL_TO_OBJECT(argv[1]);
	JS_AddObjectRoot(cx, &listener->funcobj);
	listener->id = cb->next_eid++;
	listener->next = cb->listeners;
	listener->name = name;
	cb->listeners = listener;

	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(listener->id));
	return JS_TRUE;
}

static JSBool
js_removeEventListener(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *                    argv = JS_ARGV(cx, arglist);
	int32                      id;
	struct js_listener_entry * listener;
	struct js_listener_entry **pnext;
	char *                     name;
	JSObject *                 obj = JS_THIS_OBJECT(cx, arglist);
	js_callback_t *            cb;

	if ((cb = (js_callback_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	if (argc < 1) {
		JS_ReportError(cx, "js.removeEventListener() requires exactly one parameter");
		return JS_FALSE;
	}

	if (JSVAL_IS_INT(argv[0])) {
		// Remove by ID
		if (!JS_ValueToInt32(cx, argv[0], &id))
			return JS_FALSE;
		for (listener = cb->listeners, pnext = &cb->listeners; listener; listener = (*pnext)) {
			if (listener->id == id) {
				(*pnext) = listener->next;
				JS_RemoveObjectRoot(cx, &listener->funcobj);
				free(listener);
			}
			else
				pnext = &listener->next;
		}
	}
	else {
		// Remove by name
		JSVALUE_TO_MSTRING(cx, argv[0], name, NULL);
		HANDLE_PENDING(cx, name);
		for (listener = cb->listeners, pnext = &cb->listeners; listener; listener = (*pnext)) {
			if (strcmp(listener->name, name) == 0) {
				(*pnext) = listener->next;
				JS_RemoveObjectRoot(cx, &listener->funcobj);
				free(listener);
			}
			else
				pnext = &listener->next;
		}
		free(name);
	}

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	return JS_TRUE;
}

static JSBool
js_dispatchEvent(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *                   argv = JS_ARGV(cx, arglist);
	struct js_listener_entry *listener;
	struct js_runq_entry *    rqe;
	JSObject *                obj = JS_THIS_OBJECT(cx, arglist);
	char *                    name;
	js_callback_t *           cb;

	if ((cb = (js_callback_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	if (argc < 1) {
		JS_ReportError(cx, "js.dispatchEvent() requires a event name");
		return JS_FALSE;
	}

	if (argc > 1) {
		if (!JSVAL_IS_OBJECT(argv[1])) {
			JS_ReportError(cx, "second argument must be an object");
			return JS_FALSE;
		}
		obj = JSVAL_TO_OBJECT(argv[1]);
	}

	JSVALUE_TO_MSTRING(cx, argv[0], name, NULL);
	HANDLE_PENDING(cx, name);

	for (listener = cb->listeners; listener; listener = listener->next) {
		if (strcmp(name, listener->name) == 0) {
			rqe = static_cast<js_runq_entry *>(malloc(sizeof(*rqe)));
			if (rqe == NULL) {
				JS_ReportError(cx, "error allocating %ul bytes", sizeof(*rqe));
				free(name);
				return JS_FALSE;
			}
			rqe->func = listener->func;
			rqe->funcobj = listener->funcobj;
			JS_AddObjectRoot(cx, &rqe->funcobj);
			rqe->cx = obj;
			JS_AddObjectRoot(cx, &rqe->cx);
			rqe->next = NULL;
			if (cb->rq_tail != NULL)
				cb->rq_tail->next = rqe;
			cb->rq_tail = rqe;
			if (cb->rq_head == NULL)
				cb->rq_head = rqe;
		}
	}
	free(name);

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);
	return JS_TRUE;
}

static void
js_clear_events(JSContext *cx, js_callback_t *cb)
{
	struct js_event_list *    ev;
	struct js_event_list *    nev;
	struct js_runq_entry *    rq;
	struct js_runq_entry *    nrq;
	struct js_listener_entry *le;
	struct js_listener_entry *nle;

	for (ev = cb->events, nev = NULL; ev; ev = nev) {
		nev = ev->next;
		if (ev->type == JS_EVENT_SOCKET_CONNECT)
			js_socket_finish_connect(cx, ev, true);
		if (ev->type == JS_EVENT_SOCKET_TLS) {
			js_socket_cancel_tls(cx, ev->cx);
			closesocket(ev->data.connect.sv[0]);
		}
		JS_RemoveObjectRoot(cx, &ev->cx);
		JS_RemoveObjectRoot(cx, &ev->cbobj);
		free(ev);
	}
	cb->next_eid = 0;
	cb->events = NULL;

	for (rq = cb->rq_head; rq; rq = nrq) {
		nrq = rq->next;
		JS_RemoveObjectRoot(cx, &rq->cx);
		JS_RemoveObjectRoot(cx, &rq->funcobj);
		free(rq);
	}
	cb->rq_head = NULL;
	cb->rq_tail = NULL;

	for (le = cb->listeners; le; le = nle) {
		nle = le->next;
		JS_RemoveObjectRoot(cx, &le->funcobj);
		free(le);
	}
	cb->listeners = NULL;
}

JSBool
js_handle_events(JSContext *cx, js_callback_t *cb, volatile bool *terminated)
{
	struct js_event_list **head = &cb->events;
	int                    timeout;
	unsigned               next_class = 0;
	uint64_t               deadline;
	int                    i;
	uint64_t               now;
	struct js_event_list * ev;
	struct js_event_list * tev;
	struct js_event_list * cev;
	struct js_event_list * rev;
	jsval                  rval = JSVAL_NULL;
	jsrefcount             rc;
	JSBool                 ret = JS_TRUE;
	BOOL                   input_locked = FALSE;
	bool                   timed_out;
	bool                   flush_pending;
	js_socket_private_t*   jssp;
	JSObject*              evo;
	JSObject*              evfo;
#ifdef PREFER_POLL
	struct pollfd *        fds;
	nfds_t                 sc;
	nfds_t                 cfd;
#else
	fd_set                 rfds;
	fd_set                 wfds;
	struct timeval         tv;
	SOCKET                 hsock;
#endif
	int                    sret;

	if (!cb->events_supported)
		return JS_FALSE;

	while (cb->keepGoing && !JS_IsExceptionPending(cx) && (cb->events || cb->rq_head) && !*terminated) {
		timeout = -1;   // Infinity by default...
		deadline = UINT64_MAX;
		now = (uint64_t)(xp_timer() * 1000);
		ev = NULL;
		tev = NULL;
		cev = NULL;
		rev = NULL;
		timed_out = false;
		flush_pending = false;
#ifdef PREFER_POLL
		fds = NULL;
		sc = 0;
		cfd = 0;
#else
		hsock = 0;
#endif

#ifdef PREFER_POLL
		for (ev = *head; ev; ev = ev->next) {
			if (ev->type == JS_EVENT_SOCKET_READABLE || ev->type == JS_EVENT_SOCKET_READABLE_ONCE
			    || ev->type == JS_EVENT_SOCKET_WRITABLE || ev->type == JS_EVENT_SOCKET_WRITABLE_ONCE
			    || ev->type == JS_EVENT_SOCKET_CONNECT || ev->type == JS_EVENT_SOCKET_TLS || ev->type == JS_EVENT_CONSOLE_INPUT
			    || ev->type == JS_EVENT_CONSOLE_INPUT_ONCE)
				sc++;
		}

		if (sc) {
			fds = static_cast<pollfd *>(calloc(sc, sizeof(*fds)));
			if (fds == NULL) {
				JS_ReportError(cx, "error allocating %d elements of %ul bytes", sc, sizeof(*fds));
				return JS_FALSE;
			}
		}
#else
		FD_ZERO(&rfds);
		FD_ZERO(&wfds);
#endif
		for (ev = *head; ev; ev = ev->next) {
			if (ev->type != JS_EVENT_SOCKET_READABLE && ev->type != JS_EVENT_SOCKET_READABLE_ONCE)
				continue;
			jssp = (js_socket_private_t*)JS_GetPrivate(cx, ev->cx);
			// Sockets after the first with buffered input wait for a later pass
			if (js_socket_tls_flush_pending(jssp))
				flush_pending = true;
			if (js_socket_tls_readable(jssp)) {
				rev = ev;
				break;
			}
		}

		rc = JS_SUSPENDREQUEST(cx);
		if (cb->rq_head || rev)
			timeout = 0;
		else if (flush_pending)
			timeout = 20;   // Retry the unwritten TLS output soon
		for (ev = *head; ev; ev = ev->next) {
			switch (ev->type) {
				case JS_EVENT_SOCKET_READABLE_ONCE:
				case JS_EVENT_SOCKET_READABLE:
#ifdef PREFER_POLL
					if (fds && cfd < sc) {
						fds[cfd].fd = ev->data.sock;
						fds[cfd].events = POLLIN;
						cfd++;
					}
					else
						JS_ReportError(cx, "socket count does not match event list");
#else
					FD_SET(ev->data.sock, &rfds);
					if (ev->data.sock > hsock)
						hsock = ev->data.sock;
#endif
					break;
				case JS_EVENT_SOCKET_WRITABLE_ONCE:
				case JS_EVENT_SOCKET_WRITABLE:
#ifdef PREFER_POLL
					if (fds && cfd < sc) {
						fds[cfd].fd = ev->data.sock;
						fds[cfd].events = POLLOUT;
						cfd++;
					}
					else
						JS_ReportError(cx, "socket count does not match event list");
#else
					FD_SET(ev->data.sock, &wfds);
					if (ev->data.sock > hsock)
						hsock = ev->data.sock;
#endif
					break;
				case JS_EVENT_SOCKET_CONNECT:
				case JS_EVENT_SOCKET_TLS:
#ifdef PREFER_POLL
					if (fds && cfd < sc) {
						fds[cfd].fd = ev->data.connect.sv[0];
						fds[cfd].events = POLLIN;
						cfd++;
					}
					else
						JS_ReportError(cx, "socket count does not match event list");
#else
					FD_SET(ev->data.connect.sv[0], &rfds);
					if (ev->data.connect.sv[0] > hsock)
						hsock = ev->data.connect.sv[0];
#endif
					break;
				case JS_EVENT_INTERVAL:
				case JS_EVENT_TIMEOUT: {
					uint64_t end = ev->type == JS_EVENT_INTERVAL
					    ? ev->data.interval.last + ev->data.interval.period : ev->data.timeout.end;
					if (end < deadline) {
						deadline = end;
						tev = ev;
					}
					i = end <= now ? 0 : (int)MIN(end - now, INT_MAX);
					if (timeout == -1 || i < timeout)
						timeout = i;
					break;
				}
				case JS_EVENT_CONSOLE_INPUT_ONCE:
				case JS_EVENT_CONSOLE_INPUT:
					if (!input_locked)
						js_do_lock_input(cx, TRUE);
					if (js_cx_input_pending(cx) != 0) {
						js_do_lock_input(cx, FALSE);
						timeout = 0;
						cev = ev;
					}
					else {
						input_locked = TRUE;
#ifdef PREFER_POLL
						if (fds && cfd < sc) {
							fds[cfd].fd = ev->data.sock;
							fds[cfd].events = POLLIN;
							cfd++;
						}
						else
							JS_ReportError(cx, "socket count does not match event list");
#else
						FD_SET(ev->data.sock, &rfds);
						if (ev->data.sock > hsock)
							hsock = ev->data.sock;
#endif
					}
					break;
			}
		}

		// TODO: suspend/resume request
#ifdef PREFER_POLL
		sret = poll(fds, cfd, timeout);
#else
		if (hsock == 0) {
			// No descriptors: select() would fail with EINVAL on Windows
			if (timeout > 0)
				SLEEP(timeout);
			sret = 0;
		}
		else {
			tv.tv_sec = timeout / 1000;
			tv.tv_usec = (timeout % 1000) * 1000;
			sret = select(hsock + 1, &rfds, &wfds, NULL, timeout < 0 ? NULL : &tv);
		}
#endif
		switch (sret) {
			case 0:     // Timeout
				JS_RESUMEREQUEST(cx, rc);
				ev = NULL; // Select fairly among ready classes below.
				timed_out = true;
				break;
			case -1:    // Error...
				JS_RESUMEREQUEST(cx, rc);
				if (SOCKET_ERRNO != EINTR) {
					JS_ReportError(cx, "poll() returned with error %d", SOCKET_ERRNO);
					ret = JS_FALSE;
					goto done;
				}
				goto done; // EINTR: rebuild readiness without dispatching a stale event.
			default:    // Zero or more sockets ready
				JS_RESUMEREQUEST(cx, rc);
#ifdef PREFER_POLL
				cfd = 0;
#endif
				for (ev = *head; ev; ev = ev->next) {
					if (ev == rev || ev == cev)
						break;
					if (ev->type == JS_EVENT_SOCKET_READABLE || ev->type == JS_EVENT_SOCKET_READABLE_ONCE) {
#ifdef PREFER_POLL
						if (sc && cfd < sc && fds[cfd].revents & ~(POLLOUT | POLLWRNORM | POLLWRBAND)) {
#else
						if (FD_ISSET(ev->data.sock, &rfds)) {
#endif
							break;
						}
#ifdef PREFER_POLL
						cfd++;
#endif
					}
					else if (ev->type == JS_EVENT_SOCKET_WRITABLE || ev->type == JS_EVENT_SOCKET_WRITABLE_ONCE) {
#ifdef PREFER_POLL
						if (sc && cfd < sc && fds[cfd].revents & ~(POLLIN | POLLRDNORM | POLLRDBAND | POLLPRI)) {
#else
						if (FD_ISSET(ev->data.sock, &wfds)) {
#endif
							break;
						}
#ifdef PREFER_POLL
						cfd++;
#endif
					}
					else if (ev->type == JS_EVENT_SOCKET_CONNECT || ev->type == JS_EVENT_SOCKET_TLS) {
#ifdef PREFER_POLL
						if (sc && cfd < sc && fds[cfd].revents & ~(POLLOUT | POLLWRNORM | POLLWRBAND)) {
#else
						if (FD_ISSET(ev->data.connect.sv[0], &rfds)) {
#endif
							break;
						}
#ifdef PREFER_POLL
						cfd++;
#endif
					}
					else if (ev->type == JS_EVENT_CONSOLE_INPUT || ev->type == JS_EVENT_CONSOLE_INPUT_ONCE) {
#ifdef PREFER_POLL
						if (sc && cfd < sc && fds[cfd].revents & ~(POLLOUT | POLLWRNORM | POLLWRBAND)) {
#else
						if (FD_ISSET(ev->data.sock, &rfds)) {
#endif
							break;
						}
#ifdef PREFER_POLL
						cfd++;
#endif
					}
				}
				break;
		}
		/* A ready descriptor must not suppress expired timers or the run queue.
		 * Rotate between the three classes, and between persistent events.
		 * Refresh the clock after poll/select, which may have waited. */
		now = (uint64_t)(xp_timer() * 1000);
		if (tev && deadline > now)
			tev = NULL;
		if (!ev)
			ev = rev ? rev : cev;
		for (unsigned attempt = 0; attempt < 3; attempt++) {
			unsigned event_class = next_class;
			next_class = (next_class + 1) % 3;
			if (event_class == 0 && tev) {
				ev = tev;
				break;
			}
			if (event_class == 1 && cb->rq_head) {
				ev = NULL;
				break;
			}
			if (event_class == 2 && ev)
				break;
		}

		if (ev == NULL) {
			if (cb->rq_head == NULL) {
				// The wait can end before the timer is due by our clock: wait again
				if (timed_out)
					goto done;
				char next_timer[32] = "none";
				if (deadline != UINT64_MAX)
					snprintf(next_timer, sizeof next_timer, "%lld ms", (long long)(deadline - now));
				JS_ReportError(cx, "poll() returned ready (%d), but didn't find anything (timeout: %d ms, next timer: %s)"
				               , sret, timeout, next_timer);
				ret = JS_FALSE;
				goto done;
			}
			else {
				struct js_runq_entry *rqe = cb->rq_head;
				cb->rq_head = rqe->next;
				if (cb->rq_head == NULL)
					cb->rq_tail = NULL;
				ret = JS_CallFunctionValue(cx, rqe->cx, OBJECT_TO_JSVAL(rqe->funcobj), 0, NULL, &rval);
				JS_RemoveObjectRoot(cx, &rqe->cx);
				JS_RemoveObjectRoot(cx, &rqe->funcobj);
				free(rqe);
			}
		}
		else {
			bool invoke_callback = true;
			// Store rooted copies of the object and function
			evo = ev->cx;
			JS_AddObjectRoot(cx, &evo);
			evfo = ev->cbobj;
			JS_AddObjectRoot(cx, &evfo);

			// Deal with things before running the callback
			if (ev->type == JS_EVENT_CONSOLE_INPUT || ev->type == JS_EVENT_CONSOLE_INPUT_ONCE) {
				if (input_locked) {
					js_do_lock_input(cx, FALSE);
					input_locked = FALSE;
				}
			}
			if (ev->type == JS_EVENT_SOCKET_CONNECT)
				invoke_callback = js_socket_finish_connect(cx, ev, false);

			if (ev->type == JS_EVENT_SOCKET_TLS) {
				ret = js_socket_finish_tls(cx, ev->cx);
				closesocket(ev->data.connect.sv[0]);
			}

			// Remove one-shot events before call
			if (ev->type == JS_EVENT_SOCKET_READABLE_ONCE || ev->type == JS_EVENT_SOCKET_WRITABLE_ONCE
			    || ev->type == JS_EVENT_SOCKET_CONNECT || ev->type == JS_EVENT_SOCKET_TLS || ev->type == JS_EVENT_TIMEOUT
			    || ev->type == JS_EVENT_CONSOLE_INPUT_ONCE) {
				if (ev->next)
					ev->next->prev = ev->prev;
				if (ev->prev)
					ev->prev->next = ev->next;
				else
					*head = ev->next;
				JS_RemoveObjectRoot(cx, &ev->cx);
				JS_RemoveObjectRoot(cx, &ev->cbobj);
				free(ev);
				ev = NULL;
			}

			if (ev) {
				if (ev->type == JS_EVENT_INTERVAL)
					ev->data.interval.last += ev->data.interval.period;
				/* Move before invoking JS: a callback may remove its own event. */
				if (ev->next) {
					if (ev->prev)
						ev->prev->next = ev->next;
					else
						*head = ev->next;
					ev->next->prev = ev->prev;
					struct js_event_list *tail = *head;
					while (tail->next)
						tail = tail->next;
					tail->next = ev;
					ev->prev = tail;
					ev->next = NULL;
				}
			}
			if (ret && invoke_callback)
				ret = JS_CallFunctionValue(cx, evo, OBJECT_TO_JSVAL(evfo), 0, NULL, &rval);
			JS_RemoveObjectRoot(cx, &evo);
			JS_RemoveObjectRoot(cx, &evfo);
		}

done:
#ifdef PREFER_POLL
		free(fds);
#endif
		if (input_locked)
			js_do_lock_input(cx, FALSE);

		if (!ret)
			break;
	}
	js_clear_events(cx, cb);
	return ret;
}

static jsSyncMethodSpec js_functions[] = {
	{"eval",            js_eval,            0,  JSTYPE_UNDEF,   JSDOCSTR("string script")
	 , JSDOCSTR("Evaluate a JavaScript string in its own (secure) context, returning the result")
	 , 311},
	{"gc",              js_gc,              0,  JSTYPE_VOID,    JSDOCSTR("[bool forced=true]")
	 , JSDOCSTR("Perform a garbage collection operation (freeing memory for unused allocated objects), if "
		        "*forced* is `true` (the default) a garbage collection is always performed, otherwise it "
		        "is only performed if deemed appropriate by the JavaScript engine")
	 , 311},
	{"on_exit",         js_on_exit,         1,  JSTYPE_VOID,    JSDOCSTR("string to_eval")
	 , JSDOCSTR("Add a string to evaluate/execute (LIFO stack) upon script's termination (e.g. call of "
	            "`exit()`)")
	 , 313},
	{"report_error",    js_report_error,    1,  JSTYPE_VOID,    JSDOCSTR("string error [,bool fatal=false]")
	 , JSDOCSTR("Report an error using the standard JavaScript error reporting mechanism (including script "
		        "filename and line number), if *fatal* is `true`, immediately terminates script")
	 , 313},
	{"flatten_string",  js_flatten,         1,  JSTYPE_VOID,    JSDOCSTR("string value")
	 , JSDOCSTR("Flatten a string, optimizing allocated memory used for concatenated strings")
	 , 316},
	{"exec",    js_execfile,            1,  JSTYPE_NUMBER,  JSDOCSTR("string filename [,string startup_dir], object scope [,...]")
	 , JSDOCSTR("Execute a script within the specified *scope*.  The main difference between this method "
		        "and `load()` is that scripts invoked in this way can call `exit()` without terminating "
		        "the caller.  If it does, any `on_exit()` handlers will be evaluated in the script's scope "
		        "when the script exits. \\\nNOTE: to get a child of the current scope, you need to create "
		        "an object in the current scope. An anonymous object can be created using '`new "
		        "function(){}`'. \\\nTIP: Use `js.exec.apply()` if you need to pass a variable number of "
		        "arguments to the executed script."
		        "\\\n*startup_dir* is recognized by its type (a string), so it may be left out.")
	 , 31702},
	{"setTimeout",  js_setTimeout,          2,  JSTYPE_NUMBER,  JSDOCSTR("function callback, number time [,object thisObj]")
	 , JSDOCSTR("Install a timeout timer.  `callback()` will be called `time` (milliseconds) after this "
		        "function is called. Returns an id which can be passed to `clearTimeout()`")
	 , 31900},
	{"setInterval", js_setInterval,         2,  JSTYPE_NUMBER,  JSDOCSTR("function callback, number period [,object thisObj]")
	 , JSDOCSTR("Install an interval timer.  `callback()` will be called every `period` (milliseconds) "
		        "after `setInterval()` is called. Returns an id which can be passed to `clearInterval()`")
	 , 31900},
	{"clearTimeout",    js_clearTimeout,    1,  JSTYPE_VOID,    JSDOCSTR("number id")
	 , JSDOCSTR("Remove a timeout timer")
	 , 31900},
	{"clearInterval",   js_clearInterval,   1,  JSTYPE_VOID,    JSDOCSTR("number id")
	 , JSDOCSTR("Remove an interval timer")
	 , 31900},
	{"addEventListener",    js_addEventListener,    2,  JSTYPE_NUMBER,  JSDOCSTR("string eventName, function callback")
	 , JSDOCSTR("Add a listener that is ran after `js.dispatchEvent(eventName)` is called.  Returns an id "
	            "to be passed to `js.removeEventListener()`")
	 , 31900},
	{"removeEventListener", js_removeEventListener, 1,  JSTYPE_VOID,    JSDOCSTR("number|string id")
	 , JSDOCSTR("Remove listeners added with `js.addEventListener()`.  `id` can be a string or an id "
	            "returned by `addEventListener()`.  This does not remove already triggered callbacks from "
	            "the run queue.")
	 , 31900},
	{"dispatchEvent",   js_dispatchEvent,   1,  JSTYPE_VOID,    JSDOCSTR("string eventName [,object thisObj]")
	 , JSDOCSTR("Add all listeners of eventName to the end of the run queue.  If `thisObj` is passed, "
	            "specifies `this` in the callback (the `js` object is used otherwise).")
	 , 31900},
	{"setImmediate",    js_setImmediate,    1,  JSTYPE_VOID,    JSDOCSTR("function callback [,object thisObj]")
	 , JSDOCSTR("Add `callback` to the end of the run queue. Queued callbacks, ready sockets and due "
	            "timers take turns")
	 , 31900},
	{0}
};

static JSBool js_internal_resolve(JSContext *cx, JSObject *obj, jsid id)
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

	ret = js_SyncResolve(cx, obj, name, js_properties, js_functions, NULL, 0);
	if (name)
		free(name);
	return ret;
}

static JSBool js_internal_enumerate(JSContext *cx, JSObject *obj)
{
	return js_internal_resolve(cx, obj, JSID_VOID);
}

static JSClass js_internal_class = {
	"JsInternal"                /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_get                 /* getProperty	*/
	, js_set                 /* setProperty	*/
	, js_internal_enumerate  /* enumerate	*/
	, js_internal_resolve    /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, JS_FinalizeStub        /* finalize		*/
};

static void eval_on_exit(JSContext *cx, JSObject *obj, js_callback_t* cb)
{
	char*                    p;
	jsval                    rval;
	JSObject*                script;
	BOOL                     auto_terminate = cb->auto_terminate;
	BOOL                     terminate_on_disconnect = cb->terminate_on_disconnect;
	JSObject *               glob = JS_GetGlobalObject(cx);
	global_private_t *       pt;
	str_list_t               list = NULL;
	struct js_onexit_scope **prev_oes_next = NULL;
	struct js_onexit_scope * oes = NULL;

	pt = (global_private_t *)JS_GetPrivate(cx, JS_GetGlobalObject(cx));
	if (glob == obj) {
		/* Yes, this is recursive to one level */
		while (pt->onexit) {
			if (pt->onexit->scope == glob) {
				// This shouldn't happen, but let's not go inifinite eh?
				JS_ReportError(cx, "js_EvalOnExit() extra scope is global");
				return;
			}
			else {
				oes = pt->onexit;
				eval_on_exit(cx, pt->onexit->scope, cb);
				if (oes == pt->onexit) {
					// This *really* shouldn't happen...
					JS_ReportError(cx, "js_EvalOnExit() did not pop on_exit stack");
					return;
				}
			}
		}
		list = pt->exit_func;
	}
	else {
		/* Find this scope in onexit list */
		for (prev_oes_next = &pt->onexit, oes = pt->onexit; oes; prev_oes_next = &(oes->next), oes = oes->next) {
			if (oes->scope == obj) {
				(*prev_oes_next) = oes->next;
				list = oes->onexit;
				JS_RemoveObjectRoot(cx, &oes->scope);
				free(oes);
				break;
			}
		}
		if (oes == NULL)
			return;
	}

	cb->auto_terminate = FALSE;
	cb->terminate_on_disconnect = FALSE;

	while ((p = strListPop(&list)) != NULL) {
		if ((script = JS_CompileScript(cx, obj, p, strlen(p), NULL, 0)) != NULL) {
			JS_ExecuteScriptInScope(cx, obj, script, &rval);
		}
		free(p);
	}

	strListFree(&list);
	if (glob == obj)
		pt->exit_func = NULL;

	if (auto_terminate)
		cb->auto_terminate = TRUE;
	if (terminate_on_disconnect)
		cb->terminate_on_disconnect = TRUE;
}

void js_EvalOnExit(JSContext *cx, JSObject *obj, js_callback_t* cb)
{
	eval_on_exit(cx, obj, cb);
	// The host's event loop has ended: anything a handler registered can never run
	if (obj == JS_GetGlobalObject(cx))
		js_clear_events(cx, cb);
}

JSObject* js_CreateInternalJsObject(JSContext* cx, JSObject* parent, js_callback_t* cb, js_startup_t* startup)
{
	JSObject* obj;

	if ((obj = JS_DefineObject(cx, parent, "js", &js_internal_class, NULL
	                           , JSPROP_ENUMERATE | JSPROP_READONLY)) == NULL)
		return NULL;

	if (!JS_SetPrivate(cx, obj, cb)) /* Store a pointer to js_callback_t */
		return NULL;

	if (startup != NULL) {
		JSObject*  load_path_list;
		jsval      val;
		str_list_t load_path;

		if ((load_path_list = JS_NewArrayObject(cx, 0, NULL)) == NULL)
			return NULL;
		val = OBJECT_TO_JSVAL(load_path_list);
		if (!JS_SetProperty(cx, obj, JAVASCRIPT_LOAD_PATH_LIST, &val))
			return NULL;

		if ((load_path = strListSplitCopy(NULL, startup->load_path, ",")) != NULL) {
			JSString* js_str;
			unsigned  i;

			for (i = 0; load_path[i] != NULL; i++) {
				if ((js_str = JS_NewStringCopyZ(cx, load_path[i])) == NULL)
					break;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetElement(cx, load_path_list, i, &val))
					break;
			}
			strListFree(&load_path);
		}
	}


	return obj;
}

#if defined(_MSC_VER)
void msvc_invalid_parameter_handler(const wchar_t* expression,
                                    const wchar_t* function,
                                    const wchar_t* file,
                                    unsigned int line,
                                    uintptr_t pReserved)
{
}
#endif

// Use instead of JS_CompileFile(), which treats a read error as end-of-file
// and doesn't bound its reads to the buffer it sized from fstat()
JSObject* js_CompileFile(JSContext* cx, JSObject* obj, const char* path)
{
	FILE* fp = fopen(path, "r");
	if (fp == NULL) {
		JS_ReportError(cx, "can't open %s: %s", path, strerror(errno));
		return NULL;
	}

	char*  buf = NULL;
	size_t size = 0;
	size_t len = 0;
	int    err = 0;
	off_t  flen = filelength(fileno(fp));

	while (true) {
		if (len >= size) {
			size_t newsize = size ? size * 2 : (flen > 0 ? (size_t)flen + 1 : 4096);
			char*  newbuf = static_cast<char*>(realloc(buf, newsize));
			if (newbuf == NULL) {
				free(buf);
				fclose(fp);
				JS_ReportOutOfMemory(cx);
				return NULL;
			}
			buf = newbuf;
			size = newsize;
		}
		size_t rd = fread(buf + len, sizeof(char), size - len, fp);
		if (rd == 0) {
			if (ferror(fp))
				err = errno ? errno : EIO;
			break;
		}
		len += rd;
	}
	fclose(fp);
	if (err) {
		free(buf);
		JS_ReportError(cx, "error %d (%s) reading %s at offset %u", err, strerror(err), path, (unsigned)len);
		return NULL;
	}

	JSObject* script = JS_CompileScript(cx, obj, buf, len, path, 1);
	free(buf);
	return script;
}

// Size of the calling thread's stack, or 0 if unknown
static size_t thread_stack_size(void)
{
#if defined(_WIN32)
	MEMORY_BASIC_INFORMATION mbi;
	NT_TIB*                  tib = (NT_TIB*)NtCurrentTeb();

	if (VirtualQuery(&mbi, &mbi, sizeof mbi) == 0)
		return 0;
	return (char*)tib->StackBase - (char*)mbi.AllocationBase;
#elif defined(__APPLE__)
	return pthread_get_stacksize_np(pthread_self());
#elif defined(__OpenBSD__)
	stack_t ss;

	if (pthread_stackseg_np(pthread_self(), &ss) != 0)
		return 0;
	return ss.ss_size;
#elif defined(__linux__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__DragonFly__)
	pthread_attr_t attr;
	size_t         size = 0;

	pthread_attr_init(&attr);
#if defined(__linux__)
	if (pthread_getattr_np(pthread_self(), &attr) == 0)
#else
	if (pthread_attr_get_np(pthread_self(), &attr) == 0)
#endif
		pthread_attr_getstacksize(&attr, &size);
	pthread_attr_destroy(&attr);
	return size;
#else
	return 0;
#endif
}

/* Have the JS engine report "too much recursion" before a script that
   recurses through native code (e.g. a script that load()s itself) overflows
   the native stack. Must be called on the thread that will run 'cx'. */
void js_SetStackQuota(JSContext* cx)
{
	size_t size = thread_stack_size();
	size_t reserve = size / 8;

	if (reserve < 64 * 1024)
		reserve = 64 * 1024;
	if (size > reserve * 2)
		JS_SetNativeStackQuota(cx, size - reserve);
}

void js_PrepareToExecute(JSContext *cx, JSObject *obj, const char *filename, const char* startup_dir, JSObject *scope)
{
	JSString* str;
	jsval     val;

	if (JS_GetProperty(cx, obj, "js", &val) && JSVAL_IS_OBJECT(val) && !JSVAL_IS_NULL(val)) {
		JSObject* js = JSVAL_TO_OBJECT(val);
		char      dir[MAX_PATH + 1];

		if (filename != NULL) {
			char* p;

			if ((str = JS_NewStringCopyZ(cx, filename)) != NULL)
				JS_DefineProperty(cx, js, "exec_path", STRING_TO_JSVAL(str)
				                  , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);
			if ((str = JS_NewStringCopyZ(cx, getfname(filename))) != NULL)
				JS_DefineProperty(cx, js, "exec_file", STRING_TO_JSVAL(str)
				                  , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);
			SAFECOPY(dir, filename);
			p = getfname(dir);
			*p = 0;
			if ((str = JS_NewStringCopyZ(cx, dir)) != NULL)
				JS_DefineProperty(cx, js, "exec_dir", STRING_TO_JSVAL(str)
				                  , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);
		}
		if (startup_dir == NULL)
			startup_dir = "";
		if ((str = JS_NewStringCopyZ(cx, startup_dir)) != NULL)
			JS_DefineProperty(cx, js, "startup_dir", STRING_TO_JSVAL(str)
			                  , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);
		JS_DefineProperty(cx, js, "scope", OBJECT_TO_JSVAL(scope)
		                  , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);
	}
	JS_DefineProperty(cx, scope, "exit_code", JSVAL_VOID
	                  , NULL, NULL, JSPROP_ENUMERATE | JSPROP_PERMANENT);
	js_SetStackQuota(cx);
#if defined(_MSC_VER)
	_set_invalid_parameter_handler(msvc_invalid_parameter_handler);
#endif
}

JSBool
js_CreateArrayOfStrings(JSContext* cx, JSObject* parent, const char* name, const char* str[], uintN flags)
{
	JSObject* array;
	JSString* js_str;
	jsval     val;
	size_t    i;
	jsuint    len = 0;

	if (JS_GetProperty(cx, parent, name, &val) && val != JSVAL_VOID)
		array = JSVAL_TO_OBJECT(val);
	else
	if ((array = JS_NewArrayObject(cx, 0, NULL)) == NULL)   /* Assertion here, in _heap_alloc_dbg, June-21-2004 */
		return JS_FALSE;                                  /* Caused by nntpservice.js? */

	if (!JS_DefineProperty(cx, parent, name, OBJECT_TO_JSVAL(array)
	                       , NULL, NULL, flags))
		return JS_FALSE;

	if (array == NULL || !JS_GetArrayLength(cx, array, &len))
		return JS_FALSE;

	for (i = 0; str[i] != NULL; i++) {
		if ((js_str = JS_NewStringCopyZ(cx, str[i])) == NULL)
			break;
		val = STRING_TO_JSVAL(js_str);
		if (!JS_SetElement(cx, array, len + i, &val))
			break;
	}

	return JS_TRUE;
}

#ifdef BUILD_JSDOCS
void js_register_internal_docs(jsdoc_registry_t* reg)
{
	{
		jsdoc_object_t obj = {"js", js_internal_desc, 311, js_properties, js_functions, NULL, NULL, NULL, 0, js_doc_properties};

		jsdoc_registry_add(reg, &obj);
	}
}
#endif
