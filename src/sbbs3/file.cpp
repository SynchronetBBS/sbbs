/* Synchronet file transfer-related sbbs_t class methods */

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
#include "hex.h"

/****************************************************************************/
/* Prints all information of file in file_t structure 'f'					*/
/****************************************************************************/
void sbbs_t::showfileinfo(file_t* f, bool show_extdesc, const char* search)
{
	char tmp[512];
	char tmp2[64];
	char path[MAX_PATH + 1];
	bool is_op = dir_op(f->dir);

	current_file = f;
	getfilepath(&cfg, f, path);

	// An Extended File Info module, when configured, displays it all instead:
	// passed the search expression with its % and " encoded (so its quotes
	// survive the module's command-line). A module that fails (non-zero
	// result, e.g. the file has since been removed, or a script error) leaves
	// the display to the built-in code below.
	char encoded_search[256];
	bool invoked;
	hex_encode('%', search == nullptr ? "" : search, "\"", encoded_search, sizeof encoded_search);
	int  result = exec_mod("extended file info", cfg.extfileinfo_mod, &invoked, "%s \"%s\" %d %s"
	                       , cfg.dir[f->dir]->code, f->name, show_extdesc ? 1 : 0, encoded_search);
	if (invoked && result == 0) {
		current_file = NULL;
		return;
	}
	if (!menu("fileinfo", P_NOCRLF | P_NOERROR)) {
		bprintf(P_TRUNCATE, text[FiLib], getusrlib(f->dir), cfg.lib[cfg.dir[f->dir]->lib]->lname);
		bprintf(P_TRUNCATE, text[FiDir], getusrdir(f->dir), cfg.dir[f->dir]->lname);
		bprintf(P_TRUNCATE, text[FiFilename], f->name);

		if (getfilesize(&cfg, f) >= 0)
			bprintf(P_TRUNCATE, text[FiFileSize], u64toac(f->size, tmp)
			        , byte_estimate_to_str(f->size, tmp2, sizeof(tmp2), /* units: */ 1024, /* precision: */ 1));

		bprintf(P_TRUNCATE, text[FiCredits]
		        , (cfg.dir[f->dir]->misc & DIR_FREE || (f->size > 0 && f->cost <= 0)) ? text[FREE] : u64toac(f->cost, tmp));
		if (getfilesize(&cfg, f) > 0 &&  (uint64_t)f->size == smb_getfilesize(&f->idx)) {
	#if 0 // I don't think anyone cares about the CRC-16 checksum value of a file
			if (f->file_idx.hash.flags & SMB_HASH_CRC16) {
				SAFEPRINTF(tmp, "%04x", f->file_idx.hash.data.crc16);
				bprintf(P_TRUNCATE, text[FiChecksum], "CRC-16", tmp);
			}
	#endif
			if (f->file_idx.hash.flags & SMB_HASH_CRC32) {
				SAFEPRINTF(tmp, "%08x", f->file_idx.hash.data.crc32);
				bprintf(P_TRUNCATE, text[FiChecksum], "CRC-32", tmp);
			}
			if (f->file_idx.hash.flags & SMB_HASH_MD5)
				bprintf(P_TRUNCATE, text[FiChecksum], "MD5", MD5_hex(tmp, f->file_idx.hash.data.md5));
			if (f->file_idx.hash.flags & SMB_HASH_SHA1)
				bprintf(P_TRUNCATE, text[FiChecksum], "SHA-1", SHA1_hex(tmp, f->file_idx.hash.data.sha1));
		}
		if (f->desc && f->desc[0])
			bprintf(P_TRUNCATE, text[FiDescription], f->desc);
		if (f->tags && f->tags[0])
			bprintf(P_TRUNCATE, text[FiTags], f->tags);
		if (f->author)
			bprintf(P_TRUNCATE, text[FiAuthor], f->author);
		if (f->author_org)
			bprintf(P_TRUNCATE, text[FiGroup], f->author_org);
		char* p = f->hdr.attr & MSG_ANONYMOUS ? text[UNKNOWN_USER] : f->from;
		if (p != NULL && *p != '\0') {
			bprintf(P_TRUNCATE, text[FiUploadedBy], p);
			if (f->from_prot != NULL)
				bprintf(P_TRUNCATE, " via %s ", f->from_prot);
		}
		if (is_op) {
			*tmp = '\0';
			if (f->from_ip != NULL)
				SAFEPRINTF(tmp, "[%s] ", f->from_ip);
			if (f->from_host != NULL) {
				SAFEPRINTF(tmp2, "%s ", f->from_host);
				SAFECAT(tmp, tmp2);
			}
			if (*tmp != '\0')
				bprintf(P_TRUNCATE, text[FiUploadedBy], tmp);
		}
		if (f->to_list != NULL && *f->to_list != '\0')
			bprintf(P_TRUNCATE, text[FiUploadedTo], f->to_list);
		bprintf(P_TRUNCATE, text[FiDateUled], timestr(f->hdr.when_imported.time));
		if (getfiletime(&cfg, f) > 0)
			bprintf(P_TRUNCATE, text[FiFileDate], timestr(f->time));
		bprintf(P_TRUNCATE, text[FiDateDled], timestr(f->hdr.last_downloaded));
		bprintf(P_TRUNCATE, text[FiTimesDled], f->hdr.times_downloaded);
		ulong timetodl = gettimetodl(&cfg, f, cur_cps);
		if (timetodl > 0)
			bprintf(text[FiTransferTime], sectostr(timetodl, tmp), cur_cps);
		bputs(P_TRUNCATE, text[FileHdrDescSeparator]);
	}
	if (show_extdesc && f->extdesc != NULL && *f->extdesc) {
		char* p = f->extdesc;
		SKIP_CRLF(p);
		truncsp(p);
		putmsg(p, P_NOATCODES | P_CPM_EOF | P_AUTO_UTF8);
		term->newline();
	}
	if (f->size == -1) {
		bprintf(text[FileIsNotOnline], f->name);
		if (useron_is_sysop())
			bprintf("%s\r\n", path);
	}
	current_file = NULL;
}

