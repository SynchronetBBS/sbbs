/* Standalone unit tests for termaudio.c
 *
 * Build and run:
 *   gcc -Wall -Wextra -o /tmp/termaudio_test src/sbbs3/termaudio_test.c -lm
 *   /tmp/termaudio_test
 *
 * The implementation is pulled in as a translation-unit include, the same way
 * boolsrch_test.c does it, so this builds as a single source file with no link
 * against the rest of the tree. Do NOT also pass termaudio.c on the command
 * line, and do NOT add this file to CMakeLists.txt or the MSVC projects.
 */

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

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "termaudio.c"

static int tests_run = 0;
static int tests_failed = 0;

#define CHECK(cond, fmt, ...)                                                 \
		do {                                                                      \
			tests_run++;                                                          \
			if (!(cond)) {                                                        \
				tests_failed++;                                                   \
				fprintf(stderr, "FAIL: " fmt "\n", ## __VA_ARGS__);               \
			}                                                                     \
		} while (0)

static bool near(float a, float b)
{
	return fabsf(a - b) < 0.05f;
}

int main(void)
{
	char  name[TERMAUDIO_MAX_CACHE_NAME];
	float db;

	/* --- percent curve --- */
	CHECK(near(termaudio_db_from_pct(100), 0.0f), "100 pct is unity");
	CHECK(near(termaudio_db_from_pct(50), -6.02f), "50 pct is about -6 dB");
	CHECK(near(termaudio_db_from_pct(0), TERMAUDIO_DB_MUTE), "0 pct is mute");
	CHECK(near(termaudio_db_from_pct(-5), TERMAUDIO_DB_MUTE), "negative is mute");

	/* --- volume parsing, good input --- */
	CHECK(termaudio_parse_volume("50", &db) && near(db, -6.02f), "bare 50");
	CHECK(termaudio_parse_volume("100", &db) && near(db, 0.0f), "bare 100");
	CHECK(termaudio_parse_volume("-6dB", &db) && near(db, -6.0f), "-6dB");
	CHECK(termaudio_parse_volume("-6db", &db) && near(db, -6.0f), "lowercase db");
	CHECK(termaudio_parse_volume("+3dB", &db) && near(db, 3.0f), "boost above unity");

	/* --- Review Focus 3: malformed volume --- */
	CHECK(!termaudio_parse_volume("abc", &db), "non-numeric rejected");
	CHECK(!termaudio_parse_volume("", &db), "empty rejected");
	CHECK(!termaudio_parse_volume(NULL, &db), "NULL rejected");
	CHECK(!termaudio_parse_volume("dB", &db), "suffix with no number rejected");
	CHECK(termaudio_parse_volume("-999dB", &db) && near(db, TERMAUDIO_DB_MUTE),
	      "absurdly low dB clamps to mute, not -999");
	CHECK(termaudio_parse_volume("999dB", &db) && near(db, TERMAUDIO_DB_MAX),
	      "absurdly high dB clamps, not +999");
	CHECK(termaudio_parse_volume("99999", &db) && near(db, 0.0f),
	      "percent above 100 clamps to unity");
	CHECK(!termaudio_parse_volume("1e400", &db), "overflow rejected, not inf");
	CHECK(!termaudio_parse_volume("12abc", &db), "trailing garbage rejected");
	db = 1234.0f;
	(void)termaudio_parse_volume("abc", &db);
	CHECK(near(db, 1234.0f), "rejected parse leaves *db untouched");

	/* --- volume split from a @SOUND:/@MUSIC: argument --- */
	{
		char arg[64];

		strcpy(arg, "beep.wav:50");
		db = 1234.0f;
		CHECK(termaudio_split_volume(arg, &db) && strcmp(arg, "beep.wav") == 0
		      && near(db, termaudio_db_from_pct(50)), "file and percent volume");
		strcpy(arg, "beep.wav");
		db = 1234.0f;
		CHECK(!termaudio_split_volume(arg, &db) && strcmp(arg, "beep.wav") == 0
		      && near(db, 1234.0f), "no volume: arg and *db untouched");
		strcpy(arg, "beep.wav:loud");
		db = 1234.0f;
		CHECK(termaudio_split_volume(arg, &db) && strcmp(arg, "beep.wav") == 0
		      && near(db, 1234.0f), "bad volume dropped, *db untouched");
		strcpy(arg, "C:\\sounds\\x.ogg");
		CHECK(!termaudio_split_volume(arg, &db) && strcmp(arg, "C:\\sounds\\x.ogg") == 0,
		      "drive letter is not a volume");
		strcpy(arg, "C:/sounds/x.ogg:-6dB");
		CHECK(termaudio_split_volume(arg, &db) && strcmp(arg, "C:/sounds/x.ogg") == 0
		      && near(db, -6.0f), "path with drive letter, and a volume");
		strcpy(arg, "a:50");
		CHECK(termaudio_split_volume(arg, &db) && strcmp(arg, "a") == 0,
		      "one-letter name with a volume");
		CHECK(!termaudio_split_volume(NULL, &db), "NULL arg");
	}

	/* --- cache naming --- */
	{
		uint8_t md5[16];
		int     i;
		for (i = 0; i < 16; i++)
			md5[i] = (uint8_t)i;
		termaudio_cache_name(md5, "wav", name, sizeof(name));
		CHECK(strcmp(name, "sbbs_000102030405060708090a0b0c0d0e0f.wav") == 0,
		      "hex name, got '%s'", name);
		termaudio_cache_name(md5, NULL, name, sizeof(name));
		CHECK(strcmp(name, "sbbs_000102030405060708090a0b0c0d0e0f") == 0,
		      "NULL ext omits the dot, got '%s'", name);
		termaudio_cache_name(md5, "", name, sizeof(name));
		CHECK(strcmp(name, "sbbs_000102030405060708090a0b0c0d0e0f") == 0,
		      "empty ext omits the dot, got '%s'", name);
		/* The name is sent inside an APC, where ';' separates fields, so only
		   alphanumerics may pass from the extension. */
		termaudio_cache_name(md5, "og;g", name, sizeof(name));
		CHECK(strchr(name, ';') == NULL, "';' stripped from extension, got '%s'", name);
		CHECK(strcmp(name, "sbbs_000102030405060708090a0b0c0d0e0f.ogg") == 0,
		      "remaining alphanumerics kept, got '%s'", name);
		termaudio_cache_name(md5, ";\x1b\\", name, sizeof(name));
		CHECK(strcmp(name, "sbbs_000102030405060708090a0b0c0d0e0f") == 0,
		      "an extension with nothing usable omits the dot, got '%s'", name);
		termaudio_cache_name(md5, "verylongextension", name, sizeof(name));
		CHECK(strlen(name) < TERMAUDIO_MAX_CACHE_NAME, "long ext truncated");
		/* Different content must give a different name: that property is what
		   makes an edited file re-upload instead of playing a stale copy. */
		{
			char other[TERMAUDIO_MAX_CACHE_NAME];
			md5[0] = 0xff;
			termaudio_cache_name(md5, "wav", other, sizeof(other));
			CHECK(strcmp(other, "sbbs_000102030405060708090a0b0c0d0e0f.wav") != 0,
			      "different digest gives a different name");
		}
	}

	/* --- audio state token --- */
	CHECK(termaudio_parse_audio_state("[=7;100;1n") == 1, "libsndfile present");
	CHECK(termaudio_parse_audio_state("[=7;100;0n") == 0, "libsndfile absent");
	CHECK(termaudio_parse_audio_state("[=67;84;101;114;109;1;331c") == -1,
	      "CTerm DA is not an audio report");
	CHECK(termaudio_parse_audio_state("[24;80R") == -1, "CPR is not an audio report");
	CHECK(termaudio_parse_audio_state("") == -1, "empty token");
	CHECK(termaudio_parse_audio_state(NULL) == -1, "NULL token");
	CHECK(termaudio_parse_audio_state("[=7;100;1") == -1, "missing final byte");
	CHECK(termaudio_parse_audio_state("[=7;101;1n") == -1, "wrong feature id");
	CHECK(termaudio_parse_audio_state("[=8;100;1n") == -1, "wrong report id");

	/* --- Review Focus 5: C;L reply parsing. An entry is accepted only when
	   the MD5 the client reports for the file matches the hash in its
	   content-addressed name: message text can store a file under one of our
	   names with C;S, and trusting the name alone would play it. --- */
	{
		char   names[4][TERMAUDIO_MAX_CACHE_NAME];
		size_t n;
#define H1 "0123456789abcdef0123456789abcdef"
#define H2 "fedcba9876543210fedcba9876543210"

		n = termaudio_parse_file_list("SyncTERM:C;L\nsbbs_" H1 ".wav\t" H1 "\n"
		                              "sbbs_" H2 ".ogg\t" H2 "\n", names, 4);
		CHECK(n == 2, "two matching entries parsed, got %u", (unsigned)n);
		CHECK(strcmp(names[0], "sbbs_" H1 ".wav") == 0, "first name");
		CHECK(strcmp(names[1], "sbbs_" H2 ".ogg") == 0, "second name");

		n = termaudio_parse_file_list("SyncTERM:C;L\nsbbs_" H1 ".ogg\t" H2 "\n", names, 4);
		CHECK(n == 0, "contents not matching the name are rejected (a planted file)");
		n = termaudio_parse_file_list("SyncTERM:C;L\nsbbs_" H1 "\t" H1 "\n", names, 4);
		CHECK(n == 1, "a name with no extension is accepted");
		n = termaudio_parse_file_list("SyncTERM:C;L\nsbbs_" H1 ".ogg\t"
		                              "0123456789ABCDEF0123456789ABCDEF\n", names, 4);
		CHECK(n == 1, "digest compared case-insensitively");
		n = termaudio_parse_file_list("SyncTERM:C;L\nsbbs_" H1 ".ogg\t" H1 "\r\n", names, 4);
		CHECK(n == 1, "trailing CR on the digest tolerated");
		n = termaudio_parse_file_list("SyncTERM:C;L\ntheme.ogg\t" H1 "\n", names, 4);
		CHECK(n == 0, "a name that is not ours is ignored");
		n = termaudio_parse_file_list("SyncTERM:C;L\nsbbs_0123.ogg\t0123\n", names, 4);
		CHECK(n == 0, "a short hash is rejected");
		n = termaudio_parse_file_list("SyncTERM:C;L\nsbbs_" H1 "x.ogg\t" H1 "\n", names, 4);
		CHECK(n == 0, "trailing junk after the hash is rejected");

		n = termaudio_parse_file_list("SyncTERM:C;L\n", names, 4);
		CHECK(n == 0, "header-only body yields nothing");
		n = termaudio_parse_file_list("", names, 4);
		CHECK(n == 0, "empty body yields nothing");
		n = termaudio_parse_file_list(NULL, names, 4);
		CHECK(n == 0, "NULL body yields nothing");
		n = termaudio_parse_file_list("SyncTERM:C;L\nnotabhere\n", names, 4);
		CHECK(n == 0, "line with no tab is skipped, not accepted");
		n = termaudio_parse_file_list("SyncTERM:C;L\n\tnoname\n", names, 4);
		CHECK(n == 0, "empty name before the tab is skipped");
		n = termaudio_parse_file_list("SyncTERM:C;L\nsbbs_" H1 ".wav\t" H1, names, 4);
		CHECK(n == 1, "final line without newline still parsed");
		n = termaudio_parse_file_list("SyncTERM:C;L\n"
		                              "sbbs_" H1 ".a\t" H1 "\n" "sbbs_" H1 ".b\t" H1 "\n"
		                              "sbbs_" H1 ".c\t" H1 "\n" "sbbs_" H1 ".d\t" H1 "\n"
		                              "sbbs_" H1 ".e\t" H1 "\n", names, 4);
		CHECK(n == 4, "stops at maxnames without overrunning, got %u", (unsigned)n);
#undef H1
#undef H2
	}

	/* --- APC reply scanning. Bytes that are not part of the reply are keys the
	   user typed while the server waited, and must be handed back rather than
	   discarded; the reply itself must be consumed to its terminator even when
	   it does not fit, or its remainder is later read as keystrokes. --- */
	{
		termaudio_apc_scan_t sc;
		char                 buf[64];
		const char*          in;
		bool                 done = false;
		size_t               i;

#define FEED(str) do { done = false; for (in = (str); *in != '\0' && !done; in++) \
					   done = termaudio_apc_scan_feed(&sc, (unsigned char)*in); \
} while (0)

		termaudio_apc_scan_init(&sc, buf, sizeof(buf));
		FEED("\x1b_SyncTERM:C;L\nx\ty\n\x1b\\");
		CHECK(done && strcmp(buf, "SyncTERM:C;L\nx\ty\n") == 0, "clean reply collected");
		CHECK(sc.npush == 0, "nothing handed back for a clean reply");

		termaudio_apc_scan_init(&sc, buf, sizeof(buf));
		FEED("ab\x1b_X\x1b\\");
		CHECK(done && strcmp(buf, "X") == 0, "reply found after typed keys");
		CHECK(sc.npush == 2 && memcmp(sc.pushback, "ab", 2) == 0, "typed keys handed back");

		termaudio_apc_scan_init(&sc, buf, sizeof(buf));
		FEED("\x1b[A\x1b_X\x1b\\");
		CHECK(done && strcmp(buf, "X") == 0, "reply found after an arrow key");
		CHECK(sc.npush == 3 && memcmp(sc.pushback, "\x1b[A", 3) == 0,
		      "the arrow key's whole sequence handed back, got %u bytes", (unsigned)sc.npush);

		termaudio_apc_scan_init(&sc, buf, sizeof(buf));
		FEED("\x1b\x1b_X\x1b\\");
		CHECK(done && sc.npush == 1 && sc.pushback[0] == '\x1b',
		      "a lone ESC before the reply handed back");

		termaudio_apc_scan_init(&sc, buf, 8);
		FEED("\x1b_0123456789abcdefghij\x1b\\");
		CHECK(done, "an oversized reply is still consumed to its terminator");
		CHECK(sc.overflow && strlen(buf) == 7, "and truncated to fit, got %u", (unsigned)strlen(buf));
		CHECK(sc.npush == 0, "no part of an oversized reply leaks out as keys");

		termaudio_apc_scan_init(&sc, buf, sizeof(buf));
		FEED("k\x1b");
		termaudio_apc_scan_finish(&sc);
		CHECK(!done && sc.npush == 2 && memcmp(sc.pushback, "k\x1b", 2) == 0,
		      "giving up returns a held ESC along with earlier keys");

		termaudio_apc_scan_init(&sc, buf, sizeof(buf));
		for (i = 0; i < TERMAUDIO_PUSHBACK_MAX + 50; i++)
			(void)termaudio_apc_scan_feed(&sc, 'z');
		CHECK(sc.npush == TERMAUDIO_PUSHBACK_MAX, "handed-back keys are bounded");
#undef FEED
	}

	/* --- Numeric report scanning (the MIDI feature query reply). As above,
	   anything that is not the report is a key and is handed back intact. --- */
	{
		termaudio_report_scan_t sc;
		const char*             in;
		bool                    done = false;
		const char*             midi = "\x1b[=7;102;";

#define FEED(str) do { done = false; for (in = (str); *in != '\0' && !done; in++) \
					   done = termaudio_report_scan_feed(&sc, (unsigned char)*in); \
} while (0)

		termaudio_report_scan_init(&sc, midi, 'n');
		FEED("\x1b[=7;102;1n");
		CHECK(done && sc.value == 1 && sc.npush == 0, "clean report: available");

		termaudio_report_scan_init(&sc, midi, 'n');
		FEED("\x1b[=7;102;0n");
		CHECK(done && sc.value == 0 && sc.npush == 0, "clean report: unavailable");

		termaudio_report_scan_init(&sc, midi, 'n');
		FEED("ab\x1b[A\x1b[=7;102;1n");
		CHECK(done && sc.value == 1, "report found after typed keys");
		CHECK(sc.npush == 5 && memcmp(sc.pushback, "ab\x1b[A", 5) == 0,
		      "keys and the arrow key's sequence handed back, got %u bytes", (unsigned)sc.npush);

		termaudio_report_scan_init(&sc, midi, 'n');
		FEED("\x1b[=7;100;1n\x1b[=7;102;1n");
		CHECK(done && sc.value == 1 && sc.npush == 11
		      && memcmp(sc.pushback, "\x1b[=7;100;1n", 11) == 0,
		      "a different report is handed back, not taken for this one");

		termaudio_report_scan_init(&sc, midi, 'n');
		FEED("\x1b\x1b[=7;102;1n");
		CHECK(done && sc.npush == 1 && sc.pushback[0] == '\x1b', "a lone ESC before the report handed back");

		termaudio_report_scan_init(&sc, midi, 'n');
		FEED("\x1b[=7;102;n");
		CHECK(!done && sc.npush == 10, "no value: not the report, all handed back");

		termaudio_report_scan_init(&sc, midi, 'n');
		FEED("\x1b[=7;102;99999999999n");
		CHECK(!done && sc.npush == 21, "an overflowing value is not the report");

		termaudio_report_scan_init(&sc, midi, 'n');
		FEED("q\x1b[=7;1");
		termaudio_report_scan_finish(&sc);
		CHECK(!done && sc.npush == 7 && memcmp(sc.pushback, "q\x1b[=7;1", 7) == 0,
		      "giving up returns the held partial report along with earlier keys");
#undef FEED
	}

	/* --- Notes ("ANSI music") --- */
	{
		char notes[TERMAUDIO_MAX_NOTES + 2];

		CHECK(termaudio_valid_notes("MBT140O2L8G.G16A-4<B+>P"), "a tune");
		CHECK(termaudio_valid_notes("mb t140 c#"), "lowercase and spaces");
		CHECK(!termaudio_valid_notes(""), "no notes");
		CHECK(!termaudio_valid_notes("CDX"), "a character not in the notation");
		CHECK(!termaudio_valid_notes("CD\x0e" "E"), "a control character");
		memset(notes, 'C', sizeof(notes));
		notes[TERMAUDIO_MAX_NOTES] = '\0';
		CHECK(termaudio_valid_notes(notes), "the longest tune");
		notes[TERMAUDIO_MAX_NOTES] = 'C';
		notes[TERMAUDIO_MAX_NOTES + 1] = '\0';
		CHECK(!termaudio_valid_notes(notes), "too long a tune");
	}

	printf("%d tests run, %d failed\n", tests_run, tests_failed);
	return tests_failed == 0 ? 0 : 1;
}
