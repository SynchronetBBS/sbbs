/* Synchronet JavaScript "FileBase" Object */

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
static const char js_filebase_desc[] = "Class used for accessing file databases";
static const char js_filebase_desc_ctor[] = "To create a new FileBase object: `var filebase = new FileBase(`*`string`*` code_or_path, "
	                           "[`*`bool`*` is_path=false])`\\\nwhere *code_or_path* is a file directory internal code, "
	                           "or ...\\\nwhen *is_path* is `true`, the string parameter specifies the path to a file "
	                           "base (not an internal code) - new behavior in v3.21.";
#endif
#include "sauce.h"
#include "filedat.h"
#include "utf8.h"
#include "js_request.h"


typedef struct
{
	smb_t smb;
	int smb_result;

} private_t;

/* Destructor */

static void js_finalize_filebase(JSContext *cx, JSObject *obj)
{
	private_t* p;

	if ((p = (private_t*)JS_GetPrivate(cx, obj)) == NULL)
		return;

	if (SMB_IS_OPEN(&(p->smb)))
		smb_close(&(p->smb));

	free(p);

	JS_SetPrivate(cx, obj, NULL);
}

/* Methods */

extern JSClass js_filebase_class;

static JSBool
js_open(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	private_t* p;
	jsrefcount rc;
	scfg_t*    scfg;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL) {
		return JS_FALSE;
	}

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	if (!dirnum_is_valid(scfg, p->smb.dirnum)) {
		const char* fname = getfname(p->smb.file);
		if (fname == p->smb.file || illegal_filename(fname)) {
			JS_ReportError(cx, "Invalid filebase path: '%s'", p->smb.file);
			return JS_FALSE;
		}
	}

	rc = JS_SUSPENDREQUEST(cx);
	if (!dirnum_is_valid(scfg, p->smb.dirnum)) {
		p->smb_result = smb_open(&(p->smb));
		if (p->smb_result == SMB_SUCCESS && filelength(fileno(p->smb.shd_fp)) < 1) {
			/* Fresh ad-hoc (is_path) file base: smb_open() did not initialize the SMB
			 * header. Mirror smb_open_dir()'s first-time-init: mark the base as a
			 * file directory so smb_idxreclen() returns sizeof(fileidxrec_t) (not the
			 * smaller msg-style idxrec_t) and writes/reads to/from the .sid file are
			 * the right size. Without this, smb_addfile() writes a corrupt index that
			 * loadfilenames()/get_list()/get_names() can't read back. */
			p->smb.status.attr = SMB_FILE_DIRECTORY;
			p->smb_result = smb_create(&(p->smb));
			if (p->smb_result != SMB_SUCCESS)
				smb_close(&(p->smb));
		}
	} else
		p->smb_result = smb_open_dir(scfg, &(p->smb), p->smb.dirnum);
	if (p->smb_result != SMB_SUCCESS) {
		JS_RESUMEREQUEST(cx, rc);
		return JS_TRUE;
	}
	JS_RESUMEREQUEST(cx, rc);

	JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
	return JS_TRUE;
}

static JSBool
js_close(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	private_t* p;
	jsrefcount rc;

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL) {
		return JS_FALSE;
	}

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	rc = JS_SUSPENDREQUEST(cx);
	smb_close(&(p->smb));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_lock(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	private_t* p;
	jsrefcount rc;

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL) {
		return JS_FALSE;
	}

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	rc = JS_SUSPENDREQUEST(cx);
	p->smb_result = smb_lock(&(p->smb));
	if (p->smb_result != SMB_SUCCESS) {
		JS_RESUMEREQUEST(cx, rc);
		return JS_TRUE;
	}
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, JSVAL_TRUE);

	return JS_TRUE;
}

static JSBool
js_unlock(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	private_t* p;
	jsrefcount rc;

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL) {
		return JS_FALSE;
	}

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	rc = JS_SUSPENDREQUEST(cx);
	p->smb_result = smb_unlock(&(p->smb));
	if (p->smb_result != SMB_SUCCESS) {
		JS_RESUMEREQUEST(cx, rc);
		return JS_TRUE;
	}
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, JSVAL_TRUE);

	return JS_TRUE;
}


static JSBool
js_dump_file(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	jsval*     argv = JS_ARGV(cx, arglist);
	private_t* p;
	char*      filename = NULL;

	JS_SET_RVAL(cx, arglist, JSVAL_NULL);

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	if (!SMB_IS_OPEN(&(p->smb))) {
		JS_ReportError(cx, "FileBase is not open");
		return JS_FALSE;
	}

	uintN argn = 0;
	if (argn < argc) {
		JSVALUE_TO_MSTRING(cx, argv[argn], filename, NULL);
		HANDLE_PENDING(cx, filename);
		argn++;
	}
	if (filename == NULL)
		return JS_FALSE;

	file_t file;
	if ((p->smb_result = smb_loadfile(&p->smb, filename, &file, file_detail_normal)) == SMB_SUCCESS) {
		str_list_t list = smb_msghdr_str_list(&file);
		if (list != NULL) {
			JSObject* array;
			if ((array = JS_NewArrayObject(cx, 0, NULL)) == NULL) {
				free(filename);
				strListFree(&list);
				JS_ReportError(cx, "JS_NewArrayObject failure");
				return JS_FALSE;
			}
			JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(array));
			for (int i = 0; list[i] != NULL; i++) {
				JSString* js_str = JS_NewStringCopyZ(cx, list[i]);
				if (js_str == NULL)
					break;
				JS_DefineElement(cx, array, i, STRING_TO_JSVAL(js_str), NULL, NULL, JSPROP_ENUMERATE);
			}
			strListFree(&list);
		}
	}
	smb_freefilemem(&file);
	free(filename);
	return JS_TRUE;
}

