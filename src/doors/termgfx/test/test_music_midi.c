/* Capture the complete termgfx audio-manager wire output. */
#include "audio_mgr.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t song[] = {
	'M','T','h','d', 0,0,0,6, 0,0, 0,1, 0,96,
	'M','T','r','k', 0,0,0,12,
	0,0x90,60,64, 96,0x80,60,0, 0,0xff,0x2f,0
};
static char wire[8192];
static size_t used;

static void emit(void *ctx, const void *data, size_t n, int stream)
{
	(void)ctx;
	(void)stream;
	assert(n < sizeof(wire) - used);
	memcpy(wire + used, data, n);
	used += n;
	wire[used] = 0;
}

static void clear_wire(void)
{
	used = 0;
	wire[0] = 0;
}

static void feed(termgfx_audio_t *m, const char *s)
{
	termgfx_audio_feed(m, (const uint8_t *)s, (int)strlen(s));
}

static void test_loop_replacement(termgfx_audio_t *m)
{
	static const char busy[] = "\x1b[=7;0;1n";
	static const char idle[] = "\x1b[=7;0;0n";
	uint8_t other[sizeof(song)];
	memcpy(other, song, sizeof(song));
	other[24]++; /* a different note and cache name */

	assert(termgfx_audio_music_midi(m, song, sizeof(song), -8, 1));
	assert(termgfx_audio_music_midi(m, other, sizeof(other), -8, 1));
	termgfx_audio_music_stop(m);
	assert(termgfx_audio_music_midi(m, song, sizeof(song), -8, 1));
	clear_wire();
	feed(m, busy);   /* first song */
	feed(m, idle);
	feed(m, busy);   /* replacement */
	feed(m, idle);
	feed(m, "\x1b[=7;0;1;2;1;10;1;11;");
	feed(m, "1;12;1;15;1n");  /* the current song is still playing */
	assert(!used);
	feed(m, idle);
	assert(strstr(wire, "QueueMIDI;") && strstr(wire, "\x1b[=7n"));
	assert(!strstr(strstr(wire, "QueueMIDI;") + 1, "QueueMIDI;"));

	/* A short song can finish between arming its update and the snapshot. */
	clear_wire();
	feed(m, idle);
	assert(!used);
	feed(m, "\x1b[=7n");
	assert(strstr(wire, "QueueMIDI;"));
	termgfx_audio_music_stop(m);
	clear_wire();
	feed(m, idle);
	feed(m, "\x1b[=7n");
	assert(!used);
}

