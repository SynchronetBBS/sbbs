/* Synchronet JavaScript "Archive" Object */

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
static const char js_archive_desc[] = "Class used for creating, reading, or extracting archive files on the local file system\\\n"
	                      "Note: cannot be used to update (e.g. add/remove/replace files in) an existing archive.";
static const char js_archive_desc_ctor[] = "To create a new Archive object: `var a = new Archive(`*`filename`*`)`";
#endif
#include "js_request.h"
#include "filedat.h"

/* libarchive: */
#include <archive.h>
#include <archive_entry.h>


extern JSClass js_archive_class;

static JSBool
js_create(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *     argv = JS_ARGV(cx, arglist);
	JSObject *  obj = JS_THIS_OBJECT(cx, arglist);
	char        format[32] = "";
	str_list_t  file_list = NULL;
	char        path[MAX_PATH + 1];
	bool        with_path = false;
	char        error[256] = "";
	jsval       val;
	jsrefcount  rc;
	const char* filename;

	if ((filename = static_cast<const char*>(js_GetClassPrivate(cx, obj, &js_archive_class))) == NULL)
		return JS_FALSE;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;

	uintN argn = 0;
	if (argn < argc && JSVAL_IS_STRING(argv[argn])) {
		JSString* js_str = JS_ValueToString(cx, argv[argn]);
		if (js_str == NULL) {
			JS_ReportError(cx, "string conversion error");
			return JS_FALSE;
		}
		JSSTRING_TO_STRBUF(cx, js_str, format, sizeof(format), NULL);
		argn++;
	}
	if (argc > argn && JSVAL_IS_BOOLEAN(argv[argn])) {
		with_path = JSVAL_TO_BOOLEAN(argv[argn]);
		argn++;
	}
	if (argn < argc && JSVAL_IS_OBJECT(argv[argn])) {
		JSObject* array = JSVAL_TO_OBJECT(argv[argn]);
		if (array == NULL || !JS_IsArrayObject(cx, array)) {
			JS_ReportError(cx, "invalid array object");
			return JS_FALSE;
		}
		file_list = strListInit();
		for (jsint i = 0;; i++)  {
			if (!JS_GetElement(cx, array, i, &val))
				break;
			if (!JSVAL_IS_STRING(val))
				break;
			JSVALUE_TO_STRBUF(cx, val, path, sizeof(path), NULL);
			strListPush(&file_list, path);
		}
		argn++;
	}

	char* fext;
	if (*format == '\0' && (fext = getfext(filename)) != NULL)
		SAFECOPY(format,  fext + 1);
	if (*format == '\0')
		SAFECOPY(format, "zip");
	rc = JS_SUSPENDREQUEST(cx);
	long file_count = create_archive(filename, format, with_path, file_list, error, sizeof(error));
	strListFree(&file_list);
	JS_RESUMEREQUEST(cx, rc);
	if (file_count < 0) {
		JS_ReportError(cx, error);
		return JS_FALSE;
	}
	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(file_count));
	return JS_TRUE;
}

static JSBool
js_extract(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *     argv = JS_ARGV(cx, arglist);
	JSObject *  obj = JS_THIS_OBJECT(cx, arglist);
	char*       outdir = NULL;
	const char* allowed_filename_chars = SAFEST_FILENAME_CHARS;
	str_list_t  file_list = NULL;
	bool        with_path = false;
	bool        overwrite = true;
	bool        recurse = false;
	int32       max_files = 0;
	char        error[256] = "";
	jsrefcount  rc;
	const char* filename;
	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((filename = static_cast<const char*>(js_GetClassPrivate(cx, obj, &js_archive_class))) == NULL)
		return JS_FALSE;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;

	if (JSVAL_NULL_OR_VOID(argv[0]))
		JS_ReportError(cx, "Invalid output directory specified (null or undefined)");
	else
		JSVALUE_TO_MSTRING(cx, argv[0], outdir, NULL);
	if (JS_IsExceptionPending(cx) || outdir == NULL) {
		free(outdir);
		return JS_FALSE;
	}
	uintN argn = 1;
	if (argc > argn && JSVAL_IS_BOOLEAN(argv[argn])) {
		with_path = JSVAL_TO_BOOLEAN(argv[argn]);
		if (with_path)
			allowed_filename_chars = NULL;  // We trust this archive
		argn++;
	}
	if (argc > argn && JSVAL_IS_BOOLEAN(argv[argn])) {
		overwrite = JSVAL_TO_BOOLEAN(argv[argn]);
		argn++;
	}
	if (argc > argn && JSVAL_IS_NUMBER(argv[argn])) {
		if (!JS_ValueToInt32(cx, argv[argn], &max_files)) {
			free(outdir);
			strListFree(&file_list);
			return JS_FALSE;
		}
		argn++;
	}
	while (argc > argn && JSVAL_IS_STRING(argv[argn])) {
		char path[MAX_PATH + 1];
		JSVALUE_TO_STRBUF(cx, argv[argn], path, sizeof(path), NULL);
		strListPush(&file_list, path);
		argn++;
	}
	if (argc > argn && JSVAL_IS_BOOLEAN(argv[argn])) {
		recurse = JSVAL_TO_BOOLEAN(argv[argn]);
		argn++;
	}

	rc = JS_SUSPENDREQUEST(cx);
	long extracted = extract_files_from_archive(filename, outdir, allowed_filename_chars
	                                            , with_path, overwrite, (ulong)max_files, file_list, recurse, error, sizeof(error));
	strListFree(&file_list);
	free(outdir);
	JS_RESUMEREQUEST(cx, rc);
	if (*error != '\0') {
		if (extracted >= 0)
			JS_ReportError(cx, "%s (after extracting %ld items successfully)", error, extracted);
		else
			JS_ReportError(cx, "%s", error);
		return JS_FALSE;
	}
	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(extracted));
	return JS_TRUE;
}