/****************************************************************************/
/* Prompts user for file specification. <CR> is *							*/
/* Returns padded file specification.                                       */
/* Returns NULL if input was aborted.                                       */
/****************************************************************************/
char* sbbs_t::getfilespec(char *str)
{
	bputs(text[FileSpecStarDotStar]);
	if (!getstr(str, MAX_FILENAME_LEN, K_TRIM))
		strcpy(str, ALLFILES);
	if (msgabort(true))
		return NULL;
	return str;
}

/****************************************************************************/
/* Checks to see if filename matches filespec. Returns 1 if yes, 0 if no    */
/****************************************************************************/
extern "C" bool filematch(const char *filename, const char *filespec)
{
	return wildmatchi(filename, filespec, /* path: */ FALSE);
}

/*****************************************************************************/
/* Checks the filename 'fname' for invalid symbol or character sequences     */
/*****************************************************************************/
bool sbbs_t::checkfname(const char *fname)
{
	if (illegal_filename(fname) || trashcan(fname, "file")) {
		lprintf(LOG_WARNING, "Suspicious filename attempt: '%s'", fname);
		hacklog("Filename", fname);
		return false;
	}
	return allowed_filename(&cfg, fname);
}

int sbbs_t::delfiles(const char *inpath, const char *spec, size_t keep)
{
	int result = ::delfiles(inpath, spec, keep);
	if (result < 0)
		errormsg(WHERE, ERR_REMOVE, inpath, result, spec);
	return result;
}

