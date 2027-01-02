/* Synchronet batch file transfer functions */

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
#include "filedat.h"

/****************************************************************************/
/* This is the batch menu section                                           */
/****************************************************************************/
void sbbs_t::batchmenu()
{
	bool invoked;
	exec_mod(&cfg.batxfer_mod, &invoked);
	if (!invoked)   // none configured, or no access
		bputs(text[ModuleNotAvailable]);
}

bool sbbs_t::batch_upload()
{
	char str[129];
	char keys[128];
	char ch;
	int  i;

	if (batup_total() < 1 && !okay_to_upload(cfg.upload_dir)) {
		bputs(text[UploadQueueIsEmpty]);
		return false;
	}
	cmd_keys_scope keys_scope(this, nullptr);
	xfer_prot_menu(XFER_BATCH_UPLOAD, &useron, keys, sizeof keys);
	add_quit_key(keys, sizeof keys);
	if (!create_batchup_lst())
		return false;
	sync();
	mnemonics(text[ProtocolOrQuit]);
	ch = (char)getkeys(keys, 0);
	if (is_quit_key(ch) || !online)
		return false;
	i = protnum(ch, XFER_BATCH_UPLOAD);
	if (i >= cfg.total_prots)
		return false;
	SAFEPRINTF(str, "%sBATCHUP.LST", cfg.node_dir);
	action = NODE_ULNG;
	sync();
	delfiles(cfg.temp_dir, ALLFILES);
	time_t elapsed = 0;
	protocol(cfg.prot[i], XFER_BATCH_UPLOAD, str, nulstr, /* cd: */ true, /* autohang: */ true, &elapsed);
	if (batup_total() < 1 && dirnum_is_valid(cfg.upload_dir) && !(cfg.dir[cfg.upload_dir]->misc & DIR_ULTIME))
		starttime += elapsed;
	bool   result = process_batch_upload_queue();
	delfiles(cfg.temp_dir, ALLFILES);
	autohangup(result);
	return result;
}

/****************************************************************************/
/* Credits the current user must have to download file 'f' (0 when free)    */
/****************************************************************************/
static uint64_t download_cost(sbbs_t* sbbs, const file_t* f)
{
	return download_is_free(&sbbs->cfg, f->dir, &sbbs->useron, &sbbs->client) ? 0 : f->cost;
}