/* getter */
static JSBool
js_archive_type(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	char        type[256] = "";
	jsrefcount  rc;
	const char* filename;

	if ((filename = static_cast<const char*>(js_GetClassPrivate(cx, obj, &js_archive_class))) == NULL)
		return JS_FALSE;

	rc = JS_SUSPENDREQUEST(cx);
	int result = archive_type(filename, type, sizeof(type));
	JS_RESUMEREQUEST(cx, rc);
	if (result >= 0) {
		JSString* js_str = JS_NewStringCopyZ(cx, type);
		*vp = STRING_TO_JSVAL(js_str);
	} else
		*vp = JSVAL_NULL;
	return JS_TRUE;
}

static JSBool
js_archive_name(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	const char* filename;

	if ((filename = static_cast<const char*>(js_GetClassPrivate(cx, obj, &js_archive_class))) == NULL)
		return JS_FALSE;

	JSString* js_str = JS_NewStringCopyZ(cx, filename);
	*vp = STRING_TO_JSVAL(js_str);
	return JS_TRUE;
}

// TODO: consider making 'path' and 'case-sensitive' arguments to wildmatch() configurable via method arguments
static JSBool
js_list(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *               argv = JS_ARGV(cx, arglist);
	JSObject *            obj = JS_THIS_OBJECT(cx, arglist);
	jsval                 val;
	jsrefcount            rc;
	JSObject*             array;
	JSString*             js_str;
	struct archive *      ar;
	struct archive_entry *entry;
	bool                  hash = false;
	int                   result;
	const char*           filename;
	char                  pattern[MAX_PATH + 1] = "";

	if ((filename = static_cast<const char*>(js_GetClassPrivate(cx, obj, &js_archive_class))) == NULL)
		return JS_FALSE;

	uintN argn = 0;
	if (argc > argn && JSVAL_IS_BOOLEAN(argv[argn])) {
		hash = JSVAL_TO_BOOLEAN(argv[argn]);
		argn++;
	}
	if (argc > argn && JSVAL_IS_STRING(argv[argn])) {
		JSString* js_str = JS_ValueToString(cx, argv[argn]);
		if (js_str == NULL) {
			JS_ReportError(cx, "string conversion error");
			return JS_FALSE;
		}
		JSSTRING_TO_STRBUF(cx, js_str, pattern, sizeof(pattern), NULL);
		argn++;
	}

	if ((ar = new_archive_reader()) == NULL) {
		JS_ReportError(cx, "archive_read_new() returned NULL");
		return JS_FALSE;
	}
	if ((result = archive_read_open_filename(ar, filename, 10240)) != ARCHIVE_OK) {
		JS_ReportError(cx, "archive_read_open_filename() returned %d: %s"
		               , result, archive_error_string(ar));
		archive_read_free(ar);
		return JS_FALSE;
	}

	if ((array = JS_NewArrayObject(cx, 0, NULL)) == NULL) {
		JS_ReportError(cx, "JS_NewArrayObject() returned NULL");
		archive_read_free(ar);
		return JS_FALSE;
	}

	JSBool retval = JS_TRUE;
	rc = JS_SUSPENDREQUEST(cx);
	jsint  len = 0;
	while (1) {
		result = archive_read_next_header(ar, &entry);
		if (result == ARCHIVE_OK)
			result = check_archive_entry(ar, entry, filename);
		if (result != ARCHIVE_OK) {
			if (result != ARCHIVE_EOF) {
				JS_ReportError(cx, "archive_read_next_header() returned %d: %s"
				               , result, archive_error_string(ar));
				retval = JS_FALSE;
			}
			break;
		}

		const char* p = archive_entry_pathname(entry);
		if (p == NULL)
			continue;

		if (*pattern && !wildmatch(p, pattern, /* path: */ false, /* case-sensitive: */ false))
			continue;

		const char* type;
		switch (archive_entry_filetype(entry)) {
			case AE_IFREG:
				type = "file";
				break;
			case AE_IFLNK:
				type = "link";
				break;
			case AE_IFDIR:
				type = "directory";
				break;
			default:
				continue;
		}

		JSObject* obj = JS_NewObject(cx, NULL, NULL, NULL);
		if (obj == NULL)
			break;

		js_str = JS_NewStringCopyZ(cx, type);
		if (js_str == NULL)
			break;
		val = STRING_TO_JSVAL(js_str);
		JS_SetProperty(cx, obj, "type", &val);

		js_str = JS_NewStringCopyZ(cx, p);
		if (js_str == NULL)
			break;
		val = STRING_TO_JSVAL(js_str);
		JS_SetProperty(cx, obj, "name", &val);

		if ((p = archive_entry_sourcepath(entry)) != NULL) {
			js_str = JS_NewStringCopyZ(cx, p);
			if (js_str == NULL)
				break;
			val = STRING_TO_JSVAL(js_str);
			JS_SetProperty(cx, obj, "path", &val);
		}

		if ((p = archive_entry_symlink(entry)) != NULL) {
			js_str = JS_NewStringCopyZ(cx, p);
			if (js_str == NULL)
				break;
			val = STRING_TO_JSVAL(js_str);
			JS_SetProperty(cx, obj, "symlink", &val);

//			val = INT_TO_JSVAL(archive_entry_symlink_type(entry));
//			JS_SetProperty(cx, obj, "symlink_type", &val);
		}

		if ((p = archive_entry_hardlink(entry)) != NULL) {
			js_str = JS_NewStringCopyZ(cx, p);
			if (js_str == NULL)
				break;
			val = STRING_TO_JSVAL(js_str);
			JS_SetProperty(cx, obj, "hardlink", &val);
		}

		val = DOUBLE_TO_JSVAL((jsdouble)archive_entry_mtime(entry));
		JS_SetProperty(cx, obj, "time", &val);

		val = INT_TO_JSVAL(archive_entry_mode(entry));
		JS_SetProperty(cx, obj, "mode", &val);

		if ((p = archive_entry_uname(entry)) != NULL) {
			js_str = JS_NewStringCopyZ(cx, p);
			if (js_str == NULL)
				break;
			val = STRING_TO_JSVAL(js_str);
			JS_SetProperty(cx, obj, "user", &val);
		}

		if ((p = archive_entry_gname(entry)) != NULL) {
			js_str = JS_NewStringCopyZ(cx, p);
			if (js_str == NULL)
				break;
			val = STRING_TO_JSVAL(js_str);
			JS_SetProperty(cx, obj, "group", &val);
		}

		if ((p = archive_format_name(ar)) != NULL) {
			js_str = JS_NewStringCopyZ(cx, p);
			if (js_str == NULL)
				break;
			val = STRING_TO_JSVAL(js_str);
			JS_SetProperty(cx, obj, "format", &val);
		}

		if ((p = archive_filter_name(ar, 0)) != NULL) {
			js_str = JS_NewStringCopyZ(cx, p);
			if (js_str == NULL)
				break;
			val = STRING_TO_JSVAL(js_str);
			JS_SetProperty(cx, obj, "compression", &val);
		}

		if ((p = archive_entry_fflags_text(entry)) != NULL) {
			js_str = JS_NewStringCopyZ(cx, p);
			if (js_str == NULL)
				break;
			val = STRING_TO_JSVAL(js_str);
			JS_SetProperty(cx, obj, "fflags", &val);
		}

		int64_t fsize = archive_entry_size(entry);
		// A "raw" (bare compressed file) entry's size is unknown until decompressed
		bool    sized = archive_entry_size_is_set(entry);
		if ((hash || !sized) && archive_entry_filetype(entry) == AE_IFREG) {
			MD5      md5_ctx;
			SHA1_CTX sha1_ctx;
			uint8_t  md5[MD5_DIGEST_SIZE];
			uint8_t  sha1[SHA1_DIGEST_SIZE];
			uint16_t crc16 = 0;
			uint32_t crc32 = 0;
			int64_t  total = 0;

			MD5_open(&md5_ctx);
			SHA1Init(&sha1_ctx);

			const void *buff;
			size_t      size;
			int64_t     offset;

			for (;;) {
				result = archive_read_data_block(ar, &buff, &size, &offset);
				if (result != ARCHIVE_OK)
					break;
				total += size;
				if (!hash)
					continue;
				crc32 = crc32i(~crc32, static_cast<const char*>(buff), size);
				crc16 = icrc16(crc16, static_cast<const char*>(buff), size);
				MD5_digest(&md5_ctx, buff, size);
				SHA1Update(&sha1_ctx, buff, size);
			}
			MD5_close(&md5_ctx, md5);
			SHA1Final(&sha1_ctx, sha1);
			if (!sized && result == ARCHIVE_EOF)
				fsize = total;
			if (hash) {
				val = UINT_TO_JSVAL(crc16);
				if (!JS_SetProperty(cx, obj, "crc16", &val))
					break;
				val = UINT_TO_JSVAL(crc32);
				if (!JS_SetProperty(cx, obj, "crc32", &val))
					break;
				char hex[128];
				if ((js_str = JS_NewStringCopyZ(cx, MD5_hex(hex, md5))) == NULL)
					break;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, obj, "md5", &val))
					break;
				if ((js_str = JS_NewStringCopyZ(cx, SHA1_hex(hex, sha1))) == NULL)
					break;
				val = STRING_TO_JSVAL(js_str);
				if (!JS_SetProperty(cx, obj, "sha1", &val))
					break;
			}
		}
		val = DOUBLE_TO_JSVAL((jsdouble)fsize);
		if (!JS_SetProperty(cx, obj, "size", &val))
			break;

		val = OBJECT_TO_JSVAL(obj);
		if (!JS_SetElement(cx, array, len++, &val))
			break;
	}
	archive_read_free(ar);
	JS_RESUMEREQUEST(cx, rc);
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(array));

	return retval;
}