/****************************************************************************/
/* Remove credits or minutes and adjust statistics of uploader of file 'f'	*/
/****************************************************************************/
bool sbbs_t::removefcdt(file_t* f)
{
	char str[128];
	char tmp[512];
	long cdt;
	user_t user;

	if ((user.number = matchuser(&cfg, f->from, TRUE /*sysop_alias*/)) == 0) {
		bprintf(text[UnknownUploader], f->from, f->name);
		return false;
	}
	if (getuserdat(&cfg, &user) != USER_SUCCESS)
		return false;
	cdt = 0L;
	if (cfg.dir[f->dir]->misc & DIR_CDTMIN && cur_cps) {
		if (cfg.dir[f->dir]->misc & DIR_CDTUL)
			cdt = ((ulong)(f->cost * (cfg.dir[f->dir]->up_pct / 100.0)) / cur_cps) / 60;
		if (cfg.dir[f->dir]->misc & DIR_CDTDL
		    && f->hdr.times_downloaded)  /* all downloads */
			cdt += ((ulong)((long)f->hdr.times_downloaded
			                * f->cost * (cfg.dir[f->dir]->dn_pct / 100.0)) / cur_cps) / 60;
		adjustuserval(&cfg, &user, USER_MIN, -cdt);
		snprintf(str, sizeof str, "%lu minute", cdt);
		snprintf(tmp, sizeof tmp, text[FileRemovedUserMsg]
		         , f->name, cdt ? str : text[No]);
		putsmsg(user.number, tmp);
	}
	else {
		if (cfg.dir[f->dir]->misc & DIR_CDTUL)
			cdt = (ulong)(f->cost * (cfg.dir[f->dir]->up_pct / 100.0));
		if (cfg.dir[f->dir]->misc & DIR_CDTDL
		    && f->hdr.times_downloaded)  /* all downloads */
			cdt += (ulong)((long)f->hdr.times_downloaded
			               * f->cost * (cfg.dir[f->dir]->dn_pct / 100.0));
		if (dir_op(f->dir)) {
			ultoa(cdt, str, 10);
			bprintf(text[CreditsToRemove], f->from);
			getstr(str, 10, K_NUMBER | K_LINE | K_EDIT | K_AUTODEL);
			if (msgabort(true))
				return false;
			cdt = atol(str);
		}
		adjustuserval(&cfg, &user, USER_CDT, -cdt);
		snprintf(tmp, sizeof tmp, text[FileRemovedUserMsg]
		         , f->name, cdt > 0 ? ultoac(cdt, str) : text[No]);
		putsmsg(user.number, tmp);
	}

	adjustuserval(&cfg, &user, USER_ULB, -f->size);
	adjustuserval(&cfg, &user, USER_ULS, -1);
	return true;
}

/****************************************************************************/
/****************************************************************************/
bool sbbs_t::removefile(smb_t* smb, file_t* f)
{
	int  result;

	if ((result = smb_removefile(smb, f)) == SMB_SUCCESS) {
		llprintf("U-", "removed %s from %s %s"
		            , f->name
		            , cfg.lib[cfg.dir[smb->dirnum]->lib]->sname, cfg.dir[smb->dirnum]->sname);
		f->hdr.attr |= MSG_DELETE;
		invalidate_file_total();
		return true;
	}
	errormsg(WHERE, ERR_REMOVE, f->name, result, smb->last_error);
	return false;
}

/****************************************************************************/
/****************************************************************************/
bool sbbs_t::movefile(smb_t* smb, file_t* f, int newdir)
{
	file_t newfile = *f;
	if (findfile(&cfg, newdir, f->name, NULL)) {
		bprintf(text[FileAlreadyOnline], f->name, lib_name(newdir), dir_name(newdir));
		return false;
	}

	newfile.dir = newdir;
	newfile.dfield = NULL; // addfile() ends up realloc'ing dfield (in smb_addmsg)
	int errval;
	bool result = addfile(&cfg, &newfile, newfile.extdesc, newfile.auxdata, /* client: */ NULL, &errval);
	free(newfile.dfield);
	if (!result) {
		errormsg(WHERE, "adding file", f->name, errval);
		return false;
	}
	if (!removefile(smb, f)) // Use ::removefile() here instead?
		return false;
	bprintf(text[MovedFile], f->name
	        , cfg.lib[cfg.dir[newdir]->lib]->sname, cfg.dir[newdir]->sname);
	llprintf(nulstr, "moved %s to %s %s"
	            , f->name
	            , cfg.lib[cfg.dir[newdir]->lib]->sname
	            , cfg.dir[newdir]->sname);

	/* move actual file */
	char oldpath[MAX_PATH + 1];
	getfilepath(&cfg, f, oldpath);
	newfile.dir = newdir;
	char newpath[MAX_PATH + 1];
	getfilepath(&cfg, &newfile, newpath);
	mv(oldpath, newpath, /* copy */ false);

	return true;
}