/****************************************************************************/
/* Download files from batch queue                                          */
/****************************************************************************/
bool sbbs_t::start_batch_download()
{
	char ch;
	char tmp[32];
	char str[MAX_PATH + 1];
	char path[MAX_PATH + 1];
	char list[1024] = "";
	int  error;
	int  i, xfrprot;

	if (useron.rest & UREST_DOWNLOAD) {
		bputs(text[R_Download]);
		return false;
	}

	str_list_t ini = batch_list_read(&cfg, useron.number, XFER_BATCH_DOWNLOAD);

	size_t     file_count = iniGetSectionCount(ini, NULL);
	if (file_count < 1) {
		bputs(text[DownloadQueueIsEmpty]);
		iniFreeStringList(ini);
		return false;
	}
	if (useron.dtoday + file_count > user_downloads_per_day(&cfg, &useron)) {
		bputs(text[NoMoreDownloads]);
		iniFreeStringList(ini);
		return false;
	}
	str_list_t filenames = iniGetSectionList(ini, NULL);

	if (file_count == 1) {   // Only one file in the queue? Perform a non-batch (e.g. XMODEM) download
		const char* filename = filenames[0];
		file_t      f = {{}};
		bool        result = false;
		if (!batch_file_load(&cfg, ini, filename, &f)) {
			bprintf(text[FileDoesNotExist], filename);
			batch_file_remove(&cfg, useron.number, XFER_BATCH_DOWNLOAD, filename);
		} else {
			uint reason = R_Download;
			if (!user_can_download(&cfg, f.dir, &useron, &client, &reason)) {
				bputs(text[reason]);
				batch_file_remove(&cfg, useron.number, XFER_BATCH_DOWNLOAD, filename);
			}
			else if (download_cost(this, &f) > user_available_credits(&useron))
				bprintf(text[YouOnlyHaveNCredits]
				        , u64toac(user_available_credits(&useron), tmp));
			else if (!(cfg.dir[f.dir]->misc & DIR_TFREE) && gettimetodl(&cfg, &f, cur_cps) > timeleft
			         && !dir_op(f.dir) && !(useron.exempt & UEXEMPT_TIME_ONLINE))
				bputs(text[NotEnoughTimeToDl]);
			else {
				putnode_downloading(getfilesize(&cfg, &f));
				result = sendfile(&f, useron.prot, /* autohang: */ true);
			}
			if (result == true)
				batch_file_remove(&cfg, useron.number, XFER_BATCH_DOWNLOAD, f.name);
		}
		iniFreeStringList(ini);
		iniFreeStringList(filenames);
		smb_freefilemem(&f);
		return result;
	}

	uint64_t totalcdt = 0;
	for (size_t i = 0; filenames[i] != NULL; ++i) {
		const char* filename = filenames[i];
		progress(text[Scanning], i, file_count);
		file_t      f = {{}};
		if (!batch_file_load(&cfg, ini, filename, &f)) {
			bprintf(text[FileDoesNotExist], filename);
			batch_file_remove(&cfg, useron.number, XFER_BATCH_DOWNLOAD, filename);
			continue;
		}
		uint reason = R_Download;
		if (!user_can_download(&cfg, f.dir, &useron, &client, &reason)) {
			bputs(text[reason]);
			batch_file_remove(&cfg, useron.number, XFER_BATCH_DOWNLOAD, filename);
		} else
			totalcdt += download_cost(this, &f);
		smb_freefilemem(&f);
	}
	bputs(text[Scanned]);
	if (totalcdt > user_available_credits(&useron)) {
		bprintf(text[YouOnlyHaveNCredits]
		        , u64toac(user_available_credits(&useron), tmp));
		iniFreeStringList(ini);
		iniFreeStringList(filenames);
		return false;
	}

	int64_t    totalsize = 0;
	int64_t    freesize = 0; // of the files that are free to download, time-wise
	int64_t    totaltime = 0;
	str_list_t paths = strListInit();
	for (size_t i = 0; filenames[i] != NULL; ++i) {
		file_t f = {{}};
		if (!batch_file_get(&cfg, ini, filenames[i], &f))
			continue;
		totalsize += getfilesize(&cfg, &f);
		if (cfg.dir[f.dir]->misc & DIR_TFREE)
			freesize += getfilesize(&cfg, &f);
		else
			totaltime += gettimetodl(&cfg, &f, cur_cps);
		strListPush(&paths, getfilepath(&cfg, &f, path));
		smb_freefilemem(&f);
	}
	iniFreeStringList(ini);
	iniFreeStringList(filenames);

	if (!(useron.exempt & UEXEMPT_TIME_ONLINE) && !useron_is_sysop() && totaltime > (int64_t)timeleft) {
		bputs(text[NotEnoughTimeToDl]);
		strListFree(&paths);
		return false;
	}
	i = protnum(useron.prot, XFER_BATCH_DOWNLOAD);
	if (i >= cfg.total_prots) {
		char keys[128];
		cmd_keys_scope keys_scope(this, nullptr);
		xfer_prot_menu(XFER_BATCH_DOWNLOAD, &useron, keys, sizeof keys);
		add_quit_key(keys, sizeof keys);
		sync();
		mnemonics(text[ProtocolOrQuit]);
		ch = (char)getkeys(keys, 0);
		if (is_quit_key(ch) || sys_status & SS_ABORT) {
			strListFree(&paths);
			return false;
		}
		i = protnum(ch, XFER_BATCH_DOWNLOAD);
	}
	if (i >= cfg.total_prots || !create_batchdn_lst((cfg.prot[i]->misc & PROT_NATIVE) ? true:false)) {
		strListFree(&paths);
		return false;
	}
	xfrprot = i;

	// Quoted only now: whether sh will parse the list depends on the protocol
	bool sh_escape = false;
#ifdef __unix__
	const char* batdlcmd = protcmdline(cfg.prot[xfrprot], XFER_BATCH_DOWNLOAD);
	sh_escape = *batdlcmd != '?' && *batdlcmd != '*'
	            && native_executable(&cfg, batdlcmd, (cfg.prot[xfrprot]->misc & PROT_NATIVE) ? EX_NATIVE : 0);
#endif
	for (size_t n = 0; paths[n] != NULL; ++n) {
		char qpath[MAX_PATH * 2 + 3];
		SAFECAT(list, quoted_cmdarg(paths[n], qpath, sizeof qpath, sh_escape));
		SAFECAT(list, " ");
	}
	strListFree(&paths);
	truncsp(list);
#if 0 // NFB-TODO: Download events
	list = NULL;
	for (i = 0; i < batdn_total; i++) {
		curdirnum = batdn_dir[i];         /* for ARS */
		unpadfname(batdn_name[i], fname);
		if (cfg.dir[batdn_dir[i]]->seqdev) {
			reset_pause();
			SAFEPRINTF2(path, "%s%s", cfg.temp_dir, fname);
			if (!fexistcase(path)) {
				seqwait(cfg.dir[batdn_dir[i]]->seqdev);
				bprintf(text[RetrievingFile], fname);
				SAFEPRINTF2(str, "%s%s"
				            , cfg.dir[batdn_dir[i]]->path
				            , fname);
				mv(str, path, 1); /* copy the file to temp dir */
				if (getnodedat(cfg.node_num, &thisnode, true)) {
					thisnode.aux = 40; /* clear the seq dev # */
					putnodedat(cfg.node_num, &thisnode);
				}
				CRLF;
			}
		}
		else
			SAFEPRINTF2(path, "%s%s"
			            , batdn_alt[i] > 0 && batdn_alt[i] <= cfg.altpaths
			    ? cfg.altpath[batdn_alt[i] - 1]
			    : cfg.dir[batdn_dir[i]]->path
			            , fname);
		if (list == NULL)
			list_len = 0;
		else
			list_len = strlen(list) + 1; /* add one for ' ' */
		char* np;
		if ((np = (char*)realloc(list, list_len + strlen(path) + 1 /* add one for '\0'*/)) == NULL) {
			free(list);
			errormsg(WHERE, ERR_ALLOC, "list", list_len + strlen(path));
			return false;
		}
		list = np;
		if (!list_len)
			strcpy(list, path);
		else {
			strcat(list, " ");
			strcat(list, path);
		}
		for (j = 0; j < cfg.total_dlevents; j++) {
			if (stricmp(cfg.dlevent[j]->ext, batdn_name[i] + 9))
				continue;
			if (!chk_ar(cfg.dlevent[j]->ar, &useron, &client))
				continue;
			bputs(cfg.dlevent[j]->workstr);
			external(cmdstr(cfg.dlevent[j]->cmd, path, nulstr, NULL, cfg.dlevent[j]->ex_mode), cfg.dlevent[j]->ex_mode);
			clearline();
		}
	}
#endif

	SAFEPRINTF(str, "%sBATCHDN.LST", cfg.node_dir);
	putnode_downloading(totalsize);
	time_t elapsed = 0;
	error = protocol(cfg.prot[xfrprot], XFER_BATCH_DOWNLOAD, str, list, /* cid: */ false, /* autohang: */ true, &elapsed);
	if (totalsize > 0)
		starttime += elapsed * freesize / totalsize;
	enum xfer_result result = batch_download(xfrprot, error);
	if (batdn_total())
		notdownloaded(totalsize, elapsed);
	else
		downloadedbytes(totalsize, elapsed);
	autohangup(result == XFER_SUCCESS || result == XFER_SKIPPED);

	return true;
}

