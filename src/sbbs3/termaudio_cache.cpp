/* Terminal audio: client-side cache tracking and APC emission */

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
 ****************************************************************************/

#include "sbbs.h"
#include "termaudio.h"
#include "md5.h"
#include "base64.h"

/* Bytes of C;L reply we are willing to hold, and the most cache entries we
   record from it. A client holding more than this simply re-uploads the
   overflow, which costs bandwidth but is never wrong. */
#define TERMAUDIO_LIST_BUFSIZE 8192
#define TERMAUDIO_LIST_MAX     64
#define TERMAUDIO_MAX_WARNED   32
#define TERMAUDIO_MAX_MEMO     64

/****************************************************************************/
/* Reads an APC reply (ESC _ ... ESC \) from the remote, storing the bytes	*/
/* between the introducer and the terminator. A reply too large for buf is	*/
/* still read to its end, and returned truncated. Keys the user typed while	*/
/* waiting are returned to the input stream. Returns false on timeout or		*/
/* disconnect.																*/
/****************************************************************************/
bool sbbs_t::recv_apc_reply(char* buf, size_t bufsz, size_t* len, unsigned timeout_ms)
{
	termaudio_apc_scan_t sc;
	bool                 done = false;
	int                  ch;
	size_t               i;

	if (buf == NULL || bufsz == 0 || len == NULL)
		return false;
	*len = 0;
	termaudio_apc_scan_init(&sc, buf, bufsz);
	time_t deadline = time(NULL) + ((timeout_ms / 1000) + 2);
	while (!done && online && !(sys_status & SS_ABORT) && time(NULL) <= deadline) {
		if ((ch = incom(timeout_ms)) == NOINP)
			break;
		done = termaudio_apc_scan_feed(&sc, (unsigned char)ch);
	}
	if (!done)
		termaudio_apc_scan_finish(&sc);
	for (i = 0; i < sc.npush; i++)
		ungetkey((char)sc.pushback[i]);
	if (!done)
		return false;
	if (sc.overflow)
		lprintf(LOG_DEBUG, "APC reply truncated to %u bytes", (unsigned)sc.len);
	*len = sc.len;
	return true;
}

/****************************************************************************/
/* Returns whether the terminal can play MIDI files, asking it the first		*/
/* time (CTerm 1.333 and later answer). Answering may start the terminal's	*/
/* synthesizer or open a MIDI device until it disconnects, so this is not	*/
/* part of the logon terminal detection.									*/
/****************************************************************************/
bool sbbs_t::term_midi(void)
{
	termaudio_report_scan_t sc;
	bool                    done = false;
	int                     ch;
	size_t                  i;

	if (midi_queried)
		return midi_available;
	midi_queried = true;
	if (online != ON_REMOTE || term->cterm_version < 1333)
		return false;

	term->suspend_output_rate();
	term_out("\x1b_SyncTERM:Q;midi\x1b\\");
	termaudio_report_scan_init(&sc, "\x1b[=7;102;", 'n');
	time_t deadline = time(NULL) + 5;
	while (!done && online && !(sys_status & SS_ABORT) && time(NULL) <= deadline) {
		if ((ch = incom(3000)) == NOINP)
			break;
		done = termaudio_report_scan_feed(&sc, (unsigned char)ch);
	}
	term->restore_output_rate();
	if (!done)
		termaudio_report_scan_finish(&sc);
	for (i = 0; i < sc.npush; i++)
		ungetkey((char)sc.pushback[i]);
	if (!done) {
		lprintf(LOG_DEBUG, "no MIDI support report from terminal");
		return false;
	}
	lprintf(LOG_DEBUG, "received terminal MIDI support report: %u", sc.value);
	midi_available = (sc.value == 1);
	return midi_available;
}

/****************************************************************************/
/* Logs at most one complaint per path per session. A display file naming a	*/
/* missing sound would otherwise log on every redraw.						*/
/****************************************************************************/
void sbbs_t::audio_warn_once(const char* path, const char* reason)
{
	if (path == NULL)
		return;
	if (strListFind(audio_warned, path, /* case_sensitive: */ true) >= 0)
		return;
	/* Bounded: @-codes are reachable from message text on a sub-board whose
	   n_pmode clears P_NOATCODES, so a single post could otherwise name an
	   unlimited number of distinct missing files. */
	if (strListCount(audio_warned) >= TERMAUDIO_MAX_WARNED)
		return;
	strListPush(&audio_warned, path);
	lprintf(LOG_WARNING, "audio file %s %s", path, reason);
}

