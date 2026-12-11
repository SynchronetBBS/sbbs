/* test_axis.c -- a KEY has to be able to deflect an analog stick, because a
 * twin-stick cabinet has a control that lives nowhere else.
 *
 * MAME 2003-Plus binds a cabinet's second stick (Battlezone's right tread,
 * Robotron's aim) to the RetroPad's RIGHT stick only -- not to a button, not to
 * the d-pad, and no core option moves it. Before SR_ACT_AXIS the door had no key
 * that produced an analog value on a cabinet, so half of Battlezone's control
 * panel was unreachable: the tank pivoted on its one live tread and could never
 * drive straight or reverse.
 *
 * test_binds.c pins which KEY resolves to which axis id. This pins the other
 * half -- that the key actually arrives at the core as a deflection -- by
 * driving the door's REAL input path end to end: bytes in through
 * sr_input_pump(), value out through sr_pad_get(), which is exactly what the
 * libretro callbacks do. Only the platform read seam is stubbed.
 *
 * The negative half matters as much as the positive one: every OTHER axis, and
 * every other console, must still read a CENTRED stick. A phantom deflection is
 * how a cabinet that reads both a stick and a d-pad starts drifting on its own.
 *
 * Copyright(C) 2026 Rob Swindell / SyncRetro.  GPL-2.0.
 */
#include "syncretro.h"
#include "syncretro_binds.h"
#include "syncretro_games.h"
#include "syncretro_profile.h"
#include "syncretro_plat.h"
#include "libretro.h"
#include "dirwrap.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(cond) \
		do { \
			if (!(cond)) { \
				printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
				failures++; \
			} \
		} while (0)

/* --- the stubbed seam ------------------------------------------------------
 * sr_input_pump() reads the player's keystrokes through sr_plat_read() on the
 * descriptor sr_io_in_fd() hands it. Feeding that pair IS feeding the door a
 * keystroke; everything between here and sr_pad_get() is the real code. */
static const char *g_feed;

int sr_plat_read(int fd, void *buf, size_t len)
{
	size_t n;

	(void)fd;
	if (g_feed == NULL || *g_feed == '\0')
		return SR_IO_AGAIN;         /* nothing typed: not a hangup */
	n = strlen(g_feed);
	if (n > len)
		n = len;
	memcpy(buf, g_feed, n);
	g_feed = NULL;
	return (int)n;
}

static void type(const char *keys)
{
	g_feed = keys;
	sr_input_pump();
}

/* Everything else syncretro_input.c calls, reduced to what a keystroke needs.
 * A stub that lies would make this test lie, so each returns the value that
 * means "nothing happening": no terminal capabilities, no door screen, no
 * clock drift. */
int  sr_io_in_fd(void)                      { return 3; }   /* any live fd */
int  sr_io_out_flush(void)                  { return 0; }
void sr_io_set_canvas(int w, int h)         { (void)w; (void)h; }
void sr_io_set_gfx_canvas(int w, int h)     { (void)w; (void)h; }
void sr_io_set_grid(int c, int r)           { (void)c; (void)r; }
void sr_io_set_cterm_ver(int ver)           { (void)ver; }
void sr_io_set_sdm_probed(int probed)       { (void)probed; }
void sr_io_note_syncterm(void)              { }
int  sr_io_take_grid_probe(void)            { return 0; }
void sr_io_pace_ack(void)                   { }
static unsigned enables, restores;
void sr_out_put(const void *buf, size_t n)
{
	if (n == 5 && memcmp(buf, "\x1b[=6h", n) == 0) enables++;
	if (n == 5 && memcmp(buf, "\x1b[=6l", n) == 0) restores++;
}
static int idle_wakes, idle_warning;
int sr_door_idle_wake(void)
{
	int consumed = idle_warning;
	idle_warning = 0;
	idle_wakes++;
	return consumed;
}
void sr_door_carrier_lost(void)             { }
void sr_audio_caps(int a, int b)            { (void)a; (void)b; }
void sr_audio_set_blob_ok(int on)           { (void)on; }
void sr_audio_underrun(void)                { }
int  sr_config_disc_rotate(void)            { return 0; }
const char *sr_config_launch_dir(void)      { return "."; }

/* A monotonic clock the test drives itself: the byte path arms a 250 ms
 * auto-release dwell, and a test that used the wall clock would either race it
 * or have to sleep. Here time only moves when a case says it does. */
static uint32_t g_now_ms = 1000;
uint32_t sr_plat_now_ms(void)               { return g_now_ms; }

/* An analog control panel, for the second half of this file. Its own directory,
 * so a parallel ctest run cannot race test_games.c over a shared games.ini. */
