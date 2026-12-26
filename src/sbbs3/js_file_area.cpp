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
#include "filedat.h"

#ifdef JAVASCRIPT

struct js_file_area_priv {
	scfg_t *cfg;
	user_t *user;
	client_t *client;
	const char *web_file_prefix;
	uint dirnum;
};

static void
js_file_area_finalize(JSContext *cx, JSObject *obj)
{
	struct js_file_area_priv *p;

	if ((p = (struct js_file_area_priv*)JS_GetPrivate(cx, obj)) == NULL)
		return;

	free(p);
	JS_SetPrivate(cx, obj, NULL);
}

/***************************************/
/* Dynamic Directory Object Properties */
/***************************************/
enum {
	DIR_PROP_FILES
	, DIR_PROP_UPDATE_TIME
	, DIR_PROP_CAN_ACCESS
	, DIR_PROP_CAN_UPLOAD
	, DIR_PROP_CAN_DOWNLOAD
	, DIR_PROP_IS_EXEMPT
	, DIR_PROP_IS_OPERATOR
};

static struct JSPropertySpec js_dir_properties[] = {
/*		 name				,tinyid		,flags	*/

	{   "files", DIR_PROP_FILES, JSPROP_ENUMERATE | JSPROP_SHARED | JSPROP_READONLY },
	{   "update_time", DIR_PROP_UPDATE_TIME, JSPROP_ENUMERATE | JSPROP_SHARED | JSPROP_READONLY },
	{   "can_access", DIR_PROP_CAN_ACCESS, JSPROP_ENUMERATE | JSPROP_SHARED | JSPROP_READONLY },
	{   "can_upload", DIR_PROP_CAN_UPLOAD, JSPROP_ENUMERATE | JSPROP_SHARED | JSPROP_READONLY },
	{   "can_download", DIR_PROP_CAN_DOWNLOAD, JSPROP_ENUMERATE | JSPROP_SHARED | JSPROP_READONLY },
	{   "is_exempt", DIR_PROP_IS_EXEMPT, JSPROP_ENUMERATE | JSPROP_SHARED | JSPROP_READONLY },
	{   "is_operator", DIR_PROP_IS_OPERATOR, JSPROP_ENUMERATE | JSPROP_SHARED | JSPROP_READONLY },
	{0}
};