static bool
set_file_properties(JSContext *cx, JSObject* obj, file_t* f, enum file_detail detail)
{
	char        path[MAX_PATH + 1];
	jsval       val;
	JSString*   js_str;
	const uintN flags = JSPROP_ENUMERATE;

	scfg_t*     scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}
	if (f->name == NULL
	    || (js_str = JS_NewStringCopyZ(cx, f->name)) == NULL
	    || !JS_DefineProperty(cx, obj, "name", STRING_TO_JSVAL(js_str), NULL, NULL, flags))
		return false;

	if ((js_str = JS_NewStringCopyZ(cx, getfilevpath(scfg, f, path, sizeof path))) == NULL
	    || !JS_DefineProperty(cx, obj, "vpath", STRING_TO_JSVAL(js_str), NULL, NULL, flags | JSPROP_READONLY))
		return false;

	if (((f->from != NULL && *f->from != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->from)) == NULL
	        || !JS_DefineProperty(cx, obj, "from", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	if (((f->from_ip != NULL && *f->from_ip != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->from_ip)) == NULL
	        || !JS_DefineProperty(cx, obj, "from_ip_addr", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	if (((f->from_host != NULL && *f->from_host != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->from_host)) == NULL
	        || !JS_DefineProperty(cx, obj, "from_host_name", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	if (((f->from_prot != NULL && *f->from_prot != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->from_prot)) == NULL
	        || !JS_DefineProperty(cx, obj, "from_protocol", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	if (((f->from_port != NULL && *f->from_port != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->from_port)) == NULL
	        || !JS_DefineProperty(cx, obj, "from_port", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	if (((f->author != NULL && *f->author != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->author)) == NULL
	        || !JS_DefineProperty(cx, obj, "author", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	if (((f->author_org != NULL && *f->author_org != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->author_org)) == NULL
	        || !JS_DefineProperty(cx, obj, "author_org", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	if (((f->to_list != NULL && *f->to_list != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->to_list)) == NULL
	        || !JS_DefineProperty(cx, obj, "to_list", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	val = BOOLEAN_TO_JSVAL((f->idx.attr & FILE_ANONYMOUS) != 0);
	if ((val == JSVAL_TRUE || detail > file_detail_auxdata)
	    && !JS_DefineProperty(cx, obj, "anon", val, NULL, NULL, flags))
		return false;

	if (((f->tags != NULL && *f->tags != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->tags)) == NULL
	        || !JS_DefineProperty(cx, obj, "tags", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	if (((f->desc != NULL && *f->desc != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->desc)) == NULL
	        || !JS_DefineProperty(cx, obj, "desc", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	if (((f->extdesc != NULL && *f->extdesc != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->extdesc)) == NULL
	        || !JS_DefineProperty(cx, obj, "extdesc", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	if (f->cost > 0 || detail > file_detail_auxdata) {
		val = DOUBLE_TO_JSVAL((double)f->cost);
		if (!JS_DefineProperty(cx, obj, "cost", val, NULL, NULL, flags))
			return false;
	}
	if (dirnum_is_valid(scfg, f->dir) && (scfg->dir[f->dir]->misc & DIR_FCHK) && detail >= file_detail_normal)
		val = DOUBLE_TO_JSVAL((double)getfilesize(scfg, f));
	else
		val = DOUBLE_TO_JSVAL((double)smb_getfilesize(&f->idx));
	if (!JS_DefineProperty(cx, obj, "size", val, NULL, NULL, flags))
		return false;

	if (dirnum_is_valid(scfg, f->dir) && (scfg->dir[f->dir]->misc & DIR_FCHK) && detail >= file_detail_normal)
		val = DOUBLE_TO_JSVAL((double)getfiletime(scfg, f));
	else
		val = UINT_TO_JSVAL(f->hdr.when_written.time);
	if (!JS_DefineProperty(cx, obj, "time", val, NULL, NULL, flags))
		return false;
	if (f->hdr.when_imported.time > 0 || detail > file_detail_auxdata) {
		val = UINT_TO_JSVAL(f->hdr.when_imported.time);
		if (!JS_DefineProperty(cx, obj, "added", val, NULL, NULL, flags))
			return false;
	}
	if (f->hdr.last_downloaded > 0 || detail > file_detail_auxdata) {
		val = UINT_TO_JSVAL(f->hdr.last_downloaded);
		if (!JS_DefineProperty(cx, obj, "last_downloaded", val, NULL, NULL, flags))
			return false;
	}
	if (f->hdr.times_downloaded > 0 || detail > file_detail_auxdata) {
		val = UINT_TO_JSVAL(f->hdr.times_downloaded);
		if (!JS_DefineProperty(cx, obj, "times_downloaded", val, NULL, NULL, flags))
			return false;
	}
	if (f->file_idx.hash.flags & SMB_HASH_CRC16) {
		val = UINT_TO_JSVAL(f->file_idx.hash.data.crc16);
		if (!JS_DefineProperty(cx, obj, "crc16", val, NULL, NULL, flags))
			return false;
	}
	if (f->file_idx.hash.flags & SMB_HASH_CRC32) {
		val = UINT_TO_JSVAL(f->file_idx.hash.data.crc32);
		if (!JS_DefineProperty(cx, obj, "crc32", val, NULL, NULL, flags))
			return false;
	}
	if (f->file_idx.hash.flags & SMB_HASH_MD5) {
		char hex[128];
		if ((js_str = JS_NewStringCopyZ(cx, MD5_hex(hex, f->file_idx.hash.data.md5))) == NULL
		    || !JS_DefineProperty(cx, obj, "md5", STRING_TO_JSVAL(js_str), NULL, NULL, flags))
			return false;
	}
	if (f->file_idx.hash.flags & SMB_HASH_SHA1) {
		char hex[128];
		if ((js_str = JS_NewStringCopyZ(cx, SHA1_hex(hex, f->file_idx.hash.data.sha1))) == NULL
		    || !JS_DefineProperty(cx, obj, "sha1", STRING_TO_JSVAL(js_str), NULL, NULL, flags))
			return false;
	}

	if (((f->auxdata != NULL && *f->auxdata != '\0') || detail > file_detail_auxdata)
	    && ((js_str = JS_NewStringCopyZ(cx, f->auxdata)) == NULL
	        || !JS_DefineProperty(cx, obj, "auxdata", STRING_TO_JSVAL(js_str), NULL, NULL, flags)))
		return false;

	return true;
}

static char*
parse_file_name(JSContext *cx, JSObject* obj)
{
	char*       cp = NULL;
	jsval       val;
	const char* prop_name = "name";

	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_MSTRING(cx, val, cp, NULL);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return NULL;
		}
		return cp;
	}
	JS_ReportError(cx, "Missing '%s' string in file object", prop_name);
	return NULL;
}

static BOOL
parse_file_index_properties(JSContext *cx, JSObject* obj, fileidxrec_t* idx)
{
	char*       cp = NULL;
	size_t      cp_sz = 0;
	jsval       val;
	const char* prop_name;

	if (JS_GetProperty(cx, obj, prop_name = "name", &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING(cx, cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return FALSE;
		}
		SAFECOPY(idx->name, cp);
	}
	if (JS_GetProperty(cx, obj, prop_name = "size", &val) && !JSVAL_NULL_OR_VOID(val)) {
		jsdouble d;
		if (JS_ValueToNumber(cx, val, &d))
			smb_setfilesize(&idx->idx, (uint64_t)d);
	}
	if (JS_GetProperty(cx, obj, prop_name = "crc16", &val) && !JSVAL_NULL_OR_VOID(val)) {
		idx->hash.data.crc16 = JSVAL_TO_INT(val);
		idx->hash.flags |= SMB_HASH_CRC16;
	}
	if (JS_GetProperty(cx, obj, prop_name = "crc32", &val) && !JSVAL_NULL_OR_VOID(val)) {
		if (!JS_ValueToECMAUint32(cx, val, &idx->hash.data.crc32)) {
			free(cp);
			JS_ReportError(cx, "Error converting adding '%s' property to Uint32", prop_name);
			return FALSE;
		}
		idx->hash.flags |= SMB_HASH_CRC32;
	}
	if (JS_GetProperty(cx, obj, prop_name = "md5", &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING(cx, cp);
		if (cp == NULL || strlen(cp) != MD5_DIGEST_SIZE * 2) {
			free(cp);
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return FALSE;
		}
		for (int i = 0; i < MD5_DIGEST_SIZE * 2; i += 2) {
			idx->hash.data.md5[i / 2] = HEX_CHAR_TO_INT(*(cp + i)) * 16;
			idx->hash.data.md5[i / 2] += HEX_CHAR_TO_INT(*(cp + i + 1));
		}
		idx->hash.flags |= SMB_HASH_MD5;
	}
	if (JS_GetProperty(cx, obj, prop_name = "sha1", &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING(cx, cp);
		if (cp == NULL || strlen(cp) != SHA1_DIGEST_SIZE * 2) {
			free(cp);
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return FALSE;
		}
		for (int i = 0; i < SHA1_DIGEST_SIZE * 2; i += 2) {
			idx->hash.data.sha1[i / 2] = HEX_CHAR_TO_INT(*(cp + i)) * 16;
			idx->hash.data.sha1[i / 2] += HEX_CHAR_TO_INT(*(cp + i + 1));
		}
		idx->hash.flags |= SMB_HASH_SHA1;
	}
	free(cp);
	return TRUE;
}

// As HANDLE_PENDING, but returning an SMB result (JS_FALSE == SMB_SUCCESS)
// and leaving no freed pointer for the caller to free again
#define HANDLE_PENDING_SMB(p) \
	if (JS_IsExceptionPending(cx)) { \
		FREE_AND_NULL(p); \
		free(cp); \
		return SMB_FAILURE; \
	}

int
parse_file_properties(JSContext *cx, JSObject* obj, file_t* file, char** extdesc, char** auxdata)
{
	char*       cp = NULL;
	size_t      cp_sz = 0;
	jsval       val;
	/* Not every property assigns to this: an object of nothing but extdesc,
	   auxdata or a header value (cost, added, times_downloaded) is a perfectly
	   good partial update, so success is the starting point. */
	int         result = SMB_SUCCESS;

	const char* prop_name = "name";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING_SMB(cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_FAILURE;
		}
		if ((result = smb_new_hfield_str(file, SMB_FILENAME, cp)) != SMB_SUCCESS) {
			free(cp);
			JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
			return result;
		}
	}

	prop_name = "to_list";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING_SMB(cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_FAILURE;
		}
		if ((file->to_list != NULL || *cp != '\0') && (result = smb_new_hfield_str(file, RECIPIENTLIST, cp)) != SMB_SUCCESS) {
			free(cp);
			JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
			return result;
		}
	}

	prop_name = "from";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING_SMB(cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_FAILURE;
		}
		if ((file->from != NULL || *cp != '\0') && (result = smb_new_hfield_str(file, SMB_FILEUPLOADER, cp)) != SMB_SUCCESS) {
			free(cp);
			JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
			return result;
		}
	}

	prop_name = "from_ip_addr";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING_SMB(cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_FAILURE;
		}
		if (smb_new_hfield_str(file, SENDERIPADDR, cp) != SMB_SUCCESS) {
			free(cp);
			JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
			return result;
		}
	}

	prop_name = "from_host_name";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING_SMB(cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_FAILURE;
		}
		if (smb_new_hfield_str(file, SENDERHOSTNAME, cp) != SMB_SUCCESS) {
			free(cp);
			JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
			return result;
		}
	}

	prop_name = "from_protocol";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING_SMB(cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_FAILURE;
		}
		if (smb_new_hfield_str(file, SENDERPROTOCOL, cp) != SMB_SUCCESS) {
			free(cp);
			JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
			return result;
		}
	}

	prop_name = "from_port";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING_SMB(cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_FAILURE;
		}
		if (smb_new_hfield_str(file, SENDERPORT, cp) != SMB_SUCCESS) {
			free(cp);
			JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
			return result;
		}
	}

	prop_name = "author";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING_SMB(cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_FAILURE;
		}
		if (smb_new_hfield_str(file, SMB_AUTHOR, cp) != SMB_SUCCESS) {
			free(cp);
			JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
			return result;
		}
	}

	prop_name = "author_org";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING_SMB(cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_FAILURE;
		}
		if (smb_new_hfield_str(file, SMB_AUTHOR_ORG, cp) != SMB_SUCCESS) {
			free(cp);
			JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
			return result;
		}
	}

	prop_name = "desc";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING_SMB(cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_FAILURE;
		}
		if ((file->desc != NULL || *cp != '\0') && (result = smb_new_hfield_str(file, SMB_FILEDESC, cp)) != SMB_SUCCESS) {
			free(cp);
			JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
			return result;
		}
	}
	prop_name = "extdesc";
	if (extdesc != NULL && JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		FREE_AND_NULL(*extdesc);
		JSVALUE_TO_MSTRING(cx, val, *extdesc, NULL);
		HANDLE_PENDING_SMB(*extdesc);
		if (*extdesc == NULL) {
			free(cp);
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_ERR_MEM;
		}
		truncsp(*extdesc);
	}
	prop_name = "auxdata";
	if (auxdata != NULL && JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		FREE_AND_NULL(*auxdata);
		JSVALUE_TO_MSTRING(cx, val, *auxdata, NULL);
		HANDLE_PENDING_SMB(*auxdata);
		if (*auxdata == NULL) {
			free(cp);
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_ERR_MEM;
		}
		truncsp(*auxdata);
	}
	prop_name = "tags";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JSVALUE_TO_RASTRING(cx, val, cp, &cp_sz, NULL);
		HANDLE_PENDING_SMB(cp);
		if (cp == NULL) {
			JS_ReportError(cx, "Invalid '%s' string in file object", prop_name);
			return SMB_FAILURE;
		}
		if ((file->tags != NULL || *cp != '\0') && (result = smb_new_hfield_str(file, SMB_TAGS, cp)) != SMB_SUCCESS) {
			free(cp);
			JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
			return result;
		}
	}
	prop_name = "cost";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		jsdouble d;
		if (JS_ValueToNumber(cx, val, &d)) {
			uint64_t cost = (uint64_t)d;
			if ((file->cost != 0 || cost != 0) && (result = smb_new_hfield(file, SMB_COST, sizeof(cost), &cost)) != SMB_SUCCESS) {
				free(cp);
				JS_ReportError(cx, "Error %d adding '%s' property to file object", result, prop_name);
				return result;
			}
		}
	}
	prop_name = "added";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		uint32_t t = 0;
		if (!JS_ValueToECMAUint32(cx, val, &t)) {
			free(cp);
			JS_ReportError(cx, "Error converting '%s' property to Uint32", prop_name);
			return SMB_FAILURE;
		}
		file->hdr.when_imported.time = t;
	}
	prop_name = "last_downloaded";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		uint32_t t = 0;
		if (!JS_ValueToECMAUint32(cx, val, &t)) {
			free(cp);
			JS_ReportError(cx, "Error converting '%s' property to Uint32", prop_name);
			return SMB_FAILURE;
		}
		file->hdr.last_downloaded = t;
	}
	prop_name = "times_downloaded";
	if (JS_GetProperty(cx, obj, prop_name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		uint32_t t = 0;
		if (!JS_ValueToECMAUint32(cx, val, &t)) {
			free(cp);
			JS_ReportError(cx, "Error converting '%s' property to Uint32", prop_name);
			return SMB_FAILURE;
		}
		file->hdr.times_downloaded = t;
	}

	if (JS_GetProperty(cx, obj, "anon", &val) && val == JSVAL_TRUE)
		file->hdr.attr |= FILE_ANONYMOUS;

	if (!parse_file_index_properties(cx, obj, &file->file_idx))
		result = SMB_FAILURE;

	free(cp);
	return result;
}
#undef HANDLE_PENDING_SMB

static JSBool
js_hash_file(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*        obj = JS_THIS_OBJECT(cx, arglist);
	jsval*           argv = JS_ARGV(cx, arglist);
	private_t*       p;
	char             path[MAX_PATH + 1];
	char*            filename = NULL;
	enum file_detail detail = file_detail_normal;
	jsrefcount       rc;

	JS_SET_RVAL(cx, arglist, JSVAL_NULL);

	scfg_t*          scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	file_t file;
	ZERO_VAR(file);

	uintN  argn = 0;
	if (argn < argc && JSVAL_IS_STRING(argv[argn]))  {
		JSVALUE_TO_MSTRING(cx, argv[argn], filename, NULL);
		HANDLE_PENDING(cx, filename);
		argn++;
	}
	if (filename == NULL) {
		JS_ReportError(cx, "No filename argument");
		return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	if (getfname(filename) != filename)
		SAFECOPY(path, filename);
	else {
		file.dir = p->smb.dirnum;
		file.name = filename;
		getfilepath(scfg, &file, path);
	}
	JSBool result = JS_FALSE;
	off_t size = flength(path);
	if (size == -1)
		JS_ReportError(cx, "File does not exist: %s", path);
	else {
		smb_setfilesize(&file.idx, size);
		if ((p->smb_result = smb_hashfile(path, size, &file.file_idx.hash.data)) > 0) {
			file.file_idx.hash.flags = p->smb_result;
			file.hdr.when_written.time = (uint32_t)fdate(path);
			JSObject* fobj;
			if ((fobj = JS_NewObject(cx, NULL, NULL, obj)) == NULL)
				JS_ReportError(cx, "object allocation failure, line %d", __LINE__);
			else {
				set_file_properties(cx, fobj, &file, detail);
				JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(fobj));
				result = JS_TRUE;
			}
		}
	}
	JS_RESUMEREQUEST(cx, rc);
	free(filename);
	smb_freefilemem(&file);

	return result;
}

static JSBool
js_get_file(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*        obj = JS_THIS_OBJECT(cx, arglist);
	jsval*           argv = JS_ARGV(cx, arglist);
	private_t*       p;
	char*            filename = NULL;
	enum file_detail detail = file_detail_normal;
	jsrefcount       rc;

	JS_SET_RVAL(cx, arglist, JSVAL_NULL);

	scfg_t*          scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	if (!SMB_IS_OPEN(&(p->smb))) {
		JS_ReportError(cx, "FileBase is not open");
		return JS_FALSE;
	}

	file_t file;
	ZERO_VAR(file);

	uintN  argn = 0;
	if (argn < argc && JSVAL_IS_STRING(argv[argn]))  {
		JSVALUE_TO_MSTRING(cx, argv[argn], filename, NULL);
		HANDLE_PENDING(cx, filename);
		if (filename == NULL)
			return JS_FALSE;
		argn++;
	}
	if (argn < argc && JSVAL_IS_OBJECT(argv[argn]) && !JSVAL_IS_NULL(argv[argn])) {
		free(filename);
		if ((filename = parse_file_name(cx, JSVAL_TO_OBJECT(argv[argn]))) == NULL)
			return JS_FALSE;
		argn++;
	}
	else if (filename == NULL)
		return JS_TRUE;
	if (argn < argc && JSVAL_IS_NUMBER(argv[argn])) {
		detail = static_cast<file_detail>(JSVAL_TO_INT(argv[argn]));
		argn++;
	}
	JSBool result = JS_TRUE;
	rc = JS_SUSPENDREQUEST(cx);
	if ((p->smb_result = smb_findfile(&p->smb, filename, &file)) == SMB_SUCCESS
	    && (p->smb_result = smb_getfile(&p->smb, &file, detail)) == SMB_SUCCESS) {
		JSObject* fobj;
		if ((fobj = JS_NewObject(cx, NULL, NULL, obj)) == NULL) {
			JS_ReportError(cx, "object allocation failure, line %d", __LINE__);
			result = JS_FALSE;
		}
		else {
			set_file_properties(cx, fobj, &file, detail);
			JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(fobj));
		}
	}
	JS_RESUMEREQUEST(cx, rc);
	free(filename);
	smb_freefilemem(&file);

	return result;
}

static JSBool
js_get_file_list(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*        obj = JS_THIS_OBJECT(cx, arglist);
	jsval*           argv = JS_ARGV(cx, arglist);
	private_t*       p;
	time_t           t = 0;
	char*            filespec = NULL;
	enum file_detail detail = file_detail_normal;
	enum file_sort   sort = FILE_SORT_NAME_A;
	jsrefcount       rc;

	scfg_t*          scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	if (!SMB_IS_OPEN(&(p->smb))) {
		JS_ReportError(cx, "FileBase is not open");
		return JS_FALSE;
	}

	if (dirnum_is_valid(scfg, p->smb.dirnum))
		sort = static_cast<file_sort>(scfg->dir[p->smb.dirnum]->sort);

	uintN argn = 0;
	if (argn < argc && JSVAL_IS_STRING(argv[argn]))  {
		JSVALUE_TO_MSTRING(cx, argv[argn], filespec, NULL);
		HANDLE_PENDING(cx, filespec);
		if (filespec == NULL)
			return JS_FALSE;
		argn++;
	}
	if (argn < argc && JSVAL_IS_NUMBER(argv[argn])) {
		detail = static_cast<file_detail>(JSVAL_TO_INT(argv[argn]));
		argn++;
	}
	if (argn < argc && JSVAL_IS_NUMBER(argv[argn]))  {
		t = JSVAL_TO_INT(argv[argn]);
		argn++;
	}
	if (argn < argc && JSVAL_IS_BOOLEAN(argv[argn])) {
		if (argv[argn++] == JSVAL_FALSE)
			sort = FILE_SORT_NATURAL;
		else if (argn < argc && JSVAL_IS_NUMBER(argv[argn])) {
			sort = static_cast<file_sort>(JSVAL_TO_INT(argv[argn]));
			argn++;
		}
	}

	rc = JS_SUSPENDREQUEST(cx);
	JSObject* array;
	if ((array = JS_NewArrayObject(cx, 0, NULL)) == NULL) {
		free(filespec);
		JS_RESUMEREQUEST(cx, rc);
		JS_ReportError(cx, "JS_NewArrayObject failure");
		return JS_FALSE;
	}

	JSBool result = JS_TRUE;
	size_t  file_count;
	file_t* file_list = loadfiles(&p->smb, filespec, t, detail, sort, &file_count);
	if (file_list != NULL) {
		if (file_count >= FILESTATS_MIN_COUNT && detail >= file_detail_normal
		    && dirnum_is_valid(scfg, p->smb.dirnum) && (scfg->dir[p->smb.dirnum]->misc & DIR_FCHK))
			getfilestats(scfg, p->smb.dirnum, file_list, file_count);
		for (size_t i = 0; i < file_count; i++) {
			JSObject* fobj;
			if ((fobj = JS_NewObject(cx, NULL, NULL, array)) == NULL) {
				JS_ReportError(cx, "object allocation failure, line %d", __LINE__);
				result = JS_FALSE;
				break;
			}
			set_file_properties(cx, fobj, &file_list[i], detail);
			JS_DefineElement(cx, array, i, OBJECT_TO_JSVAL(fobj), NULL, NULL, JSPROP_ENUMERATE);
		}
		freefiles(file_list, file_count);
	}
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(array));
	JS_RESUMEREQUEST(cx, rc);
	free(filespec);

	return result;
}

static JSBool
js_get_file_names(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*      obj = JS_THIS_OBJECT(cx, arglist);
	jsval*         argv = JS_ARGV(cx, arglist);
	private_t*     p;
	time_t         t = 0;
	char*          filespec = NULL;
	enum file_sort sort = FILE_SORT_NAME_A;
	jsrefcount     rc;

	scfg_t*        scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	if (!SMB_IS_OPEN(&(p->smb))) {
		JS_ReportError(cx, "FileBase is not open");
		return JS_FALSE;
	}

	if (dirnum_is_valid(scfg, p->smb.dirnum))
		sort = static_cast<file_sort>(scfg->dir[p->smb.dirnum]->sort);

	uintN argn = 0;
	if (argn < argc && JSVAL_IS_STRING(argv[argn]))  {
		JSVALUE_TO_MSTRING(cx, argv[argn], filespec, NULL);
		HANDLE_PENDING(cx, filespec);
		if (filespec == NULL)
			return JS_FALSE;
		argn++;
	}
	if (argn < argc && JSVAL_IS_NUMBER(argv[argn]))  {
		t = JSVAL_TO_INT(argv[argn]);
		argn++;
	}
	if (argn < argc && JSVAL_IS_BOOLEAN(argv[argn])) {
		if (argv[argn++] == JSVAL_FALSE)
			sort = FILE_SORT_NATURAL;
		else if (argn < argc && JSVAL_IS_NUMBER(argv[argn])) {
			sort = static_cast<file_sort>(JSVAL_TO_INT(argv[argn]));
			argn++;
		}
	}

	rc = JS_SUSPENDREQUEST(cx);
	JSObject* array;
	if ((array = JS_NewArrayObject(cx, 0, NULL)) == NULL) {
		free(filespec);
		JS_RESUMEREQUEST(cx, rc);
		JS_ReportError(cx, "JS_NewArrayObject failure");
		return JS_FALSE;
	}

	str_list_t file_list = loadfilenames(&p->smb, filespec, t, sort, NULL);
	if (file_list != NULL) {
		for (size_t i = 0; file_list[i] != NULL; i++) {
			JSString* js_str;
			if ((js_str = JS_NewStringCopyZ(cx, file_list[i])) == NULL)
				return JS_FALSE;
			JS_DefineElement(cx, array, i, STRING_TO_JSVAL(js_str), NULL, NULL, JSPROP_ENUMERATE);
		}
		strListFree(&file_list);
	}
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(array));
	JS_RESUMEREQUEST(cx, rc);
	free(filespec);

	return JS_TRUE;
}

static JSBool
js_get_file_name(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval* argv = JS_ARGV(cx, arglist);
	char   filepath[MAX_PATH + 1] = "";
	char   filename[SMB_FILEIDX_NAMELEN + 1] = "";

	JS_SET_RVAL(cx, arglist, JSVAL_NULL);

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;

	uintN     argn = 0;
	JSVALUE_TO_STRBUF(cx, argv[argn], filepath, sizeof(filepath), NULL);
	JSString* js_str;
	if ((js_str = JS_NewStringCopyZ(cx, smb_fileidxname(getfname(filepath), filename, sizeof(filename)))) != NULL)
		JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));

	return JS_TRUE;
}

static JSBool
js_format_file_name(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval* argv = JS_ARGV(cx, arglist);
	char   filepath[MAX_PATH + 1] = "";
	int32  size = 12;
	bool   pad = false;

	JS_SET_RVAL(cx, arglist, JSVAL_NULL);

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;

	uintN argn = 0;
	JSVALUE_TO_STRBUF(cx, argv[argn], filepath, sizeof(filepath), NULL);
	argn++;
	if (argn < argc && JSVAL_IS_NUMBER(argv[argn])) {
		if (!JS_ValueToInt32(cx, argv[argn], &size))
			return JS_FALSE;
		argn++;
	}
	if (argn < argc && JSVAL_IS_BOOLEAN(argv[argn])) {
		pad = JSVAL_TO_BOOLEAN(argv[argn]);
		argn++;
	}
	if (size < 1) {
		JS_ReportError(cx, "Invalid size: %d", size);
		return JS_FALSE;
	}
	char* buf = static_cast<char *>(calloc(size + 1, 1));
	if (buf == NULL) {
		JS_ReportError(cx, "malloc failure: %d", size + 1);
		return JS_FALSE;
	}
	JSString* js_str;
	if ((js_str = JS_NewStringCopyZ(cx, format_filename(getfname(filepath), buf, size, pad))) != NULL)
		JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));
	free(buf);

	return JS_TRUE;
}

static JSBool
js_get_file_path(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	jsval*     argv = JS_ARGV(cx, arglist);
	private_t* p;
	char*      filename = NULL;
	jsrefcount rc;
	file_t     file;

	ZERO_VAR(file);
	JS_SET_RVAL(cx, arglist, JSVAL_NULL);

	scfg_t* scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	uintN argn = 0;
	if (argn < argc && JSVAL_IS_STRING(argv[argn]))  {
		JSVALUE_TO_MSTRING(cx, argv[argn], filename, NULL);
		HANDLE_PENDING(cx, filename);
		argn++;
	}
	if (argn < argc && JSVAL_IS_OBJECT(argv[argn]) && !JSVAL_IS_NULL(argv[argn])) {
		free(filename);
		if ((filename = parse_file_name(cx, JSVAL_TO_OBJECT(argv[argn]))) == NULL)
			return JS_FALSE;
		argn++;
	}
	else if (filename == NULL)
		return JS_TRUE;

	JSBool result = JS_FALSE;
	rc = JS_SUSPENDREQUEST(cx);
	if ((p->smb_result = smb_loadfile(&p->smb, filename, &file, file_detail_normal)) == SMB_SUCCESS) {
		char      path[MAX_PATH + 1];
		JSString* js_str;
		if ((js_str = JS_NewStringCopyZ(cx, getfilepath(scfg, &file, path))) != NULL)
			JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));
		smb_freefilemem(&file);
		result = JS_TRUE;
	}
	else
		JS_ReportError(cx, "%d loading file '%s'", p->smb_result, filename);
	JS_RESUMEREQUEST(cx, rc);
	free(filename);

	return result;
}