static JSBool
js_read(JSContext *cx, uintN argc, jsval *arglist)
{
	jsval *               argv = JS_ARGV(cx, arglist);
	JSObject *            obj = JS_THIS_OBJECT(cx, arglist);
	jsrefcount            rc;
	struct archive *      ar;
	struct archive_entry *entry;
	int                   result;
	const char*           filename;
	char                  pattern[MAX_PATH + 1] = "";

	if ((filename = static_cast<const char*>(js_GetClassPrivate(cx, obj, &js_archive_class))) == NULL)
		return JS_FALSE;

	if (js_argcIsInsufficient(cx, argc, 1))
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, JSVAL_NULL);

	uintN argn = 0;
	if (argc > argn && JSVAL_IS_STRING(argv[argn])) {
		JSString* js_str = JS_ValueToString(cx, argv[argn]);
		if (js_str == NULL) {
			JS_ReportError(cx, "string conversion error");
			return JS_FALSE;
		}
		JSSTRING_TO_STRBUF(cx, js_str, pattern, sizeof(pattern), NULL);
		argn++;
	}

	if ((ar = new_archive_reader()) == NULL) {
		JS_ReportError(cx, "archive_read_new() returned NULL");
		return JS_FALSE;
	}
	if ((result = archive_read_open_filename(ar, filename, 10240)) != ARCHIVE_OK) {
		JS_ReportError(cx, "archive_read_open_filename() returned %d: %s"
		               , result, archive_error_string(ar));
		archive_read_free(ar);
		return JS_FALSE;
	}

	JSBool retval = JS_TRUE;
	rc = JS_SUSPENDREQUEST(cx);
	while (1) {
		result = archive_read_next_header(ar, &entry);
		if (result == ARCHIVE_OK)
			result = check_archive_entry(ar, entry, filename);
		if (result != ARCHIVE_OK) {
			if (result != ARCHIVE_EOF) {
				JS_ReportError(cx, "archive_read_next_header() returned %d: %s"
				               , result, archive_error_string(ar));
				retval = JS_FALSE;
			}
			break;
		}

		if (archive_entry_filetype(entry) != AE_IFREG)
			continue;

		const char* pathname = archive_entry_pathname(entry);
		if (pathname == NULL)
			continue;

		if (stricmp(pathname, pattern) != 0)
			continue;

		char*       p = NULL;
		size_t      total = 0;
		const void *buff;
		size_t      size;
		int64_t     offset;

		for (;;) {
			result = archive_read_data_block(ar, &buff, &size, &offset);
			if (result == ARCHIVE_EOF)
				break;
			else if (result != ARCHIVE_OK) {
				JS_ReportError(cx, "archive_read_next_header() returned %d: %s"
				               , result, archive_error_string(ar));
				retval = JS_FALSE;
				break;
			}
			char* np = static_cast<char*>(realloc(p, total + size));
			if (np == NULL) {
				JS_ReportError(cx, "realloc failure of %" PRIi64 " bytes", total + size);
				retval = JS_FALSE;
				break;
			}
			p = np;
			memcpy(p + total, buff, size);
			total += size;
		}
		if (retval == JS_TRUE) {
			JSString* js_str = JS_NewStringCopyN(cx, p, total);
			JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(js_str));
		}
		free(p);
		break;
	}
	archive_read_free(ar);
	JS_RESUMEREQUEST(cx, rc);

	return retval;
}

