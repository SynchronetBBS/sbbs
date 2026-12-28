/* Synchronet file download routines */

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
#include "telnet.h"
#include "filedat.h"

/****************************************************************************/
/* Call this function *AFTER* a file has been successfully downloaded		*/
/* Updates downloader, uploader and downloaded file data                    */
/* Must have offset, dir and name fields filled prior to call.              */
/****************************************************************************/
void sbbs_t::downloadedfile(file_t* f, time_t elapsed)
{
	off_t length;

	length = getfilesize(&cfg, f);
	if (length > 0 && !(cfg.dir[f->dir]->misc & DIR_NOSTAT)) {
		logon_dlb += length;  /* Update 'this call' stats */
		logon_dls++;
	}
	show_xfer_result(f, length, /* upload: */ false, elapsed);
	llprintf("D-", "downloaded %s (%" PRId64 " bytes) from %s %s"
	         , f->name
	         , length
	         , cfg.lib[cfg.dir[f->dir]->lib]->sname
	         , cfg.dir[f->dir]->sname);

	if (!user_downloaded_file(&cfg, &useron, &client, f->dir, f->name, length))
		errormsg(WHERE, "updating file", f->name, 0);
	mqtt_file_download(mqtt, &useron, f->dir, f->name, length, &client);

	user_event(EVENT_DOWNLOAD);
}

/****************************************************************************/
/* Display the "sent" or "received" line for a completed file transfer,		*/
/* with its duration and rate when known (elapsed >= 0)						*/
/****************************************************************************/
void sbbs_t::show_xfer_result(file_t* f, off_t bytes, bool upload, time_t elapsed)
{
	file_t* saved_file = current_file;

	xfer_bytes = bytes;
	xfer_elapsed = elapsed;
	current_file = f;
	if (elapsed >= 0)
		bputs(text[upload ? FileReceivedIn : FileSentIn]);
	else {
		char tmp[32];
		bprintf(text[upload ? FileNBytesReceived : FileNBytesSent], f->name, u64toac(bytes, tmp));
	}
	current_file = saved_file;
}

/****************************************************************************/
/* This function is to be called when a file is successfully downloaded,	*/
/* to re-calculate and store the user's download through-put (in CPS).		*/
/****************************************************************************/
void sbbs_t::downloadedbytes(off_t size, time_t elapsed)
{
	if (elapsed <= 1)
		cur_cps = (uint)size;
	else
		cur_cps = (uint)(size / elapsed);
	putuserdec32(useron.number, USER_DLCPS, cur_cps);
}

/****************************************************************************/
/* This function is called when a file is unsuccessfully downloaded.        */
/* It logs the transfer time and checks for possible leech protocol use.    */
/****************************************************************************/
void sbbs_t::notdownloaded(off_t size, time_t elapsed)
{
	char tmp2[256];
	char tmp[512];

	llprintf(nulstr, "Estimated Time: %s  Transfer Time: %s"
	            , sectostr(cur_cps ? (uint)(size / cur_cps) : 0, tmp)
	            , sectostr((uint)(elapsed), tmp2));
	if (cfg.leech_pct && cur_cps                 /* leech detection */
	    && elapsed >= cfg.leech_sec
	    && elapsed >= (double)(size / cur_cps) * (double)cfg.leech_pct / 100.0) {
		lprintf(LOG_ERR, "Possible use of leech protocol (leech=%u  downloads=%u)"
		        , useron.leech + 1, useron.dls);
		useron.leech = (uchar)adjustuserval(&cfg, &useron, USER_LEECH, 1);
	}
}

const char* sbbs_t::protcmdline(prot_t* prot, enum XFER_TYPE type)
{
	switch (type) {
		case XFER_UPLOAD:
			return prot->ulcmd;
		case XFER_DOWNLOAD:
			return prot->dlcmd;
		case XFER_BATCH_UPLOAD:
			return prot->batulcmd;
		case XFER_BATCH_DOWNLOAD:
			return prot->batdlcmd;
	}

	return "invalid transfer type";
}

void sbbs_t::data_transfer_begin(uchar& local_binary_tx, uchar& remote_binary_tx)
{
	sys_status |= SS_FILEXFER;    /* disable spy during file xfer */
	local_binary_tx = telnet_local_option[TELNET_BINARY_TX];
	remote_binary_tx = telnet_remote_option[TELNET_BINARY_TX];
	/* enable telnet binary transmission in both directions */
	request_telnet_opt(TELNET_DO, TELNET_BINARY_TX);
	request_telnet_opt(TELNET_WILL, TELNET_BINARY_TX);
	console |= CON_RAW_IN;
}