/****************************************************************************/
/* Asks the client which of our cache entries it already holds. Issued at	*/
/* most once per session: putmsg() strips C;L out of displayed text so that	*/
/* untrusted text cannot elicit a reply, and that guarantee only holds while	*/
/* the server is the sole source of the query.								*/
/****************************************************************************/
void sbbs_t::audio_cache_list(void)
{
	char   body[TERMAUDIO_LIST_BUFSIZE];
	size_t len = 0;
	char   names[TERMAUDIO_LIST_MAX][TERMAUDIO_MAX_CACHE_NAME];
	size_t count;
	size_t i;

	audio_cache_listed = true;      /* one attempt per session, pass or fail */
	if (audio_cache_names == NULL)
		audio_cache_names = strListInit();

	term->suspend_output_rate();
	term_out("\x1b_SyncTERM:C;L;sbbs_*\x1b\\");
	bool got = recv_apc_reply(body, sizeof(body), &len, 3000);
	term->restore_output_rate();
	if (!got) {
		lprintf(LOG_DEBUG, "no C;L reply; treating the client cache as empty");
		return;                     /* empty list: everything re-uploads */
	}
	count = termaudio_parse_file_list(body, names, TERMAUDIO_LIST_MAX);
	for (i = 0; i < count; i++)
		strListPush(&audio_cache_names, names[i]);
	lprintf(LOG_DEBUG, "client already holds %u cached audio file(s)"
	        , (unsigned)count);
}

/****************************************************************************/
/* Finds the cache name recorded this session for path, if the file's size	*/
/* and modification time are unchanged since it was named.					*/
/****************************************************************************/
static bool audio_memo_find(str_list_t memo, const char* path, off_t len, time_t mtime
                            , char* name, size_t namesz)
{
	size_t i;

	for (i = 0; memo != NULL && memo[i] != NULL; i++) {
		char*       end;
		long long   size = strtoll(memo[i], &end, 10);
		long long   when;
		const char* n;
		const char* tab;

		if (*end != '\t')
			continue;
		when = strtoll(end + 1, &end, 10);
		if (*end != '\t')
			continue;
		n = end + 1;
		if ((tab = strchr(n, '\t')) == NULL)
			continue;
		if (size != (long long)len || when != (long long)mtime || strcmp(tab + 1, path) != 0)
			continue;
		if ((size_t)(tab - n) >= namesz)
			return false;
		memcpy(name, n, (size_t)(tab - n));
		name[tab - n] = '\0';
		return true;
	}
	return false;
}

/****************************************************************************/
/* Uploads path to the client's cache unless it is already there, and writes	*/
/* the content-addressed cache name. Returns false if the file cannot be		*/
/* read or exceeds maxsize.													*/
/****************************************************************************/
bool sbbs_t::audio_cache_file(const char* path, char* cachename, size_t cnsz
                              , uint32_t maxsize)
{
	BYTE        digest[MD5_DIGEST_SIZE];
	off_t       len;
	FILE*       fp;
	char*       data;
	char*       b64;
	size_t      b64size;
	const char* ext;
	time_t      mtime;
	char        name[TERMAUDIO_MAX_CACHE_NAME];
	bool        ok = false;

	if (path == NULL || cachename == NULL || cnsz == 0)
		return false;
	len = flength(path);
	if (len <= 0) {
		audio_warn_once(path, "is missing or empty");
		return false;
	}
	/* maxsize bounds what may be SENT now. A larger file can still be played
	   if @CACHE_AUDIO: already put it on the client, and only the cache name,
	   which needs the contents, can tell. So before reading, refuse only what
	   neither limit allows. */
	if (len > (off_t)maxsize && len > (off_t)cfg.max_cache_file_size) {
		audio_warn_once(path, "exceeds the configured size limits");
		return false;
	}
	/* A file unchanged since it was named this session need not be read and
	   hashed again just to find the client already holds it. */
	mtime = fdate(path);
	if (audio_memo_find(audio_name_memo, path, len, mtime, name, sizeof(name))) {
		if (!audio_cache_listed)
			audio_cache_list();
		if (strListFind(audio_cache_names, name, /* case_sensitive: */ true) >= 0) {
			if (strlen(name) >= cnsz)
				return false;
			strcpy(cachename, name);
			return true;
		}
	}
	if ((data = (char*)malloc((size_t)len)) == NULL)
		return false;
	if ((fp = fopen(path, "rb")) == NULL) {
		free(data);
		audio_warn_once(path, "cannot be opened");
		return false;
	}
	if (fread(data, 1, (size_t)len, fp) != (size_t)len) {
		fclose(fp);
		free(data);
		audio_warn_once(path, "could not be read");
		return false;
	}
	fclose(fp);

	MD5_calc(digest, data, (size_t)len);
	ext = getfext(path);
	termaudio_cache_name(digest, (ext != NULL) ? ext + 1 : NULL, name, sizeof(name));
	if (strlen(name) >= cnsz) {
		free(data);
		return false;
	}
	strcpy(cachename, name);
	if (strListCount(audio_name_memo) < TERMAUDIO_MAX_MEMO) {
		char entry[MAX_PATH + TERMAUDIO_MAX_CACHE_NAME + 64];
		char probe[TERMAUDIO_MAX_CACHE_NAME];
		if (!audio_memo_find(audio_name_memo, path, len, mtime, probe, sizeof(probe))) {
			safe_snprintf(entry, sizeof(entry), "%lld\t%lld\t%s\t%s"
			              , (long long)len, (long long)mtime, name, path);
			strListPush(&audio_name_memo, entry);
		}
	}

	if (!audio_cache_listed)
		audio_cache_list();

	if (strListFind(audio_cache_names, name, /* case_sensitive: */ true) >= 0) {
		free(data);
		return true;                /* client holds it already; no wire traffic */
	}
	if (len > (off_t)maxsize) {
		free(data);
		audio_warn_once(path, "exceeds the configured size limit; preload it with @CACHE_AUDIO:");
		return false;
	}

	b64size = (((size_t)len + 2) / 3) * 4 + 16;
	if ((b64 = (char*)malloc(b64size)) == NULL) {
		free(data);
		return false;
	}
	if (b64_encode(b64, b64size, data, (size_t)len) > 0) {
		bool saved_lbuf = term->suspend_lbuf;
		term->suspend_output_rate();
		term->suspend_lbuf = true;
		term_out("\x1b_SyncTERM:C;S;");
		term_out(name);
		term_out(";");
		term_out(b64);
		term_out("\x1b\\");
		term->suspend_lbuf = saved_lbuf;
		term->restore_output_rate();
		strListPush(&audio_cache_names, name);
		ok = true;
	}
	free(b64);
	free(data);
	return ok;
}