/****************************************************************************/
/* Creates the file BATCHDN.LST in the node directory. Returns true if      */
/* everything goes okay, false if not.                                      */
/****************************************************************************/
bool sbbs_t::create_batchdn_lst(bool native)
{
	char  path[MAX_PATH + 1];
	int   errval;

	SAFEPRINTF(path, "%sBATCHDN.LST", cfg.node_dir);
	FILE* fp = fopen(path, "wb");
	if (fp == NULL) {
		errormsg(WHERE, ERR_OPEN, path);
		return false;
	}
	bool        result = false;
	uint64_t    totalcdt = 0;
	const char* list_desc = "Batch Download File List";
	bprintf(text[CreatingFileList], list_desc);
	str_list_t  ini = batch_list_read(&cfg, useron.number, XFER_BATCH_DOWNLOAD);
	str_list_t  filenames = iniGetSectionList(ini, /* prefix: */ NULL);
	for (size_t i = 0; filenames[i] != NULL; ++i) {
		const char* filename = filenames[i];
		file_t      f = {};
		f.dir = batch_file_dir(&cfg, ini, filename);
		uint        reason = R_Download;
		if (!user_can_download(&cfg, f.dir, &useron, &client, &reason)) {
			bputs(text[reason]);
			batch_file_remove(&cfg, useron.number, XFER_BATCH_DOWNLOAD, filename);
			continue;
		}
		if (!loadfile(&cfg, f.dir, filename, &f, file_detail_index, &errval)) {
			errormsg(WHERE, "loading file", filename, errval);
			batch_file_remove(&cfg, useron.number, XFER_BATCH_DOWNLOAD, filename);
			continue;
		}
		getfilepath(&cfg, &f, path);
		if (!fexistcase(path)) {
			bprintf(text[FileDoesNotExist], path);
			batch_file_remove(&cfg, useron.number, XFER_BATCH_DOWNLOAD, filename);
		}
		else if (totalcdt + download_cost(this, &f) > user_available_credits(&useron)) {
			char tmp[128];
			bprintf(text[YouOnlyHaveNCredits]
			        , u64toac(user_available_credits(&useron), tmp));
			batch_file_remove(&cfg, useron.number, XFER_BATCH_DOWNLOAD, filename);
		}
		else {
#ifdef _WIN32
			if (!native) {
				char tmp[MAX_PATH + 1];
				GetShortPathName(path, tmp, sizeof(tmp));
				SAFECOPY(path, tmp);
			}
#endif
			fprintf(fp, "%s\r\n", path);
			totalcdt += download_cost(this, &f);
			result = true;
		}
		smb_freefilemem(&f);
	}
	fclose(fp);
	iniFreeStringList(ini);
	iniFreeStringList(filenames);
	bprintf(text[CreatedFileList], list_desc);
	return result;
}