static JSBool
js_get_file_size(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	jsval*     argv = JS_ARGV(cx, arglist);
	private_t* p;
	char*      filename = NULL;
	jsrefcount rc;
	file_t     file;

	ZERO_VAR(file);
	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(-1));

	scfg_t* scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	uintN argn = 0;
	if (argn < argc && JSVAL_IS_STRING(argv[argn]))  {
		JSVALUE_TO_MSTRING(cx, argv[argn], filename, NULL);
		HANDLE_PENDING(cx, filename);
		argn++;
	}
	if (argn < argc && JSVAL_IS_OBJECT(argv[argn]) && !JSVAL_IS_NULL(argv[argn])) {
		free(filename);
		if ((filename = parse_file_name(cx, JSVAL_TO_OBJECT(argv[argn]))) == NULL)
			return JS_FALSE;
		argn++;
	}
	else if (filename == NULL)
		return JS_TRUE;

	rc = JS_SUSPENDREQUEST(cx);
	if ((p->smb_result = smb_loadfile(&p->smb, filename, &file, file_detail_normal)) == SMB_SUCCESS) {
		JS_SET_RVAL(cx, arglist, DOUBLE_TO_JSVAL((jsdouble)getfilesize(scfg, &file)));
		smb_freefilemem(&file);
	}
	JS_RESUMEREQUEST(cx, rc);
	free(filename);

	return JS_TRUE;
}