/****************************************************************************/
/* Resolves fname to the file to send: a bare filename is in text/sound/,	*/
/* or mods/text/sound/ when a file of that name is there; any other fname	*/
/* is a path, used as given.												*/
/****************************************************************************/
bool sbbs_t::sound_path(const char* fname, char* path, size_t size)
{
	if (*fname == '\0')
		return false;
	if (getfname(fname) != fname) {
		if (strlen(fname) >= size)
			return false;
		strcpy(path, fname);
		return true;
	}
	if (cfg.mods_dir[0] != '\0') {
		if (snprintf(path, size, "%stext/sound/%s", cfg.mods_dir, fname) < (int)size
		    && fexistcase(path))
			return true;
	}
	return snprintf(path, size, "%ssound/%s", cfg.text_dir, fname) < (int)size;
}

/****************************************************************************/
/* Returns true if sounds may be sent to the terminal. Not when the user	*/
/* has ANSI turned off, though the client may support audio: a non-ANSI		*/
/* Terminal counts the control strings that play them as displayed text.	*/
/****************************************************************************/
bool sbbs_t::audio_enabled(void)
{
	return term->audio_files && term->supports(ANSI) && !(useron.misc & NO_SOUND);
}

/****************************************************************************/
/* Plays fname (see sound_path()) as a sound effect or as looping			*/
/* background music, uploading it first if the client lacks it.				*/
/* Music already looping on the music channel is not restarted; only its	*/
/* volume is set. Returns false if nothing was played: the terminal cannot	*/
/* decode audio files, the user has set NO_SOUND, or the file is unusable.	*/
/****************************************************************************/
bool sbbs_t::play_sound(const char* fname, bool music, float db)
{
	char path[MAX_PATH + 1];
	char cachename[TERMAUDIO_MAX_CACHE_NAME];

	if (!audio_enabled())
		return false;
	if (!sound_path(fname, path, sizeof(path)))
		return false;
	if (!audio_cache_file(path, cachename, sizeof(cachename)
	                      , cfg.max_sound_file_size))
		return false;
	if (music && strcmp(cachename, audio_music_name) == 0) {
		audio_music_volume(db);
		return true;
	}
	audio_play(cachename, music, db);
	return true;
}

