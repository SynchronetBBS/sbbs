/* Synchronet file contents display routines */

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
/* Views file with:                                                         */
/* (B)atch download, (V)iew file (E)xtended info, (Q)uit, or [Next]:        */
/* Directory operators (and those exempt from the remove-files restriction) */
/* may also (M)ove or (R)emove the file.                                    */
/* call with ext=1 for default to extended info, or 0 for file view         */
/* Returns -1 for Batch, 1 for Next, -2 for Previous, or 0 for Quit         */
/****************************************************************************/
int sbbs_t::viewfile(file_t* f, bool ext, const char* search)
{
	char ch, str[256];

	curdirnum = f->dir;   /* for ARS */
	bool can_edit = dir_op(f->dir) || useron.exempt & UEXEMPT_REMOVE_FILES || stricmp(f->from, useron.alias) == 0;
	bool can_remove = !(useron.rest & UREST_REMOVE_FILES)
	                  && (dir_op(f->dir) || useron.exempt & UEXEMPT_REMOVE_FILES);
	while (online) {
		clearabort();
		SAFEPRINTF(str, text[FileInfoPrompt], f->name);
		if (ext) {
			showfileinfo(f, /* show_extdesc: */ true, search);
			if (can_remove)
				SAFEPRINTF(str, text[FileInfoOpPrompt], f->name);
			else if (can_edit)
				SAFEPRINTF(str, text[FileInfoEditPrompt], f->name);
		} else
			viewfilecontents(f);
		sync();
		mnemonics(str);
		SAFECOPY(str, "BEVQPN\b-\r");
		if (can_edit)
			SAFECAT(str, "D");
		if (can_remove)
			SAFECAT(str, "MR");
		ch = (char)getkeys(str, 0);
		if (ch == 'Q' || sys_status & SS_ABORT)
			return 0;
		switch (ch) {
			case 'B':
				addtobatdl(f);
				term->newline();
				return -1;
			case 'D':
				editfiledesc(f);
				continue;
			case 'M':
			case 'R':
				if (!removemovefile(f, ch == 'R'))
					continue;
				return 1;
			case 'E':
				if (ext && can_edit) {
					if (!editfiledesc(f))
						continue;
					editfileinfo(f);
				} else
					ext = true;
				continue;
			case 'V':
				ext = false;
				continue;
			case 'P':
			case '\b':
			case '-':
				return -2;
			case 'N':
			case CR:
				return 1;
		}
	}
	return 0;
}

/****************************************************************************/
/* Removes (do_remove) or prompts for a destination directory and moves    */
/* (!do_remove) the file f. The caller has checked the user's access.      */
/* Returns false if cancelled or failed, true if the file was removed/moved */
/****************************************************************************/
bool sbbs_t::removemovefile(file_t* f, bool do_remove)
{
	char   path[MAX_PATH + 1];
	bool   remfile = true;
	bool   remcdt = true;
	size_t ml = 0, md = 0;

	if (do_remove) {
		if (noyes(text[RemoveFileQ]))
			return false;
		if (dir_op(f->dir)) {
			remfile = !noyes(text[DeleteFileQ]);
			remcdt = !noyes(text[RemoveCreditsQ]);
		}
	} else {
		term->newline();
		for (int i = 0; i < usrlibs; i++)
			bprintf(text[MoveToLibLstFmt], i + 1, cfg.lib[usrlib[i]]->lname);
		sync();
		bprintf(text[MoveToLibPrompt], cfg.dir[f->dir]->lib + 1);
		int n = getnum(usrlibs);
		if (n < 0)
			return false;
		ml = n ? n - 1 : cfg.dir[f->dir]->lib;
		term->newline();
		for (int i = 0; i < usrdirs[ml]; i++)
			bprintf(text[MoveToDirLstFmt], i + 1, cfg.dir[usrdir[ml][i]]->lname);
		sync();
		bprintf(text[MoveToDirPrompt], usrdirs[ml]);
		n = getnum(usrdirs[ml]);
		if (n < 0)
			return false;
		md = n ? n - 1 : usrdirs[ml] - 1;
		term->newline();
	}

	smb_t smb{};
	if (!smb_init_dir(&cfg, &smb, f->dir))
		return false;
	if (smb_open_dir(&cfg, &smb, f->dir) != SMB_SUCCESS)
		return false;
	bool result = false;
	if (do_remove) {
		if (removefile(&smb, f)) {
			if (remfile) {
				getfilepath(&cfg, f, path);
				if (remove(path) != 0 && fexist(path))
					errormsg(WHERE, ERR_REMOVE, path);
			}
			if (f->cost > 0 && remcdt)
				removefcdt(f);
			result = true;
		}
	} else
		result = movefile(&smb, f, usrdir[ml][md]);
	smb_close(&smb);
	return result;
}

/****************************************************************************/
/* Returns the index of the first file viewer for 'path' that the user may  */
/* use (with the current directory's ARS), or -1 if there is none           */
/****************************************************************************/
int sbbs_t::find_fview(const char* path)
{
	for (int i = 0; i < cfg.total_fviews; i++) {
		if (file_type_match(path, cfg.fview[i]->ext) && chk_ar(cfg.fview[i]->ar, &useron, &client))
			return i;
	}
	return -1;
}

/*****************************************************************************/
/*****************************************************************************/
bool sbbs_t::viewfile(const char* inpath)
{
	char path[MAX_PATH + 1];
	int  i;

	SAFECOPY(path, inpath);
	if (!fexistcase(path)) {
		bputs(text[FileNotFound]);
		return false;
	}
	if ((i = find_fview(path)) < 0) {
		bprintf(text[NonviewableFile], getfname(path));
		return false;
	}
	fview_t* fview = cfg.fview[i];
	term->cond_newline(); // e.g. after the "[Next]" prompt: a viewer's output starts on its own line
	if ((i = external(cmdstr(fview->cmd, path, path, NULL, fview->ex_mode), fview->ex_mode)) != 0) {
		errormsg(WHERE, ERR_EXEC, cmdstr_output, i);    /* must have EX_SH to ^C */
		return false;
	}
	return true;
}

/****************************************************************************/
/****************************************************************************/
bool sbbs_t::viewfilecontents(file_t* f)
{
	char path[MAX_PATH + 1];

	getfilepath(&cfg, f, path);
	// The user just sees "File not found": the missing file is the sysop's to fix
	if (!fexistcase(path))
		lprintf(LOG_WARNING, "File (%s) in directory (%s) not found: %s", f->name
		        , dirnum_is_valid(f->dir) ? cfg.dir[f->dir]->code : "?", path);
	uint savedir = curdirnum;
	curdirnum = f->dir; /* for ARS */
	bool result = viewfile(path);
	curdirnum = savedir;
	return result;
}

/****************************************************************************/
/* Whether viewfilecontents() would display the file: it exists and a file  */
/* viewer for it is available to the user. Displays nothing.                */
/****************************************************************************/
bool sbbs_t::can_view_file(file_t* f)
{
	char path[MAX_PATH + 1];

	getfilepath(&cfg, f, path);
	if (!fexistcase(path))
		return false;
	uint savedir = curdirnum;
	curdirnum = f->dir; /* for ARS */
	bool result = find_fview(path) >= 0;
	curdirnum = savedir;
	return result;
}