static JSBool js_dir_get(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	jsval                     idval;
	jsint                     tiny;
	struct js_file_area_priv *p;

	if ((p = (struct js_file_area_priv*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	JS_IdToValue(cx, id, &idval);
	tiny = JSVAL_TO_INT(idval);

	switch (tiny) {
		case DIR_PROP_FILES:
			*vp = UINT_TO_JSVAL(getfiles(p->cfg, p->dirnum));
			break;
		case DIR_PROP_UPDATE_TIME:
			*vp = UINT_TO_JSVAL((uint32_t)dir_newfiletime(p->cfg, p->dirnum));
			break;
		case DIR_PROP_CAN_ACCESS:
			*vp = BOOLEAN_TO_JSVAL(p->user == NULL || user_can_access_dir(p->cfg, p->dirnum, p->user, p->client));
			break;
		case DIR_PROP_CAN_UPLOAD:
			*vp = BOOLEAN_TO_JSVAL(p->user == NULL || user_can_upload(p->cfg, p->dirnum, p->user, p->client, /* reason: */ NULL));
			break;
		case DIR_PROP_CAN_DOWNLOAD:
			*vp = BOOLEAN_TO_JSVAL(p->user == NULL || user_can_download(p->cfg, p->dirnum, p->user, p->client, /* reason: */ NULL));
			break;
		case DIR_PROP_IS_EXEMPT:
			*vp = BOOLEAN_TO_JSVAL(p->user == NULL || download_is_free(p->cfg, p->dirnum, p->user, p->client));
			break;
		case DIR_PROP_IS_OPERATOR:
			*vp = BOOLEAN_TO_JSVAL(p->user == NULL || user_is_dirop(p->cfg, p->dirnum, p->user, p->client));
			break;
	}
	return JS_TRUE;
}

static JSClass js_dir_class = {
	"FileDir"               /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_dir_get             /* getProperty	*/
	, JS_StrictPropertyStub  /* setProperty	*/
	, JS_EnumerateStub       /* enumerate	*/
	, JS_ResolveStub         /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, js_file_area_finalize  /* finalize		*/
};

static bool js_file_area_set_string(JSContext* cx, JSObject* obj, const char* name, const char* str)
{
	JSString* js_str = JS_NewStringCopyZ(cx, str);
	if (js_str == NULL)
		return false;
	jsval     val = STRING_TO_JSVAL(js_str);
	return JS_DefineProperty(cx, obj, name, val, NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY) == JS_TRUE;
}

static bool js_file_area_set_uint(JSContext* cx, JSObject* obj, const char* name, uint32_t num)
{
	return JS_DefineProperty(cx, obj, name, UINT_TO_JSVAL(num), NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY) == JS_TRUE;
}

// file_area.protocol_list[]: all configured transfer protocols, regardless of the user's access
static bool js_file_area_protocols(JSContext* cx, JSObject* areaobj, scfg_t* cfg)
{
	JSObject* array = JS_NewArrayObject(cx, 0, NULL);
	if (array == NULL)
		return false;
	jsval     val = OBJECT_TO_JSVAL(array);
	if (!JS_DefineProperty(cx, areaobj, "protocol_list", val, NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return false;
	for (int i = 0; i < cfg->total_prots; i++) {
		prot_t*   prot = cfg->prot[i];
		JSObject* obj = JS_NewObject(cx, NULL, NULL, array);
		if (obj == NULL)
			return false;
		val = OBJECT_TO_JSVAL(obj);
		if (!JS_SetElement(cx, array, i, &val))
			return false;
		char      key[2] = { prot->mnemonic, '\0' };
		if (!js_file_area_set_string(cx, obj, "key", key)
		    || !js_file_area_set_string(cx, obj, "name", prot->name)
		    || !js_file_area_set_string(cx, obj, "ars", prot->arstr)
		    || !js_file_area_set_string(cx, obj, "upload_cmd", prot->ulcmd)
		    || !js_file_area_set_string(cx, obj, "download_cmd", prot->dlcmd)
		    || !js_file_area_set_string(cx, obj, "batch_upload_cmd", prot->batulcmd)
		    || !js_file_area_set_string(cx, obj, "batch_download_cmd", prot->batdlcmd)
		    || !js_file_area_set_uint(cx, obj, "settings", prot->misc))
			return false;
	}
	return true;
}

// file_area.compressor_list[]: all configured compressible file types, regardless of the user's access
static bool js_file_area_compressors(JSContext* cx, JSObject* areaobj, scfg_t* cfg)
{
	JSObject* array = JS_NewArrayObject(cx, 0, NULL);
	if (array == NULL)
		return false;
	jsval     val = OBJECT_TO_JSVAL(array);
	if (!JS_DefineProperty(cx, areaobj, "compressor_list", val, NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
		return false;
	for (int i = 0; i < cfg->total_fcomps; i++) {
		fcomp_t*  fcomp = cfg->fcomp[i];
		JSObject* obj = JS_NewObject(cx, NULL, NULL, array);
		if (obj == NULL)
			return false;
		val = OBJECT_TO_JSVAL(obj);
		if (!JS_SetElement(cx, array, i, &val))
			return false;
		if (!js_file_area_set_string(cx, obj, "extension", fcomp->ext)
		    || !js_file_area_set_string(cx, obj, "cmd", fcomp->cmd)
		    || !js_file_area_set_string(cx, obj, "ars", fcomp->arstr)
		    || !js_file_area_set_uint(cx, obj, "settings", fcomp->ex_mode))
			return false;
	}
	return true;
}

JSBool js_file_area_resolve(JSContext* cx, JSObject* areaobj, jsid id)
{
	char                      str[128];
	char                      vpath[128];
	JSObject*                 alllibs;
	JSObject*                 alldirs;
	JSObject*                 libobj;
	JSObject*                 dirobj;
	JSObject*                 lib_list;
	JSObject*                 dir_list;
	JSString*                 js_str;
	jsval                     val;
	jsint                     lib_index;
	jsint                     dir_index;
	int                       l, d;
	char*                     name = NULL;
	struct js_file_area_priv *p;

	if ((p = (struct js_file_area_priv*)JS_GetPrivate(cx, areaobj)) == NULL)
		return JS_FALSE;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval))
			JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(idval), name, NULL);
	}

	/* file_area.properties */
	if (name == NULL || strcmp(name, "min_diskspace") == 0) {
		if (name)
			free(name);
		val = DOUBLE_TO_JSVAL((jsdouble)p->cfg->min_dspace);
		JS_DefineProperty(cx, areaobj, "min_diskspace", val, NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);
		if (name)
			return JS_TRUE;
	}

	if (name == NULL || strcmp(name, "max_filename_length") == 0) {
		if (name)
			free(name);
		val = UINT_TO_JSVAL(p->cfg->filename_maxlen);
		JS_DefineProperty(cx, areaobj, "max_filename_length", val, NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);
		if (name)
			return JS_TRUE;
	}

	if (name == NULL || strcmp(name, "settings") == 0) {
		if (name)
			free(name);
		val = UINT_TO_JSVAL(p->cfg->file_misc);
		JS_DefineProperty(cx, areaobj, "settings", val, NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);
		if (name)
			return JS_TRUE;
	}

	if (name == NULL || strcmp(name, "web_vpath_prefix") == 0) {
		if (name)
			free(name);
		if (p->web_file_prefix == NULL)
			val = JSVAL_VOID;
		else {
			if ((js_str = JS_NewStringCopyZ(cx, p->web_file_prefix)) == NULL)
				return JS_FALSE;
			val = STRING_TO_JSVAL(js_str);
		}
		JS_DefineProperty(cx, areaobj, "web_vpath_prefix", val, NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);
		if (name)
			return JS_TRUE;
	}

	if (name == NULL || strcmp(name, "protocol_list") == 0) {
		if (!js_file_area_protocols(cx, areaobj, p->cfg)) {
			free(name);
			return JS_FALSE;
		}
		if (name) {
			free(name);
			return JS_TRUE;
		}
	}

	if (name == NULL || strcmp(name, "compressor_list") == 0) {
		if (!js_file_area_compressors(cx, areaobj, p->cfg)) {
			free(name);
			return JS_FALSE;
		}
		if (name) {
			free(name);
			return JS_TRUE;
		}
	}

	if (name == NULL || strcmp(name, "lib") == 0 || strcmp(name, "dir") == 0 || strcmp(name, "lib_list") == 0
	    || strcmp(name, "user_dir") == 0 || strcmp(name, "sysop_dir") == 0 || strcmp(name, "upload_dir") == 0
	    || strcmp(name, "offline_dir") == 0) {
		if (name)
			FREE_AND_NULL(name);
		if ((alllibs = JS_NewObject(cx, NULL, NULL, areaobj)) == NULL)
			return JS_FALSE;

		val = OBJECT_TO_JSVAL(alllibs);
		if (!JS_SetProperty(cx, areaobj, "lib", &val))
			return JS_FALSE;

		if ((alldirs = JS_NewObject(cx, NULL, NULL, areaobj)) == NULL)
			return JS_FALSE;

		val = OBJECT_TO_JSVAL(alldirs);
		if (!JS_SetProperty(cx, areaobj, "dir", &val))
			return JS_FALSE;


		/* file_area.lib_list[] */
		if ((lib_list = JS_NewArrayObject(cx, 0, NULL)) == NULL)
			return JS_FALSE;

		val = OBJECT_TO_JSVAL(lib_list);
		if (!JS_SetProperty(cx, areaobj, "lib_list", &val))
			return JS_FALSE;

		for (l = 0; l < p->cfg->total_libs; l++) {

			if ((libobj = JS_NewObject(cx, NULL, NULL, NULL)) == NULL)
				return JS_FALSE;

			val = OBJECT_TO_JSVAL(libobj);
			lib_index = -1;
			if (p->user == NULL || user_can_access_lib(p->cfg, l, p->user, p->client)) {

				if (!JS_GetArrayLength(cx, lib_list, (jsuint*)&lib_index))
					return JS_FALSE;

				if (!JS_SetElement(cx, lib_list, lib_index, &val))
					return JS_FALSE;
			}

			/* Add as property (associative array element) */
			if (!JS_DefineProperty(cx, alllibs, p->cfg->lib[l]->sname, val
			                       , NULL, NULL, JSPROP_READONLY | JSPROP_ENUMERATE))
				return JS_FALSE;

			val = INT_TO_JSVAL(lib_index);
			if (!JS_SetProperty(cx, libobj, "index", &val))
				return JS_FALSE;

			val = INT_TO_JSVAL(l);
			if (!JS_SetProperty(cx, libobj, "number", &val))
				return JS_FALSE;

			if ((js_str = JS_NewStringCopyZ(cx, p->cfg->lib[l]->sname)) == NULL)
				return JS_FALSE;
			val = STRING_TO_JSVAL(js_str);
			if (!JS_SetProperty(cx, libobj, "name", &val))
				return JS_FALSE;

			if ((js_str = JS_NewStringCopyZ(cx, p->cfg->lib[l]->lname)) == NULL)
				return JS_FALSE;
			val = STRING_TO_JSVAL(js_str);
			if (!JS_SetProperty(cx, libobj, "description", &val))
				return JS_FALSE;

			if ((js_str = JS_NewStringCopyZ(cx, p->cfg->lib[l]->arstr)) == NULL)
				return JS_FALSE;
			val = STRING_TO_JSVAL(js_str);
			if (!JS_SetProperty(cx, libobj, "ars", &val))
				return JS_FALSE;

			if ((js_str = JS_NewStringCopyZ(cx, p->cfg->lib[l]->vdir)) == NULL)
				return JS_FALSE;
			val = STRING_TO_JSVAL(js_str);
			if (!JS_SetProperty(cx, libobj, "vdir", &val))
				return JS_FALSE;

			val = BOOLEAN_TO_JSVAL(lib_index >= 0);
			if (!JS_SetProperty(cx, libobj, "can_access", &val))
				return JS_FALSE;

			if ((js_str = JS_NewStringCopyZ(cx, p->cfg->lib[l]->code_prefix)) == NULL)
				return JS_FALSE;
			val = STRING_TO_JSVAL(js_str);
			if (!JS_SetProperty(cx, libobj, "code_prefix", &val))
				return JS_FALSE;


			/* dir_list[] */
			if ((dir_list = JS_NewArrayObject(cx, 0, NULL)) == NULL)
				return JS_FALSE;

			val = OBJECT_TO_JSVAL(dir_list);
			if (!JS_SetProperty(cx, libobj, "dir_list", &val))
				return JS_FALSE;

			for (d = 0; d < p->cfg->total_dirs; d++) {
				if (p->cfg->dir[d]->lib != l)
					continue;

				if ((dirobj = JS_NewObject(cx, &js_dir_class, NULL, NULL)) == NULL)
					return JS_FALSE;
				struct js_file_area_priv *np = static_cast<js_file_area_priv *>(malloc(sizeof(struct js_file_area_priv)));
				if (np == NULL)
					continue;
				*np = *p;
				np->dirnum = d;
				JS_SetPrivate(cx, dirobj, np);

				val = OBJECT_TO_JSVAL(dirobj);
				dir_index = -1;
				if (p->user == NULL || user_can_access_dir(p->cfg, d, p->user, p->client)) {

					if (!JS_GetArrayLength(cx, dir_list, (jsuint*)&dir_index))
						return JS_FALSE;

					if (!JS_SetElement(cx, dir_list, dir_index, &val))
						return JS_FALSE;
				}

				/* Add as property (associative array element) */
				if (!JS_DefineProperty(cx, alldirs, p->cfg->dir[d]->code, val
				                       , NULL, NULL, JSPROP_READONLY | JSPROP_ENUMERATE))
					return JS_FALSE;

				if (d == p->cfg->user_dir
				    && !JS_DefineProperty(cx, areaobj, "user_dir", val
				                          , NULL, NULL, JSPROP_READONLY))
					return JS_FALSE;

				if (d == p->cfg->sysop_dir
				    && !JS_DefineProperty(cx, areaobj, "sysop_dir", val
				                          , NULL, NULL, JSPROP_READONLY))
					return JS_FALSE;

				if (d == p->cfg->upload_dir
				    && !JS_DefineProperty(cx, areaobj, "upload_dir", val
				                          , NULL, NULL, JSPROP_READONLY))
					return JS_FALSE;

				if (d == p->cfg->lib[l]->offline_dir
				    && !JS_DefineProperty(cx, libobj, "offline_dir", val
				                          , NULL, NULL, JSPROP_READONLY))
					return JS_FALSE;

				val = INT_TO_JSVAL(dir_index);
				if (!JS_SetProperty(cx, dirobj, "index", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(d);
				if (!JS_SetProperty(cx, dirobj, "number", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(lib_index);
				if (!JS_SetProperty(cx, dirobj, "lib_index", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(p->cfg->dir[d]->lib);
				if (!JS_SetProperty(cx, dirobj, "lib_number", &val))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->lib[p->cfg->dir[d]->lib]->sname)) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "lib_name", &val))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->code)) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "code", &val))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->sname)) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "name", &val))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->lname)) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "description", &val))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, dir_area_tag(p->cfg, p->cfg->dir[d], str, sizeof(str)))) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "area_tag", &val))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->path)) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "path", &val))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->arstr)) == NULL)
					return JS_FALSE;
				if (!JS_DefineProperty(cx, dirobj, "ars", STRING_TO_JSVAL(js_str)
				                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->ul_arstr)) == NULL)
					return JS_FALSE;
				if (!JS_DefineProperty(cx, dirobj, "upload_ars", STRING_TO_JSVAL(js_str)
				                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->dl_arstr)) == NULL)
					return JS_FALSE;
				if (!JS_DefineProperty(cx, dirobj, "download_ars", STRING_TO_JSVAL(js_str)
				                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->ex_arstr)) == NULL)
					return JS_FALSE;
				if (!JS_DefineProperty(cx, dirobj, "exempt_ars", STRING_TO_JSVAL(js_str)
				                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY)) /* exception here: Oct-15-2006 */
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->op_arstr)) == NULL)
					return JS_FALSE;
				if (!JS_DefineProperty(cx, dirobj, "operator_ars", STRING_TO_JSVAL(js_str)
				                       , NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->exts)) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "extensions", &val))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->upload_sem)) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "upload_sem", &val))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->data_dir)) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "data_dir", &val))
					return JS_FALSE;

				val = UINT_TO_JSVAL(p->cfg->dir[d]->misc);
				if (!JS_SetProperty(cx, dirobj, "settings", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(p->cfg->dir[d]->seqdev);
				if (!JS_SetProperty(cx, dirobj, "seqdev", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(p->cfg->dir[d]->sort);
				if (!JS_SetProperty(cx, dirobj, "sort", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(p->cfg->dir[d]->maxfiles);
				if (!JS_SetProperty(cx, dirobj, "max_files", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(p->cfg->dir[d]->maxage);
				if (!JS_SetProperty(cx, dirobj, "max_age", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(p->cfg->dir[d]->up_pct);
				if (!JS_SetProperty(cx, dirobj, "upload_credit_pct", &val))
					return JS_FALSE;

				val = INT_TO_JSVAL(p->cfg->dir[d]->dn_pct);
				if (!JS_SetProperty(cx, dirobj, "download_credit_pct", &val))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->vdir)) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "vdir", &val))
					return JS_FALSE;

				snprintf(vpath, sizeof vpath, "%s/", dir_vpath(p->cfg, p->cfg->dir[d], str, sizeof str));
				if ((js_str = JS_NewStringCopyZ(cx, vpath)) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "vpath", &val))
					return JS_FALSE;
				if (!JS_DefineProperties(cx, dirobj, js_dir_properties))
					return JS_FALSE;

				if ((js_str = JS_NewStringCopyZ(cx, p->cfg->dir[d]->vshortcut)) == NULL)
					return JS_FALSE;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, dirobj, "vshortcut", &val))
					return JS_FALSE;

				val = BOOLEAN_TO_JSVAL(d == p->cfg->lib[l]->offline_dir);
				if (!JS_SetProperty(cx, dirobj, "is_offline", &val))
					return JS_FALSE;

				val = BOOLEAN_TO_JSVAL(d == p->cfg->upload_dir);
				if (!JS_SetProperty(cx, dirobj, "is_upload", &val))
					return JS_FALSE;

				val = BOOLEAN_TO_JSVAL(d == p->cfg->sysop_dir);
				if (!JS_SetProperty(cx, dirobj, "is_sysop", &val))
					return JS_FALSE;

			}

		}
	}
	if (name)
		free(name);

	return JS_TRUE;
}