bool sbbs_t::editfilename(file_t* f)
{
	char str[MAX_FILENAME_LEN + 1];
	char tmp[MAX_PATH + 1];
	char path[MAX_PATH + 1];

	bputs(text[EditFilename]);
	SAFECOPY(str, f->name);
	if (!getstr(str, sizeof(str) - 1, K_EDIT | K_AUTODEL | K_TRIM))
		return false;
	if (msgabort(true))
		return false;
	if (strcmp(str, f->name) == 0)
		return true;
	/* rename */
	if (findfile_other(&cfg, f->dir, str, f->idx.number)) {
		bprintf(text[FileAlreadyThere], str);
		return false;
	}
	SAFEPRINTF2(path, "%s%s", cfg.dir[f->dir]->path, f->name);
	SAFEPRINTF2(tmp, "%s%s", cfg.dir[f->dir]->path, str);
	if (fexistcase(path) && rename(path, tmp) != 0) {
		bprintf(text[CouldntRenameFile], path, tmp);
		return false;
	}
	bprintf(text[FileRenamed], path, tmp);
	smb_new_hfield_str(f, SMB_FILENAME, str);
	int result;
	if (!updatefile(&cfg, f, &result)) {
		errormsg(WHERE, "updating file", f->name, result);
		return false;
	}
	return true;
}

bool sbbs_t::editfiledesc(file_t* f)
{
	// Description
	bputs(text[EditDescription]);
	char fdesc[LEN_FDESC + 1] = "";
	if (f->desc != NULL)
		SAFECOPY(fdesc, f->desc);
	getstr(fdesc, sizeof(fdesc) - 1, K_LINE | K_EDIT | K_AUTODEL | K_TRIM);
	if (msgabort(true))
		return false;
	if (strcmp(fdesc, f->desc != NULL ? f->desc : "") == 0)
		return true;
	// Change the stored record, not 'f': it was loaded when the listing began,
	// and another node may have changed the file's header (e.g. by downloading
	// it) or moved its extended description's data blocks since
	smb_t smb;
	int   result;
	if ((result = smb_open_dir(&cfg, &smb, f->dir)) != SMB_SUCCESS) {
		errormsg(WHERE, ERR_OPEN, smb.file, result, smb.last_error);
		return false;
	}
	file_t stored{};
	if ((result = smb_loadfile(&smb, f->name, &stored, file_detail_normal)) != SMB_SUCCESS) {
		smb_freefilemem(&stored);
		smb_close(&smb);
		bprintf(text[FileDoesNotExist], f->name);
		return false;
	}
	if ((result = smb_new_hfield_str(&stored, SMB_FILEDESC, fdesc)) == SMB_SUCCESS)
		result = smb_updatemsg(&smb, &stored);
	if (result != SMB_SUCCESS)
		errormsg(WHERE, "updating file", f->name, result, smb.last_error);
	smb_freefilemem(&stored);
	smb_close(&smb);
	if (result != SMB_SUCCESS)
		return false;
	smb_new_hfield_str(f, SMB_FILEDESC, fdesc);  // for the listing's redisplay
	return true;
}