/****************************************************************************/
/* Creates the file BATCHUP.LST in the node directory. Returns true if      */
/* everything goes okay, false if not.                                      */
/* This list is not used by any protocols to date.                          */
/****************************************************************************/
bool sbbs_t::create_batchup_lst()
{
	char  path[MAX_PATH + 1];

	SAFEPRINTF(path, "%sBATCHUP.LST", cfg.node_dir);
	FILE* fp = fopen(path, "wb");
	if (fp == NULL) {
		errormsg(WHERE, ERR_OPEN, path);
		return false;
	}
	str_list_t ini = batch_list_read(&cfg, useron.number, XFER_BATCH_UPLOAD);
	str_list_t filenames = iniGetSectionList(ini, /* prefix: */ NULL);
	for (size_t i = 0; filenames[i] != NULL; ++i) {
		const char* filename = filenames[i];
		file_t      f = {{}};
		if (!batch_file_get(&cfg, ini, filename, &f))
			continue;
		fprintf(fp, "%s%s\r\n", cfg.dir[f.dir]->path, filename);
		smb_freefilemem(&f);
	}
	fclose(fp);
	iniFreeStringList(ini);
	iniFreeStringList(filenames);
	return true;
}

/****************************************************************************/
/* Processes files that were supposed to be received in the batch queue     */
/****************************************************************************/
/* Reads each directory's file index once for the whole batch (see uploadfile) */
struct upload_dupe_cache_scope {
	sbbs_t* sbbs;
	upload_dupe_cache_scope(sbbs_t* sbbs) : sbbs(sbbs)
	{
		sbbs->upload_dupe_cache = dupe_cache_create(&sbbs->cfg);
	}
	~upload_dupe_cache_scope()
	{
		dupe_cache_free(sbbs->upload_dupe_cache);
		sbbs->upload_dupe_cache = nullptr;
	}
};