static JSBool js_file_area_enumerate(JSContext *cx, JSObject *obj)
{
	return js_file_area_resolve(cx, obj, JSID_VOID);
}

static JSClass js_file_area_class = {
	"FileArea"              /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, JS_PropertyStub        /* getProperty	*/
	, JS_StrictPropertyStub      /* setProperty	*/
	, js_file_area_enumerate /* enumerate	*/
	, js_file_area_resolve   /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, js_file_area_finalize  /* finalize		*/
};

DLLEXPORT JSObject* js_CreateFileAreaObject(JSContext* cx, JSObject* parent, scfg_t* cfg
                                            , user_t* user, client_t* client, const char* web_file_prefix) {
	JSObject*                 obj;
	struct js_file_area_priv *p;

	obj = JS_DefineObject(cx, parent, "file_area", &js_file_area_class, NULL
	                      , JSPROP_ENUMERATE | JSPROP_READONLY);

	if (obj == NULL)
		return NULL;

	p = (struct js_file_area_priv *)malloc(sizeof(struct js_file_area_priv));
	if (p == NULL)
		return NULL;

	memset(p, 0, sizeof(*p));
	p->cfg = cfg;
	p->user = user;
	p->client = client;
	p->web_file_prefix = web_file_prefix;

	if (!JS_SetPrivate(cx, obj, p)) {
		free(p);
		return NULL;
	}

#ifdef BUILD_JSDOCS
	// Ensure they're all created for JSDOCS
	js_file_area_enumerate(cx, obj);
#endif

	return obj;
}

