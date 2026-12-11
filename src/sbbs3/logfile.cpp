/* Synchronet log file routines */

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

#include <string>
#include <vector>
#include "sbbs.h"
#include "mqtt.h"
#include "filedat.h"
#include "git_branch.h"
#include "git_hash.h"

const char* log_line_ending = "\r\n";

extern "C" bool hacklog(scfg_t* cfg, struct mqtt* mqtt, const char* prot, const char* user, const char* text, const char* host, union xp_sockaddr* addr)
{
	char   tstr[64];
	char   fname[MAX_PATH + 1];
	FILE*  fp;
	char   ip[INET6_ADDRSTRLEN];
	time_t now = time(NULL);

	SAFEPRINTF(fname, "%shack.log", cfg->logs_dir);

	if ((fp = fopenlog(cfg, fname, /* shareable: */false)) == NULL)
		return false;

	inet_addrtop(addr, ip, sizeof(ip));
	fprintf(fp, "SUSPECTED %s HACK ATTEMPT for user '%s' on %.24s%sUsing port %u at %s [%s]%s"
	        , prot
	        , user
	        , timestr(cfg, (time32_t)now, tstr)
	        , log_line_ending
	        , inet_addrport(addr)
	        , host
	        , ip
	        , log_line_ending
	        );
	if (text != NULL)
		fprintf(fp, "Details: %s%s", text, log_line_ending);
	fputs(log_line_ending, fp);
	fcloselog(fp);

	if (mqtt != NULL) {
		char topic[128];
		char str[1024];
		if (text == NULL)
			text = "";
		snprintf(str, sizeof(str), "%s\t%u\t%s\t%s\t%s", user, inet_addrport(addr), host, ip, text);
		snprintf(topic, sizeof(topic), "hack/%s", prot);
		strlwr(topic);
		mqtt_pub_timestamped_msg(mqtt, TOPIC_BBS_ACTION, topic, now, str);
	}

	return true;
}

bool sbbs_t::hacklog(const char* prot, const char* text)
{
	return ::hacklog(&cfg, mqtt, prot, useron.alias, text, client_name, &client_addr);
}

extern "C" bool spamlog(scfg_t* cfg, struct mqtt* mqtt, const char* prot, const char* action
                        , const char* reason, const char* host, const char* ip_addr
                        , const char* to, const char* from)
{
	char   to_user[256];
	char   tstr[64];
	char   fname[MAX_PATH + 1];
	FILE*  fp;
	time_t now = time(NULL);

	SAFEPRINTF(fname, "%sspam.log", cfg->logs_dir);

	if ((fp = fopenlog(cfg, fname, /* shareable: */false)) == NULL)
		return false;

	if (to == NULL)
		to_user[0] = 0;
	else
		SAFEPRINTF(to_user, "to: %.128s", to);

	if (from == NULL)
		from = host;

	fprintf(fp, "SUSPECTED %s SPAM %s on %.24s%sHost: %s [%s]%sFrom: %.128s %s%s"
	        , prot
	        , action
	        , timestr(cfg, (time32_t)now, tstr)
	        , log_line_ending
	        , host
	        , ip_addr
	        , log_line_ending
	        , from
	        , to_user
	        , log_line_ending
	        );
	if (reason != NULL)
		fprintf(fp, "Reason: %s%s", reason, log_line_ending);
	fputs(log_line_ending, fp);
	fcloselog(fp);

	if (mqtt != NULL) {
		char str[1024];
		char topic[128];
		if (reason == NULL)
			reason = (char*)"";
		snprintf(str, sizeof(str), "%s\t%s\t%s\t%s\t%s\t%s", prot, host, ip_addr, from, to_user, reason);
		snprintf(topic, sizeof(topic), "spam/%s", action);
		strlwr(topic);
		mqtt_pub_timestamped_msg(mqtt, TOPIC_BBS_ACTION, topic, now, str);
	}

	return true;
}

extern "C" int errorlog(scfg_t* cfg, struct mqtt* mqtt, int level, const char* host, const char* text)
{
	FILE*  fp;
	char   buf[128];
	char   path[MAX_PATH + 1];
	time_t now = time(NULL);

	if (host == NULL)
		host = "";

	SAFEPRINTF(path, "%serror.log", cfg->logs_dir);
	if ((fp = fopenlog(cfg, path, /* shareable: */false)) == NULL)
		return -1;
	fprintf(fp, "%.24s %s/%s %s%s%s%s%s"
	        , ctime_r(&now, buf)
	        , GIT_BRANCH
	        , GIT_HASH
	        , host
	        , log_line_ending
	        , text
	        , log_line_ending
	        , log_line_ending
	        );
	fcloselog(fp);
	if (cfg->erruser && level <= cfg->errlevel) {
		char subject[128];
		SAFEPRINTF2(subject, "%s %sERROR occurred", host, level <= LOG_CRIT ? "CRITICAL " : "");
		notify(cfg, cfg->erruser, subject, /* strip_ctrl: */false, text, /* replyto */NULL);
	}
	mqtt_errormsg(mqtt, level, text);

	return 0;
}