bool sbbs_t::process_batch_upload_queue()
{
	char       src[MAX_PATH + 1];
	char       dest[MAX_PATH + 1];
	int        uploaded = 0;
	upload_dupe_cache_scope dupe_cache_scope(this);

	str_list_t ini = batch_list_read(&cfg, useron.number, XFER_BATCH_UPLOAD);
	str_list_t filenames = iniGetSectionList(ini, /* prefix: */ NULL);
	for (size_t i = 0; filenames[i] != NULL; ++i) {
		const char* filename = filenames[i];
		int         dir = batch_file_dir(&cfg, ini, filename);
		curdirnum = dir; /* for ARS */
		reset_pause();

		SAFEPRINTF2(src, "%s%s", cfg.temp_dir, filename);
		SAFEPRINTF2(dest, "%s%s", cfg.dir[dir]->path, filename);
		if (fexistcase(src) && fexistcase(dest)) { /* file's in two places */
			bprintf(text[FileAlreadyOnline], filename, lib_name(dir), dir_name(dir));
			xp_remove_file(src);    /* this is the one received */
			continue;
		}

		if (fexist(src))
			mv(src, dest, /* copy: */ false);

		file_t f = {{}};
		if (!batch_file_get(&cfg, ini, filename, &f))
			continue;
		if (uploadfile(&f)) {
			batch_file_remove(&cfg, useron.number, XFER_BATCH_DOWNLOAD, filename);
			++uploaded;
		}
		smb_freefilemem(&f);
	}
	iniFreeStringList(filenames);
	iniFreeStringList(ini);

	if (cfg.upload_dir == INVALID_DIR) // no blind upload dir specified
		return uploaded > 0 && batup_total() == 0;

	DIR*    dir = opendir(cfg.temp_dir);
	DIRENT* dirent;
	while (dir != NULL && (dirent = readdir(dir)) != NULL) {
		reset_pause();
		SAFEPRINTF2(src, "%s%s", cfg.temp_dir, dirent->d_name);
		if (isdir(src))
			continue;
		if (!checkfname(dirent->d_name)) {
			bprintf(text[BadFilename], dirent->d_name);
			continue;
		}
		SAFEPRINTF2(dest, "%s%s", cfg.dir[cfg.upload_dir]->path, dirent->d_name);
		if (fexistcase(dest)) {
			bprintf(text[FileAlreadyOnline], dirent->d_name
			        , lib_name(cfg.upload_dir)
			        , dir_name(cfg.upload_dir));
			continue;
		}
		if (mv(src, dest, /* copy: */ false))
			continue;

		int x, y = 0;
		for (x = 0; x < usrlibs; x++) {
			progress(text[SearchingForDupes], x, usrlibs);
			for (y = 0; y < usrdirs[x]; y++)
				if (cfg.dir[usrdir[x][y]]->misc & DIR_DUPES
				    && dupe_cache_findname(upload_dupe_cache, &cfg, usrdir[x][y], dirent->d_name))
					break;
			if (y < usrdirs[x])
				break;
		}
		bputs(text[SearchedForDupes]);
		if (x < usrlibs) {
			bprintf(text[FileAlreadyOnline], dirent->d_name
			        , lib_name(usrdir[x][y]), dir_name(usrdir[x][y]));
		} else {
			file_t f = {{}};
			f.dir = cfg.upload_dir;
			smb_hfield_str(&f, SMB_FILENAME, dirent->d_name);
			if (uploadfile(&f))
				++uploaded;
			smb_freefilemem(&f);
		}
	}
	if (dir != NULL)
		closedir(dir);

	return uploaded > 0 && batup_total() == 0;
}

/****************************************************************************/
/* Processes files that were supposed to be sent from the batch queue       */
/* xfrprot is -1 if downloading files from within QWK (no DSZLOG)           */
/* error is the exit code of the protocol driver                            */
/* Returns the most significant reason that files weren't sent, if any      */
/****************************************************************************/
enum sbbs_t::xfer_result sbbs_t::batch_download(int xfrprot, int error)
{
	FILE*      fp = batch_list_open(&cfg, useron.number, XFER_BATCH_DOWNLOAD, /* for_modify: */ true);
	if (fp == NULL)
		return XFER_FAILED;
	str_list_t ini = iniReadFile(fp);
	str_list_t filenames = iniGetSectionList(ini, /* prefix: */ NULL);
	enum xfer_result failure = XFER_SUCCESS; // the one to tell the user the reason for