#ifdef BUILD_JSDOCS
static jsSyncPropertySpec js_file_area_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "min_diskspace",	0,	JSPROP_ENUMERATE,	31010
	    , JSDOCSTR("Minimum amount of available disk space (in bytes) required for user uploads to be allowed") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "max_filename_length",	0,	JSPROP_ENUMERATE,	320
	    , JSDOCSTR("Maximum allowed length of filenames (in characters) uploaded by users") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "settings",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("File area settings (bit-flags) - see `FM_*` in `sbbsdefs.js` for details") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "web_vpath_prefix",	0,	JSPROP_ENUMERATE,	31902
	    , JSDOCSTR("Web file virtual path prefix") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{0}
};

static jsSyncPropertySpec js_file_area_protocol_list_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "key",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("Key (letter) used to select this protocol") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "name",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("Name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "ars",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("Access requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "upload_cmd",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("Upload command line") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "download_cmd",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("Download command line") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "batch_upload_cmd",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("Batch upload command line") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "batch_download_cmd",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("Batch download command line") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "settings",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("Settings (bit-flags) - see `PROT_*` in `sbbsdefs.js` for details") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};

static jsSyncPropertySpec js_file_area_compressor_list_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "extension",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("File extension (type) created") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "cmd",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("Command line") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "ars",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("Access requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "settings",	0,	JSPROP_ENUMERATE,	322
	    , JSDOCSTR("Execution options (bit-flags) - see `EX_*` in `sbbsdefs.js` for details") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};