void sbbs_t::logentry(const char *code, const char *entry)
{
	char str[512];

	now = time(NULL);
	SAFEPRINTF4(str, "Node %2d  %s%s   %s", cfg.node_num, timestr(now), log_line_ending, entry);
	logline(code, str);
}

/****************************************************************************/
/* Writes 'str' verbatim into node.log 										*/
/****************************************************************************/
void sbbs_t::log(const char *str)
{
	if (logfile_fp == NULL || online == ON_LOCAL)
		return;
	if (logcol >= 78 || (logcol > 1 && (78 - logcol) < strlen(str))) {
		fputs(log_line_ending, logfile_fp);
		logcol = 1;
	}
	if (logcol == 1) {
		fputs("   ", logfile_fp);
		logcol = 4;
	}
	fputs(str, logfile_fp);
	if (*lastchar(str) == LF) {
		logcol = 1;
		fflush(logfile_fp);
	}
	else
		logcol += strlen(str);
}

/****************************************************************************/
/* Writes 'str' on it's own line in node.log (using LOG_INFO level)			*/
/****************************************************************************/
void sbbs_t::logline(const char *code, const char *str)
{
	logline(LOG_INFO, code, str);
}

/****************************************************************************/
/* Writes 'str' on it's own line in node.log								*/
/****************************************************************************/
void sbbs_t::logline(int level, const char *code, const char *str)
{
	if (strchr(str, '\n') == NULL)  // Keep the console log pretty
		lputs(level, str);
	if (logfile_fp == NULL || (online == ON_LOCAL && strcmp(code, "!!")))
		return;
	if (logcol != 1)
		fputs(log_line_ending, logfile_fp);
	fprintf(logfile_fp, "%-2.2s %s%s", code, str, log_line_ending);
	logcol = 1;
	fflush(logfile_fp);
}

/****************************************************************************/
/* Writes formatted string on it's own line in node.log						*/
/****************************************************************************/
void sbbs_t::llprintf(int level, const char* code, const char *fmt, ...)
{
	va_list argptr;
	char    sbuf[1024];

	va_start(argptr, fmt);
	vsnprintf(sbuf, sizeof sbuf, fmt, argptr);
	TERMINATE(sbuf);
	va_end(argptr);
	logline(level, code, sbuf);
}

/****************************************************************************/
/* Writes INFO-level formatted string on it's own line in node.log			*/
/****************************************************************************/
void sbbs_t::llprintf(const char* code, const char *fmt, ...)
{
	va_list argptr;
	char    sbuf[1024];

	va_start(argptr, fmt);
	vsnprintf(sbuf, sizeof sbuf, fmt, argptr);
	TERMINATE(sbuf);
	va_end(argptr);
	logline(code, sbuf);
}

/****************************************************************************/
/* Writes a comma then 'ch' to log, tracking column.						*/
/****************************************************************************/
void sbbs_t::logch(char ch, bool comma)
{

	if (logfile_fp == NULL || (online == ON_LOCAL))
		return;
	if ((uchar)ch < ' ')   /* Don't log control chars */
		return;
	if (logcol == 1) {
		logcol = 4;
		fprintf(logfile_fp, "   ");
	}
	else if (logcol >= 78) {
		logcol = 4;
		fprintf(logfile_fp, "%s   ", log_line_ending);
	}
	if (comma && logcol != 4) {
		fprintf(logfile_fp, ",");
		logcol++;
	}
	if (ch & 0x80) {
		ch &= 0x7f;
		if (ch < ' ')
			return;
		fprintf(logfile_fp, "/");
	}
	fprintf(logfile_fp, "%c", ch);
	logcol++;
}