void sbbs_t::data_transfer_end(uchar local_binary_tx, uchar remote_binary_tx)
{
	sys_status &= ~SS_FILEXFER;
	/* Restore each direction's saved state, 0 (never negotiated) being Text/NVT mode (#1534) */
	request_telnet_opt(local_binary_tx == TELNET_DO ? TELNET_WILL : TELNET_WONT, TELNET_BINARY_TX);
	request_telnet_opt(remote_binary_tx == TELNET_WILL ? TELNET_DO : TELNET_DONT, TELNET_BINARY_TX);
	console &= ~CON_RAW_IN;
}

/****************************************************************************/
/* Handles start and stop routines for transfer protocols                   */
/****************************************************************************/
int sbbs_t::protocol(prot_t* prot, enum XFER_TYPE type
                     , const char *fpath, const char *fspec, bool cd, bool autohangup, time_t* elapsed)
{
	char  protlog[256], *p;
	char* cmdline;
	char  msg[256];
	int   i;
	long  ex_mode;
	FILE* stream;

	SAFECOPY(xfer_prot, prot->name);
	SAFEPRINTF(protlog, "%sPROTOCOL.LOG", cfg.node_dir);
	remove(protlog);                        /* Deletes the protocol log */
	autohang = false;
	if (autohangup) {
		if (useron.misc & AUTOHANG)
			autohang = true;
		else if (text[HangUpAfterXferQ][0])
			autohang = yesno(text[HangUpAfterXferQ]);
	}
	if (sys_status & SS_ABORT || !online) {    /* if ctrl-c or hangup */
		return -1;
	}
	bprintf(text[StartXferNow], prot->name);
	if (cd)
		p = cfg.temp_dir;
	else
		p = NULL;

	ex_mode = EX_BIN;
	if (prot->misc & PROT_NATIVE)
		ex_mode |= EX_NATIVE;
#ifdef __unix__     /* file xfer progs may use stdio on Unix */
	if (!(prot->misc & PROT_SOCKET))
		ex_mode |= EX_STDIO;
#endif

	cmdline = cmdstr(protcmdline(prot, type), fpath, fspec, NULL, ex_mode);
	SAFEPRINTF(msg, "Transferring %s", cmdline);
	spymsg(msg);
	uchar  local_binary_tx, remote_binary_tx;
	data_transfer_begin(local_binary_tx, remote_binary_tx);
	time_t start = time(NULL);
	i = external(cmdline, ex_mode, p);
	time_t end = time(NULL);
	data_transfer_end(local_binary_tx, remote_binary_tx);

	// Save DSZLOG to logfile
	if ((stream = fnopen(NULL, protlog, O_RDONLY)) != NULL) {
		while (!feof(stream) && !ferror(stream)) {
			if (!fgets(protlog, sizeof(protlog), stream))
				break;
			truncsp(protlog);
			logline(LOG_DEBUG, nulstr, protlog);
		}
		fclose(stream);
	}

	if (!autohang) {
		int top = keybuftop;
		rioctl(IOFI);       // flush what's left of the protocol
		term->find_cursor();
		keybuftop = top;    // and any more of it received while waiting for the reply
	}
	term->newline();
	if (autohang)
		sys_status |= SS_PAUSEOFF;           /* Pause off after download */
	if (elapsed != nullptr) {
		*elapsed = end - start;
		if (*elapsed < 0)
			*elapsed = 0;
	}
	return i;
}

/****************************************************************************/
/* Invokes the timed auto-hangup after transfer routine                     */
/****************************************************************************/
void sbbs_t::autohangup()
{
	int  a, c;
	char k;
	char tmp[512];

	if (online != ON_REMOTE)
		return;
	sync();
	sys_status &= ~SS_PAUSEOFF;       /* turn pause back on */
	rioctl(IOFI);
	if (!autohang)
		return;
	reset_pause();
	bputs(text[Disconnecting]);
	attr(GREEN);
	outchar('[');
	for (c = 9, a = 0; c > -1 && online && !a; c--) {
		checkline();
		attr(LIGHTGRAY | HIGH);
		bputs(ultoa(c, tmp, 10));
		attr(GREEN);
		outchar(']');
		while ((k = inkey(K_NONE, DELAY_AUTOHG)) != 0 && online) {
			if (TO_UPPERCASE(k) == 'H') {
				c = 0;
				break;
			}
			if (TO_UPPERCASE(k) == 'A') {
				a = 1;
				break;
			}
		}
		if (!a) {
			outchar(BS);
			outchar(BS);
		}
	}
	if (c == -1) {
		bputs(text[Disconnected]);
		hangup();
	}
	else
		term->newline();
}