static jsSyncPropertySpec js_file_area_lib_list_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "index",	0,	JSPROP_ENUMERATE,	312
	    , JSDOCSTR("Index into lib_list array (or -1 if not in array)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "number",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Unique (zero-based) number for this library") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "name",	0,	JSPROP_ENUMERATE,	310
	    , JSDOCSTR("Name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "description",	0,	JSPROP_ENUMERATE,	310
	    , JSDOCSTR("Description") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "ars",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Access requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "vdir",	0,	JSPROP_ENUMERATE,	31902
	    , JSDOCSTR("Virtual directory name (for FTP or Web access)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "can_access",	0,	JSPROP_ENUMERATE,	318
	    , JSDOCSTR("User has sufficient access to this library's directories") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "code_prefix",	0,	JSPROP_ENUMERATE,	31802
	    , JSDOCSTR("Internal code prefix (for directories)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{0}
};

static jsSyncPropertySpec js_file_area_lib_list_dir_list_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "index",	0,	JSPROP_ENUMERATE,	312
	    , JSDOCSTR("Index into dir_list array (or -1 if not in array)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "number",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Unique (zero-based) number for this directory") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "lib_index",	0,	JSPROP_ENUMERATE,	312
	    , JSDOCSTR("Library index") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "lib_number",	0,	JSPROP_ENUMERATE,	31012
	    , JSDOCSTR("Library number") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "lib_name",	0,	JSPROP_ENUMERATE,	312
	    , JSDOCSTR("Library name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "code",	0,	JSPROP_ENUMERATE,	310
	    , JSDOCSTR("Directory internal code") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "name",	0,	JSPROP_ENUMERATE,	310
	    , JSDOCSTR("Directory name") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "description",	0,	JSPROP_ENUMERATE,	310
	    , JSDOCSTR("Directory description") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "area_tag",	0,	JSPROP_ENUMERATE,	319
	    , JSDOCSTR("Directory area tag for file echoes") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "path",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Directory file storage location") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "ars",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Directory access requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "upload_ars",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Directory upload requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "download_ars",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Directory download requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "exempt_ars",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Directory exemption requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "operator_ars",	0,	JSPROP_ENUMERATE,	311
	    , JSDOCSTR("Directory operator requirements") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "extensions",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Allowed file extensions (comma delimited)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "upload_sem",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Upload semaphore file") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "data_dir",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Directory data storage location") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "settings",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Toggle options (bit-flags)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "seqdev",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Sequential (slow storage) device number") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "sort",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Sort order (see `FileBase.SORT` for valid values)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "max_files",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Configured maximum number of files") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "max_age",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Configured maximum age (in days) of files before expiration") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "upload_credit_pct",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Percent of file size awarded uploader in credits upon file upload") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "download_credit_pct",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("Percent of file size awarded uploader in credits upon subsequent downloads") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "vdir",	0,	JSPROP_ENUMERATE,	31902
	    , JSDOCSTR("Virtual directory name (for FTP or Web access)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "vpath",	0,	JSPROP_ENUMERATE,	31902
	    , JSDOCSTR("Virtual path (for FTP or Web access), with trailing slash") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "files",	0,	JSPROP_ENUMERATE,	31802
	    , JSDOCSTR("Number of files currently in this directory") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "update_time",	0,	JSPROP_ENUMERATE,	319
	    , JSDOCSTR("Time-stamp of file base index of this directory") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "can_access",	0,	JSPROP_ENUMERATE,	318
	    , JSDOCSTR("User has sufficient access to view this directory (e.g. list files)") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "can_upload",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("User has sufficient access to upload files to this directory") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "can_download",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("User has sufficient access to download files from this directory") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "is_exempt",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("User is exempt from download credit costs (or the directory is configured for free downloads)") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "is_operator",	0,	JSPROP_ENUMERATE,	31006
	    , JSDOCSTR("User has operator access to this directory") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "vshortcut",	0,	JSPROP_ENUMERATE,	32002
	    , JSDOCSTR("Virtual shortcut (for FTP or Web access), optional") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "is_offline",	0,	JSPROP_ENUMERATE,	314
	    , JSDOCSTR("Directory is for off-line storage") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "is_upload",	0,	JSPROP_ENUMERATE,	314
	    , JSDOCSTR("Directory is for uploads only") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "is_sysop",	0,	JSPROP_ENUMERATE,	314
	    , JSDOCSTR("Directory is for uploads to sysop only") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{0}
};