static JSBool
js_get_file_time(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	jsval*     argv = JS_ARGV(cx, arglist);
	private_t* p;
	char*      filename = NULL;
	jsrefcount rc;
	file_t     file;

	ZERO_VAR(file);
	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(-1));

	scfg_t* scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	uintN argn = 0;
	if (argn < argc && JSVAL_IS_STRING(argv[argn]))  {
		JSVALUE_TO_MSTRING(cx, argv[argn], filename, NULL);
		HANDLE_PENDING(cx, filename);
		argn++;
	}
	if (argn < argc && JSVAL_IS_OBJECT(argv[argn]) && !JSVAL_IS_NULL(argv[argn])) {
		free(filename);
		if ((filename = parse_file_name(cx, JSVAL_TO_OBJECT(argv[argn]))) == NULL)
			return JS_FALSE;
		argn++;
	}
	else if (filename == NULL)
		return JS_TRUE;

	rc = JS_SUSPENDREQUEST(cx);
	if ((p->smb_result = smb_loadfile(&p->smb, filename, &file, file_detail_normal)) == SMB_SUCCESS) {
		JS_SET_RVAL(cx, arglist, UINT_TO_JSVAL((uint32)getfiletime(scfg, &file)));
		smb_freefilemem(&file);
	}
	JS_RESUMEREQUEST(cx, rc);
	free(filename);

	return JS_TRUE;
}

