/*
 * test_keymap.c -- unit test for syncduke_map_key() (terminal byte/seq -> scancode).
 *
 * syncduke_input.c is engine-independent, so this links it directly with no Duke/SDL
 * (plus termgfx/caps.c, which syncduke_input.c uses to parse the JXL cap-probe reply,
 * and termgfx/sixel.c for the sixel probe verdicts). Build+run:
 *   cc -I../Game/src -I../../termgfx -I../../../xpdev -ffunction-sections -Wl,--gc-sections -o ../build/test_keymap test_keymap.c \
 *      ../syncduke_input.c ../../termgfx/caps.c ../../termgfx/keymode.c \
 *      ../../termgfx/sixel.c ../../termgfx/controller.c ../../termgfx/termgfx_plat.c && ../build/test_keymap
 *
 * syncduke_door.c is NOT linked: it now reaches the door32/idle/config layers, which
 * would drag in xpdev for a key test. Its handful of entry points are stubbed below.
 */

#include <stdio.h>
#include <string.h>
#include "../syncduke.h"
#include "audio_mgr.h"
#include "keyboard.h"

/* syncduke_input.c calls these (DSR pacing ack, Ctrl-S stats toggle) -- defined in
 * syncduke_io.c, which the keymap test doesn't link. Stub them; not exercised here. */
void syncduke_pace_ack(void) { }
void syncduke_stats_toggle(void) { }
void syncduke_depth_cycle(void) { }
void syncduke_tier_cycle(void) { }
void syncduke_node_userlist_request(void) { }
void syncduke_out_put(const void *buf, size_t len) { (void)buf; (void)len; }   /* kitty-flag push: not exercised here */

/* syncduke_node.c's page-compose hooks the pump routes keys through -- stub them. */
int  syncduke_node_composing(void) { return 0; }
void syncduke_node_compose_key(int c) { (void)c; }
void syncduke_node_page_request(void) { }
void syncduke_term_restore(void) { }   /* hangup path's terminal restore: no terminal here */

/* syncduke_door.c / syncduke_io.c entry points the pump calls (see the note up top). */
int  syncduke_door_socket(void) { return -1; }   /* dev mode: EOF is not a hangup */
void syncduke_hangup(const char *r) { (void)r; }
int  syncduke_idle_wake(void) { return 0; }
int  syncduke_idle_check(void) { return 0; }
void syncduke_set_sdm_probed(int v) { (void)v; }
void syncduke_set_cterm_ver(int v) { (void)v; }
void termgfx_audio_set_blob_ok(termgfx_audio_t *m, int v) { (void)m; (void)v; }
int  termgfx_term_parse_status(const uint8_t *b, int n) { (void)b; (void)n; return -1; }

/* termgfx audio + pacing the pump touches (music-key / native-turn paths) -- stub out. */
uint32_t syncduke_rtt(void) { return 0; }
termgfx_audio_t *sd_audio;
void termgfx_audio_feed(termgfx_audio_t *m, const uint8_t *b, int n) { (void)m; (void)b; (void)n; }
int  termgfx_audio_tier(const termgfx_audio_t *m) { (void)m; return -1; }
void sd_music_pending_retry(void) { }


void syncduke_hsteer(int *center_col, int *half_cols) { if (center_col) *center_col = 40; if (half_cols) *half_cols = 40; }
/* syncduke_door.c's hangup() logs via syncduke_log() (in syncduke_log.c, not linked here). */
void syncduke_log(const char *fmt, ...) { (void)fmt; }

static int fails;
#define GP 1   /* gameplay */
#define MN 0   /* menu / text-entry */

static void expect(const char *what, const char *seq, int len, int gp, int want)
{
	int got = syncduke_map_key(seq, len, gp);
	if (got != want) {
		printf("FAIL %-16s want %3d got %3d\n", what, want, got);
		fails++;
	} else {
		printf("ok   %-16s -> %3d\n", what, got);
	}
}

int main(void)
{
	/* universal (same in both modes) */
	expect("ESC",         "\x1b", 1, GP, sc_Escape);
	expect("Enter(CR)",   "\r",   1, GP, sc_Return);
	expect("Enter(LF)",   "\n",   1, GP, sc_Return);
	expect("Tab",         "\t",   1, GP, sc_Tab);
	expect("Backspace",   "\x7f", 1, GP, sc_BackSpace);
	expect("Up(CSI)",     "\x1b[A", 3, GP, sc_UpArrow);
	expect("Down(CSI)",   "\x1b[B", 3, GP, sc_DownArrow);
	expect("Right(CSI)",  "\x1b[C", 3, GP, sc_RightArrow);
	expect("Left(CSI)",   "\x1b[D", 3, GP, sc_LeftArrow);
	expect("Up(SS3)",     "\x1bOA", 3, GP, sc_UpArrow);

	/* gameplay action layer (SyncDOOM-style) */
	expect("Fire(Space)", " ",    1, GP, sc_LeftControl);
	expect("Forward(W)",  "w",    1, GP, sc_UpArrow);
	expect("Back(S)",     "s",    1, GP, sc_DownArrow);
	expect("StrafeL(A)",  "a",    1, GP, sc_Comma);
	expect("StrafeR(D)",  "d",    1, GP, sc_Period);
	expect("Use(E)",      "e",    1, GP, sc_Space);
	expect("Jump(Q)",     "q",    1, GP, sc_A);
	/* AutoRun moved to Ctrl-R, so plain R now reaches Duke's Steroids hotkey.
	 * Ctrl-R itself is handled a layer up, in handle_key(), not map_ascii(). */
	expect("Steroids(R)", "r",    1, GP, sc_R);
	expect("Crouch(Z)",   "z",    1, GP, sc_Z);     /* falls through to literal */
	expect("Weapon3",     "3",    1, GP, sc_3);
	expect("Holo(H)",     "h",    1, GP, sc_H);     /* inventory letter, literal */

	/* menu / text-entry: action layer OFF -> letters & space literal */
	expect("menu Space",  " ",    1, MN, sc_Space);
	expect("menu w",      "w",    1, MN, sc_W);
	expect("menu a",      "a",    1, MN, sc_A);
	expect("menu Up",     "\x1b[A", 3, MN, sc_UpArrow);   /* nav still works */
	expect("menu Enter",  "\r",   1, MN, sc_Return);

	expect("unknown",     "~",    1, GP, -1);

	printf(fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
	return fails ? 1 : 0;
}
