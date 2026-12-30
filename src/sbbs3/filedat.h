/* Synchronet FileBase Access functions */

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

#ifndef _FILEDAT_H_
#define _FILEDAT_H_

#include "scfgdefs.h"	// scfg_t
#include "client.h"
#include "dllexport.h"
#include "smblib.h"
#include "sauce.h"

#ifdef __cplusplus
extern "C" {
#endif

DLLEXPORT bool			newfiles(smb_t*, time_t);
DLLEXPORT time_t		newfiletime(smb_t*);
DLLEXPORT bool			update_newfiletime(smb_t*, time_t);
DLLEXPORT time_t		dir_newfiletime(scfg_t*, int dirnum);
DLLEXPORT time_t		lastfiletime(smb_t*); // Reads the last index record

DLLEXPORT bool			findfile(scfg_t* cfg, int dirnum, const char *filename, file_t*);
DLLEXPORT bool			findfile_other(scfg_t* cfg, int dirnum, const char *filename, uint32_t number);
/* Upload duplicate-check cache: each directory's index read once for the life of the cache (e.g. one batch upload) */
typedef struct dupe_cache dupe_cache_t;
DLLEXPORT dupe_cache_t*	dupe_cache_create(scfg_t*);
DLLEXPORT void			dupe_cache_free(dupe_cache_t*);
DLLEXPORT bool			dupe_cache_findfile(dupe_cache_t*, scfg_t*, int dirnum, file_t*); // like findfile(cfg, dirnum, NULL, file)
DLLEXPORT bool			dupe_cache_findname(dupe_cache_t*, scfg_t*, int dirnum, const char* filename); // like findfile(cfg, dirnum, filename, NULL)
DLLEXPORT bool			dupe_cache_addfile(dupe_cache_t*, int dirnum, const char* filename, uint64_t size, const struct hash_info*);
DLLEXPORT bool			loadfile(scfg_t*, int dirnum, const char* filename, file_t*, enum file_detail, int* result);
DLLEXPORT file_t*		loadfiles(smb_t*, const char* filespec, time_t, enum file_detail, enum file_sort, size_t* count);
DLLEXPORT void			sortfiles(file_t*, size_t count, enum file_sort);
DLLEXPORT void			freefiles(file_t*, size_t count);
DLLEXPORT str_list_t	loadfilenames(smb_t*, const char* filespec, time_t t, enum file_sort, size_t* count);
DLLEXPORT void			sortfilenames(str_list_t, size_t count, enum file_sort);
DLLEXPORT bool			updatefile(scfg_t*, file_t*, int* result);
DLLEXPORT char*			getfilepath(scfg_t*, file_t*, char* path);
DLLEXPORT char*			getfilevpath(scfg_t*, file_t*, char* path, size_t);
DLLEXPORT off_t			getfilesize(scfg_t*, file_t*);
DLLEXPORT time_t		getfiletime(scfg_t*, file_t*);
DLLEXPORT size_t		getfilestats(scfg_t*, int dirnum, file_t*, size_t count);
/* Below this many files, checking each one is cheaper than reading the directory */
#define FILESTATS_MIN_COUNT 32
DLLEXPORT ulong			gettimetodl(scfg_t*, file_t*, uint rate_cps);
DLLEXPORT ulong			getuserxfers(scfg_t*, const char* from, uint to);
DLLEXPORT bool			hashfile(scfg_t*, file_t*);
DLLEXPORT bool			addfile(scfg_t*, file_t*, const char* extdesc, const char* metadata, client_t*, int* result);
DLLEXPORT bool			removefile(scfg_t*, int dirnum, const char* filename, int* result);
DLLEXPORT char*			format_filename(const char* fname, char* buf, size_t, bool pad);
DLLEXPORT bool			safest_filename(const char* fname);
DLLEXPORT bool			illegal_filename(const char* fname);
DLLEXPORT char*			legalize_filename(char* fname);
DLLEXPORT bool			allowed_filename(scfg_t*, const char* fname);
DLLEXPORT bool			extract_diz(scfg_t*, file_t*, str_list_t diz_fname, char* path, size_t);
DLLEXPORT char*			read_diz(const char* path, struct sauce_charinfo*);
DLLEXPORT void			free_diz(char*);
DLLEXPORT char*			format_diz(const char* src, char* dest, size_t maxlen, int width, bool ice_color);
DLLEXPORT char*			prep_file_desc(const char *src, char* dst);
DLLEXPORT int			file_client_hfields(file_t*, client_t*);
DLLEXPORT int			file_sauce_hfields(file_t*, struct sauce_charinfo*);
DLLEXPORT char*			liberal_filepattern(const char* filespec, char* buf, size_t size);

DLLEXPORT str_list_t	directory(const char* path);
// The formats create_archive() can write, and so may be configured as supported
#define CREATABLE_ARCHIVE_FORMATS "zip, 7z, tgz, tbz"
// The formats a dated log file may be archived in: create_archive() writes
// "gz" (a single compressed file) too
#define LOG_ARCHIVE_FORMATS "gz, zip, 7z, tgz, tbz"
DLLEXPORT long			create_archive(const char* archive, const char* format
						               ,bool with_path, str_list_t file_list, char* error, size_t maxerrlen);
DLLEXPORT char*			cmdstr(scfg_t*, user_t*, const char* instr, const char* fpath, const char* fspec, char* cmd, size_t);
DLLEXPORT const char*	quoted_cmdarg(const char* str, char* buf, size_t maxlen, bool sh_escape);
DLLEXPORT long			extract_files_from_archive(const char* archive, const char* outdir, const char* allowed_filename_chars
						                           ,bool with_path, bool overwrite, long max_files, str_list_t file_list, bool recurse, char* error, size_t);
struct archive;
struct archive_entry;
DLLEXPORT struct archive* new_archive_reader(void);
DLLEXPORT int			check_archive_entry(struct archive*, struct archive_entry*, const char* archive);
DLLEXPORT int			archive_type(const char* archive, char* str, size_t size);
extern const char*		supported_archive_formats[];
DLLEXPORT bool			file_type_match(const char* filename, const char* type);

/* Batch file transfer queues */
DLLEXPORT char*			batch_list_name(scfg_t* , uint usernumber, enum XFER_TYPE, char* fname, size_t);
DLLEXPORT FILE*			batch_list_open(scfg_t* , uint usernumber, enum XFER_TYPE, bool for_modify);
DLLEXPORT str_list_t	batch_list_read(scfg_t* , uint usernumber, enum XFER_TYPE);
DLLEXPORT bool			batch_list_write(scfg_t*, uint usernumber, enum XFER_TYPE, str_list_t list);
DLLEXPORT bool			batch_list_sort(scfg_t*, uint usernumber, enum XFER_TYPE);
DLLEXPORT bool			batch_list_clear(scfg_t*, uint usernumber, enum XFER_TYPE);

DLLEXPORT bool			batch_file_add(scfg_t*, uint usernumber, enum XFER_TYPE, file_t*);
DLLEXPORT bool			batch_file_exists(scfg_t*, uint usernumber, enum XFER_TYPE, const char* filename);
DLLEXPORT int			batch_file_remove(scfg_t*, uint usernumber, enum XFER_TYPE, const char* filename);
DLLEXPORT bool			batch_file_remove_n(scfg_t*, uint usernumber, enum XFER_TYPE, uint n);
DLLEXPORT size_t		batch_file_count(scfg_t*, uint usernumber, enum XFER_TYPE);
DLLEXPORT bool			batch_file_get(scfg_t*, str_list_t, const char* filename, file_t*);
DLLEXPORT int			batch_file_dir(scfg_t*, str_list_t, const char* filename);
DLLEXPORT bool			batch_file_load(scfg_t*, str_list_t, const char* filename, file_t*);

#ifdef __cplusplus
}
#endif
#endif /* Don't add anything after this line */