// Does the summary have any text (not just box-drawing or block graphics)?
static bool desc_has_text(const char* desc)
{
	if (desc == NULL)
		return false;
	if (!str_is_ascii(desc) && utf8_str_is_valid(desc)) {
		size_t len = strlen(desc);
		for (size_t i = 0; i < len;) {
			enum unicode_codepoint cp;
			int                    n = utf8_getc(desc + i, len - i, &cp);
			if (n < 1)
				break;
			i += n;
			if (cp < 0x80 ? IS_ALPHANUMERIC(cp) : (cp < 0x2500 || cp > 0x25FF))
				return true;
		}
		return false;
	}
	for (; *desc != '\0'; desc++) {
		uchar ch = *desc;
		if (IS_ALPHANUMERIC(ch)
		    || (ch >= (uchar)CP437_LATIN_CAPITAL_LETTER_C_WITH_CEDILLA
		        && ch <= (uchar)CP437_LATIN_CAPITAL_LETTER_N_WITH_TILDE)
		    || (ch >= (uchar)CP437_GREEK_SMALL_LETTER_ALPHA
		        && ch <= (uchar)CP437_GREEK_SMALL_LETTER_DELTA))
			return true;
	}
	return false;
}

static void get_diz(scfg_t* scfg, file_t* file, char** extdesc)
{
	char diz_fpath[MAX_PATH + 1];
	if (extract_diz(scfg, file, /* diz_fnames: */ NULL, diz_fpath, sizeof(diz_fpath))) {
		char                  extbuf[LEN_EXTDESC + 1] = "";
		struct sauce_charinfo sauce;
		char*                 lines = read_diz(diz_fpath, &sauce);
		if (lines != NULL) {
			format_diz(lines, extbuf, sizeof(extbuf), sauce.width, sauce.ice_color);
			free_diz(lines);
			free(*extdesc);
			*extdesc = strdup(extbuf);
			file_sauce_hfields(file, &sauce);
			if (file->desc == NULL)
				smb_new_hfield_str(file, SMB_FILEDESC, prep_file_desc(extbuf, extbuf));
		}
		(void)remove(diz_fpath);
	}
}

static JSBool
js_add_file(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	jsval*     argv = JS_ARGV(cx, arglist);
	private_t* p;
	char*      extdesc = NULL;
	char*      auxdata = NULL;
	file_t     file;
	client_t*  client = NULL;
	bool       use_diz_always = false;
	bool       use_diz_never = false;
	jsrefcount rc;

	ZERO_VAR(file);
	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	scfg_t* scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	if (!SMB_IS_OPEN(&(p->smb))) {
		JS_ReportError(cx, "FileBase is not open");
		return JS_FALSE;
	}

	uintN argn = 0;
	if (argn < argc && JSVAL_IS_OBJECT(argv[argn]) && !JSVAL_IS_NULL(argv[argn])) {
		p->smb_result = parse_file_properties(cx, JSVAL_TO_OBJECT(argv[argn]), &file, &extdesc, &auxdata);
		if (p->smb_result != SMB_SUCCESS)
			return JS_FALSE;
		argn++;
	}
	if (argn < argc && JSVAL_IS_BOOLEAN(argv[argn])) {
		if (JSVAL_TO_BOOLEAN(argv[argn]))
			use_diz_always = true;
		else
			use_diz_never = true;
		argn++;
	}
	if (argn < argc && JSVAL_IS_OBJECT(argv[argn]) && !JSVAL_IS_NULL(argv[argn])) {
		JSObject* objarg = JSVAL_TO_OBJECT(argv[argn]);
		JSClass*  cl;
		if (objarg != NULL && (cl = JS_GetClass(cx, objarg)) != NULL && strcmp(cl->name, "Client") == 0) {
			client = static_cast<client_t *>(JS_GetPrivate(cx, objarg));
		}
	}

	file.dir = p->smb.dirnum;
	rc = JS_SUSPENDREQUEST(cx);
	if (file.name != NULL) {
		if ((extdesc == NULL || use_diz_always == true)
		    && !use_diz_never
		    && dirnum_is_valid(scfg, file.dir)
		    && (scfg->dir[file.dir]->misc & DIR_DIZ)) {
			get_diz(scfg, &file, &extdesc);
		}
		// Derive the summary from the extended description (e.g. DIZ) when
		// there's no usable one (e.g. a TIC "Desc" of all box-drawing chars)
		if (extdesc != NULL && !desc_has_text(file.desc)) {
			char desc[LEN_EXTDESC + 1];
			SAFECOPY(desc, extdesc);
			prep_file_desc(desc, desc);
			if (desc[0] != '\0') {
				if (file.desc == NULL)
					smb_new_hfield_str(&file, SMB_FILEDESC, desc);
				else
					smb_hfield_replace_str(&file, SMB_FILEDESC, desc);
			}
		}
		char fpath[MAX_PATH + 1];
		getfilepath(scfg, &file, fpath);
		if (file.from_ip == NULL)
			file_client_hfields(&file, client);
		p->smb_result = smb_addfile(&p->smb, &file, SMB_SELFPACK, extdesc, auxdata, fpath);
		if (p->smb_result == SMB_SUCCESS)
			invalidate_file_total();
		JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(p->smb_result == SMB_SUCCESS));
	}
	JS_RESUMEREQUEST(cx, rc);
	smb_freefilemem(&file);
	free(extdesc);
	free(auxdata);

	return JS_TRUE;
}

static JSBool
js_update_file(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	jsval*     argv = JS_ARGV(cx, arglist);
	private_t* p;
	file_t     file;
	char*      filename = NULL;
	JSObject*  fileobj = NULL;
	bool       use_diz_always = false;
	bool       readd_always = false;
	jsrefcount rc;

	ZERO_VAR(file);
	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	scfg_t* scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	if (!SMB_IS_OPEN(&(p->smb))) {
		JS_ReportError(cx, "FileBase is not open");
		return JS_FALSE;
	}

	uintN argn = 0;
	if (argn < argc) {
		JSVALUE_TO_MSTRING(cx, argv[argn], filename, NULL);
		HANDLE_PENDING(cx, filename);
		argn++;
	}
	if (argn < argc && JSVAL_IS_OBJECT(argv[argn])) {
		fileobj = JSVAL_TO_OBJECT(argv[argn]);
		argn++;
	}
	if (argn < argc && JSVAL_IS_BOOLEAN(argv[argn])) {
		use_diz_always = JSVAL_TO_BOOLEAN(argv[argn]);
		argn++;
	}
	if (argn < argc && JSVAL_IS_BOOLEAN(argv[argn])) {
		readd_always = JSVAL_TO_BOOLEAN(argv[argn]);
		argn++;
	}

	JSBool result = JS_TRUE;
	char*  extdesc = NULL;
	char*  auxdata = NULL;
	rc = JS_SUSPENDREQUEST(cx);
	if (filename != NULL && fileobj != NULL
	    && (p->smb_result = smb_loadfile(&p->smb, filename, &file, file_detail_auxdata)) == SMB_SUCCESS) {
		/* The lookup ignores case: carry on with the stored name, so a caller
		   spelling it differently isn't taken as renaming the file to itself */
		if (stricmp(filename, file.name) == 0 && strcmp(filename, file.name) != 0)
			strcpy(filename, file.name);
		p->smb_result = parse_file_properties(cx, fileobj, &file, &extdesc, &auxdata);
		if (p->smb_result == SMB_SUCCESS
		    && strcmp(filename, file.name) != 0 && smb_findfile_other(&p->smb, file.name, file.idx.number) == SMB_SUCCESS) {
			JS_ReportError(cx, "file (%s) already exists in base", file.name);
			p->smb_result = SMB_DUPE_MSG;
			result = JS_FALSE;
		}
		/* Only extract the DIZ when explicitly asked to, or when the file has no
		   extended description to keep: an update that simply doesn't mention the
		   extended description must not replace the stored one. */
		if (p->smb_result == SMB_SUCCESS
		    && (use_diz_always == true
		        || (extdesc == NULL && (file.extdesc == NULL || *file.extdesc == '\0')))
		    && dirnum_is_valid(scfg, file.dir)
		    && (scfg->dir[file.dir]->misc & DIR_DIZ)) {
			get_diz(scfg, &file, &extdesc);
		}
		if (p->smb_result == SMB_SUCCESS) {
			char orgfname[MAX_PATH + 1];
			char newfname[MAX_PATH + 1];
			getfilepath(scfg, &file, newfname);
			SAFECOPY(orgfname, newfname);
			*getfname(orgfname) = '\0';
			SAFECAT(orgfname, filename);
			if (strcmp(orgfname, newfname) != 0 && fexistcase(orgfname) && rename(orgfname, newfname) != 0) {
				JS_ReportError(cx, "%d renaming '%s' to '%s'", errno, orgfname, newfname);
				result = JS_FALSE;
				p->smb_result = SMB_ERR_RENAME;
			} else {
				if (file.extdesc != NULL)
					truncsp(file.extdesc);
				if (file.auxdata != NULL)
					truncsp(file.auxdata);
				/* A property absent from the file object means "leave it alone",
				   so keep the stored text rather than writing over it with NULL.
				   An empty string still clears it. */
				const char* new_extdesc = (extdesc != NULL) ? extdesc : file.extdesc;
				const char* new_auxdata = (auxdata != NULL) ? auxdata : file.auxdata;
				if (!readd_always && strcmp(new_extdesc ? new_extdesc : "", file.extdesc ? file.extdesc : "") == 0
				    && strcmp(new_auxdata ? new_auxdata : "", file.auxdata ? file.auxdata : "") == 0) {
					p->smb_result = smb_putfile(&p->smb, &file);
					if (p->smb_result != SMB_SUCCESS) {
						JS_ReportError(cx, "%d writing '%s'", p->smb_result, file.name);
						result = JS_FALSE;
					}
				} else if (!readd_always) {
					// The text changed: write new data blocks in place, so the file
					// keeps its number and index position and never stops existing.
					p->smb_result = smb_updatefile(&p->smb, &file, SMB_SELFPACK, new_extdesc, new_auxdata);
					if (p->smb_result != SMB_SUCCESS) {
						JS_ReportError(cx, "%d updating '%s'", p->smb_result, file.name);
						result = JS_FALSE;
					}
				} else {
					// Re-adding is the point of readd_always: the file is removed and
					// added back so that it dates, and lists, as newly imported.
					if ((p->smb_result = smb_removefile_by_name(&p->smb, filename)) == SMB_SUCCESS) {
						file.hdr.when_imported.time = 0; // we want the file to appear as "new"
						p->smb_result = smb_addfile(&p->smb, &file, SMB_SELFPACK, new_extdesc, new_auxdata, newfname);
						invalidate_file_total();
					}
					else {
						JS_ReportError(cx, "%d removing '%s'", p->smb_result, filename);
						result = JS_FALSE;
					}
				}
			}
		}
		JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(p->smb_result == SMB_SUCCESS));
	}
	JS_RESUMEREQUEST(cx, rc);
	smb_freefilemem(&file);
	free(filename);
	free(extdesc);
	free(auxdata);

	return result;
}

