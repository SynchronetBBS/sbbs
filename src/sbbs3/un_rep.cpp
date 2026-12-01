/* Synchronet QWK replay (REP) packet unpacking routine */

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
#include "qwk.h"
#include "filedat.h"

/****************************************************************************/
/* Unpacks .REP packet, 'repfile' is the path and filename of the packet    */
/****************************************************************************/
bool sbbs_t::unpack_rep(char* repfile)
{
	char        str[MAX_PATH + 1], fname[MAX_PATH + 1];
	char        rep_fname[MAX_PATH + 1];
	char        msg_fname[MAX_PATH + 1];
	char        tmp[512];
	char        error[256];
	char        inbox[MAX_PATH + 1];
	char        block[QWK_BLOCK_LEN];
	int         file;
	int         i, j, k, lastsub = INVALID_SUB;
	uint        blocks;
	int         usernum;
	long        l, size;
	int         n;
	ulong       ex;
	ulong       tmsgs = 0;
	ulong       dupes = 0;
	ulong       errors = 0;
	node_t      node;
	FILE*       rep;
	DIR*        dir;
	DIRENT*     dirent;
	smbmsg_t    msg;
	str_list_t  headers = NULL;
	str_list_t  voting = NULL;
	link_list_t user_list = {0};
	msg_filters msg_filters{};
	const char* AttemptedToUploadREPpacket = "Attempted to upload REP packet";

	memset(&msg, 0, sizeof(msg));

	if (repfile != NULL) {
		delfiles(cfg.temp_dir, ALLFILES);
		SAFECOPY(rep_fname, repfile);
	} else
		SAFEPRINTF2(rep_fname, "%s%s.rep", cfg.temp_dir, cfg.sys_id);
	if (!fexistcase(rep_fname)) {
		if (online == ON_REMOTE) {
			bputs(text[QWKReplyNotReceived]);
			logline(LOG_NOTICE, "U!", AttemptedToUploadREPpacket);
		} else
			logline(LOG_NOTICE, nulstr, "REP file not received");
		return false;
	}
	byte_estimate_to_str(flength(rep_fname), tmp, sizeof tmp, 1024, 1);
	lprintf(LOG_INFO, "Unpacking QWK Reply Packet: %s (%s bytes)", rep_fname, tmp);
	long file_count = extract_files_from_archive(rep_fname
	                                             , /* outdir: */ cfg.temp_dir
	                                             , /* allowed_filename_chars: */ SAFEST_FILENAME_CHARS
	                                             , /* with_path: */ false
	                                             , /* overwrite: */ true
	                                             , /* max_files */ 1000
	                                             , /* file_list: */ NULL /* all files */
	                                             , /* recurse: */ false
	                                             , error, sizeof(error));
	if (file_count > 0) {
		lprintf(LOG_DEBUG, "libarchive extracted %lu files from %s", file_count, rep_fname);
	} else {
		if (*error)
			lprintf(LOG_NOTICE, "libarchive error (%s) extracting %s", error, rep_fname);
		for (k = 0; k < cfg.total_fextrs; k++)
			if (!stricmp(cfg.fextr[k]->ext, useron.tmpext) && chk_ar(cfg.fextr[k]->ar, &useron, &client))
				break;
		if (k >= cfg.total_fextrs) {
			lprintf(LOG_WARNING, "No extractable file type matching user's REP packet type: %s", useron.tmpext);
			return false;
		}
		ex = EX_STDOUT;
		if (online != ON_REMOTE)
			ex |= EX_OFFLINE;
		i = external(cmdstr(cfg.fextr[k]->cmd, rep_fname, ALLFILES, NULL, cfg.fextr[k]->ex_mode), ex | cfg.fextr[k]->ex_mode);
		if (i) {
			bputs(text[QWKExtractionFailed]);
			logline(LOG_NOTICE, "U!", AttemptedToUploadREPpacket);
			logline(LOG_NOTICE, nulstr, "Extraction failed");
			return false;
		}
	}
	SAFEPRINTF2(msg_fname, "%s%s.msg", cfg.temp_dir, cfg.sys_id);
	if (!fexistcase(msg_fname)) {
		bputs(text[QWKReplyNotReceived]);
		logline(LOG_NOTICE, "U!", AttemptedToUploadREPpacket);
		logline(LOG_NOTICE, nulstr, "MSG file not received");
		return false;
	}
	size = (long)flength(msg_fname);
	if (size < QWK_BLOCK_LEN || (size % QWK_BLOCK_LEN) != 0) {
		errormsg(WHERE, ERR_LEN, msg_fname, size);
		return false;
	}
	if ((rep = fnopen(&file, msg_fname, O_RDONLY)) == NULL) {
		errormsg(WHERE, ERR_OPEN, msg_fname, O_RDONLY);
		return false;
	}
	size = (long)filelength(file);

	SAFEPRINTF(fname, "%sHEADERS.DAT", cfg.temp_dir);
	if (fexistcase(fname)) {
		lprintf(LOG_DEBUG, "Reading %s", fname);
		FILE* fp;
		set_qwk_flag(QWK_HEADERS);
		if ((fp = fopen(fname, "r")) == NULL)
			errormsg(WHERE, ERR_OPEN, fname, 0);
		else {
			headers = iniReadFile(fp);
			fclose(fp);
		}
		remove(fname);
	}
	SAFEPRINTF(fname, "%sVOTING.DAT", cfg.temp_dir);
	if (fexistcase(fname)) {
		if (useron.rest & UREST_VOTE)
			bputs(text[R_Voting]);
		else {
			lprintf(LOG_DEBUG, "Reading %s", fname);
			FILE* fp;
			set_qwk_flag(QWK_VOTING);
			if ((fp = fopen(fname, "r")) == NULL)
				errormsg(WHERE, ERR_OPEN, fname, 0);
			else {
				voting = iniReadFile(fp);
				fclose(fp);
#ifdef _DEBUG
				for (uint u = 0; voting[u]; u++)
					lprintf(LOG_DEBUG, "VOTING.DAT: %s", voting[u]);
#endif
			}
		}
		remove(fname);
	}

	if (fread(block, QWK_BLOCK_LEN, 1, rep) != 1)
		errormsg(WHERE, ERR_READ, repfile, QWK_BLOCK_LEN);

	if (strnicmp((char *)block, cfg.sys_id, strlen(cfg.sys_id))) {
		iniFreeStringList(headers);
		iniFreeStringList(voting);
		fclose(rep);
		bputs(text[QWKReplyNotReceived]);
		logline(LOG_NOTICE, "U!", AttemptedToUploadREPpacket);
		logline(LOG_NOTICE, nulstr, "Incorrect QWK BBS ID");
		return false;
	}
	/********************/
	/* Process messages */
	/********************/
	if (online == ON_REMOTE) {
		logline("U+", "Uploaded REP packet");
		bputs(text[QWKUnpacking]);
	}

	msg_filters.ip_can = trashcan_list(&cfg, "ip");
	msg_filters.host_can = trashcan_list(&cfg, "host");
	msg_filters.subject_can = trashcan_list(&cfg, "subject");
	msg_filters.twit_list = list_of_twits(&cfg);
	str_list_t ip_silent_list = trashcan_list(&cfg, "ip-silent");
	strListMerge(&msg_filters.ip_can, ip_silent_list);
	free(ip_silent_list);

	now = time(NULL);
	for (l = QWK_BLOCK_LEN; l < size; l += blocks * QWK_BLOCK_LEN) {
		if (terminated) {
			bprintf("!Terminated");
			break;
		}

		term->lncntr = 0;                   /* defeat pause */
		if (fseek(rep, l, SEEK_SET) != 0) {
			errormsg(WHERE, ERR_SEEK, msg_fname, l);
			errors++;
			break;
		}
		if (fread(block, 1, QWK_BLOCK_LEN, rep) != QWK_BLOCK_LEN) {
			errormsg(WHERE, ERR_READ, msg_fname, (long)ftell(rep));
			errors++;
			break;
		}
		snprintf(tmp, sizeof tmp, "%.6s", block + 116);
		blocks = atoi(tmp);  /* i = number of blocks */
		long confnum = atol((char *)block + 1);
		if (blocks < 2) {
			if (block[0] == 'V' && blocks == 1 && voting != NULL) {  /* VOTING DATA */
				if (!qwk_voting(&voting, l, (useron.rest & UREST_QWK_NODE) ? NET_QWK : NET_NONE, /* QWKnet ID : */ useron.alias, confnum, msg_filters)) {
					lprintf(LOG_WARNING, "QWK vote failure, offset %ld of %s", l, getfname(msg_fname));
					errors++;
				}
				continue;
			}
			lprintf(LOG_WARNING
			        , "%s msg blocks less than 2 (read '%c' at offset %ld, '%s' at offset %ld)"
			        , getfname(msg_fname), block[0], l, tmp, l + 116);
			if (l > QWK_BLOCK_LEN)
				errors++;
			blocks = 1;
			continue;
		}

		if (!qwk_new_msg(confnum, &msg, block, /* offset: */ l, headers, /* parse_sender_hfields: */ useron.rest & UREST_QWK_NODE ? true:false)) {
			errors++;
			continue;
		}

		if (confnum == 0) {                      /* E-mail */
			if (msg.from == NULL)
				bprintf("E-mail to %s: %s\r\n", msg.to, msg.subj);
			else
				bprintf("E-mail from %s to %s\r\n", msg.from, msg.to);
			if (msg.to != NULL) {
				if (stricmp(msg.to, "NETMAIL") == 0) {  /* QWK to FidoNet NetMail */
					qwktonetmail(rep, block, NULL, 0);
					continue;
				}
				if (strchr(msg.to, '@')) {
					qwktonetmail(rep, block, msg.to, 0);
					continue;
				}
				if (!stricmp(msg.to, "SBBS")) {    /* to SBBS, config stuff */
					qwkcfgline(msg.subj, INVALID_SUB);
					continue;
				}
			}

			usernum = 0;
			if (msg.to != NULL) {
				usernum = atoi(msg.to);
				if (usernum > lastuser(&cfg))
					usernum = 0;
				if (!usernum)
					usernum = matchuser(&cfg, msg.to, TRUE /* sysop_alias */);
			}
			uint reason;
			// An unknown recipient is checked as no recipient (0): the per-day limit only
			if (!user_can_send_mail(&cfg, NET_NONE, usernum, /* count: */ 1, &useron
			                        , (useron_is_sysop() ? CANSEND_SYSOP : 0)
			                        | ((useron.rest & UREST_QWK_NODE) ? CANSEND_NO_LIMIT : 0), &reason)) {
				if (reason == R_Feedback)
					bprintf(text[R_Feedback], cfg.sys_op);
				else
					bputs(text[reason]);
				continue;
			}
			if (!usernum) {
				bputs(text[UnknownUser]);
				continue;
			}

			bool forwarded = false;
			if ((getusermisc(&cfg, usernum) & NETMAIL) && (cfg.sys_misc & SM_FWDTONET)) {
				getuserstr(&cfg, usernum, USER_NETMAIL, str, sizeof(str));
				off_t body = ftello(rep);
				uint  sent_today = useron.etoday;
				qwktonetmail(rep, block, str, 0);
				if (!(cfg.msg_misc & MM_FWDKEEP))
					continue;
				// qwktonetmail() counts (and announces) a message it sent
				forwarded = useron.etoday != sent_today;
				if (!forwarded)
					llprintf(LOG_NOTICE, "E!", "QWK e-mail to %s #%d not forwarded to %s: kept locally only"
					         , username(&cfg, usernum, tmp), usernum, str);
				fseeko(rep, body, SEEK_SET); // Keep a local copy too: import the body again
			}

			SAFEPRINTF(smb.file, "%smail", cfg.data_dir);
			smb.retry_time = cfg.smb_retry_time;

			if (lastsub != INVALID_SUB) {
				smb_close(&smb);
				lastsub = INVALID_SUB;
			}

			smb.subnum = INVALID_SUB;
			if ((k = smb_open(&smb)) != 0) {
				errormsg(WHERE, ERR_OPEN, smb.file, k, smb.last_error);
				errors++;
				continue;
			}

			if (!filelength(fileno(smb.shd_fp))) {
				smb.status.max_crcs = cfg.mail_maxcrcs;
				smb.status.max_msgs = 0;
				smb.status.max_age = cfg.mail_maxage;
				smb.status.attr = SMB_EMAIL;
				if ((k = smb_create(&smb)) != 0) {
					smb_close(&smb);
					errormsg(WHERE, ERR_CREATE, smb.file, k, smb.last_error);
					errors++;
					continue;
				}
			}

			if ((k = smb_locksmbhdr(&smb)) != 0) {
				smb_close(&smb);
				errormsg(WHERE, ERR_LOCK, smb.file, k, smb.last_error);
				errors++;
				continue;
			}

			if ((k = smb_getstatus(&smb)) != 0) {
				smb_close(&smb);
				errormsg(WHERE, ERR_READ, smb.file, k, smb.last_error);
				errors++;
				continue;
			}

			smb_unlocksmbhdr(&smb);

			bool dupe = false;
			if (qwk_import_msg(rep, block, blocks
			                   , /* fromhub: */ 0, &smb, /* touser: */ usernum, &msg, &dupe)) {
				if (!forwarded) { // a forwarded message was counted and announced when sent
					if (usernum == 1) {
						useron.fbacks = (uint)adjustuserval(&cfg, &useron, USER_FBACKS, 1);
						logon_fbacks++;
					}
					else {
						useron.emails = (uint)adjustuserval(&cfg, &useron, USER_EMAILS, 1);
						logon_emails++;
					}
					useron.etoday = (uint)adjustuserval(&cfg, &useron, USER_ETODAY, 1);
					bprintf(P_REMOTE, text[Emailed], username(&cfg, usernum, tmp), usernum);
				}
				llprintf("E+", "sent QWK e-mail to %s #%d"
				            , username(&cfg, usernum, tmp), usernum);
				if (cfg.node_num) {
					for (k = 1; k <= cfg.sys_nodes; k++) { /* Tell user, if online */
						getnodedat(k, &node);
						if (node.useron == usernum && !(node.misc & NODE_POFF)
						    && (node.status == NODE_INUSE
						        || node.status == NODE_QUIET)) {
							SAFEPRINTF2(str, text[EmailNodeMsg]
							            , cfg.node_num, msg.from);
							putnmsg(k, str);
							break;
						}
					}
				}
				if (cfg.node_num == 0 || k > cfg.sys_nodes) {
					SAFEPRINTF(str, text[UserSentYouMail], msg.from);
					putsmsg(usernum, str);
				}
				tmsgs++;
			} else {
				if (dupe)
					dupes++;
				else
					errors++;
			}
			smb_close(&smb);
		}    /* end of email */

		/**************************/
		else {  /* message on a sub-board */
			    /**************************/
			if ((n = resolve_qwkconf(confnum)) == INVALID_SUB) {
				bprintf(P_REMOTE, text[QWKInvalidConferenceN], confnum);
				llprintf(LOG_NOTICE, "P!", "Invalid QWK conference number %ld", confnum);
				errors++;
				continue;
			}

			/* if posting, add to new-scan config for QWKnet nodes automatically */
			if (useron.rest & UREST_QWK_NODE)
				subscan[n].cfg |= SUB_CFG_NSCAN;

			if (msg.to != NULL) {
				if (stricmp(msg.to, "SBBS") == 0) { /* to SBBS, config stuff */
					qwkcfgline(msg.subj, n);
					continue;
				}
			}

#if 0   /* This stuff isn't really necessary anymore */
			if (!SYSOP && cfg.sub[n]->misc & SUB_QNET) {   /* QWK Netted */
				sprintf(str, "%-25.25s", "DROP");         /* Drop from new-scan? */
				if (!strnicmp((char *)block + 71, str, 25))  /* don't allow post */
					continue;
				sprintf(str, "%-25.25s", "ADD");          /* Add to new-scan? */
				if (!strnicmp((char *)block + 71, str, 25))  /* don't allow post */
					continue;
			}
#endif

			if (useron.rest & UREST_QWK_NODE && !(cfg.sub[n]->misc & SUB_QNET)) {
				bputs(text[CantPostOnSub]);
				logline(LOG_NOTICE, "P!", "Attempted to post QWK message on non-QWKnet sub");
				continue;
			}

			uint reason = CantPostOnSub;
			if (!user_can_post(&cfg, n, &useron, &client, &reason)) {
				bputs(text[reason]);
				llprintf(LOG_NOTICE, "P!", "QWK Post not allowed, reason = %u (%s)", reason, text[reason]);
				continue;
			}

			if ((block[0] == '*' || block[0] == '+')
			    && !(cfg.sub[n]->misc & SUB_PRIV)) {
				bputs(text[PrivatePostsNotAllowed]);
				logline(LOG_NOTICE, "P!", "QWK Private post attempt");
				continue;
			}

			if (block[0] == '*' || block[0] == '+'           /* Private post */
			    || cfg.sub[n]->misc & SUB_PONLY) {
				if (msg.to == NULL || !msg.to[0]
				    || stricmp(msg.to, "All") == 0) {      /* to blank */
					bputs(text[NoToUser]);              /* or all */
					continue;
				}
			}

#if 0   /* This stuff isn't really necessary anymore */
			if (!SYSOP && !(useron.rest & UREST_QWK_NODE)) {
				sprintf(str, "%-25.25s", "SYSOP");
				if (!strnicmp((char *)block + 21, str, 25)) {
					sprintf(str, "%-25.25s", username(&cfg, 1, tmp));
					memcpy((char *)block + 21, str, 25);        /* change from sysop */
				}                                           /* to user name */
			}
#endif


			if (qwk_msg_filtered(&msg, msg_filters))
				continue;

			if (n != lastsub) {
				if (lastsub != INVALID_SUB)
					smb_close(&smb);
				lastsub = INVALID_SUB;
				SAFEPRINTF2(smb.file, "%s%s", cfg.sub[n]->data_dir, cfg.sub[n]->code);
				smb.retry_time = cfg.smb_retry_time;
				smb.subnum = n;
				if ((j = smb_open(&smb)) != 0) {
					errormsg(WHERE, ERR_OPEN, smb.file, j, smb.last_error);
					errors++;
					continue;
				}

				if (!filelength(fileno(smb.shd_fp))) {
					smb.status.max_crcs = cfg.sub[n]->maxcrcs;
					smb.status.max_msgs = cfg.sub[n]->maxmsgs;
					smb.status.max_age = cfg.sub[n]->maxage;
					smb.status.attr = cfg.sub[n]->misc & SUB_HYPER ? SMB_HYPERALLOC:0;
					if ((j = smb_create(&smb)) != 0) {
						smb_close(&smb);
						lastsub = INVALID_SUB;
						errormsg(WHERE, ERR_CREATE, smb.file, j, smb.last_error);
						errors++;
						continue;
					}
				}

				if ((j = smb_locksmbhdr(&smb)) != 0) {
					smb_close(&smb);
					lastsub = INVALID_SUB;
					errormsg(WHERE, ERR_LOCK, smb.file, j, smb.last_error);
					errors++;
					continue;
				}
				if ((j = smb_getstatus(&smb)) != 0) {
					smb_close(&smb);
					lastsub = INVALID_SUB;
					errormsg(WHERE, ERR_READ, smb.file, j, smb.last_error);
					errors++;
					continue;
				}
				smb_unlocksmbhdr(&smb);
				lastsub = n;
			}

			bool dupe = false;
			if (qwk_import_msg(rep, block, blocks
			                   , /* fromhub: */ 0, &smb, /* touser: */ 0, &msg, &dupe)) {
				logon_posts++;
				user_posted_msg(&cfg, &useron, 1);
				bprintf(P_REMOTE, text[Posted], cfg.grp[cfg.sub[n]->grp]->sname
				        , cfg.sub[n]->lname);
				llprintf("P+", "posted QWK message on %s %s"
				            , cfg.grp[cfg.sub[n]->grp]->sname, cfg.sub[n]->lname);
				signal_sub_sem(&cfg, n);
				int destuser = lookup_user(&cfg, &user_list, msg.to);
				if (destuser > 0) {
					SAFEPRINTF4(str, text[MsgPostedToYouVia]
					            , msg.from
					            , (useron.rest & UREST_QWK_NODE) ? useron.alias : "QWK"
					            , cfg.grp[cfg.sub[n]->grp]->sname, cfg.sub[n]->lname);
					putsmsg(destuser, str);
				}
				if (!(useron.rest & UREST_QWK_NODE)) {
					char topic[128];
					snprintf(topic, sizeof(topic), "post/%s", cfg.sub[n]->code);
					snprintf(str, sizeof(str), "%u\t%s\t%u\t%u\t%s\t%s"
					         , useron.number, useron.alias, useron.ptoday, useron.posts, msg.to, msg.subj);
					mqtt_pub_timestamped_msg(mqtt, TOPIC_BBS_ACTION, topic, time(NULL), str);
					user_event(EVENT_POST);
				}
				tmsgs++;
			} else {
				if (dupe)
					dupes++;
				else
					errors++;
			}
		}   /* end of public message */
	}

	qwk_handle_remaining_votes(&voting, (useron.rest & UREST_QWK_NODE) ? NET_QWK : NET_NONE, /* QWKnet ID : */ useron.alias);

	update_qwkroute(NULL);          /* Write ROUTE.DAT */

	smb_freemsgmem(&msg);

	iniFreeStringList(headers);
	iniFreeStringList(voting);

	strListFree(&msg_filters.ip_can);
	strListFree(&msg_filters.host_can);
	strListFree(&msg_filters.subject_can);
	strListFree(&msg_filters.twit_list);
	// user_list is zero-initialized; listFree only touches list->sem when
	// LINK_LIST_SEMAPHORE is set in flags (which it never is here).
	// coverity[FORWARD_NULL:SUPPRESS]
	listFree(&user_list);

	if (lastsub != INVALID_SUB)
		smb_close(&smb);
	fclose(rep);

	/* QWKE support */
	SAFEPRINTF(fname, "%sTODOOR.EXT", cfg.temp_dir);
	if (fexistcase(fname)) {
		set_qwk_flag(QWK_EXT);
		FILE* fp = fopen(fname, "r");
		char* p;
		if (fp != NULL) {
			while (!feof(fp)) {
				if (!fgets(str, sizeof(str) - 1, fp))
					break;
				if (strnicmp(str, "AREA ", 5) == 0) {
					p = str + 5;
					SKIP_WHITESPACE(p);
					if ((n = resolve_qwkconf(atoi(p))) != INVALID_SUB) {
						FIND_WHITESPACE(p);
						SKIP_WHITESPACE(p);
						if (strchr(p, 'D'))
							subscan[n].cfg &= ~SUB_CFG_NSCAN;
						else if (strchr(p, 'a') || strchr(p, 'g'))
							subscan[n].cfg |= SUB_CFG_NSCAN;
						else if (strchr(p, 'p'))
							subscan[n].cfg |= SUB_CFG_NSCAN | SUB_CFG_YSCAN;
					}
					continue;
				}
				if (strnicmp(str, "RESET ", 6) == 0) {
					p = str + 6;
					SKIP_WHITESPACE(p);
					if ((n = resolve_qwkconf(atoi(p))) != INVALID_SUB) {
						FIND_WHITESPACE(p);
						SKIP_WHITESPACE(p);
						/* If the [#ofmessages] is blank then the pointer should be set back to the start of the message base */
						if (*p == 0)
							subscan[n].ptr = 0;
						else {
							/* otherwise it should be set back [#ofmessages] back from the end of the message base. */
							uint32_t last = 0;
							getlastmsg(n, &last, /* time_t* */ NULL);
							l = last - atol(p);
							if (l < 0)
								l = 0;
							subscan[n].ptr = l;
						}
					}
				}
			}
			fclose(fp);
		}
	}

	if (useron.rest & UREST_QWK_NODE) {
		fremove(WHERE, msg_fname, /* log-all-errors: */ true);
		SAFEPRINTF(fname, "%sATTXREF.DAT", cfg.temp_dir);
		if (fexistcase(fname))
			remove(fname);

		dir = opendir(cfg.temp_dir);
		while (dir != NULL && (dirent = readdir(dir)) != NULL) {               /* Extra files */
			// Move files
			SAFEPRINTF2(str, "%s%s", cfg.temp_dir, dirent->d_name);
			if (isdir(str))
				continue;
			if (stricmp(dirent->d_name, getfname(msg_fname)) == 0)
				continue;

			if (::trashcan(&cfg, dirent->d_name, "file")) {
				lprintf(LOG_NOTICE, "Ignored blocked filename: %s", dirent->d_name);
				continue;
			}

			// Create directory if necessary
			SAFEPRINTF2(inbox, "%sqnet/%s.in", cfg.data_dir, useron.alias);
			if (mkpath(inbox) != 0)
				errormsg(WHERE, ERR_CREATE, inbox, 0);

			SAFEPRINTF2(fname, "%s/%s", inbox, dirent->d_name);
			mv(str, fname, 1);
			SAFEPRINTF2(str, text[ReceivedFileViaQWK], dirent->d_name, useron.alias);
			putsmsg(1, str);
			lprintf(LOG_NOTICE, "Received file: %s", dirent->d_name);
		}
		if (dir != NULL)
			closedir(dir);
		SAFEPRINTF(fname, "%sqnet-rep.now", cfg.data_dir);
		ftouch(fname);
	}

	if (online == ON_REMOTE) {
		bputs(text[QWKUnpacked]);
		term->newline();
		/**********************************************/
		/* Hang-up now if that's what the user wanted */
		/**********************************************/
		autohangup();
	} else
		lprintf(LOG_INFO, "Unpacking completed: %s (%lu msgs, %lu errors, %lu dupes)", rep_fname, tmsgs, errors, dupes);

	return errors == 0;
}