static jsSyncMethodSpec js_archive_functions[] = {
	{ "create",     js_create,      1,  JSTYPE_NUMBER
	  , JSDOCSTR("[string format] [,bool with_path=false] [,array file_list]")
	  , JSDOCSTR("Create an archive of the specified format (e.g. 'zip', '7z', 'tgz').\\\n"
		         "Returns the number of files archived.\\\n"
		         "Will throw exception upon error."
		         "\\\nOptional arguments are matched by type, in the order shown: any may be left out if the "
		         "argument given in its place has a different type, but don't "
		         "pass `undefined` or `null` for one: the arguments after it would be ignored.")
	  , 31900},
	{ "read",       js_read,        1,  JSTYPE_STRING
	  , JSDOCSTR("string path/filename")
	  , JSDOCSTR("Read and return the contents of the specified archived text file.")
	  , 31900},
	{ "extract",    js_extract,     1,  JSTYPE_NUMBER
	  , JSDOCSTR("string output_directory [,bool with_path=false] [,bool overwrite=true] [,number max_files=0] [,string file/pattern [...]] [,bool recurse=false]")
	  , JSDOCSTR("Extract files from an archive to specified output directory.\\\n"
		         "Returns the number of files extracted.\\\n"
		         "Will throw exception upon error."
		         "\\\nOptional arguments are matched by type, in the order shown: any may be left out if the "
		         "argument given in its place has a different type, but don't "
		         "pass `undefined` or `null` for one: the arguments after it would be ignored.")
	  , 31900},
	{ "list",       js_list,        1,  JSTYPE_ARRAY
	  , JSDOCSTR("[bool hash=false] [,string file/pattern]")
	  , JSDOCSTR("Get list of archive contents as an array of objects, optionally filtered by a specified "
		         "path/filename pattern.\n\nArchived object properties:\n"
		         "\n| Name | Type | Description |\n| `type` | string | Item type: 'file', 'link', or "
		         "'directory' |\n| `name` | string | Item path/name |\n"
		         "| `path` | string | Source path |\n| `symlink` | string |\n"
		         "| `hardlink` | string |\n| `size` | number | Item size in bytes |\n"
		         "| `time` | number | Modification date/time in time_t format |\n"
		         "| `mode` | number | Permissions/mode flags |\n"
		         "| `user` | string | Owner name |\n| `group` | string | Owner group |\n"
		         "| `format` | string | Archive format |\n| `compression` | string | Compression method |\n"
		         "| `fflags` | string |\n| `crc16` | number | 16-bit CRC, when *hash* is true and `type` is "
		         "'file' |\n| `crc32` | number | 32-bit CRC, when *hash* is true and `type` is 'file' |\n"
		         "| `md5` | string | Hexadecimal MD-5 sum, when *hash* is true and `type` is 'file' |\n"
		         "| `sha1` | string | Hexadecimal SHA-1 sum, when *hash* is true and `type` is 'file' |\n"
		         "\nWhen the `hash` parameter is `true`, calculates and returns hash/digest values of files "
		         "in stored archive."
		         "\\\nOptional arguments are matched by type, in the order shown: any may be left out if the "
		         "argument given in its place has a different type, but don't "
		         "pass `undefined` or `null` for one: the arguments after it would be ignored.")
	  , 31900},
	{0}
};