static JSBool
js_renew_file(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	jsval*     argv = JS_ARGV(cx, arglist);
	private_t* p;
	char*      fname = NULL;
	jsrefcount rc;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	scfg_t*    scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	if (!SMB_IS_OPEN(&(p->smb))) {
		JS_ReportError(cx, "FileBase is not open");
		return JS_FALSE;
	}

	uintN argn = 0;
	if (argn < argc) {
		JSVALUE_TO_MSTRING(cx, argv[argn], fname, NULL);
		HANDLE_PENDING(cx, fname);
		argn++;
	}
	if (fname == NULL)
		return JS_TRUE;

	rc = JS_SUSPENDREQUEST(cx);
	file_t file;
	if ((p->smb_result = smb_loadfile(&p->smb, fname, &file, file_detail_auxdata)) == SMB_SUCCESS) {
		char path[MAX_PATH + 1];
		p->smb_result = smb_renewfile(&p->smb, &file, SMB_SELFPACK, getfilepath(scfg, &file, path));
		smb_freefilemem(&file);
	}
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(p->smb_result == SMB_SUCCESS));
	JS_RESUMEREQUEST(cx, rc);
	free(fname);

	return JS_TRUE;
}

static JSBool
js_remove_file(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject*  obj = JS_THIS_OBJECT(cx, arglist);
	jsval*     argv = JS_ARGV(cx, arglist);
	private_t* p;
	char*      fname = NULL;
	bool       delfile = false;
	jsrefcount rc;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	scfg_t*    scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "JS_GetRuntimePrivate returned NULL");
		return JS_FALSE;
	}

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL)
		return JS_FALSE;

	if (!SMB_IS_OPEN(&(p->smb))) {
		JS_ReportError(cx, "FileBase is not open");
		return JS_FALSE;
	}

	uintN argn = 0;
	if (argn < argc) {
		JSVALUE_TO_MSTRING(cx, argv[argn], fname, NULL);
		HANDLE_PENDING(cx, fname);
		argn++;
	}
	if (argn < argc && JSVAL_IS_BOOLEAN(argv[argn])) {
		delfile = JSVAL_TO_BOOLEAN(argv[argn]);
		argn++;
	}
	if (fname == NULL)
		return JS_TRUE;

	JSBool result = JS_TRUE;
	rc = JS_SUSPENDREQUEST(cx);
	file_t file;
	if ((p->smb_result = smb_loadfile(&p->smb, fname, &file, file_detail_normal)) == SMB_SUCCESS) {
		char path[MAX_PATH + 1];
		if (delfile && remove(getfilepath(scfg, &file, path)) != 0) {
			JS_ReportError(cx, "%d removing '%s'", errno, path);
			p->smb_result = SMB_ERR_DELETE;
			result = JS_FALSE;
		} else {
			p->smb_result = smb_removefile(&p->smb, &file);
			if (p->smb_result == SMB_SUCCESS)
				invalidate_file_total();
		}
		smb_freefilemem(&file);
	}
	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(p->smb_result == SMB_SUCCESS));
	JS_RESUMEREQUEST(cx, rc);
	free(fname);

	return result;
}

/* FileBase Object Properties */
enum {
	FB_PROP_LAST_ERROR
	, FB_PROP_FILE
	, FB_PROP_DEBUG
	, FB_PROP_RETRY_TIME
	, FB_PROP_RETRY_DELAY
	, FB_PROP_FIRST_FILE     /* first file number */
	, FB_PROP_LAST_FILE      /* last file number */
	, FB_PROP_LAST_FILE_TIME /* last file index time */
	, FB_PROP_FILES          /* total files */
	, FB_PROP_UPDATE_TIME
	, FB_PROP_MAX_FILES      /* Maximum number of file to keep in dir */
	, FB_PROP_MAX_AGE        /* Maximum age of file to keep in dir (in days) */
	, FB_PROP_ATTR           /* Attributes for this file base (SMB_HYPER,etc) */
	, FB_PROP_DIRNUM         /* Directory number */
	, FB_PROP_IS_OPEN
	, FB_PROP_STATUS         /* Last SMBLIB returned status value (e.g. retval) */
};

static JSBool js_filebase_set(JSContext *cx, JSObject *obj, jsid id, JSBool strict, jsval *vp)
{
	time32_t   t;
	jsval      idval;
	jsint      tiny;
	private_t* p;

	if ((p = (private_t*)js_GetClassPrivate(cx, obj, &js_filebase_class)) == NULL) {
		return JS_FALSE;
	}

	JS_IdToValue(cx, id, &idval);
	tiny = JSVAL_TO_INT(idval);

	switch (tiny) {
		case FB_PROP_RETRY_TIME:
			if (!JS_ValueToInt32(cx, *vp, (int32*)&(p->smb).retry_time))
				return JS_FALSE;
			break;
		case FB_PROP_RETRY_DELAY:
			if (!JS_ValueToInt32(cx, *vp, (int32*)&(p->smb).retry_delay))
				return JS_FALSE;
			break;
		case FB_PROP_UPDATE_TIME:
			if (!JS_ValueToInt32(cx, *vp, (int32*)&t))
				return JS_FALSE;
			update_newfiletime(&(p->smb), t);
			break;
	}

	return JS_TRUE;
}

static JSBool js_filebase_get(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	jsval      idval;
	char*      s = NULL;
	JSString*  js_str;
	jsint      tiny;
	idxrec_t   idx;
	private_t* p;
	jsrefcount rc;

	if ((p = (private_t*)JS_GetPrivate(cx, obj)) == NULL)
		return JS_FALSE;

	JS_IdToValue(cx, id, &idval);
	tiny = JSVAL_TO_INT(idval);

	switch (tiny) {
		case FB_PROP_FILE:
			s = p->smb.file;
			break;
		case FB_PROP_LAST_ERROR:
			s = p->smb.last_error;
			break;
		case FB_PROP_STATUS:
			*vp = INT_TO_JSVAL(p->smb_result);
			break;
		case FB_PROP_RETRY_TIME:
			*vp = INT_TO_JSVAL(p->smb.retry_time);
			break;
		case FB_PROP_RETRY_DELAY:
			*vp = INT_TO_JSVAL(p->smb.retry_delay);
			break;
		case FB_PROP_FIRST_FILE:
			rc = JS_SUSPENDREQUEST(cx);
			memset(&idx, 0, sizeof(idx));
			smb_getfirstidx(&(p->smb), &idx);
			JS_RESUMEREQUEST(cx, rc);
			*vp = UINT_TO_JSVAL(idx.number);
			break;
		case FB_PROP_LAST_FILE:
			rc = JS_SUSPENDREQUEST(cx);
			smb_getstatus(&(p->smb));
			JS_RESUMEREQUEST(cx, rc);
			*vp = UINT_TO_JSVAL(p->smb.status.last_file);
			break;
		case FB_PROP_LAST_FILE_TIME:
			rc = JS_SUSPENDREQUEST(cx);
			*vp = UINT_TO_JSVAL((uint32_t)lastfiletime(&p->smb));
			JS_RESUMEREQUEST(cx, rc);
			break;
		case FB_PROP_FILES:
			rc = JS_SUSPENDREQUEST(cx);
			smb_getstatus(&(p->smb));
			JS_RESUMEREQUEST(cx, rc);
			*vp = UINT_TO_JSVAL(p->smb.status.total_files);
			break;
		case FB_PROP_UPDATE_TIME:
			*vp = UINT_TO_JSVAL((uint32_t)newfiletime(&p->smb));
			break;
		case FB_PROP_MAX_FILES:
			*vp = UINT_TO_JSVAL(p->smb.status.max_files);
			break;
		case FB_PROP_MAX_AGE:
			*vp = UINT_TO_JSVAL(p->smb.status.max_age);
			break;
		case FB_PROP_ATTR:
			*vp = UINT_TO_JSVAL(p->smb.status.attr);
			break;
		case FB_PROP_DIRNUM:
			*vp = INT_TO_JSVAL(p->smb.dirnum);
			break;
		case FB_PROP_IS_OPEN:
			*vp = BOOLEAN_TO_JSVAL(SMB_IS_OPEN(&(p->smb)));
			break;
	}

	if (s != NULL) {
		if ((js_str = JS_NewStringCopyZ(cx, s)) == NULL)
			return JS_FALSE;
		*vp = STRING_TO_JSVAL(js_str);
	}

	return JS_TRUE;
}