	for (size_t i = 0; filenames[i] != NULL; ++i) {
		char* filename = filenames[i];
		enum xfer_result result = XFER_SUCCESS;
		reset_pause();
		if (xfrprot != -1 && !checkprotresult(cfg.prot[xfrprot], error, filename, &result)) {
			if (result == XFER_NOT_ATTEMPTED)
				SAFECOPY(xfer_detail, " (not attempted)");
			// What ended the batch matters more than the files skipped before it
			if (failure == XFER_SUCCESS || failure == XFER_SKIPPED
			    || (failure == XFER_NOT_ATTEMPTED && result != XFER_SKIPPED))
				failure = result;
			file_t f = {{}};
			if (batch_file_load(&cfg, ini, filename, &f)) {
				log_failed_download(&f);
				smb_freefilemem(&f);
			} else
				llprintf(LOG_NOTICE, "D!", "attempted to download %s%s", filename, xfer_detail);
		} else {
			file_t f = {{}};
			if (!batch_file_load(&cfg, ini, filename, &f)) {
				errormsg(WHERE, "loading file", filename, i);
				continue;
			}
			iniRemoveSection(&ini, filename);
			downloadedfile(&f);
			smb_freefilemem(&f);
		}
	}
	iniWriteFile(fp, ini);
	iniCloseFile(fp);
	xfer_failure_reason(failure);
	iniFreeStringList(ini);
	iniFreeStringList(filenames);
	return failure;
}

/****************************************************************************/
/* Adds a list of files to the batch download queue 						*/
/****************************************************************************/
void sbbs_t::batch_add_list(char *list)
{
	char   str[1024];
	char   path[MAX_PATH + 1];
	int    file;
	int    i, j, k;
	FILE * stream;
	file_t f;

	if ((stream = fnopen(&file, list, O_RDONLY)) != NULL) {
		bputs(text[SearchingAllLibs]);
		while (!feof(stream)) {
			checkline();
			if (!online)
				break;
			if (!fgets(str, sizeof(str) - 1, stream))
				break;
			truncnl(str);
			reset_pause();
			for (i = j = k = 0; i < usrlibs; i++) {
				for (j = 0; j < usrdirs[i]; j++, k++) {
					outchar('.');
					if (k && !(k % 5))
						bputs("\b\b\b\b\b     \b\b\b\b\b");
					if (loadfile(&cfg, usrdir[i][j], str, &f, file_detail_normal, NULL)) {
						if (fexist(getfilepath(&cfg, &f, path)))
							addtobatdl(&f);
						else
							bprintf(text[FileIsNotOnline], f.name);
						smb_freefilemem(&f);
						break;
					}
				}
				if (j < usrdirs[i])
					break;
			}
		}
		fclose(stream);
		remove(list);
		term->newline();
	}
}

/**************************************************************************/
/* Add file 'f' to batch download queue. Return 1 if successful, 0 if not */
/**************************************************************************/
bool sbbs_t::addtobatdl(file_t* f)
{
	char     str[256], tmp2[256];
	char     tmp[512];
	uint     i;
	uint     reason = R_Download;
	uint64_t totalcost, totalsize;
	uint64_t totaltime;

	if (!user_can_download(&cfg, f->dir, &useron, &client, &reason)) {
		bprintf(text[CantAddToQueue], f->name);
		bputs(text[reason]);
		return false;
	}
	if (getfilesize(&cfg, f) < 1) {
		bprintf(text[CantAddToQueue], f->name);
		bprintf(text[FileIsNotOnline], f->name);
		return false;
	}

	str_list_t ini = batch_list_read(&cfg, useron.number, XFER_BATCH_DOWNLOAD);
	if (iniSectionExists(ini, f->name)) {
		bprintf(text[FileAlreadyInQueue], f->name);
		iniFreeStringList(ini);
		return false;
	}

	bool       result = false;
	str_list_t filenames = iniGetSectionList(ini, /* prefix: */ NULL);
	size_t file_count = strListCount(filenames);
	if (useron.dtoday + file_count >= user_downloads_per_day(&cfg, &useron)) {
		bprintf(text[CantAddToQueue], f->name);
		bputs(text[NoMoreDownloads]);
	} else if (file_count >= cfg.max_batdn) {
		bprintf(text[CantAddToQueue], f->name);
		bputs(text[BatchDlQueueIsFull]);
	} else {
		totalcost = 0;
		totaltime = 0;
		totalsize = 0;
		for (i = 0; filenames[i] != NULL; ++i) {
			const char* filename = filenames[i];
			file_t      bf = {{}};
			if (!batch_file_load(&cfg, ini, filename, &bf))
				continue;
			totalcost += download_cost(this, &bf);
			totalsize += getfilesize(&cfg, &bf);
			if (!(cfg.dir[bf.dir]->misc & DIR_TFREE) && cur_cps)
				totaltime += bf.size / (ulong)cur_cps;
			smb_freefilemem(&bf);
		}
		if (cfg.dir[f->dir]->misc & DIR_FREE)
			f->cost = 0L;
		totalcost += download_cost(this, f);
		if (totalcost > user_available_credits(&useron)) {
			bprintf(text[CantAddToQueue], f->name);
			bprintf(text[YouOnlyHaveNCredits], u64toac(user_available_credits(&useron), tmp));
		} else {
			totalsize += f->size;
			if (!(cfg.dir[f->dir]->misc & DIR_TFREE) && cur_cps)
				totaltime += f->size / (ulong)cur_cps;
			if (!(useron.exempt & UEXEMPT_TIME_ONLINE) && totaltime > timeleft) {
				bprintf(text[CantAddToQueue], f->name);
				bputs(text[NotEnoughTimeToDl]);
			} else {
				if (batch_file_add(&cfg, useron.number, XFER_BATCH_DOWNLOAD, f)) {
					bprintf(P_WORDWRAP, text[FileAddedToBatDlQueue]
					        , f->name, strListCount(filenames) + 1, cfg.max_batdn
					        , byte_estimate_to_str(totalcost, tmp, sizeof(tmp), 1, 1)
					        , byte_estimate_to_str(totalsize, tmp2, sizeof(tmp2), 1, 1)
					        , sectostr((uint)(totalsize / MAX((uint64_t)cur_cps, 1)), str));
					result = true;
				}
			}
		}
	}
	iniFreeStringList(ini);
	iniFreeStringList(filenames);
	return result;
}