bool sbbs_t::checkdszlog(const char* fpath)
{
	char  path[MAX_PATH + 1];
	char  rpath[MAX_PATH + 1];
	char  str[MAX_PATH + 128];
	char* p;
	char  code;
	ulong bytes;
	FILE* fp;
	bool  success = false;

	SAFEPRINTF(path, "%sPROTOCOL.LOG", cfg.node_dir);
	if ((fp = fopen(path, "r")) == NULL)
		return false;

	SAFECOPY(rpath, fpath);
	fexistcase(rpath);

	while (!ferror(fp)) {
		if (!fgets(str, sizeof(str), fp))
			break;
		if ((p = strrchr(str, ' ')) != NULL)
			*p = 0; /* we don't care about no stinking serial number */
		p = str;
		code = *p;
		FIND_WHITESPACE(p); // Skip code
		SKIP_WHITESPACE(p);
		bytes = strtoul(p, NULL, 10);
		FIND_WHITESPACE(p); // Skip bytes
		SKIP_WHITESPACE(p);
		FIND_WHITESPACE(p); // Skip DTE rate
		SKIP_WHITESPACE(p);
		FIND_WHITESPACE(p); // Skip "bps" rate
		SKIP_WHITESPACE(p);
		FIND_WHITESPACE(p); // Skip CPS
		SKIP_WHITESPACE(p);
		FIND_WHITESPACE(p); // Skip "cps"
		SKIP_WHITESPACE(p);
		FIND_WHITESPACE(p); // Skip errors
		SKIP_WHITESPACE(p);
		FIND_WHITESPACE(p); // Skip "errors"
		SKIP_WHITESPACE(p);
		FIND_WHITESPACE(p); // Skip flows
		SKIP_WHITESPACE(p);
		FIND_WHITESPACE(p); // Skip block size
		SKIP_WHITESPACE(p);
		p = getfname(p);  /* DSZ stores fullpath, BiModem doesn't */
		if (stricmp(p, getfname(fpath)) == 0 || stricmp(p, getfname(rpath)) == 0) {
			/* E for Error or L for Lost Carrier or s for Skipped */
			/* or only sent 0 bytes! */
			if (code != 'E' && code != 'L' && code != 's' && bytes != 0)
				success = true;
			break;
		}
	}
	fclose(fp);
	return success;
}


/****************************************************************************/
/* Checks dsz compatible log file for errors in transfer                    */
/* Returns 1 if the file in the struct file_t was successfully transfered   */
/****************************************************************************/
bool sbbs_t::checkprotresult(prot_t* prot, int error, const char* fpath)
{
	bool success;

	if (prot->misc & PROT_DSZLOG)
		success = checkdszlog(fpath);
	else
		success = (error == 0);

	if (!success)
		bprintf(text[FileNotSent], getfname(fpath));

	return success;
}

bool sbbs_t::checkprotresult(prot_t* prot, int error, file_t* f)
{
	char str[512];
	char tmp[128];
	char fpath[MAX_PATH + 1];

	getfilepath(&cfg, f, fpath);
	if (!checkprotresult(prot, error, fpath)) {
		if (f->dir >= 0 && f->dir < cfg.total_dirs)
			SAFEPRINTF4(str, "attempted to download %s (%s) from %s %s"
			            , f->name, ultoac((ulong)f->size, tmp)
			            , cfg.lib[cfg.dir[f->dir]->lib]->sname, cfg.dir[f->dir]->sname);
		else if (f->dir == cfg.total_dirs)
			SAFECOPY(str, "attempted to download QWK packet");
		else if (f->dir == cfg.total_dirs + 1)
			SAFEPRINTF(str, "attempted to download attached file: %s"
			           , f->name);
		else
			SAFEPRINTF2(str, "attempted to download file (%s) from unknown dir: %ld"
			            , f->name, (long)f->dir);
		logline(LOG_NOTICE, "D!", str);
		return false;
	}
	return true;
}


/************************************************************************/
/* Wait (for a limited period of time) for sequential dev to become 	*/
/* available for file retrieval 										*/
/************************************************************************/
void sbbs_t::seqwait(uint devnum)
{
	char   loop = 0;
	int    i;
	time_t start;
	node_t node;

	if (!devnum)
		return;
	for (start = now = time(NULL); online && now - start < 90; now = time(NULL)) {
		if (msgabort())              /* max wait ^^^^ sec */
			break;
		getnodedat(cfg.node_num, &thisnode, true);    /* open and lock this record */
		for (i = 1; i <= cfg.sys_nodes; i++) {
			if (i == cfg.node_num)
				continue;
			if (getnodedat(i, &node, true)) {
				if ((node.status == NODE_INUSE || node.status == NODE_QUIET)
				    && node.action == NODE_RFSD && node.aux == devnum) {
					putnodedat(i, &node);
					break;
				}
				putnodedat(i, &node);
			}
		}
		if (i > cfg.sys_nodes) {
			thisnode.action = NODE_RFSD;
			thisnode.aux = devnum;
			putnodedat(cfg.node_num, &thisnode); /* write devnum, unlock, and ret */
			return;
		}
		putnodedat(cfg.node_num, &thisnode);
		if (!loop)
			bprintf(text[WaitingForDeviceN], devnum);
		loop = 1;
		mswait(100);
	}

}