void js_register_file_area_docs(jsdoc_registry_t* reg)
{
	{
		jsdoc_object_t obj = {"file_area", "File Transfer Areas", 31000, NULL, NULL, NULL, NULL, NULL, 0, js_file_area_doc_properties};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"file_area.protocol_list", "File Transfer Protocols (all configured)", 32200, NULL, NULL, NULL, NULL, NULL, 0, js_file_area_protocol_list_doc_properties};
		obj.kind = JSDOC_KIND_ARRAY;

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"file_area.compressor_list", "Compressible File Types (all configured)", 32200, NULL, NULL, NULL, NULL, NULL, 0, js_file_area_compressor_list_doc_properties};
		obj.kind = JSDOC_KIND_ARRAY;

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"file_area.lib", "Associative array of all libraries (use name as index)", 31200, NULL, NULL, NULL, NULL, NULL, 0, NULL};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"file_area.dir", "Associative array of all directories (use internal code as index)", 31100, NULL, NULL, NULL, NULL, NULL, 0, NULL};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"file_area.lib_list", "File Transfer Libraries (current user has access to)", 31000, NULL, NULL, NULL, NULL, NULL, 0, js_file_area_lib_list_doc_properties};
		obj.kind = JSDOC_KIND_ARRAY;

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"file_area.lib_list.dir_list", "File Transfer Directories  (current user has access to)", 31000, NULL, NULL, NULL, NULL, NULL, 0, js_file_area_lib_list_dir_list_doc_properties};
		obj.kind = JSDOC_KIND_ARRAY;

		jsdoc_registry_add(reg, &obj);
	}
}
#endif

#endif  /* JAVSCRIPT */