#define FB_PROP_FLAGS JSPROP_ENUMERATE | JSPROP_READONLY

static jsSyncPropertySpec js_filebase_properties[] = {
/*		 name				,tinyid					,flags,				ver	*/

	{   "error", FB_PROP_LAST_ERROR, FB_PROP_FLAGS,     31900
		, JSDOCSTR("Last occurred file base error description") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "last_error", FB_PROP_LAST_ERROR, JSPROP_READONLY,   31900 , NULL JSDOCTYPE(JSDOC_TYPE_STRING)},               /* alias */
	{   "status", FB_PROP_STATUS, FB_PROP_FLAGS,     31900
		, JSDOCSTR("Return value of last *SMB Library* function call") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "file", FB_PROP_FILE, FB_PROP_FLAGS,     31900
		, JSDOCSTR("Base path and filename of file base") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "debug", FB_PROP_DEBUG, 0,                 31900 , NULL JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "retry_time", FB_PROP_RETRY_TIME, JSPROP_ENUMERATE,  31900
		, JSDOCSTR("File base open/lock retry timeout (in seconds)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "retry_delay", FB_PROP_RETRY_DELAY, JSPROP_ENUMERATE,  31900
		, JSDOCSTR("Delay between file base open/lock retries (in milliseconds)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "first_file", FB_PROP_FIRST_FILE, FB_PROP_FLAGS,     31900
		, JSDOCSTR("First file number") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "last_file", FB_PROP_LAST_FILE, FB_PROP_FLAGS,     31900
		, JSDOCSTR("Last file number") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "last_file_time", FB_PROP_LAST_FILE_TIME, FB_PROP_FLAGS,     31900
		, JSDOCSTR("Time-stamp of last file") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "files", FB_PROP_FILES, FB_PROP_FLAGS,     31900
		, JSDOCSTR("Total number of files") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "update_time", FB_PROP_UPDATE_TIME, JSPROP_ENUMERATE,  31900
		, JSDOCSTR("Time-stamp of file base index (only writable when file base is closed)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "max_files", FB_PROP_MAX_FILES, FB_PROP_FLAGS,     31900
		, JSDOCSTR("Maximum number of files before expiration") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "max_age", FB_PROP_MAX_AGE, FB_PROP_FLAGS,     31900
		, JSDOCSTR("Maximum age (in days) of files to store") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "attributes", FB_PROP_ATTR, FB_PROP_FLAGS,     31900
		, JSDOCSTR("File base attributes") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "dirnum", FB_PROP_DIRNUM, FB_PROP_FLAGS,     31900
		, JSDOCSTR("Directory number (0-based, -1 if invalid)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "is_open", FB_PROP_IS_OPEN, FB_PROP_FLAGS,     31900
		, JSDOCSTR("*true* if the file base has been opened successfully") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{0}
};


static jsSyncMethodSpec js_filebase_functions[] = {
	{"open",            js_open,            0, JSTYPE_BOOLEAN
	 , JSDOCSTR("")
	 , JSDOCSTR("Open file base")
	 , 31900},
	{"lock",            js_lock,           0, JSTYPE_BOOLEAN
	 , JSDOCSTR("")
	 , JSDOCSTR("Lock an open file base for maintenance (prevents subsequent/concurrent opens if locked "
	            "successfully, i.e. returns `true`)")
	 , 32105},
	{"unlock",          js_unlock,         0, JSTYPE_BOOLEAN
	 , JSDOCSTR("")
	 , JSDOCSTR("Unlock a locked file base")
	 , 32105},
	{"close",           js_close,           0, JSTYPE_BOOLEAN
	 , JSDOCSTR("")
	 , JSDOCSTR("Close file base (if open), unlocks the base if it was previously locked")
	 , 31900},
	{"get",             js_get_file,        2, JSTYPE_OBJECT
	 , JSDOCSTR("string|object filename_or_file_meta [,number detail=FileBase.DETAIL.NORM]")
	 , JSDOCSTR("Get a file metadata object or `null` on failure. The file-meta-object may contain the "
		        "following properties (depending on *detail* value):\n"
		        "\n| `name` | Filename *(required)* |\n| `vpath` | Virtual path to file *READ ONLY* |\n"
		        "| `desc` | Description (summary, 58 chars or less) |\n"
		        "| `extdesc` | Extended description (multi-line description, e.g. DIZ) |\n"
		        "| `author` | File author name (e.g. from SAUCE record) |\n"
		        "| `author_org` | File author organization (group, e.g. from SAUCE record) |\n"
		        "| `from` | Uploader's user name (e.g. for awarding credits) |\n"
		        "| `from_ip_addr` | Uploader's IP address (if available, for security tracking) |\n"
		        "| `from_host_name` | Uploader's host name (if available, for security tracking) |\n"
		        "| `from_protocol` | TCP/IP protocol used by uploader (if available, for security "
		        "tracking) |\n| `from_port` | TCP/UDP port number used by uploader (if available, for "
		        "security tracking) |\n| `to_list` | Comma-separated list of recipient user numbers (for "
		        "user-to-user transfers) |\n| `tags` | Space-separated list of tags |\n"
		        "| `anon` | `true` if the file was uploaded anonymously |\n"
		        "| `size` | File size, in bytes, at the time of upload |\n"
		        "| `cost` | File credit value (0=free) |\n"
		        "| `time` | File modification date/time (in time_t format) |\n"
		        "| `added` | Date/time file was uploaded/imported (in time_t format) |\n"
		        "| `last_downloaded` | Date/time file was last downloaded (in time_t format) or 0=never |\n"
		        "| `times_downloaded` | Total number of times file has been downloaded |\n"
		        "| `crc16` | 16-bit CRC of file contents |\n"
		        "| `crc32` | 32-bit CRC of file contents |\n"
		        "| `md5` | 128-bit MD5 digest of file contents (hexadecimal) |\n"
		        "| `sha1` | 160-bit SHA-1 digest of file contents (hexadecimal) |\n"
		        "| `auxdata` | File auxiliary information (JSON) |"
		        )
	 , 31900},
	{"get_list",        js_get_file_list,   4, JSTYPE_ARRAY
	 , JSDOCSTR("[string filespec] [,number detail=FileBase.DETAIL.NORM] [,number since-time=0] [,bool "
"sort=true [,number order]]")
	 , JSDOCSTR("Get a list (array) of file metadata objects, the default sort order is the "
		        "sysop-configured order or `FileBase.SORT.NAME_AI`"
		        "\\\nOptional arguments are matched by type, in the order shown: any may be left out if the "
		        "argument given in its place has a different type, but don't "
		        "pass `undefined` or `null` for one: the arguments after it would be ignored. *order* is only "
		        "used after a *sort* of `true`."
		        )
	 , 31900},
	{"get_name",        js_get_file_name,   1, JSTYPE_STRING
	 , JSDOCSTR("string path/filename")
	 , JSDOCSTR("Return index-formatted (e.g. shortened) version of filename without path (file base does not have to be open)")
	 , 31900},
	{"get_names",       js_get_file_names,  3, JSTYPE_ARRAY
	 , JSDOCSTR("[string filespec] [,number since-time=0] [,bool sort=true [,number order]]")
	 , JSDOCSTR("Get a list of index-formatted (e.g. shortened) filenames (strings) from file base index, "
		        "the default sort order is the sysop-configured order or `FileBase.SORT.NAME_AI`"
		        "\\\nOptional arguments are matched by type, in the order shown: any may be left out if the "
		        "argument given in its place has a different type, but don't "
		        "pass `undefined` or `null` for one: the arguments after it would be ignored. *order* is only "
		        "used after a *sort* of `true`.")
	 , 31900},
	{"get_path",        js_get_file_path,   1, JSTYPE_STRING
	 , JSDOCSTR("string|object filename_or_file_meta")
	 , JSDOCSTR("Get the full path to the local file")
	 , 31900},
	{"get_size",        js_get_file_size,   1, JSTYPE_NUMBER
	 , JSDOCSTR("string|object filename_or_file_meta")
	 , JSDOCSTR("Get the size of the local file, in bytes, or -1 if it does not exist")
	 , 31900},
	{"get_time",        js_get_file_time,   1, JSTYPE_NUMBER
	 , JSDOCSTR("string|object filename_or_file_meta")
	 , JSDOCSTR("Get the modification date/time stamp of the local file")
	 , 31900},
	{"add",             js_add_file,        1, JSTYPE_BOOLEAN
	 , JSDOCSTR("object file-meta-object [,bool use_diz=true-if-no-extdesc] [,object client=none]")
	 , JSDOCSTR("Add a file to the file base, returning `true` on success or `false` upon failure.  Pass "
	            "`use_diz` parameter as `true` or `false` to force or prevent the extraction/import of "
	            "description file (e.g. FILE_ID.DIZ) within archive (e.g. ZIP) file."
	            "\\\nOptional arguments are matched by type, in the order shown: any may be left out if the "
	            "argument given in its place has a different type, but don't "
	            "pass `undefined` or `null` for one: the arguments after it would be ignored.")
	 , 31900},
	{"remove",          js_remove_file,     2, JSTYPE_BOOLEAN
	 , JSDOCSTR("string filename [,bool delete=false]")
	 , JSDOCSTR("Remove an existing file from the file base and optionally delete file"
		        ", may throw exception on errors (e.g. file remove failure)")
	 , 31900},
	{"update",          js_update_file,     3, JSTYPE_BOOLEAN
	 , JSDOCSTR("string filename, object file-meta-object [,bool use_diz_always=false] [,bool readd_always=false]")
	 , JSDOCSTR("Update metadata and/or rename an existing file in the file base"
		        ", may throw exception on errors (e.g. file rename failure)")
	 , 31900},
	{"renew",           js_renew_file,      1, JSTYPE_BOOLEAN
	 , JSDOCSTR("string filename")
	 , JSDOCSTR("Remove and re-add (as new) an existing file in the file base")
	 , 31900},
	{"hash",            js_hash_file,       1, JSTYPE_OBJECT
	 , JSDOCSTR("string filename_or_fullpath")
	 , JSDOCSTR("Calculate hashes of a file's contents (file base does not have to be open)")
	 , 31900},
	{"dump",            js_dump_file,       1, JSTYPE_ARRAY
	 , JSDOCSTR("string filename")
	 , JSDOCSTR("Dump file header fields to an array of strings for diagnostic uses")
	 , 31900},
	{"format_name",     js_format_file_name, 1, JSTYPE_STRING
	 , JSDOCSTR("string path/filename [,number size=12] [,bool pad=false]")
	 , JSDOCSTR("Return formatted (e.g. shortened) version of filename without path (file base does not have to be open) for display (also available as a class method)"
		        "\\\nOptional arguments are matched by type, in the order shown: any may be left out if the "
		        "argument given in its place has a different type, but don't "
		        "pass `undefined` or `null` for one: the arguments after it would be ignored.")
	 , 31900},
	{0}
};

static JSBool js_filebase_resolve(JSContext *cx, JSObject *obj, jsid id)
{
	char*  name = NULL;
	JSBool ret;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval)) {
			JSVALUE_TO_MSTRING(cx, idval, name, NULL);
			HANDLE_PENDING(cx, name);
		}
	}

	ret = js_SyncResolve(cx, obj, name, js_filebase_properties, js_filebase_functions, NULL, 0);
	if (name)
		free(name);
	return ret;
}

static JSBool js_filebase_enumerate(JSContext *cx, JSObject *obj)
{
	return js_filebase_resolve(cx, obj, JSID_VOID);
}

JSClass js_filebase_class = {
	"FileBase"              /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_filebase_get        /* getProperty	*/
	, js_filebase_set        /* setProperty	*/
	, js_filebase_enumerate  /* enumerate	*/
	, js_filebase_resolve    /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, js_finalize_filebase   /* finalize		*/
};

/* FileBase Constructor (open file base) */
static JSBool
js_filebase_constructor(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject * obj;
	jsval *    argv = JS_ARGV(cx, arglist);
	char       base[MAX_PATH + 1] = "";
	bool       is_path = false;
	private_t* p;
	scfg_t*    scfg;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));

	obj = JS_NewObject(cx, &js_filebase_class, NULL, NULL);
	if (obj == nullptr)
		return JS_FALSE;
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(obj));
	if ((p = (private_t*)malloc(sizeof(private_t))) == NULL) {
		JS_ReportError(cx, "malloc failed");
		return JS_FALSE;
	}

	memset(p, 0, sizeof(private_t));
	p->smb.retry_time = scfg->smb_retry_time;

	if(argc >= 1) {
		uintN argn = 0;
		JSVALUE_TO_STRBUF(cx, argv[argn], base, sizeof base, NULL);
		++argn;
		if (JS_IsExceptionPending(cx)) {
			free(p);
			return JS_FALSE;
		}
		if (*base == '\0') {
			JS_ReportError(cx, "Invalid 'path_or_code' parameter");
			free(p);
			return JS_FALSE;
		}
		if (argn < argc && JSVAL_IS_BOOLEAN(argv[argn])) {
			is_path = JSVAL_TO_BOOLEAN(argv[argn]);
			++argn;
		}
	}

	if (!JS_SetPrivate(cx, obj, p)) {
		JS_ReportError(cx, "JS_SetPrivate failed");
		free(p);
		return JS_FALSE;
	}


	if(argc >= 1) {
		if (is_path) {
			p->smb.dirnum = INVALID_DIR;
			SAFECOPY(p->smb.file, base);
		} else if (dirnum_is_valid(scfg, p->smb.dirnum = getdirnum(scfg, base))) {
			safe_snprintf(p->smb.file, sizeof(p->smb.file), "%s%s"
						  , scfg->dir[p->smb.dirnum]->data_dir, scfg->dir[p->smb.dirnum]->code);
		} else { /* unknown code */
			JS_ReportError(cx, "Unrecognized file area (directory) internal code: '%s'", base);
		}
	}

	return JS_TRUE;
}