#ifdef BUILD_JSDOCS
static jsSyncPropertySpec js_archive_doc_properties[] = {
/*		 name,				tinyid,	flags,					ver	*/
	{   "type",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Format/compression type of archive file") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "name",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	319
	    , JSDOCSTR("Filename specified in constructor") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{0}
};
#endif

static JSBool
js_archive_constructor(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *obj = JS_THIS_OBJECT(cx, arglist);
	jsval *   argv = JS_ARGV(cx, arglist);
	JSString* str;
	char*     filename;

	obj = JS_NewObject(cx, &js_archive_class, NULL, NULL);
	if (obj == nullptr)
		return JS_FALSE;
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(obj));
	if (argc < 1 || (str = JS_ValueToString(cx, argv[0])) == NULL) {
		JS_ReportError(cx, "No filename specified");
		return JS_FALSE;
	}

	JSSTRING_TO_MSTRING(cx, str, filename, NULL);

	if (!JS_SetPrivate(cx, obj, filename)) {
		JS_ReportError(cx, "JS_SetPrivate failed");
		return JS_FALSE;
	}

	if (!JS_DefineProperty(cx, obj, "type", JSVAL_VOID, js_archive_type, NULL, JSPROP_ENUMERATE | JSPROP_READONLY)) {
		JS_ReportError(cx, "JS_DefineProperty failed");
		return JS_FALSE;
	}
	if (!JS_DefineProperty(cx, obj, "name", JSVAL_VOID, js_archive_name, NULL, JSPROP_ENUMERATE | JSPROP_READONLY)) {
		JS_ReportError(cx, "JS_DefineProperty failed");
		return JS_FALSE;
	}


	return JS_TRUE;
}