/****************************************************************************/
/* Error handling routine. Prints to local and remote screens the error     */
/* information, function, action, object and access and then attempts to    */
/* write the error information into the file ERROR.LOG and NODE.LOG         */
/****************************************************************************/
void sbbs_t::errormsg(int line, const char* function, const char *src, const char* action, const char *object
                      , int access, const char *extinfo)
{
	char          repeat[128] = "";
	char          errno_str[128];
	char          errno_info[256] = "";
	static time_t lasttime;
	uint          repeat_count;

	/* prevent recursion */
	if (errormsg_inside)
		return;
	errormsg_inside = true;
	now = time(NULL);

	if (errno != 0 && strcmp(action, ERR_CHK) != 0)
		safe_snprintf(errno_info, sizeof(errno_info), "%d (%s) "
	#ifdef _WIN32
		              "(WinError %u) "
	#endif
		              , errno, safe_strerror(errno, errno_str, sizeof(errno_str))
	#ifdef _WIN32
		              , GetLastError()
	#endif
		              );

	int level = LOG_ERR;
	if ((repeat_count = repeated_error(line, function)) > 0) {
		snprintf(repeat, sizeof repeat, "[x%u]", repeat_count + 1);
		// De-duplicate by reducing severity of log messages
		if ((now - lasttime) < 12 * 60 * 60)
			level = LOG_WARNING;
	}
	lasttime = now;
	lprintf(level, "!ERROR%s %s"
	        "in %s line %u (%s) %s \"%s\" access=%d %s%s"
	        , repeat
	        , errno_info
	        , src, line, function, action, object, access
	        , extinfo == NULL ? "":"info="
	        , extinfo == NULL ? "":extinfo);

	if (online == ON_REMOTE) {
		int savatr = curatr;
		attr(cfg.color[clr_err]);
		bprintf("\7\r\n!ERROR%s %s %s\r\n", repeat, action, object);   /* tell user about error */
		bputs("\r\nThe sysop has been notified.\r\n");
		pause();
		attr(savatr);
		term->newline();
	}
	if (repeat_count == 0 && cfg.node_num > 0) {
		if (getnodedat(cfg.node_num, &thisnode, true)) {
			if (thisnode.errors < UCHAR_MAX)
				thisnode.errors++;
			criterrs = thisnode.errors;
			putnodedat(cfg.node_num, &thisnode);
		}
	}

	if (logfile_fp != NULL) {
		fprintf(logfile_fp, "%s!! ERROR%s %s %s%s"
		        , logcol == 1 ? "" : log_line_ending
		        , repeat
		        , action
		        , object
		        , log_line_ending);
		logcol = 1;
		fflush(logfile_fp);
	}

	/* errormsg never touches nodefile_mutex; the LOCK CID is propagated
	 * inter-procedurally from getnodedat/putnodedat callers. */
	// coverity[LOCK:SUPPRESS]
	errormsg_inside = false;
}

// Rename a full undated log file to <name>.<YYYYMMDDTHHMMSS>.log (#1469)
static bool timestamp_rotate_log(const char* path)
{
	char      dest[MAX_PATH + 1];
	char      stamp[16];
	struct tm tm{};
	time_t    now = time(NULL);

	SAFECOPY(dest, path);
	char* ext = getfext(dest);
	if (ext != NULL)
		*ext = '\0';
	localtime_r(&now, &tm);
	strftime(stamp, sizeof stamp, "%Y%m%dT%H%M%S", &tm);
	size_t len = strlen(dest);
	snprintf(dest + len, sizeof dest - len, ".%s.log", stamp);
	if (fexist(dest))
		return false;
	return rename(path, dest) == 0;
}

/****************************************************************************/
/* Open a log file for append, supporting log rotation based on size		*/
/* For undated logs only: a dated log (logs/) is archived by age instead	*/
/****************************************************************************/
extern "C" FILE* fopenlog(scfg_t* cfg, const char* path, bool shareable)
{
	int mode = O_WRONLY | O_CREAT | O_APPEND;
	int       file;
	FILE*     fp;

	if (shareable)
		mode |= O_DENYNONE;
	if ((fp = fnopen(&file, path, mode)) == NULL)
		return NULL;

	if (cfg->max_log_size && (cfg->max_logs_kept || cfg->timestamp_rotated_logs) && filelength(file) >= (off_t)cfg->max_log_size) {
#ifdef _WIN32 // Can't rename an open file on Windows
		fclose(fp);
#endif
		if (!cfg->timestamp_rotated_logs || !timestamp_rotate_log(path))
			backup(path, cfg->max_logs_kept, /* rename: */ TRUE);
#ifndef _WIN32
		fclose(fp);
#endif
		if ((fp = fnopen(NULL, path, mode)) == NULL)
			return NULL;
	}
	return fp;
}