bool sbbs_t::sendfile(char* fname, char prot, const char* desc, bool autohang)
{
	char keys[128];
	char ch;
	int  i;
	int  error;
	bool result;

	i = protnum(prot, XFER_DOWNLOAD);
	if (i >= cfg.total_prots) {
		cmd_keys_scope keys_scope(this, nullptr);
		xfer_prot_menu(XFER_DOWNLOAD, &useron, keys, sizeof keys);
		add_quit_key(keys, sizeof keys);
		mnemonics(text[ProtocolOrQuit]);
		ch = (char)getkeys(keys, 0);

		if (is_quit_key(ch) || sys_status & SS_ABORT)
			return false;
		i = protnum(ch, XFER_DOWNLOAD);
		if (i >= cfg.total_prots)
			return false;
	}
	time_t elapsed = 0;
	error = protocol(cfg.prot[i], XFER_DOWNLOAD, fname, fname, false, autohang, &elapsed);

	// A wildcard path is expanded by some protocol drivers (e.g. DSZ, or a shell): #250
	glob_t g = {};
	bool   globbed = false;
	if (flength(fname) < 0 && strcspn(fname, "*?") != strlen(fname)) {
		glob(fname, 0, NULL, &g);
		globbed = true;
	}
	bool   expanded = globbed && g.gl_pathc > 0;
	size_t count = expanded ? g.gl_pathc : 1;
	size_t sent = 0;
	off_t  total = 0;
	bool   dszlog = (cfg.prot[i]->misc & PROT_DSZLOG) != 0;
	if (dszlog || error == 0) {
		for (size_t n = 0; n < count; ++n) {
			const char* path = expanded ? g.gl_pathv[n] : fname;
			if (dszlog && !checkdszlog(path)) {
				if (count > 1) {
					bprintf(text[FileNotSent], getfname(path));
					llprintf(LOG_NOTICE, "D!", "attempted to download %s: %s", desc == NULL ? "file" : desc, path);
				}
				continue;
			}
			off_t length = flength(path);
			if (length < 0)
				length = 0;
			logon_dlb += length;    /* Update stats */
			logon_dls++;
			useron.dls = (uint)adjustuserval(&cfg, &useron, USER_DLS, 1);
			useron.dlb = (uint32_t)adjustuserval(&cfg, &useron, USER_DLB, length);
			// The protocol's elapsed time covers every file sent, not just this one
			time_t file_elapsed = (count > 1) ? -1 : elapsed;
			if (current_file != nullptr && strcmp(current_file->name, getfname(path)) == 0)
				show_xfer_result(current_file, length, /* upload: */ false, file_elapsed);
			else {
				file_t f = {{}};
				f.name = getfname(path);
				f.dir = INVALID_DIR;
				f.size = length;
				show_xfer_result(&f, length, /* upload: */ false, file_elapsed);
			}
			char bytes[32];
			llprintf("D-", "downloaded %s: %s (%s bytes)"
			         , desc == NULL ? "file" : desc, path, u64toac(length, bytes));
			total += length;
			sent++;
		}
	}
	if (globbed)
		globfree(&g);

	result = (sent > 0 && sent == count);
	if (sent > 0)
		downloadedbytes(total, elapsed);
	if (result)
		autohangup();
	else if (sent == 0) {
		bprintf(text[FileNotSent], getfname(fname));
		llprintf(LOG_NOTICE, "D!", "attempted to download %s: %s", desc == NULL ? "file" : desc, fname);
	}
	return result;
}

// contains some copy/pasta from downloadedfile()
bool sbbs_t::sendfile(file_t* f, char prot, bool autohang)
{
	char path[MAX_PATH + 1];
	char str[256];

	SAFEPRINTF2(str, "from %s %s"
	            , cfg.lib[cfg.dir[f->dir]->lib]->sname
	            , cfg.dir[f->dir]->sname);
	current_file = f;
	bool result = sendfile(getfilepath(&cfg, f, path), prot, str, autohang);
	current_file = nullptr;
	if (result == true) {
		if (cfg.dir[f->dir]->misc & DIR_TFREE && cur_cps)
			starttime += f->size / (ulong)cur_cps;
		off_t length = getfilesize(&cfg, f);
		if (length > 0 && !(cfg.dir[f->dir]->misc & DIR_NOSTAT)) {
			logon_dlb += length;  /* Update 'this call' stats */
			logon_dls++;
		}
		if (!user_downloaded_file(&cfg, &useron, &client, f->dir, f->name, length))
			errormsg(WHERE, "updating file", f->name, 0);
		user_event(EVENT_DOWNLOAD);
	}
	return result;
}