static void js_finalize_archive(JSContext *cx, JSObject *obj)
{
	void* p;

	if ((p = JS_GetPrivate(cx, obj)) == NULL)
		return;
	free(p);
	JS_SetPrivate(cx, obj, NULL);
}

static JSBool js_archive_resolve(JSContext *cx, JSObject *obj, jsid id)
{
	char*  name = NULL;
	JSBool ret;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval))
			JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(idval), name, NULL);
	}

	ret = js_SyncResolve(cx, obj, name, NULL, js_archive_functions, NULL, 0);
	if (name)
		free(name);
	return ret;
}

static JSBool js_archive_enumerate(JSContext *cx, JSObject *obj)
{
	return js_archive_resolve(cx, obj, JSID_VOID);
}

JSClass js_archive_class = {
	"Archive"               /* name			*/
	, JSCLASS_HAS_PRIVATE    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, JS_PropertyStub        /* getProperty	*/
	, JS_StrictPropertyStub  /* setProperty	*/
	, js_archive_enumerate   /* enumerate	*/
	, js_archive_resolve     /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, js_finalize_archive    /* finalize		*/
};

JSObject* js_CreateArchiveClass(JSContext* cx, JSObject* parent, const str_list_t supported_formats)
{
	JSObject* obj = JS_InitClass(cx, parent, NULL
	                             , &js_archive_class
	                             , js_archive_constructor
	                             , 1 /* number of constructor args */
	                             , NULL /* props, set in constructor */
	                             , NULL /* funcs, set in constructor */
	                             , NULL, NULL);
	if (obj != NULL && supported_formats != NULL) {
		jsval val;
		if (JS_GetProperty(cx, parent, js_archive_class.name, &val) && !JSVAL_NULL_OR_VOID(val)) {
			JSObject* constructor;
			JS_ValueToObject(cx, val, &constructor);
			js_CreateArrayOfStrings(cx, constructor, "supported_formats", (const char **)supported_formats
			                        , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		}
	}
	return obj;
}

#ifdef BUILD_JSDOCS
static jsSyncPropertySpec js_archive_class_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "supported_formats",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	32002
	    , JSDOCSTR("Array of the archive formats (file extensions) that this BBS can create, e.g. `zip`") JSDOCTYPE(JSDOC_TYPE_ARRAY)},
	{0}
};

void js_register_archive_docs(jsdoc_registry_t* reg)
{
	{
		jsdoc_object_t obj = {"Archive", js_archive_desc, 31900, NULL, js_archive_functions, NULL, js_archive_desc_ctor, NULL, 0, js_archive_doc_properties};
		obj.kind = JSDOC_KIND_CLASS;

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"Archive (class)", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0, js_archive_class_doc_properties};

		jsdoc_registry_add(reg, &obj);
	}
}
#endif