/****************************************************************************/
// Write a line to a log file, with date/timestamp and newline terminator
// May close the file if reached max size
// Returns number of characters written
/****************************************************************************/
extern "C" size_t fprintlog(scfg_t* cfg, FILE** fp, const char* str)
{
	struct tm tm{};
	time_t now = time(NULL);
	localtime_r(&now, &tm);
	size_t result = fprintf(*fp, "%u-%02u-%02u %02u:%02u:%02u  %s\n"
		, 1900 + tm.tm_year, tm.tm_mon + 1, tm.tm_mday
		, tm.tm_hour, tm.tm_min, tm.tm_sec
		, str);
	fflush(*fp);
	if (cfg->max_log_size && (cfg->max_logs_kept || cfg->timestamp_rotated_logs) && ftello(*fp) >= (off_t)cfg->max_log_size) {
		fclose(*fp);
		*fp = NULL;
	}
	return result;
}

extern "C" void fcloselog(FILE* fp)
{
	fclose(fp);
}

/****************************************************************************/
/* Dated log files: archived and removed by age (#1464)						*/
/* The size-rotated logs (fopenlog) are in logs_dir itself, never in logs/	*/
/****************************************************************************/

static const char* dated_log_format[] = { "gz", "zip", "7z", "tgz", "tbz", NULL };

// A pattern names files in the log files directory or in one sub-directory
// of it (e.g. "logs/http-*.log"): no wildcards in the sub-directory name
extern "C" bool dated_log_pattern_valid(const char* pattern)
{
	if (pattern == NULL || *pattern == '\0' || *pattern == '/')
		return false;
	if (strpbrk(pattern, "\\:") != NULL || strstr(pattern, "..") != NULL)
		return false;
	const char* slash = strchr(pattern, '/');
	if (slash == NULL)
		return true;
	return slash[1] != '\0' && strchr(slash + 1, '/') == NULL
	       && memchr(pattern, '*', slash - pattern) == NULL && memchr(pattern, '?', slash - pattern) == NULL;
}

// The archive format a file name's extension is, or NULL
static const char* dated_log_archived(const char* fname)
{
	const char* ext = getfext(fname);
	if (ext == NULL)
		return NULL;
	for (int i = 0; dated_log_format[i] != NULL; ++i) {
		if (stricmp(ext + 1, dated_log_format[i]) == 0)
			return dated_log_format[i];
	}
	return NULL;
}

static void dated_log_msg(dated_log_msg_t msg, void* cbdata, int level, const char* fmt, ...)
{
	char    str[MAX_PATH * 3];
	va_list argptr;

	if (msg == NULL)
		return;
	va_start(argptr, fmt);
	vsnprintf(str, sizeof str, fmt, argptr);
	str[sizeof str - 1] = '\0';
	va_end(argptr);
	msg(cbdata, level, str);
}

// Compress (when the format is set) and/or move (to dest_dir) a dated log file
static bool dated_log_archive(dated_log_t* log, const char* path, time_t mtime, const char* dest_dir
                              , dated_log_msg_t msg, void* cbdata)
{
	char dest[MAX_PATH + 1];
	char error[256] = "";

	if (log->format[0] != '\0') {
		if (strListFind((str_list_t)dated_log_format, log->format, /* case-sensitive: */ false) < 0) {
			dated_log_msg(msg, cbdata, LOG_ERR, "!ERROR unsupported archive format for %s: %s", log->pattern, log->format);
			return false;
		}
		SAFEPRINTF3(dest, "%s%s.%s", dest_dir, getfname(path), log->format);
	} else
		SAFEPRINTF2(dest, "%s%s", dest_dir, getfname(path));
	if (fexist(dest)) {
		dated_log_msg(msg, cbdata, LOG_WARNING, "Not archiving %s: %s already exists", path, dest);
		return false;
	}
	if (log->format[0] != '\0') {
		const char* list[] = { path, NULL };
		long        result = create_archive(dest, log->format, /* with_path: */ false, (str_list_t)list, error, sizeof error);
		if (result != 1) {
			(void)remove(dest);
			dated_log_msg(msg, cbdata, LOG_ERR, "!ERROR %ld creating %s: %s", result, dest, error);
			return false;
		}
	} else if (rename(path, dest) != 0) { // e.g. to another volume
		if (!nfcopy(path, dest)) {
			(void)remove(dest);
			dated_log_msg(msg, cbdata, LOG_ERR, "!ERROR %d copying %s to %s", errno, path, dest);
			return false;
		}
	}
	setfdate(dest, mtime); // the age carries over to the archived file
	if (fexist(path) && remove(path) != 0) {
		dated_log_msg(msg, cbdata, LOG_ERR, "!ERROR %d removing %s (archived as %s)", errno, path, dest);
		return false;
	}
	return true;
}

namespace {
struct dated_log_dir_t {
	std::string path;    // with trailing slash
	std::string rel;     // relative to the log files directory ("" or "logs/")
	bool        archive; // the Archive Directory: matched by file name only
};
}