// Edit the extended description, keeping the auxiliary data (#1269)
bool sbbs_t::editfileextdesc(file_t* f)
{
	char   msgtmp[MAX_PATH + 1];
	char*  extdesc;
	char*  auxdata;
	smb_t  dirsmb;
	FILE*  fp;
	off_t  length;
	size_t len;
	int    result;

	if ((result = smb_open_dir(&cfg, &dirsmb, f->dir)) != SMB_SUCCESS) {
		errormsg(WHERE, ERR_OPEN, dirsmb.file, result, dirsmb.last_error);
		return false;
	}
	msg_tmp_fname(useron.xedit, msgtmp, sizeof(msgtmp));
	(void)removecase(msgtmp);
	msgtotxt(&dirsmb, f, msgtmp, /* header: */ false, GETMSGTXT_BODY_ONLY);
	if (!editfile(msgtmp, cfg.level_linespermsg[useron.level], WM_EXPANDLF, f->to, f->from, f->subj, nulstr)
	    || (length = flength(msgtmp)) < 1) {
		smb_close(&dirsmb);
		return false;
	}
	if ((extdesc = (char*)malloc((size_t)length + 1)) == NULL) {
		smb_close(&dirsmb);
		errormsg(WHERE, ERR_ALLOC, msgtmp, (size_t)length + 1);
		return false;
	}
	if ((fp = fopen(msgtmp, "rb")) == NULL) {
		free(extdesc);
		smb_close(&dirsmb);
		errormsg(WHERE, ERR_OPEN, msgtmp, O_RDONLY);
		return false;
	}
	len = fread(extdesc, 1, (size_t)length, fp);
	fclose(fp);
	extdesc[len] = '\0';
	if (len >= 2 && extdesc[len - 2] == '\r' && extdesc[len - 1] == '\n')
		extdesc[len - 2] = '\0';

	if ((auxdata = smb_getmsgtxt(&dirsmb, f, GETMSGTXT_TAIL_ONLY)) != NULL) {
		// Drop the line terminator smb_getmsgtxt() appends to each data field
		len = strlen(auxdata);
		if (len >= 2 && auxdata[len - 2] == '\r' && auxdata[len - 1] == '\n')
			auxdata[len - 2] = '\0';
	}
	if ((result = smb_getmsgidx(&dirsmb, f)) == SMB_SUCCESS)
		result = smb_updatefile(&dirsmb, f, SMB_SELFPACK, extdesc, auxdata);
	if (result != SMB_SUCCESS)
		errormsg(WHERE, ERR_WRITE, dirsmb.file, result, dirsmb.last_error);
	else {
		smb_freemsgtxt(f->extdesc);
		f->extdesc = smb_getmsgtxt(&dirsmb, f, GETMSGTXT_BODY_ONLY);
	}
	free(extdesc);
	smb_freemsgtxt(auxdata);
	smb_close(&dirsmb);
	return result == SMB_SUCCESS;
}

bool sbbs_t::editfileinfo(file_t* f)
{
	char str[MAX_PATH + 1];

	// Tags
	if ((cfg.dir[f->dir]->misc & DIR_FILETAGS) || dir_op(f->dir)) {
		char tags[64] = "";
		bputs(text[TagFilePrompt]);
		if (f->tags != NULL)
			SAFECOPY(tags, f->tags);
		getstr(tags, sizeof(tags) - 1, K_LINE | K_EDIT | K_AUTODEL | K_TRIM);
		if (msgabort(true))
			return false;
		if ((f->tags == NULL && *tags != '\0') || (f->tags != NULL && strcmp(tags, f->tags)))
			smb_new_hfield_str(f, SMB_TAGS, tags);
	}
	if (!noyes(text[EditExtDescriptionQ]))
		editfileextdesc(f);
	if (dir_op(f->dir)) {
		char uploader[LEN_ALIAS + 1];
		SAFECOPY(uploader, f->from);
		bputs(text[EditUploader]);
		getstr(uploader, sizeof(uploader), K_EDIT | K_AUTODEL | K_TRIM);
		if (msgabort(true))
			return false;
		if (*uploader != '\0' || *f->from != '\0')
			smb_new_hfield_str(f, SMB_FILEUPLOADER, uploader);
		SAFEPRINTF(str, "%" PRIu64, f->cost);
		bputs(text[EditCreditValue]);
		getstr(str, 10, K_NUMBER | K_EDIT | K_AUTODEL);
		if (msgabort(true))
			return false;
		f->cost = atol(str);
		smb_new_hfield(f, SMB_COST, sizeof(f->cost), &f->cost);
		ultoa(f->hdr.times_downloaded, str, 10);
		bputs(text[EditTimesDownloaded]);
		getstr(str, 5, K_NUMBER | K_EDIT | K_AUTODEL);
		if (msgabort(true))
			return false;
		f->hdr.times_downloaded = atoi(str);
		if (msgabort(true))
			return false;
		inputnstime32((time32_t*)&f->hdr.when_imported.time);
	}
	int result;
	if (!updatefile(&cfg, f, &result)) {
		errormsg(WHERE, "updating file", f->name, result);
		return false;
	}
	return true;
}