#define AXIS_DIR "axisfx"

#define REST_PCT(p) ((int16_t)((p) * 32767 / 100))

static void write_fixture(void)
{
	FILE *f;

	mkpath(AXIS_DIR);
	f = fopen(AXIS_DIR "/games.ini", "w");
	fputs("[paperboy]\n"
	      "name        = Paperboy\n"
	      "analog_rest = 45,57\n"
	      "\n"
	      "[bzone]\n"
	      "name        = Battlezone\n", f);
	fclose(f);
}

static int button(unsigned port, unsigned id)
{
	return sr_pad_get(port, RETRO_DEVICE_JOYPAD, 0, id);
}

static void test_controllers(void)
{
	sr_profile_select("pad", NULL);
	type("\x1b[?0;9c\x1b[=1;7;2;1J");
	CHECK(enables == 0);
	type("\x1b[<0;9c\x1b[<0;9c");
	CHECK(enables == 1);
	type("\x1b[=1;7;2;1J\x1b[=2;7;1;304;0;1J\x1b[=2;7;3;16;1;2J"
	     "\x1b[=2;7;3;17;1;2J\x1b[=2;7;3;2;0;65534J\x1b[=4;7J\x1b[=6J");
	/* Interleave devices. Only device 2's frame is complete. */
	type("\x1b[=3;7;1;304;1J\x1b[=3;7;3;16;1J"
	     "\x1b[=1;13;1;3J\x1b[=2;13;3;0;65535;65534J"
	     "\x1b[=3;13;3;0;65534J\x1b[=4;13J");
	CHECK(!button(0, RETRO_DEVICE_ID_JOYPAD_B));
	CHECK(!button(0, RETRO_DEVICE_ID_JOYPAD_LEFT));
	CHECK(button(1, RETRO_DEVICE_ID_JOYPAD_RIGHT));
	CHECK(sr_pad_get(1, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X) == 32767);
	type("\x1b[=3;7;3;17;2J\x1b[=3;7;3;2;36000J\x1b[=4;7");
	CHECK(!button(0, RETRO_DEVICE_ID_JOYPAD_DOWN));
	type("J");
	CHECK(button(0, RETRO_DEVICE_ID_JOYPAD_B));
	CHECK(button(0, RETRO_DEVICE_ID_JOYPAD_LEFT));
	CHECK(button(0, RETRO_DEVICE_ID_JOYPAD_DOWN));
	CHECK(button(0, RETRO_DEVICE_ID_JOYPAD_L2));
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_BUTTON, RETRO_DEVICE_ID_JOYPAD_L2) == 18000);

	/* Invalid values, mismatched arity and oversized numbers can't release B. */
	type("\x1b[=3;7;1;304;2J\x1b[=3;7;1;304;0;9J\x1b[=3;7;1;304;4294967296J\x1b[=4;7J");
	CHECK(button(0, RETRO_DEVICE_ID_JOYPAD_B));
	type("z"); /* both the keyboard and gamepad now hold B */
	type("\x1b[=3;7;1;304;0J\x1b[=4;7J");
	CHECK(button(0, RETRO_DEVICE_ID_JOYPAD_B));
	g_now_ms += 5000;
	sr_input_pump();
	CHECK(!button(0, RETRO_DEVICE_ID_JOYPAD_B));
	CHECK(button(0, RETRO_DEVICE_ID_JOYPAD_DOWN));

	sr_input_release_all();
	sr_input_set_suspended(1);
	type("\x1b[=3;7;1;304;1J\x1b[=4;7J");
	CHECK(sr_input_take_anykey());
	sr_input_set_suspended(0);
	type("\x1b[=3;7;3;16;0J\x1b[=4;7J");
	CHECK(!button(0, RETRO_DEVICE_ID_JOYPAD_B));
	type("\x1b[=3;7;1;304;0J\x1b[=4;7J\x1b[=3;7;1;304;1J\x1b[=4;7J");
	CHECK(button(0, RETRO_DEVICE_ID_JOYPAD_B));
	/* A third announcement is ignored while both ports are occupied. */
	type("\x1b[=1;19;1;1J\x1b[=2;19;1;288;0;1J\x1b[=4;19J");
	type("\x1b[=3;7;3;16;2J\x1b[=5;7J\x1b[=4;7J");
	type("\x1b[=3;19;1;288;1J\x1b[=4;19J");
	CHECK(!button(0, RETRO_DEVICE_ID_JOYPAD_B));
	CHECK(!button(0, RETRO_DEVICE_ID_JOYPAD_RIGHT));
	/* Reconnecting the ignored device announces a fresh ID and claims port 1. */
	type("\x1b[=1;20;1;1J\x1b[=2;20;1;288;0;1J\x1b[=3;20;1;288;1J\x1b[=4;20J");
	CHECK(button(0, RETRO_DEVICE_ID_JOYPAD_B));
	CHECK(!button(1, RETRO_DEVICE_ID_JOYPAD_B));
	/* A resting stick can jitter around any position. Keep every sample for
	 * the game while measuring idle activity from the last deliberate move. */
	int wakes = idle_wakes;
	idle_warning = 1;
	type("\x1b[=3;13;3;0;65532J\x1b[=4;13J");
	CHECK(idle_warning && idle_wakes == wakes);
	CHECK(sr_pad_get(1, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X) == 32766);
	type("\x1b[=3;13;3;0;63534J\x1b[=4;13J\x1b[=3;13;3;0;61534J\x1b[=4;13J");
	CHECK(idle_warning && idle_wakes == wakes);
	type("\x1b[=3;13;3;0;59534J\x1b[=4;13J");
	CHECK(!idle_warning && idle_wakes == wakes + 1);
	CHECK(!button(1, RETRO_DEVICE_ID_JOYPAD_RIGHT));
	type("\x1b[=3;13;3;0;59532J\x1b[=4;13J");
	CHECK(sr_pad_get(1, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X) == 0);
	type("\x1b[=3;13;3;0;52000J\x1b[=4;13J");
	CHECK(sr_pad_get(1, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X) == 26000);
	sr_input_restore_modes();
	sr_input_restore_modes();
	CHECK(restores == 1);
	CHECK(!button(0, RETRO_DEVICE_ID_JOYPAD_B));
}