int main(void)
{
	termgfx_audio_t *m = termgfx_audio_create(emit, NULL);
	assert(m);
	termgfx_audio_set_cache_prefix(m, "door");
	termgfx_audio_probe(m);
	assert(!strstr(wire, "Q;midi"));
	feed(m, "\x1b[=7;102;1n");
	assert(!termgfx_audio_midi_available(m) && !strstr(wire, "C;L;"));
	termgfx_audio_probe_midi(m);
	assert(strstr(wire, "\x1b_SyncTERM:Q;midi\x1b\\"));
	assert(!termgfx_audio_music_available(m));
	assert(!termgfx_audio_music_midi(m, song, sizeof(song), -8, 1));
	feed(m, "\x1b[=7;102;0n");
	assert(!termgfx_audio_midi_available(m));
	feed(m, "\x1b[=7;102;");
	assert(!termgfx_audio_midi_available(m));
	feed(m, "1n\x1b[=7;100;0n");
	assert(termgfx_audio_music_available(m) && termgfx_audio_tier(m) == 0);

	uint8_t invalid[sizeof(song)];
	memcpy(invalid, song, sizeof(song));
	invalid[9] = 2;  /* type 2 */
	assert(!termgfx_audio_music_midi(m, invalid, sizeof(invalid), -8, 1));
	assert(!termgfx_audio_music_midi(m, song, 12, -8, 1));
	assert(!termgfx_audio_music_midi(m, "MUS\x1a", 4, -8, 1));

	clear_wire();
	assert(termgfx_audio_music_midi(m, song, sizeof(song), -8, 1));
	const char *store = strstr(wire, "SyncTERM:C;S;door/music/");
	const char *flush = strstr(wire, "SyncTERM:A;Flush;C=0");
	const char *volume = strstr(wire, "SyncTERM:A;Volume;C=0");
	const char *queue = strstr(wire, "SyncTERM:A;QueueMIDI;door/music/");
	const char *update = strstr(wire, "SyncTERM:A;Update;C=0");
	assert(store && flush && volume && queue && update);
	assert(store < queue && flush < queue && volume < queue && queue < update);
	const char *leaf = store + strlen("SyncTERM:C;S;door/music/");
	char hash[33];
	memcpy(hash, leaf, 32);
	hash[32] = 0;
	assert(strncmp(leaf + 32, ".mid;TVRoZA", 10) == 0); /* SMF header, base64 */
	assert(strncmp(queue + strlen("SyncTERM:A;QueueMIDI;door/music/"), leaf, 36) == 0);

	clear_wire();
	/* Reject truncated chunks and missing declared tracks without flushing. */
	assert(!termgfx_audio_music_midi(m, song, sizeof(song) - 1, -8, 1));
	memcpy(invalid, song, sizeof(song));
	invalid[9] = 1;
	invalid[11] = 2;
	assert(!termgfx_audio_music_midi(m, invalid, sizeof(invalid), -8, 1));
	assert(!used);
	feed(m, "\x1b[=7;2;0n\x1b[=7;0;1n\x1b[=7;0;");
	assert(!used);
	feed(m, "0n");
	assert(strstr(wire, "QueueMIDI;door/music/") && strstr(wire, "Update;C=0"));
	assert(!strstr(wire, "C;S;") && !strstr(wire, "Flush;"));
	clear_wire();
	termgfx_audio_music_volume(m, -15);
	assert(strstr(wire, "Volume;C=0;") && !strstr(wire, "QueueMIDI"));
	termgfx_audio_music_stop(m);
	assert(strstr(wire, "Flush;C=0"));
	clear_wire();
	feed(m, "\x1b[=7;0;0n");
	assert(!used);

	assert(termgfx_audio_music_midi(m, song, sizeof(song), -8, 0));
	assert(strstr(wire, "QueueMIDI;") && !strstr(wire, "C;S;") && !strstr(wire, "Update;"));
	clear_wire();
	feed(m, "\x1b[=7;0;0n");
	assert(!used);

	/* RIFF/RMID can wrap the same SMF. Skip the odd, padded JUNK chunk. */
	uint8_t rmid[30 + sizeof(song)] = "RIFF\0\0\0\0RMIDJUNK\1\0\0\0X\0data";
	rmid[4] = sizeof(rmid) - 8;
	rmid[26] = sizeof(song);
	memcpy(rmid + 30, song, sizeof(song));
	assert(termgfx_audio_music_midi(m, rmid, sizeof(rmid), -8, 1));
	assert(strstr(wire, "QueueMIDI;") && strstr(wire, "Update;C=0"));
	rmid[26]++;
	assert(!termgfx_audio_music_midi(m, rmid, sizeof(rmid), -8, 1));

	/* Changing to rendered music retires the native loop. */
	termgfx_audio_set_tier(m, 1);
	clear_wire();
	assert(termgfx_audio_music_play(m, "rendered", -8, 1) == TERMGFX_MUSIC_RENDER);
	assert(strstr(wire, "Flush;C=0"));
	clear_wire();
	feed(m, "\x1b[=7;0;0n");
	assert(!used);
	termgfx_audio_music_volume(m, -9);
	assert(strstr(wire, "Volume;C=2;"));
	termgfx_audio_destroy(m);

	/* A MIDI-only client can reuse its cached copy on a new connection. */
	m = termgfx_audio_create(emit, NULL);
	assert(m);
	termgfx_audio_set_cache_prefix(m, "door");
	clear_wire();
	termgfx_audio_probe_midi(m);
	feed(m, "\x1b[=7;102;1n");
	assert(strstr(wire, "C;L;door/music/*"));
	char listing[128];
	snprintf(listing, sizeof(listing), "\x1b_SyncTERM:C;L\ndoor/music/%s.mid\t%s\n\x1b\\", hash, hash);
	feed(m, listing);
	clear_wire();
	assert(termgfx_audio_music_midi(m, song, sizeof(song), -8, 1));
	assert(strstr(wire, "QueueMIDI;") && !strstr(wire, "C;S;"));
	clear_wire();
	termgfx_audio_music_play(m, "sampled", -8, 1);
	assert(strstr(wire, "Flush;C=0"));
	feed(m, "\x1b[=7n"); /* collect the snapshot from before switching to sampled music */
	test_loop_replacement(m);
	termgfx_audio_destroy(m);
	return 0;
}