bool sbbs_t::clearbatdl(void)
{
	return batch_list_clear(&cfg, useron.number, XFER_BATCH_DOWNLOAD);
}

bool sbbs_t::clearbatul(void)
{
	return batch_list_clear(&cfg, useron.number, XFER_BATCH_UPLOAD);
}

int64_t sbbs_t::batdn_bytes(void)
{
	int64_t total = 0;
	str_list_t ini = batch_list_read(&cfg, useron.number, XFER_BATCH_DOWNLOAD);
	str_list_t filenames = iniGetSectionList(ini, NULL);

	for (size_t i = 0; filenames[i]; ++i) {
		const char* filename = filenames[i];
		file_t      f{};
		if (batch_file_load(&cfg, ini, filename, &f))
			total += getfilesize(&cfg, &f);
	}
	iniFreeStringList(filenames);
	iniFreeStringList(ini);
	return total;
}

int64_t sbbs_t::batdn_cost(void)
{
	int64_t total = 0;
	str_list_t ini = batch_list_read(&cfg, useron.number, XFER_BATCH_DOWNLOAD);
	str_list_t filenames = iniGetSectionList(ini, NULL);

	for (size_t i = 0; filenames[i]; ++i) {
		const char* filename = filenames[i];
		file_t      f{};
		if (!batch_file_load(&cfg, ini, filename, &f))
			continue;
		total += download_cost(this, &f);
	}
	iniFreeStringList(filenames);
	iniFreeStringList(ini);
	return total;
}

uint sbbs_t::batdn_time(void)
{
	int64_t total = 0;

	if (cur_cps) {
		str_list_t ini = batch_list_read(&cfg, useron.number, XFER_BATCH_DOWNLOAD);
		str_list_t filenames = iniGetSectionList(ini, NULL);

		for (size_t i = 0; filenames[i]; ++i) {
			const char* filename = filenames[i];
			file_t      f{};
			if (batch_file_load(&cfg, ini, filename, &f))
				total += getfilesize(&cfg, &f) / cur_cps;
		}
		iniFreeStringList(filenames);
		iniFreeStringList(ini);
		if (total > UINT_MAX)
			total = UINT_MAX;
	}
	return (uint)total;
}

size_t sbbs_t::batdn_total(void)
{
	return batch_file_count(&cfg, useron.number, XFER_BATCH_DOWNLOAD);
}

size_t sbbs_t::batup_total(void)
{
	return batch_file_count(&cfg, useron.number, XFER_BATCH_UPLOAD);
}