int main(void)
{
	write_fixture();

	/* --- a cabinet ---------------------------------------------------------- */
	sr_profile_select("arcade", NULL);

	/* At rest the stick is centred. This is the state every cabinet whose driver
	 * never reads an axis must see forever. */
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
	                 RETRO_DEVICE_ID_ANALOG_Y) == 0);

	/* P deflects the right stick UP. Negative, because libretro's Y axis is
	 * DOWN-positive -- and up is the tread going FORWARD, which is the whole
	 * point: it is what Battlezone could not do. */
	type("p");
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
	                 RETRO_DEVICE_ID_ANALOG_Y) < 0);

	/* ...and it must not leak anywhere else: not onto the other axis of the same
	 * stick, not onto the LEFT stick (which on the Intellivision is the disc),
	 * and above all not as a BUTTON. The axis ids live in pad-array slots above
	 * the last RetroPad id; if sr_pad_get() ever passed one through as a button,
	 * pressing P would press R3 at the core. */
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
	                 RETRO_DEVICE_ID_ANALOG_X) == 0);
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_Y) == 0);
	CHECK(sr_pad_get(0, RETRO_DEVICE_JOYPAD, 0, SR_AXIS_RIGHT_Y_NEG) == 0);
	CHECK(sr_pad_get(0, RETRO_DEVICE_JOYPAD, 0, SR_AXIS_RIGHT_Y_POS) == 0);
	CHECK(sr_pad_get(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R3) == 0);

	/* The dwell expires and the stick centres itself. A tread left running
	 * because a key-up never came is a tank that drives off on its own. */
	g_now_ms += 5000;
	sr_input_pump();
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
	                 RETRO_DEVICE_ID_ANALOG_Y) == 0);

	/* ; deflects the other way: the same tread in reverse. */
	type(";");
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
	                 RETRO_DEVICE_ID_ANALOG_Y) > 0);

	/* Both at once is a stick pulled two ways -- centred, not one side winning.
	 * On the cabinet it is both tread levers held against each other. */
	type("p");
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
	                 RETRO_DEVICE_ID_ANALOG_Y) == 0);

	/* The stick is the SECOND one. The d-pad keys keep driving the first, as
	 * buttons, exactly as they did before any of this existed. */
	g_now_ms += 5000;
	sr_input_pump();
	type("w");
	CHECK(sr_pad_get(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP) == 1);
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
	                 RETRO_DEVICE_ID_ANALOG_Y) == 0);

	/* --- the second player ---------------------------------------------------
	 * A cabinet's coin and start buttons are per-player inputs: 2-player start is
	 * START on port 1, and no key on port 0 reaches it. Same path, same pump --
	 * what changes is which controller the core reads it off. */
	g_now_ms += 5000;
	sr_input_pump();
	type("2");
	CHECK(sr_pad_get(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START) == 1);
	CHECK(sr_pad_get(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START) == 0);

	/* Player 2's stick is player 1's five columns right, and lands on port 1
	 * alone: a key that moved both players would be worse than one that moved
	 * neither. */
	g_now_ms += 5000;
	sr_input_pump();
	type("i");
	CHECK(sr_pad_get(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP) == 1);
	CHECK(sr_pad_get(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP) == 0);

	/* ...and player 1 keeps his, the arrows included -- most cabinets alternate
	 * turns on one set of controls, and those play on port 0 whoever is holding
	 * them. */
	g_now_ms += 5000;
	sr_input_pump();
	type("w");
	CHECK(sr_pad_get(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP) == 1);
	CHECK(sr_pad_get(1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP) == 0);
	g_now_ms += 5000;
	sr_input_pump();

	/* --- an ANALOG control panel ---------------------------------------------
	 * A handlebar is not a switch. Paperboy reads its bars through the cabinet's
	 * ADC, and the value it reads when nobody is touching them is NOT the middle
	 * of the converter's range -- measured at 45% of the stick's travel, with the
	 * speed axis at 57%. A frontend that answers "centred" hands the driver a
	 * handlebar turned left and pushed flat out, which is the bug this reads on:
	 * the bike rode itself into the curb before the player touched a key.
	 *
	 * games.ini carries the measurement, so the door needs no per-game C. */
	sr_games_load(AXIS_DIR, "paperboy.zip");

	/* Nothing held: the stick sits where the cabinet's handlebar sits. */
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_X) == REST_PCT(45));
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_Y) == REST_PCT(57));

	/* A steering key deflects that axis fully -- a keyboard has no half-press,
	 * and the cabinet's stops are where the bars actually go -- and leaves the
	 * other axis alone. Turning must not also change gear. */
	type("a");
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_X) < 0);
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_Y) == REST_PCT(57));

	/* Released, the bars spring back to REST -- not to centre. Centre is where
	 * the door used to leave them, and it is a turn. */
	g_now_ms += 5000;
	sr_input_pump();
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_X) == REST_PCT(45));

	type("d");
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_X) > REST_PCT(45));

	/* Both ways at once is a handlebar held against itself: rest, not a winner. */
	type("a");
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_X) == REST_PCT(45));
	g_now_ms += 5000;
	sr_input_pump();

	/* The d-pad bits keep going out unchanged. A cabinet can read both, and the
	 * ones that read only the stick ignore them exactly as they always have. */
	type("w");
	CHECK(sr_pad_get(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP) == 1);
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_Y) < REST_PCT(57));
	g_now_ms += 5000;
	sr_input_pump();

	/* Player 2's panel is the same machine: his port rests in the same place, so
	 * a two-player analog cabinet does not drive one player into the curb. */
	CHECK(sr_pad_get(1, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_X) == REST_PCT(45));
	type("j");
	CHECK(sr_pad_get(1, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_X) < 0);
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_X) == REST_PCT(45));
	g_now_ms += 5000;
	sr_input_pump();

	/* The second stick is untouched by any of it: a twin-stick cabinet and an
	 * analog one are different machines, and the right stick answers only P/;. */
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
	                 RETRO_DEVICE_ID_ANALOG_Y) == 0);

	/* --- and every OTHER cabinet is byte for byte what it was ----------------
	 * A section with no analog_rest is a digital control panel, which is nearly
	 * all of them. Its left stick must read dead centre whatever the player
	 * holds, or a driver that polls an axis it does not use starts drifting. */
	sr_games_load(AXIS_DIR, "bzone.zip");
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_X) == 0);
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_Y) == 0);
	type("a");
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
	                 RETRO_DEVICE_ID_ANALOG_X) == 0);
	CHECK(sr_pad_get(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT) == 1);
	g_now_ms += 5000;
	sr_input_pump();

	/* --- a cartridge console ------------------------------------------------
	 * The other two consoles ship the SAME binary. On a gamepad profile P and ;
	 * are unbound and the analog stick is dead, so a core that polls it reads a
	 * centred stick -- byte for byte what it read before the cabinet grew a
	 * second one. */
	g_now_ms += 5000;
	sr_input_pump();
	sr_profile_select("pad", NULL);
	type("p");
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
	                 RETRO_DEVICE_ID_ANALOG_Y) == 0);
	type(";");
	CHECK(sr_pad_get(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT,
	                 RETRO_DEVICE_ID_ANALOG_Y) == 0);

	test_controllers();
	remove(AXIS_DIR "/games.ini");
	printf("%s: %d failure(s)\n", failures ? "FAIL" : "ok", failures);
	return failures != 0;
}