/****************************************************************************/
/* Plays a tune (e.g. "MBT140O2L8CDE") as "ANSI music". Only CTerm's		*/
/* introducer (CSI |) is used: the others are also standard sequences, and	*/
/* other terminals could display the notes. Returns false if nothing was	*/
/* sent: the notes are invalid, the terminal is not CTerm, or the user has	*/
/* set NO_SOUND or turned ANSI off.											*/
/****************************************************************************/
bool sbbs_t::play_notes(const char* notes)
{
	if (!termaudio_valid_notes(notes))
		return false;
	if (term->cterm_version < 1 || !term->supports(ANSI) || (useron.misc & NO_SOUND))
		return false;
	term_out("\x1b[|");
	term_out(notes);
	term_out("\x0e");
	return true;
}

/****************************************************************************/
/* Plays the sound of a lightbar event: a text string (LightbarMoveSound,	*/
/* LightbarHoverSound or LightbarChooseSound) with an @SOUND: code			*/
/****************************************************************************/
void sbbs_t::lightbar_sound(int text_id)
{
	if (!cfg.lightbar_sounds || !audio_enabled()
	    || text[text_id][0] == '\0')
		return;
	putmsg(text[text_id], P_SAVEATR | P_NOABORT | P_NOPAUSE);
}

/****************************************************************************/
/* Uploads fname (see sound_path()) to the client's cache without playing	*/
/* it, subject to the larger max_cache_file_size limit.						*/
/****************************************************************************/
bool sbbs_t::cache_sound(const char* fname)
{
	char path[MAX_PATH + 1];
	char cachename[TERMAUDIO_MAX_CACHE_NAME];

	if (!audio_enabled())
		return false;
	if (!sound_path(fname, path, sizeof(path)))
		return false;
	return audio_cache_file(path, cachename, sizeof(cachename)
	                        , cfg.max_cache_file_size);
}

/****************************************************************************/
/* Loads a cached file into a patch slot and queues it on a channel.			*/
/****************************************************************************/
void sbbs_t::audio_play(const char* cachename, bool music, float db)
{
	char     buf[TERMAUDIO_MAX_CACHE_NAME + 128];
	unsigned slot;
	unsigned chan;

	if (cachename == NULL || *cachename == '\0')
		return;
	slot = audio_next_slot;
	audio_next_slot = (audio_next_slot + 1) % (TERMAUDIO_SLOT_LAST + 1);
	if (music) {
		chan = TERMAUDIO_CHAN_MUSIC;
		SAFECOPY(audio_music_name, cachename);
	}
	else {
		if (audio_next_chan < TERMAUDIO_CHAN_FIRST
		    || audio_next_chan > TERMAUDIO_CHAN_LAST)
			audio_next_chan = TERMAUDIO_CHAN_FIRST;
		chan = audio_next_chan++;
	}
	safe_snprintf(buf, sizeof(buf), "\x1b_SyncTERM:A;Load;S=%u;%s\x1b\\"
	              , slot, cachename);
	term_out(buf);
	safe_snprintf(buf, sizeof(buf), "\x1b_SyncTERM:A;Queue;C=%u;S=%u;V=%.1fdB%s\x1b\\"
	              , chan, slot, db, music ? ";L" : "");
	term_out(buf);
}

/****************************************************************************/
/* Stops all sounds. Like audio_flush_music(), sends nothing to a non-ANSI	*/
/* terminal: update_terminal() stops the sounds when ANSI is turned off.	*/
/****************************************************************************/
void sbbs_t::audio_flush_all(void)
{
	char     buf[64];
	unsigned chan;

	if (!term->supports(ANSI))
		return;
	audio_music_name[0] = '\0';
	for (chan = TERMAUDIO_CHAN_MUSIC; chan <= TERMAUDIO_CHAN_LAST; chan++) {
		safe_snprintf(buf, sizeof(buf), "\x1b_SyncTERM:A;Flush;C=%u\x1b\\", chan);
		term_out(buf);
	}
}

void sbbs_t::audio_flush_music(unsigned fade_ms)
{
	char buf[64];

	if (!term->supports(ANSI))
		return;
	audio_music_name[0] = '\0';
	if (fade_ms)
		safe_snprintf(buf, sizeof(buf), "\x1b_SyncTERM:A;Flush;C=%u;O=%u\x1b\\"
		              , TERMAUDIO_CHAN_MUSIC, fade_ms);
	else
		safe_snprintf(buf, sizeof(buf), "\x1b_SyncTERM:A;Flush;C=%u\x1b\\"
		              , TERMAUDIO_CHAN_MUSIC);
	term_out(buf);
}

void sbbs_t::audio_music_volume(float db)
{
	char buf[64];

	safe_snprintf(buf, sizeof(buf), "\x1b_SyncTERM:A;Volume;C=%u;V=%.1fdB\x1b\\"
	              , TERMAUDIO_CHAN_MUSIC, db);
	term_out(buf);
}