extern "C" dated_log_stats_t dated_log_maint(scfg_t* cfg, time_t now, time_t time_limit
                                             , dated_log_msg_t msg, void* cbdata)
{
	dated_log_stats_t           stats{};
	char                        archive[MAX_PATH + 1] = "";
	time_t                      start = time(NULL);
	std::vector<dated_log_dir_t> dirs;

	for (int i = 0; i < cfg->total_dated_logs; ++i) {
		const char* pattern = cfg->dated_log[i]->pattern;
		if (!dated_log_pattern_valid(pattern)) {
			dated_log_msg(msg, cbdata, LOG_ERR, "!ERROR invalid dated log file pattern: %s", pattern);
			continue;
		}
		const char* slash = strchr(pattern, '/');
		std::string rel(pattern, slash == NULL ? 0 : slash - pattern + 1);
		bool        found = false;
		for (size_t d = 0; d < dirs.size() && !found; ++d)
			found = dirs[d].rel == rel;
		if (!found)
			dirs.push_back({ std::string(cfg->logs_dir) + rel, rel, false });
	}
	if (cfg->logs_archive_dir[0] != '\0') {
		SAFECOPY(archive, cfg->logs_archive_dir);
		backslash(archive);
		char a[MAX_PATH + 1], l[MAX_PATH + 1];
		if (FULLPATH(a, archive, sizeof a) != NULL) {
			for (size_t d = 0; d < dirs.size(); ++d) {
				if (FULLPATH(l, dirs[d].path.c_str(), sizeof l) != NULL && strcmp(a, l) == 0)
					archive[0] = '\0';
			}
		}
	}
	if (archive[0] != '\0')
		dirs.push_back({ archive, "", true });

	for (size_t d = 0; d < dirs.size() && !stats.incomplete; ++d) {
		const dated_log_dir_t& dir = dirs[d];
		char                   spec[MAX_PATH + 1];
		glob_t                 g;

		SAFEPRINTF(spec, "%s*", dir.path.c_str());
		if (glob(spec, GLOB_NOSORT, NULL, &g) != 0)
			continue;
		for (size_t f = 0; f < g.gl_pathc; ++f) {
			const char* path = g.gl_pathv[f];
			char        stem[MAX_PATH + 1];

			if (isdir(path))
				continue;
			SAFECOPY(stem, getfname(path));
			const char* archived = dated_log_archived(stem);
			char*       ext = getfext(stem);
			if (archived != NULL && ext != NULL)
				*ext = '\0';
			dated_log_t* log = NULL;
			for (int i = 0; i < cfg->total_dated_logs && log == NULL; ++i) {
				const char* pattern = cfg->dated_log[i]->pattern;
				if (!dated_log_pattern_valid(pattern))
					continue;
				const char* base = getfname(pattern);
				size_t      dlen = base - pattern;
				if (!dir.archive && (dlen != dir.rel.size() || strnicmp(pattern, dir.rel.c_str(), dlen) != 0))
					continue;
				if (wildmatchi(stem, base, /* path: */ false))
					log = cfg->dated_log[i];
			}
			if (log == NULL)
				continue;
			time_t mtime = fdate(path);
			if (mtime <= 0)
				continue;
			time_t age = now - mtime;
			off_t  length = flength(path);
			if (log->remove_days && age >= (time_t)log->remove_days * 24 * 60 * 60) {
				if (remove(path) == 0) {
					++stats.removed;
					stats.removed_bytes += length;
				} else {
					++stats.errors;
					dated_log_msg(msg, cbdata, LOG_ERR, "!ERROR %d removing %s", errno, path);
				}
			} else if (!dir.archive && archived == NULL && log->archive_days
			           && age >= (time_t)log->archive_days * 24 * 60 * 60
			           && (log->format[0] != '\0' || archive[0] != '\0')) {
				const char* dest_dir = archive[0] != '\0' ? archive : dir.path.c_str();
				if (archive[0] != '\0' && !isdir(archive) && mkpath(archive) != 0) {
					++stats.errors;
					dated_log_msg(msg, cbdata, LOG_ERR, "!ERROR %d creating directory %s", errno, archive);
					break;
				}
				if (dated_log_archive(log, path, mtime, dest_dir, msg, cbdata)) {
					++stats.archived;
					stats.archived_bytes += length;
				} else
					++stats.errors;
			} else
				continue;
			if (time_limit && time(NULL) - start >= time_limit) {
				stats.incomplete = true;
				break;
			}
		}
		globfree(&g);
	}
	return stats;
}