JSObject* js_CreateFileBaseClass(JSContext* cx, JSObject* parent)
{
	JSObject* obj;
	JSObject* constructor;
	jsval     val;

	obj = JS_InitClass(cx, parent, NULL
	                   , &js_filebase_class
	                   , js_filebase_constructor
	                   , 1 /* number of constructor args */
	                   , NULL
	                   , NULL
	                   , NULL, NULL);

	if (JS_GetProperty(cx, parent, js_filebase_class.name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JS_ValueToObject(cx, val, &constructor);
		JS_DefineFunction(cx, constructor, "format_name", js_format_file_name, 1, 0);
		JSObject* detail = JS_DefineObject(cx, constructor, "DETAIL", NULL, NULL, JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		if (detail != NULL) {
			JS_DefineProperty(cx, detail, "MIN", INT_TO_JSVAL(file_detail_index), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, detail, "NORM", INT_TO_JSVAL(file_detail_normal), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, detail, "EXTENDED", INT_TO_JSVAL(file_detail_extdesc), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, detail, "AUXDATA", INT_TO_JSVAL(file_detail_auxdata), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, detail, "MAX", INT_TO_JSVAL(file_detail_auxdata + 1), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		}
		JSObject* sort = JS_DefineObject(cx, constructor, "SORT", NULL, NULL, JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		if (sort != NULL) {
			JS_DefineProperty(cx, sort, "NATURAL", INT_TO_JSVAL(FILE_SORT_NATURAL), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, sort, "NAME_AI", INT_TO_JSVAL(FILE_SORT_NAME_A), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, sort, "NAME_DI", INT_TO_JSVAL(FILE_SORT_NAME_D), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, sort, "NAME_AS", INT_TO_JSVAL(FILE_SORT_NAME_AC), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, sort, "NAME_DS", INT_TO_JSVAL(FILE_SORT_NAME_DC), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, sort, "DATE_A", INT_TO_JSVAL(FILE_SORT_DATE_A), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, sort, "DATE_D", INT_TO_JSVAL(FILE_SORT_DATE_D), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, sort, "SIZE_A", INT_TO_JSVAL(FILE_SORT_SIZE_A), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
			JS_DefineProperty(cx, sort, "SIZE_D", INT_TO_JSVAL(FILE_SORT_SIZE_D), NULL, NULL
			                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		}
	}
	return obj;
}

#ifdef BUILD_JSDOCS
static jsSyncPropertySpec js_filebase_detail_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "MIN",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Include indexed-filenames only") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "NORM",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Normal level of file detail (e.g. full filenames, minimal metadata)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "EXTENDED",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Normal level of file detail plus extended descriptions") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "AUXDATA",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	320
	    , JSDOCSTR("Normal level of file detail plus extended descriptions and auxiliary data (JSON format)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "MAX",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Maximum file detail, include undefined/null property values") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};

static jsSyncPropertySpec js_filebase_sort_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "NATURAL",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Natural/index order (no sorting)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "NAME_AI",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Filename ascending, case insensitive sort order") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "NAME_DI",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Filename descending, case insensitive sort order") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "NAME_AS",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Filename ascending, case sensitive sort order") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "NAME_DS",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Filename descending, case sensitive sort order") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "DATE_A",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Import date/time ascending sort order") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "DATE_D",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Import date/time descending sort order") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "SIZE_A",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	31902
	    , JSDOCSTR("File size in bytes, ascending sort order") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "SIZE_D",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	31902
	    , JSDOCSTR("File size in bytes, descending sort order") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};

void js_register_filebase_docs(jsdoc_registry_t* reg)
{
	{
		jsdoc_object_t obj = {"FileBase", js_filebase_desc, 31900, js_filebase_properties, js_filebase_functions, NULL, js_filebase_desc_ctor, NULL, 0, NULL};
		obj.kind = JSDOC_KIND_CLASS;

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"FileBase (class)", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0, NULL};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"FileBase.DETAIL", "Detail level numeric constants (in increasing verbosity)", 0, NULL, NULL, NULL, NULL, NULL, 0, js_filebase_detail_doc_properties};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"FileBase.SORT", "Sort order numeric constants", 0, NULL, NULL, NULL, NULL, NULL, 0, js_filebase_sort_doc_properties};

		jsdoc_registry_add(reg, &obj);
	}
}
#endif
