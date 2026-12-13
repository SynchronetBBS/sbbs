/*
 * syncduke_input.c -- terminal input -> Build/Duke keyboard state.
 *
 * The engine's keyboard.c pulls a raw scancode byte from _readlastkeyhit() and
 * runs it through keyhandler() (low 7 bits = scancode, 0x80 bit = release). The
 * SDL build fed that from SDL key-down/up events; we feed it from terminal bytes.
 *
 * The hard part is that a terminal has NO key-up: holding a key produces auto-
 * repeated key-DOWN bytes and nothing on release. So each mapped byte enqueues a
 * key-down immediately and arms a synthetic key-up SYNCDUKE_KEY_HOLD *frames* later; a
 * fresh byte for the same key re-arms the hold (auto-repeat keeps it down).
 *
 * The hold is counted in PRESENTED FRAMES, not totalclock ticks. Duke reads the
 * keyboard by POLLING KB_KeyDown[] once per frame (the menu also self-debounces
 * via KB_ClearKeyDown), so a key must stay down across at least one full frame to
 * be reliably seen. Tying expiry to frames (advanced once per _nextpage) -- rather
 * than to wall-clock ticks, which also advance during the engine's busy-wait
 * _idle()/KB_KeyWaiting loops -- guarantees that and is independent of how long a
 * frame takes to encode/transmit. (Ticks raced: a fast key-up fired mid-frame
 * before the menu ever polled it, so taps were dropped.)
 *
 * This file is self-contained (engine-independent: it only needs the sc_* #define
 * constants from keyboard.h) so the keymap can be unit-tested standalone. The
 * caller passes the engine's totalclock as `now`.
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <winsock2.h>   /* the door input source is a Winsock SOCKET (recv/ioctlsocket) */
  #include <windows.h>    /* QueryPerformanceCounter (monotonic clock) */
#else
  #include <unistd.h>
  #include <fcntl.h>
  #include <errno.h>
  #include <time.h>
#endif

#include "geometry.h"   /* termgfx: TERMGFX_SIXEL_SAFE_MAX */
#include "sixel.h"      /* termgfx: termgfx_sixel_vscale_verdict */
#include "controller.h"
#include "syncduke.h"
#include "keyboard.h"   /* sc_* scancode constants (pure #defines) */
#include "keymode.h"  /* termgfx: key-mode negotiation + kitty/evdev decode */
#include "termgfx_plat.h"  /* termgfx: termgfx_plat_tty_raw() -- the tty line discipline */
#include "caps.h"       /* termgfx: termgfx_caps_parse_jxl (cap-probe reply scan) */
#include "term.h"       /* termgfx: termgfx_term_parse_status (DECSSDT reply scan) */
#include "audio_mgr.h"  /* termgfx: SyncTERM audio-APC manager (cap-probe feed) */

extern termgfx_audio_t *sd_audio;   /* the audio manager (owned by syncduke_io.c) */

/* How many presented frames a key stays "down" after its last byte -- this bridges
 * the gaps in terminal auto-repeat so a held key reads as continuously down. Three
 * sliders (Setup Controls, ala SyncDoom): KEY TAP (a fresh single press), KEY HOLD (a
 * repeat byte of an already-held key), and a separate TURN HOLD for the turn keys
 * (Left/Right arrows). Stored as 0..63 slider values; frames = 1 + v/9 (so default
 * 9 -> 2 frames, the old constant). FAST TURN defeats Duke's turn-accel ramp (which a
 * terminal's gappy repeat keeps resetting -> you'd otherwise stay stuck turning slow). */
static int     g_tap_bar   = 9;   /* KEY TAP   slider (0..63) -> 2 frames (a fresh press) */
static int     g_hold_bar  = 9;   /* KEY HOLD  slider (0..63) -> 2 frames (a repeat byte) */
static int     g_turn_bar  = 27;  /* TURN HOLD slider (0..63) -> 4 frames (turn keys) */
/* FAST TURN: a turbo boost to the continuous arrow-key turn rate (Setup Controls). The base
 * TURN SPEED is already responsive; this adds ~50% for extra-fast turning. Default OFF;
 * toggleable in Setup Controls and persisted to duke3d.cfg. */
volatile int   syncduke_fast_turn;  /* -> syncduke_key_turn rate in this file */

/* ---- raw scancode-byte queue (what _readlastkeyhit drains) ---- */
#define RAWQ_SZ 256
static uint8_t rawq[RAWQ_SZ];
static int     rawq_head, rawq_tail;

static void rawq_emit(uint8_t b)
{
	int nt = (rawq_tail + 1) & (RAWQ_SZ - 1);
	if (nt == rawq_head)
		return;                 /* full: drop (never happens in practice) */
	rawq[rawq_tail] = b;
	rawq_tail = nt;
}

/* A keyboard release must leave a controller-held scancode down. */
static uint8_t pad_down[128];
static void rawq_push(uint8_t b)
{
	if (!pad_down[b & 127])
		rawq_emit(b);
}

int syncduke_input_has_raw(void) { return rawq_head != rawq_tail; }

int syncduke_input_pop_raw(void)
{
	uint8_t b;
	if (rawq_head == rawq_tail)
		return 0;
	b = rawq[rawq_head];
	rawq_head = (rawq_head + 1) & (RAWQ_SZ - 1);
	return b;
}

/* ---- per-scancode synthetic-release tracking ---- */
static uint8_t held[128];        /* scancode currently down (awaiting auto-release) */
static int32_t release_at[128];  /* frame counter value at which to release it */

/* kitty keyboard protocol active: the terminal answered our CSI?u progressive-enhancement
 * query, so keys arrive as CSI-u events with explicit press/repeat/release.  That gives the
 * door true key-up (crisp hold-to-move) instead of the auto-release timeout below.  Set when
 * the report lands (csi_final 'u' case), which also pushes our flags (CSI>11u). */
/* The negotiated key mode (enable/restore sequences, evdev-wins precedence and
 * the settle window all live in ../termgfx/keymode.h, shared with the sibling
 * doors).  What stays here is Duke's own key -> Build-scancode map. */
static termgfx_keymode_t g_km;

/* Sticky-crouch toggle -- BYTE PATH ONLY.  A plain terminal has no key-up (auto-repeat is
 * laggy), so momentary crouch (hold Z) is unusable there: instead 'z' toggles this latch and
 * we re-assert the Crouch scancode (sc_Z) every pump while it's on -- press once to crouch,
 * again to stand.  Under a NATIVE key-up path (kitty keyboard / SyncTERM evdev) crouch is
 * instead MOMENTARY like the original -- 'z' flows through hold_press/hold_release (hold to
 * duck, release to stand) -- so this latch stays 0 there. */
static int g_crouch_toggle;

/* PgUp/PgDn look "notch" (syncduke_pitch_step), consumed each tic in processinput() (player.c): one
 * fixed step per press.  Used on the BYTE path (no reliable key-up) -- a tap tilts a deterministic
 * step and STAYS; auto-repeat ramps it.  Under NATIVE key-up (kitty/evdev) the door instead drives
 * the engine's real Look_/Aim_ keys (look_hold below), so pitch matches the original exactly.
 * Signed: + = up, - = down. */
volatile int syncduke_pitch_step;

/* F1 help request (door -> game).  The door sets this to 1 when F1 is pressed in gameplay;
 * game.c opens the GAME CONTROLS screen (menu case 707) over the game and flips it to 2
 * ("showing"); menues.c clears it to 0 and resumes gameplay when the screen is dismissed.
 * Replaces Duke's built-in F1HELP (the DOS keyboard chart, wrong for a terminal door). */
volatile int syncduke_help_request;

/* `now` is the presented-frame counter (see file header), NOT totalclock. */
/* While the Ctrl-P page compose is open, keys reach the scancode layer on the kitty/
 * evdev paths (and Esc on every path, via the byte-path lone-ESC).  Route Enter/Esc/
 * Backspace to the compose and swallow everything else, so nothing reaches the game
 * while you type.  Printable text is captured earlier, in handle_key(). */
static int compose_eat_sc(int sc)
{
	if (!syncduke_node_composing())
		return 0;
	if (sc == sc_Escape)         syncduke_node_compose_key(0x1b);
	else if (sc == sc_Return)    syncduke_node_compose_key('\r');
	else if (sc == sc_BackSpace) syncduke_node_compose_key(0x08);
	return 1;
}

static void press(int sc, int now)
{
	/* A genuine keystroke (legacy-byte path). Hooked here and in hold_press()
	 * rather than at their common rawq_push(), because syncduke_input_expire()
	 * synthesizes key-ups through that -- which would forge activity for a
	 * player who has already walked away. */
	if (syncduke_idle_wake())
		return;                 /* it answered the countdown: consumed */

	if (sc <= 0 || sc >= 128)
		return;
	if (compose_eat_sc(sc))
		return;
	rawq_push((uint8_t)sc);          /* key-down */
	{   /* Pick the hold: turn keys (Left/Right) use TURN HOLD; otherwise a fresh press
		 * uses KEY TAP, a repeat byte of an already-held key uses KEY HOLD. */
		int bar;
		if (sc == sc_LeftArrow || sc == sc_RightArrow)
			bar = g_turn_bar;
		else if (held[sc])
			bar = g_hold_bar;
		else
			bar = g_tap_bar;
		release_at[sc] = now + 1 + bar / 9;
	}
	held[sc] = 1;
}

void syncduke_input_expire(int now)
{
	int sc;
	/* Auto-release timed-out presses.  kitty-HELD movement keys carry a far-future release_at
	 * (see hold_press) so they stay down until the explicit key-up; momentary press() keys
	 * (F-keys, Center) still time out here -- needed so they don't stick under kitty. */
	for (sc = 1; sc < 128; sc++) {
		if (held[sc] && (int32_t)(now - release_at[sc]) >= 0) {
			rawq_push((uint8_t)(sc | 0x80));    /* key-up */
			held[sc] = 0;
		}
	}
}

/* Explicit key-down/up with held-state tracking: used by any input path that gives a real key-up
 * (kitty keyboard protocol, SyncTERM evdev reports) instead of the byte-path auto-release timeout.
 * A repeat re-asserts an existing down (idempotent); release clears it. */
static void hold_press(int sc)
{
	/* The native (kitty/evdev) key-down path -- the other REAL input source. */
	if (syncduke_idle_wake())
		return;

	if (sc <= 0 || sc >= 128)
		return;
	if (compose_eat_sc(sc))
		return;
	if (!held[sc])
		rawq_push((uint8_t)sc);          /* key-down (once; repeats don't re-push) */
	held[sc]       = 1;
	release_at[sc] = INT32_MAX;          /* held until the explicit key-up; expire() won't fire */
}

static void hold_release(int sc)
{
	/* A real key-up counts as presence, but is never CONSUMED: swallowing a
	 * release would leave the key stuck down in the engine. */
	(void)syncduke_idle_wake();

	if (sc <= 0 || sc >= 128)
		return;
	if (held[sc]) {
		rawq_push((uint8_t)(sc | 0x80)); /* key-up */
		held[sc] = 0;
	}
}

/* Native (kitty/evdev) held look/aim: drive the engine's real Look_/Aim_ scancode `sc` so the engine
 * does the authentic pitch itself -- Look_Up/Down (PgUp/PgDn, KP9/KP3 -> sc_kpad_9/3) auto-center on
 * release; Aim_Up/Down (Home/End, KP7/KP1 -> sc_kpad_7/1) hold position.  Same pattern as Look_Right
 * (Delete).  ev: 3 = release, else press/repeat (re-assert the hold). */
static void look_hold(int sc, int ev)
{
	if (ev == 3)
		hold_release(sc);
	else
		hold_press(sc);
}

int syncduke_kitty_active(void) { return termgfx_keymode_kitty_active(&g_km); }

/* The negotiated key mode, for syncduke_io.c's terminal-restore path (which
 * undoes whatever was enabled here).  Owned by this module because this is where
 * the CTDA / CSI?u replies are parsed. */
termgfx_keymode_t *syncduke_keymode(void) { return &g_km; }

/* SyncTERM (CTerm) "physical key event reporting" active: the CTDA probe reply advertised
 * cap 8, so we enabled it (CSI=1h reports + CSI=2h suppress-translation) and keys now arrive
 * as CSI = <evdev-code>[;...] K (press) / k (release) edges instead of translated bytes.  Like
 * kitty this gives true key-up (crisp hold-to-move); unlike kitty the identity is a LAYOUT-
 * INDEPENDENT physical scancode (WASD works on AZERTY/Dvorak) and modifiers are their own keys.
 * SyncTERM doesn't speak kitty and kitty terminals don't advertise CTDA cap 8, so the two paths
 * are mutually exclusive in practice; the negotiation guards enforce it regardless. */
static unsigned g_evdev_mods;             /* held modifiers, TERMGFX_MOD_* */

/* Enable-time settle window.  When SyncTERM enters physical-key mode it immediately RESYNCS the
 * keys held at that instant -- emitting a PRESS report for each (e.g. the key still held from
 * selecting the door at the BBS menu).  We must not act on those, or a stray held key would skip
 * Duke's opening sequence.  So for a short window after enabling we DROP non-modifier press edges
 * (releases and modifier tracking are always honoured, so nothing sticks).  The resync arrives
 * within ~1 round-trip, well inside this window; evdev sends no auto-repeat, so one drop suffices
 * even if the key stays physically down. */
int syncduke_evdev_active(void) { return termgfx_keymode_evdev_active(&g_km); }

/*
 * Map one terminal byte or escape sequence to a Build scancode (or -1).
 *
 * The control scheme mirrors src/doors/syncdoom's: a terminal has no mouse and
 * no key-up, so movement/turn/strafe live on WASD + the arrow keys and the
 * action keys are plain bytes. We emit the Build SCANCODE that Duke's default
 * config binds to each action (see Game/src/_functio.h keydefaults):
 *
 *   W/S  -> forward/back   = Up/Down arrow scancodes (Move_Forward/Backward)
 *   A/D  -> strafe L/R     = ',' / '.'               (Strafe_Left/Right)
 *   arrows: Up/Down move, Left/Right TURN            (Turn_Left/Right)
 *   Space-> Fire           = Left Ctrl               (Fire)   <- the plain fire key
 *   E    -> Open/Use       = Space                   (Open)
 *   Q    -> Jump           = A                       (Jump)
 *   ^R   -> AutoRun toggle = CapsLock                (AutoRun; plain R stays
 *                                                     Duke's Steroids hotkey)
 *   Tab  -> Map;  Enter/Esc/Backspace -> menu/turn-around;  1..0 -> weapon select
 *   other letters keep their own scancode, so Duke's letter-bound inventory
 *   (H/J/N/M ...) and Z=Crouch still work.
 *
 * `gameplay` gates the action layer: when 0 (in a menu / typing a save name) the
 * WASD/Space remaps are skipped so letters and Space arrive literally. Arrow and
 * edit keys map the same in both modes (menu navigation needs them).
 *
 * Duke's arrow scancodes are single bytes here (0x5a/0x6a/0x6b/0x6c) -- the
 * engine already collapsed the PC extended-key (0xe0) encoding.
 */
static int syncduke_letter_sc(unsigned char c)
{
	static const uint8_t a2sc[26] = {
		sc_A, sc_B, sc_C, sc_D, sc_E, sc_F, sc_G, sc_H, sc_I, sc_J,
		sc_K, sc_L, sc_M, sc_N, sc_O, sc_P, sc_Q, sc_R, sc_S, sc_T,
		sc_U, sc_V, sc_W, sc_X, sc_Y, sc_Z
	};
	if (c >= 'a' && c <= 'z')
		c -= 32;
	if (c >= 'A' && c <= 'Z')
		return a2sc[c - 'A'];
	if (c >= '1' && c <= '9')
		return sc_1 + (c - '1');        /* sc_1..sc_9 contiguous */
	if (c == '0')
		return sc_0;
	return -1;
}

int syncduke_map_key(const char *seq, int len, int gameplay)
{
	unsigned char c;

	if (len <= 0)
		return -1;

	/* arrow / cursor escape sequences (CSI "ESC [ X" or SS3 "ESC O X") */
	if (len >= 3 && seq[0] == 0x1b && (seq[1] == '[' || seq[1] == 'O')) {
		switch (seq[2]) {
			case 'A': return sc_UpArrow;     /* forward / menu-up    */
			case 'B': return sc_DownArrow;   /* back / menu-down     */
			case 'C': return sc_RightArrow;  /* turn right / menu-rt */
			case 'D': return sc_LeftArrow;   /* turn left / menu-lt  */
			default:  return -1;
		}
	}

	if (len != 1)
		return -1;
	c = (unsigned char)seq[0];

	/* universal edit/control keys (both modes) */
	switch (c) {
		case 0x1b: return sc_Escape;
		case '\r':
		case '\n': return sc_Return;
		case '\t': return sc_Tab;
		case 0x08:
		case 0x7f: return sc_BackSpace;
	}

	if (gameplay) {
		switch (c) {
			case ' ':           return sc_LeftControl;  /* Fire         */
			case 'w': case 'W': return sc_UpArrow;      /* forward      */
			case 's': case 'S': return sc_DownArrow;    /* back         */
			case 'a': case 'A': return sc_Comma;        /* strafe left  */
			case 'd': case 'D': return sc_Period;       /* strafe right */
			case 'e': case 'E': return sc_Space;        /* Open/Use     */
			case 'q': case 'Q': return sc_A;            /* Jump         */
			case '[':           return sc_OpenBracket;  /* Inventory <- (select prev) */
			case ']':           return sc_CloseBracket; /* Inventory -> (select next) */
		}
		/* fall through: r=Steroids, z=crouch, inventory letters (H/J/N/M ...), weapon digits.
		 * AutoRun moved to Ctrl-R (handle_key) so plain R reaches Duke's Steroids hotkey. */
	} else {
		if (c == ' ')
			return sc_Space;        /* menus/text: space is its own key */
	}

	return syncduke_letter_sc(c);
}

/* ---- terminal pixel-canvas size, learned from probe replies (0 = unknown) ---- */
static int g_term_px_w, g_term_px_h;    /* text-area px (ESC[14t / cell*grid estimate): sixel/out sizing */
static int g_cell_w, g_cell_h;          /* cell pixel size from ESC[16t */
static int g_gfx_w, g_gfx_h;            /* graphics-canvas px from XTSMGRAPHICS: JXL fill/center */
static int g_grid_rows, g_grid_cols;    /* text grid, from the startup size probe's cursor report */
static int g_px_exact;                  /* term_px came from ESC[14t (authoritative): don't re-estimate */

/* syncduke.ini [video] use_cell_size: when the terminal didn't report exact pixels
 * (ESC[14t), estimate the window from its reported CELL size (ESC[16t) x the text grid
 * rather than assuming an 8x16 font -- so a non-SyncTERM sixel terminal with a larger
 * font still fills its window. Set by syncduke_config.c; default on. */
int syncduke_use_cell_size = 1;

/* (Re)derive the text-area pixel size from the best available probe data, unless
 * ESC[14t already gave it exactly. Called whenever a cell-size or grid report lands,
 * so the two replies can arrive in either order. */
static void syncduke_estimate_px(void)
{
	int cw, ch;
	if (g_px_exact || g_grid_rows <= 0 || g_grid_cols <= 0)
		return;
	cw = (syncduke_use_cell_size && g_cell_w > 0) ? g_cell_w : 8;
	ch = (syncduke_use_cell_size && g_cell_h > 0) ? g_cell_h : 16;
	g_term_px_w = g_grid_cols * cw;
	g_term_px_h = g_grid_rows * ch;
}

int syncduke_term_px_w(void) { return g_term_px_w; }
int syncduke_term_px_h(void) { return g_term_px_h; }
int syncduke_term_cell_w(void) { return g_cell_w; }
int syncduke_term_cell_h(void) { return g_cell_h; }

/* Terminal text-row count for the bottom-anchored stats strip: the size-probe's
 * cursor report is authoritative; fall back to pixel-canvas / cell height, then 24. */
int syncduke_term_rows(void)
{
	if (g_grid_rows > 0)
		return g_grid_rows;
	if (g_term_px_h > 0 && g_cell_h > 0)
		return g_term_px_h / g_cell_h;
	return 24;
}

/* Terminal text-column count, same precedence as syncduke_term_rows(). The text tier
 * renders one game cell per terminal character cell, so it must use the REAL grid --
 * dividing the pixel canvas by a hardcoded 8 overcounts columns on any terminal whose
 * cell isn't 8px wide (e.g. Windows Terminal), spilling the render past the canvas. */
int syncduke_term_cols(void)
{
	if (g_grid_cols > 0)
		return g_grid_cols;
	if (g_term_px_w > 0 && g_cell_w > 0)
		return g_term_px_w / g_cell_w;
	return 80;
}
/* Real graphics canvas for image-fill: XTSMGRAPHICS if SyncTERM answered it, else
 * the text-area pixels (ESC[14t / estimate), so non-SyncTERM terminals still fill. */
/* No graphics geometry advertised (xterm ships with window ops OFF, so it answers
 * neither ESC[14t nor XTSMGRAPHICS): assume xterm's default 1000x1000 ceiling rather
 * than trusting a cols*cell estimate it may refuse to draw. An oversized sixel is
 * DISCARDED WHOLE, not clipped -- a black screen, not a cropped one. */
int syncduke_canvas_w(void) { return g_gfx_w > 0 ? g_gfx_w : g_term_px_w; }
int syncduke_canvas_h(void) { return g_gfx_h > 0 ? g_gfx_h : g_term_px_h; }

/* The terminal's advertised sixel GRAPHICS geometry, or 0 if it never said. The
 * caller clamps what it DRAWS to this (an oversized sixel is discarded whole), but
 * must still CENTER against the real canvas above -- clamping the canvas itself
 * pins the image to the left of a big window. */
int syncduke_gfx_w(void) { return g_gfx_w; }
int syncduke_gfx_h(void) { return g_gfx_h; }

/* Incremental CSI parser state -- bytes of an escape sequence (and of a probe
 * reply) can split across reads, so it persists between syncduke_input_pump() calls. */
static enum { P_NORMAL, P_ESC, P_CSI, P_APC, P_APC_ESC } pstate;
static unsigned apc_len;   /* bytes swallowed in the current APC/string seq (bail if unterminated) */

/* Lone-ESC disambiguation: a bare ESC (Escape key) shares its first byte with the
 * start of an escape sequence (arrows = ESC[A, etc.). Once the socket holds nothing
 * more and SYNCDUKE_ESC_MS has passed we deliver the pending ESC as Escape -- without
 * this the menu key only registers when the NEXT key is hit. */
#define SYNCDUKE_ESC_MS 50
static uint32_t g_esc_at_ms;

/* read()s per pump. Enough that the terminal is normally drained (so a split sequence
 * completes in the same pump), bounded so a flooding client cannot stall the frame. */
#define SYNCDUKE_PUMP_READS 16

static uint32_t syncduke_in_now_ms(void)
{
#ifdef _WIN32
	static LARGE_INTEGER freq;
	LARGE_INTEGER        c;
	if (freq.QuadPart == 0)
		QueryPerformanceFrequency(&freq);
	QueryPerformanceCounter(&c);
	return (uint32_t)((uint64_t)c.QuadPart * 1000ULL / (uint64_t)freq.QuadPart);
#else
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint32_t)(t.tv_sec * 1000u + t.tv_nsec / 1000000u);
#endif
}
static char csi_intro;          /* '[' or 'O' */
static char csi_par[96];        /* parameter bytes between intro and final */

/* SyncTERM detected? A device-attributes reply to our ESC[<c (CTDA) query that
 * carries a '<' marker (CTDA) or a '=' "CTerm" version is SyncTERM-specific. Only
 * SyncTERM honors the cterm 2x-both-axes sixel scaling, so the door uses it only
 * when this is set (portable vertical-only aspect otherwise). */
static int g_is_syncterm;
int syncduke_is_syncterm(void) { return g_is_syncterm; }

/* JXL support, learned from SyncTERM's reply to our APC Q;JXL query (CTQJS, sent
 * once at term-enter): ESC[=1;{0,1}-n. 1 = the terminal can decode JPEG XL, so the
 * present path serves the JXL/APC tier (far smaller frames) instead of sixel. */
static int g_jxl_supported;
int syncduke_jxl_supported(void) { return g_jxl_supported; }
static int g_img_blob_ok;   /* CTerm >= 1.329: draw JXL inline (DrawJXLBlob, no cache) */
int syncduke_img_blob_ok(void) { return g_img_blob_ok; }

static int g_img_zoom_ok;   /* CTerm >= 1.332: terminal-side integer upscale (APC ZX/ZY) */
int syncduke_img_zoom_ok(void) { return g_img_zoom_ok; }

/* Sixel vertical-scaling probe (termgfx sixel.h): the door draws the same sliver
 * with pan=1 then pan=2 and we compare how far the cursor advanced. Armed only for
 * a non-SyncTERM sixel terminal -- SyncTERM scales both axes anyway. The rows come
 * from the CPR handler below, which already parses them for the size probe. */
static int g_vscale_rows[TERMGFX_SIXEL_PROBE_ROWS];
static int g_vscale_n     = -1;   /* -1 = not armed; 0..N = reports collected */
static int g_vscale_ok    = 0;    /* verdict: terminal honors pan */
static int g_vscale_done  = 0;

void syncduke_vscale_arm(void)   { g_vscale_n = 0; g_vscale_done = 0; }
int  syncduke_vscale_done(void)  { return g_vscale_done; }
int  syncduke_sixel_vscale(void) { return g_vscale_ok; }

static int g_status_type = -1;   /* pre-door DECSSDT status-line type (DECRQSS reply); -1 = not captured */
int syncduke_status_type(void) { return g_status_type; }

/* Sixel support + "the terminal answered our capability probe at all", from the
 * device-attributes reply: DA1 (ESC[c -> ESC[?...c) param 4 = sixel; CTDA
 * (ESC[<c -> ESC[<..c) cap 4 = pixel ops; any SyncTERM marker implies sixel. A
 * terminal that answers DA1 WITHOUT sixel (e.g. Windows conhost) -> the present
 * path falls back to the text tier instead of blasting it unrenderable sixel. */
static int g_have_sixel, g_probe_replied;
int syncduke_have_sixel(void)    { return g_have_sixel; }
int syncduke_probe_replied(void) { return g_probe_replied; }
static int csi_len, csi_truncated;

/* --- terminal mouse (xterm SGR) steering, ala SyncDoom -----------------------------
 * A terminal can't warp the pointer or report relative motion (only ABSOLUTE, screen-
 * clamped cell coords).  Two styles, cycled per-user with Ctrl-O (OFF/STEER/FOLLOW):
 *
 *   STEER (default) -- the pointer's column offset from the image centre sets a turn
 *     RATE (a virtual joystick): further off-centre = faster turn.  Never runs out of
 *     travel, but keeps turning while the pointer sits off-centre.
 *
 *   FOLLOW -- relative "mouse-look": turn by how far the pointer MOVED since the last
 *     sim-tic, so the view stops the instant the pointer stops (like the DOS game).
 *     Because the coords are absolute+clamped it would stall once the pointer hits the
 *     window edge, so while pinned there we creep gently in that direction (bounded by
 *     the idle timeout) to let a big turn finish.
 *
 * Either way Left button = Fire, vertical does nothing (movement stays on the keyboard),
 * and the sensitivity slider (Setup Controls / g_mouse_sens) scales the turn.  STEER
 * publishes a continuous LEVEL (syncduke_mouse_turn) the engine reads each tic; FOLLOW
 * accumulates per-tic deltas drained by syncduke_mouse_turn_tic().  A brief idle relaxes
 * turn/fire so an abandoned / off-window pointer can't spin or fire forever.  Ctrl-O
 * cycles the mode; syncduke_io.c keeps the terminal's SGR tracking in sync. */
#define SYNCDUKE_MOUSE_OFF       0     /* g_mouse_mode: steering disabled */
#define SYNCDUKE_MOUSE_STEER     1     /* g_mouse_mode: offset->rate joystick (default) */
#define SYNCDUKE_MOUSE_FOLLOW    2     /* g_mouse_mode: relative mouse-look */
#define SYNCDUKE_MOUSE_IDLE_MS   600   /* relax steer/fire after this long with no report */

volatile int syncduke_mouse_turn;      /* -> angvel  (player.c getinput) */
volatile int syncduke_mouse_fire;      /* -> Fire bit (player.c getinput) */
volatile int syncduke_mouse_msg;       /* set on Ctrl-O toggle; player.c getinput flashes MOUSE ON/OFF */

/* Continuous arrow-key turn level (gameplay), the real fix for sluggish/jerky turning.
 * Duke reads the turn keys per sim-tic from KB_KeyDown[], but on a terminal the door only
 * refreshes that once per PRESENTED FRAME (gappy auto-repeat + a frame-counted synthetic
 * release), so turning came in uneven, frame-rate-tied bursts -- no key-hold slider can fix
 * that. Instead each Left/Right arrow byte sets a turn rate here that the engine's getinput()
 * adds to angvel EVERY sim-tic (like the mouse steer), relaxed to neutral after a short idle
 * once the auto-repeat stops -- giving smooth, responsive turning like SyncDOOM's. */
volatile int    syncduke_key_turn;     /* signed angvel/tic: + = right, - = left */
static uint32_t g_key_turn_ms;         /* time of the last arrow byte (idle relax) */
#define SYNCDUKE_KEY_TURN_IDLE_MS 140  /* stop turning this long after the last arrow byte */

static int      g_mouse_mode = SYNCDUKE_MOUSE_STEER; /* off/steer/follow (default steer; Ctrl-O cycles) */
static int      g_mouse_sens = 30;     /* sensitivity, a 0..63 slider (Setup Mouse); STEER max
                                        * angvel at the edge = sens*2, FOLLOW angvel = sens/cell. */
static int      g_mouse_col;           /* last reported pointer cell (1-based) */
static int      g_mouse_have;          /* a report has arrived (neutral until then) */
static int      g_mouse_anchor_col;    /* FOLLOW: pointer col at the last consumed delta */
static int      g_follow_accum;        /* FOLLOW: angvel accrued from motion, not yet drained by a tic */
static int      g_mouse_buttons;       /* bit0 left/fire, 1 middle, 2 right */
static uint32_t g_mouse_last_ms;       /* time of the last report (idle timeout) */

int  syncduke_mouse_enabled(void) { return g_mouse_mode != SYNCDUKE_MOUSE_OFF; }
int  syncduke_mouse_mode(void)    { return g_mouse_mode; }
int  syncduke_mouse_sens(void)    { return g_mouse_sens; }
/* Floor at 1: sensitivity 0 yields zero turn rate (steering effectively dead, like
 * disabling the mouse), so the slider's left end is 1 -- a small but real effect. */
void syncduke_mouse_sens_set(int v) { g_mouse_sens = v < 1 ? 1 : (v > 63 ? 63 : v); }

/* keyboard-feel sliders/toggle for the Setup Controls menu (0..63 sliders) */
int  syncduke_kb_tap(void)         { return g_tap_bar; }
void syncduke_kb_tap_set(int v)    { g_tap_bar = v < 0 ? 0 : (v > 63 ? 63 : v); }
int  syncduke_kb_hold(void)        { return g_hold_bar; }
void syncduke_kb_hold_set(int v)   { g_hold_bar = v < 0 ? 0 : (v > 63 ? 63 : v); }
int  syncduke_kb_turn(void)        { return g_turn_bar; }
void syncduke_kb_turn_set(int v)   { g_turn_bar = v < 0 ? 0 : (v > 63 ? 63 : v); }
int  syncduke_kb_fastturn(void)    { return syncduke_fast_turn; }
void syncduke_kb_fastturn_set(int v) { syncduke_fast_turn = v ? 1 : 0; }

/* Pointer column offset from the image centre -> signed turn rate, scaled so the image
 * edge is full deflection (mirrors SyncDoom's mouse_steer_rate).  The image's centre
 * cell and half-width come from the shared geometry (which accounts for centering on
 * terminals that report a cell size, and the top-left fallback elsewhere). */
static int syncduke_mouse_steer(void)
{
	int center, halfw, off, mag, dz;

	syncduke_hsteer(&center, &halfw);
	if (halfw < 2)
		halfw = 2;
	off = g_mouse_col - center;
	mag = off < 0 ? -off : off;
	dz  = halfw / 10;                  /* ~10% centre deadzone */
	if (dz < 1)
		dz = 1;
	if (mag <= dz)
		return 0;
	if (mag > halfw)
		mag = halfw;                   /* past the image edge -> full turn */
	mag = (mag - dz) * (g_mouse_sens * 2) / (halfw - dz);
	return off < 0 ? -mag : mag;
}

/* FOLLOW: slow edge-creep when the pointer is jammed against the image edge (the
 * terminal clamps the coord there, so no more motion is reported and a big turn
 * would stall).  Half the sensitivity, so it's a gentle "keep going" rather than a
 * spin.  Returns 0 when the pointer isn't at an edge. */
static int syncduke_follow_edge(void)
{
	int center, halfw, creep;

	syncduke_hsteer(&center, &halfw);
	if (halfw < 2)
		halfw = 2;
	creep = g_mouse_sens / 2;
	if (creep < 1)
		creep = 1;
	if (g_mouse_col <= center - halfw + 1)
		return -creep;
	if (g_mouse_col >= center + halfw - 1)
		return  creep;
	return 0;
}

/* One xterm SGR mouse report: ESC[<button;col;row M(press/motion) | m(release).
 * button low 2 bits = which button; bit 5 (32) marks a motion (not click) report. */
static void syncduke_mouse_event(int button, int col, int row, int release)
{
	/* Mouse activity is presence too: with mouse-steer a player can drive for a
	 * long stretch without a keystroke. Consumed on wake so that answering the
	 * countdown cannot also fire a weapon. */
	if (syncduke_idle_wake())
		return;

	uint32_t now = syncduke_in_now_ms();
	(void)row;

	/* FOLLOW: accrue the pointer's travel since the last report as pending turn.
	 * Re-anchor (no turn) on the first report or after an idle gap, so a resumed
	 * pointer doesn't lurch by the whole distance it jumped while we weren't
	 * hearing from it. */
	if (g_mouse_mode == SYNCDUKE_MOUSE_FOLLOW) {
		if (!g_mouse_have || (int32_t)(now - g_mouse_last_ms) > SYNCDUKE_MOUSE_IDLE_MS)
			g_mouse_anchor_col = col;
		g_follow_accum += (col - g_mouse_anchor_col) * g_mouse_sens;
		g_mouse_anchor_col = col;
	}

	g_mouse_col = col;
	g_mouse_have = 1;
	g_mouse_last_ms = now;
	if (!(button & 32)) {              /* a real button press/release, not motion */
		int bit = button & 3;
		if (release)
			g_mouse_buttons &= ~(1 << bit);
		else
			g_mouse_buttons |= (1 << bit);
	}
	if (g_mouse_mode == SYNCDUKE_MOUSE_STEER)
		syncduke_mouse_turn = syncduke_mouse_steer();
	if (g_mouse_mode != SYNCDUKE_MOUSE_OFF)
		syncduke_mouse_fire = (g_mouse_buttons & 1) ? 1 : 0;
}

/* Per sim-tic turn contribution the engine's getinput() adds to angvel. STEER reads
 * the continuous level; FOLLOW drains the motion accrued since the last tic (and, if
 * still, edge-creeps while the pointer is pinned at the window edge and not idle). */
int syncduke_mouse_turn_tic(void)
{
	if (g_mouse_mode == SYNCDUKE_MOUSE_FOLLOW) {
		int t = g_follow_accum;
		g_follow_accum = 0;
		if (t == 0 && g_mouse_have &&
		    (int32_t)(syncduke_in_now_ms() - g_mouse_last_ms) <= SYNCDUKE_MOUSE_IDLE_MS)
			t = syncduke_follow_edge();
		return t;
	}
	return syncduke_mouse_turn;        /* STEER level, or 0 when OFF/idle */
}

/* Each pump: if the pointer has gone quiet, relax to neutral -- an abandoned off-centre
 * or off-window pointer (a terminal sends no focus-out) must not spin or hold fire. */
static void syncduke_mouse_idle(void)
{
	if (g_mouse_have && (int32_t)(syncduke_in_now_ms() - g_mouse_last_ms) > SYNCDUKE_MOUSE_IDLE_MS) {
		syncduke_mouse_turn = 0;
		syncduke_mouse_fire = 0;
		g_follow_accum = 0;
		g_mouse_buttons = 0;
	}
}

/* Stop the continuous arrow-key turn once the terminal's auto-repeat has stopped (no arrow
 * byte for SYNCDUKE_KEY_TURN_IDLE_MS). Runs every pump, like the mouse idle relax. */
static void syncduke_key_turn_idle(void)
{
	if (syncduke_key_turn && (int32_t)(syncduke_in_now_ms() - g_key_turn_ms) > SYNCDUKE_KEY_TURN_IDLE_MS)
		syncduke_key_turn = 0;
}

/* The native hold-to-turn (true key-up + Duke's accel ramp) is non-deterministic/overshoots on a
 * laggy link (the release edge is RTT-delayed; the ramp engages unpredictably in the frame/tic
 * bursts).  Past a latency threshold we use the byte-path SYNTHETIC turn instead -- a constant,
 * TURN-SPEED-tunable rate with no ramp.  Hysteresis + dwell keep the mode from FLAPPING as the RTT
 * EMA jitters around the threshold: go synthetic only when RTT clearly exceeds *_SYNTH, back to
 * native only below *_NATIVE, and never switch more than once per *_DWELL_MS (rtt==0 = unmeasured,
 * holds the current latch). */
#define SYNCDUKE_TURN_SYNTH_RTT   150u
#define SYNCDUKE_TURN_NATIVE_RTT  100u
#define SYNCDUKE_TURN_DWELL_MS    1200u

/* 1 when the turn keys currently use the native hold: a true-key-up path (kitty/evdev) on a
 * low-latency link.  Drives the stats-overlay "turn:" indicator and the turn_edge() decision. */
int syncduke_turn_native(void)
{
	static int      native = 1;     /* latch: 1 = native hold, 0 = synthetic */
	static uint32_t last_switch;
	uint32_t        now = syncduke_in_now_ms();
	uint32_t        rtt = syncduke_rtt();

	if (rtt != 0 && (uint32_t)(now - last_switch) >= SYNCDUKE_TURN_DWELL_MS) {
		if (native && rtt > SYNCDUKE_TURN_SYNTH_RTT) {
			native = 0;
			last_switch = now;
		} else if (!native && rtt < SYNCDUKE_TURN_NATIVE_RTT) {
			native = 1;
			last_switch = now;
		}
	}
	return (syncduke_kitty_active() || syncduke_evdev_active()) && native;
}

/* Apply one gameplay turn-key edge under a true-key-up path (dir +1 = right, -1 = left).
 *   - When STRAFING (the Shift=Run+Strafe modifier holds sc_LeftAlt) the arrows must reach the
 *     engine as scancodes for it to side-step, so always drive the native key.
 *   - Otherwise pick by latency: native hold on a fast link (crisp, engine accel ramp), or the
 *     synthetic constant rate (TURN SPEED slider, no ramp) on a laggy link -- deterministic and
 *     tunable.  On release we clear BOTH so nothing lingers regardless of which the press used. */
static void turn_edge(int dir, int down)
{
	int sc = (dir > 0) ? sc_RightArrow : sc_LeftArrow;

	if (held[sc_LeftAlt] || syncduke_turn_native()) {     /* strafing, or crisp native turn */
		if (down)
			hold_press(sc);
		else
			hold_release(sc);
		return;
	}
	if (down) {                                           /* high-latency: synthetic constant rate */
		int rate = 2 + g_turn_bar * 3 / 4;            /* TURN SPEED: ~2 (min) .. ~49 angvel/tic */
		if (syncduke_fast_turn)
			rate += rate / 2;                     /* FAST TURN: +50% */
		syncduke_key_turn = (dir > 0) ? rate : -rate;
		g_key_turn_ms     = syncduke_in_now_ms();
	} else {
		syncduke_key_turn = 0;
		hold_release(sc);                             /* no-op if the press went synthetic */
	}
}

/* Clear the transient steering state (held button, pending turn/fire, FOLLOW delta
 * reference) so a mode change starts from a clean pointer. */
static void syncduke_mouse_reset(void)
{
	syncduke_mouse_turn = 0;
	syncduke_mouse_fire = 0;
	g_follow_accum = 0;
	g_mouse_anchor_col = g_mouse_col;
	g_mouse_buttons = 0;
	if (g_mouse_mode == SYNCDUKE_MOUSE_OFF)
		g_mouse_have = 0;
}

void syncduke_mouse_toggle(void)
{
	g_mouse_mode = (g_mouse_mode == SYNCDUKE_MOUSE_OFF)   ? SYNCDUKE_MOUSE_STEER
	             : (g_mouse_mode == SYNCDUKE_MOUSE_STEER)  ? SYNCDUKE_MOUSE_FOLLOW
	                                                       : SYNCDUKE_MOUSE_OFF;
	syncduke_mouse_reset();
	syncduke_mouse_msg = 1;        /* engine flashes the new mode next gameplay frame */
	/* syncduke_io.c reconciles the terminal's SGR-tracking enable with the mode. */
}

/* Apply a mouse-steering MODE (off/steer/follow) WITHOUT the on-screen flash -- used to
 * restore the saved default at startup (config.c), where announcing it is spurious
 * clutter. Ctrl-O (syncduke_mouse_toggle) still flashes for live in-game changes. */
void syncduke_mouse_mode_set(int m)
{
	g_mouse_mode = m < SYNCDUKE_MOUSE_OFF ? SYNCDUKE_MOUSE_OFF
	             : m > SYNCDUKE_MOUSE_FOLLOW ? SYNCDUKE_MOUSE_FOLLOW : m;
	syncduke_mouse_reset();
}

/* Legacy on/off entry (maps to OFF/STEER) kept for the older [SyncDuke] MouseSteering
 * key and any on/off caller; MouseMode (0/1/2) is the current persisted setting. */
void syncduke_mouse_set(int on)
{
	syncduke_mouse_mode_set(on ? SYNCDUKE_MOUSE_STEER : SYNCDUKE_MOUSE_OFF);
}

/* Parse up to `max` ';'-separated decimal params from csi_par; return the count. */
static int csi_params(int *out, int max)
{
	int n = 0, i = 0, have = 0, v = 0;
	for (i = 0; i <= csi_len && n < max; i++) {
		char c = (i < csi_len) ? csi_par[i] : ';';   /* sentinel terminator */
		if (c >= '0' && c <= '9') { v = v * 10 + (c - '0'); have = 1; }
		else if (c == ';') {
			if (have)
				out[n++] = v;
			v = 0;
			have = 0;
		}
	}
	return n;
}

/* Parse a kitty keyboard-protocol event from csi_par: "CSI <key> ; <mods> : <event> ..."
 * (mods/event optional).  Returns the key codepoint; *mod gets the modifier value (1 = none;
 * +1 shift, +2 alt, +4 ctrl, +8 super -- so ctrl alone = 5) and *ev the event type (1 = press,
 * 2 = repeat, 3 = release).  Works for both the CSI-u key events and the legacy CSI-letter /
 * CSI-~ functional keys, which carry the same ;mods:event tail under the protocol. */
static int kitty_key(int *mod, int *ev)
{
	return termgfx_kitty_parse(csi_par, csi_len, mod, ev);
}

/* True when csi_par is a kitty RELEASE event (and the protocol is active).  Lets the press-only
 * key cases (PgUp/PgDn look, Center, F-keys) ignore the matching key-up so they don't fire twice
 * per tap once every key reports press AND release. */
static int kitty_release_event(void)
{
	int m, e;
	if (!syncduke_kitty_active())
		return 0;
	kitty_key(&m, &e);
	return e == 3;
}

/* kitty reports the numpad with two DIFFERENT codepoint sets depending on NumLock:
 *   NumLock ON  -> the DIGIT keys      KP_0..KP_9 / KP_. / KP_ENTER   (57399..57414)
 *   NumLock OFF -> the FUNCTION keys   KP_LEFT/RIGHT/UP/DOWN/HOME/END/PGUP/PGDN/INSERT/DELETE
 *                                      (57417..57426; KP_BEGIN=57427 arrives as CSI E, handled there)
 * Terminals differ on NumLock state (foot with NumLock off sends the function set; Contour was
 * tested NumLock on), so fold the function codepoint back to its physical digit-key codepoint and
 * let the one keypad map below serve both -- numpad keys then behave identically regardless of
 * NumLock.  (Ground truth: foot 1.62.2, ~/kitty_capture.log.) */
static int kitty_kp_normalize(int cp)
{
	switch (cp) {
		case 57417: return 57403;   /* KP_LEFT   -> KP_4 */
		case 57418: return 57405;   /* KP_RIGHT  -> KP_6 */
		case 57419: return 57407;   /* KP_UP     -> KP_8 */
		case 57420: return 57401;   /* KP_DOWN   -> KP_2 */
		case 57421: return 57408;   /* KP_PAGE_UP-> KP_9 */
		case 57422: return 57402;   /* KP_PAGE_DN-> KP_3 */
		case 57423: return 57406;   /* KP_HOME   -> KP_7 */
		case 57424: return 57400;   /* KP_END    -> KP_1 */
		case 57425: return 57399;   /* KP_INSERT -> KP_0 */
		case 57426: return 57409;   /* KP_DELETE -> KP_. */
		case 57427: return 57404;   /* KP_BEGIN  -> KP_5 (defensive; foot sends CSI E for this) */
	}
	return cp;
}

/* Dispatch one decoded key byte to its action.  `kev` selects the input model:
 *   0 = legacy byte path  -> press() with an auto-release timeout (terminal gives no key-up)
 *   1 = kitty press, 2 = kitty repeat, 3 = kitty release
 * Door shortcuts/toggles (Ctrl-S/T/O, Ctrl-A..F, sticky crouch) act on a fresh press only; the
 * game keys hold (kitty, until key-up) or auto-release (byte). */
static void handle_key(int c, int gameplay, int now, int kev)
{
	char cb = (char)c;
	int  sc;

	if (syncduke_node_composing()) {                 /* Ctrl-P page compose: capture text, eat keys */
		if (kev != 2 && kev != 3)                    /* a fresh press only (byte / kitty), not repeat/release */
			syncduke_node_compose_key(c);            /* Enter/Esc/Backspace on kitty/evdev arrive as
			                                          * scancodes -> handled in press()/hold_press() */
		return;
	}

	if (kev == 3) {                                  /* key-up (native only): release the held game scancode */
		sc = syncduke_map_key(&cb, 1, gameplay);     /* incl. z=Crouch: native crouch is momentary -- release stands up */
		if (sc > 0)
			hold_release(sc);
		return;
	}

	if (kev != 2) {                                  /* a fresh press (byte path or kitty press) */
		if (c == 0x13) { syncduke_stats_toggle(); return; }   /* Ctrl-S: stats overlay */
		if (c == 0x14) { syncduke_depth_cycle(); return; }    /* Ctrl-T: pipeline depth */
		if (c == 0x0f) { syncduke_mouse_toggle(); return; }   /* Ctrl-O: mouse steering */
		if (c == 0x12) { press(sc_CapsLock, now); return; }   /* Ctrl-R: AutoRun toggle (frees R for Steroids) */
		if (c == 0x15) { syncduke_node_userlist_request(); return; }   /* Ctrl-U: who's online */
		if (c == 0x10) { syncduke_node_page_request();     return; }   /* Ctrl-P: page/message a node */
		if (c >= 0x01 && c <= 0x07) {                         /* Ctrl-A..G mirror the door's F1..F7 */
			if (c == 0x01) {                                  /* Ctrl-A = F1 = GAME CONTROLS help */
				if (gameplay)
					syncduke_help_request = 1;
			} else if (c == 0x04) {                           /* Ctrl-D = F4 = cycle graphics tier (like the real F4) */
				syncduke_tier_cycle();
			} else {
				press(sc_F1 + (c - 1), now);                  /* Ctrl-B/C/E/F/G = Duke F2/F3/F5/F6/F7 (save/load/quicksave/chase view) */
			}
			return;
		}
		if (gameplay && (c == 'z' || c == 'Z') && kev == 0) { g_crouch_toggle = !g_crouch_toggle; return; }   /* byte path: sticky crouch (no key-up to hold a duck); native 'z' falls through to hold_press */
	} else if (c == 0x13 || c == 0x14 || c == 0x0f || c == 0x12 || c == 0x15 || c == 0x10 || (c >= 0x01 && c <= 0x07)
	           || (gameplay && (c == 'z' || c == 'Z'))) {
		return;                                      /* swallow kitty auto-repeat of a shortcut/toggle */
	}

	sc = syncduke_map_key(&cb, 1, gameplay);
	if (sc > 0) {
		if (kev == 0)
			press(sc, now);                          /* byte path: timeout release */
		else
			hold_press(sc);                         /* kitty: hold until the release event */
	}
}



/* Apply one physical key edge (down=1 press / 0 release).  Modifier keys update g_evdev_mods;
 * arrows/nav/F-keys drive scancodes & door actions directly (mirroring csi_final); everything
 * else folds to an ASCII byte (honouring Shift/Ctrl) and reuses handle_key() with a synthetic
 * kitty-style event (1=press, 3=release) so the hold/shortcut/map logic is shared verbatim. */
static void evdev_edge(int code, int down, int gameplay, int now)
{
	int c;

	/* Modifiers.  Shift = Run + Strafe (held): we assert BOTH the engine's Run (sc_LeftShift) and
	 * Strafe (sc_LeftAlt) scancodes.  Run speeds forward/back; Strafe turns the Left/Right arrows
	 * into strafe (and is a no-op on its own, so forward/back are unaffected).  Both are INTERNAL
	 * scancodes fed to the engine -- never a real Alt back to SyncTERM -- so this sidesteps the
	 * SyncTERM modifier reservation entirely.  (Physical Alt itself is SAFE to be only tracked:
	 * SyncTERM reserves Alt+arrow [window resize] and Alt+letter [hangup/download/...] locally; a
	 * held physical Alt would trigger those AND lose its key-up to SyncTERM's resize mode -> a
	 * latched-down "freeze", so we never forward physical Alt.)  The Shift bit also gates the
	 * menu/text uppercase fold below. */
	switch (code) {
		case 29: case 97:                                /* L/R Ctrl: track only */
			if (down)
				g_evdev_mods |= TERMGFX_MOD_CTRL;
			else
				g_evdev_mods &= ~TERMGFX_MOD_CTRL;
			return;
		case 42: case 54:                                /* L/R Shift = Run (sc_LeftShift) + Strafe (sc_LeftAlt) */
			if (down) {
				g_evdev_mods |= TERMGFX_MOD_SHIFT;
				hold_press(sc_LeftShift);
				hold_press(sc_LeftAlt);
			} else {
				g_evdev_mods &= ~TERMGFX_MOD_SHIFT;
				hold_release(sc_LeftShift);
				hold_release(sc_LeftAlt);
			}
			return;
		case 56: case 100:                               /* L/R physical Alt: track only (NOT forwarded -- see above) */
			if (down)
				g_evdev_mods |= TERMGFX_MOD_ALT;
			else
				g_evdev_mods &= ~TERMGFX_MOD_ALT;
			return;
	}

	/* Drop the enable-time held-key resync (termgfx/keymode.h) so a key still held from
	 * launching the door can't skip the opening.  Only press edges; releases fall through. */
	if (down && termgfx_keymode_evdev_settling(&g_km, syncduke_in_now_ms()))
		return;

	/* The numpad ARROWS (8/2/4/6) alias the main arrows: move/turn in gameplay AND navigate menus
	 * (so they work everywhere the main arrows do).  The trade-off vs the digit fold is you can't
	 * type 8/2/4/6 from the numpad in a save name -- rare; the top row + KP5/7/9/1/3/0 still do. */
	{
		int sc = (code == 72) ? sc_UpArrow :
		         (code == 80) ? sc_DownArrow :
		         (code == 75) ? sc_LeftArrow :
		         (code == 77) ? sc_RightArrow : 0;
		if (sc) {
			if (gameplay && (sc == sc_LeftArrow || sc == sc_RightArrow))
				turn_edge(sc == sc_RightArrow ? 1 : -1, down);   /* adaptive turn (KP4/KP6) */
			else if (down)
				hold_press(sc);                                  /* forward/back, or menu nav */
			else
				hold_release(sc);
			return;
		}
	}

	/* The rest of the numpad carries Duke's GAMEPLAY VIEW controls (in menus it folds to digits):
	 * KP5 = Center_View, KP0 = Look_Left (peek), KP./Delete = Look_Right.  Insert is deliberately NOT
	 * mapped to Look_Left -- it would collide with SyncTERM's Shift-Insert (paste); Kpad0 covers it. */
	if (gameplay) {
		int sc = 0;
		switch (code) {
			case 76:  sc = sc_kpad_5;      break;        /* KP5    -> Center_View */
			case 82:  sc = sc_kpad_0;      break;        /* KP0    -> Look_Left   */
			case 83:  sc = sc_kpad_Period; break;        /* KP.    -> Look_Right  */
			case 111: sc = sc_Delete;      break;        /* Delete -> Look_Right  */
		}
		if (sc) {
			if (down)
				hold_press(sc);
			else
				hold_release(sc);
			return;
		}
	}

	switch (code) {                                  /* arrows / navigation / function keys */
		case 103:                                        /* Up   -> forward */
			if (down)
				hold_press(sc_UpArrow);
			else
				hold_release(sc_UpArrow);
			return;
		case 108:                                        /* Down -> back    */
			if (down)
				hold_press(sc_DownArrow);
			else
				hold_release(sc_DownArrow);
			return;
		case 105: /* Left  -> turn (adaptive native/synthetic in gameplay; single-step in menus) */
			if (gameplay)
				turn_edge(-1, down);
			else if (down)
				press(sc_LeftArrow, now);
			return;
		case 106: /* Right -> turn */
			if (gameplay)
				turn_edge(1, down);
			else if (down)
				press(sc_RightArrow, now);
			return;
		/* Look (PgUp/PgDn, KP9/KP3) & Aim (Home/End, KP7/KP1): drive the engine's native Look_/Aim_
		 * keys so pitch behaves exactly like the original -- Look auto-centers on release, Aim holds.
		 * evdev has real key-up.  In menus the numpad folds to a digit; Home/End -> first/last item. */
		case 104: if (gameplay) { look_hold(sc_kpad_9, down ? 1 : 3); return; } return;   /* PgUp -> Look up */
		case 109: if (gameplay) { look_hold(sc_kpad_3, down ? 1 : 3); return; } return;   /* PgDn -> Look down */
		case 73:  if (gameplay) { look_hold(sc_kpad_9, down ? 1 : 3); return; } return;   /* KP9 -> Look up / (menu: nothing, like PgUp) */
		case 81:  if (gameplay) { look_hold(sc_kpad_3, down ? 1 : 3); return; } return;   /* KP3 -> Look down / (menu: nothing, like PgDn) */
		case 102: if (gameplay) { look_hold(sc_kpad_7, down ? 1 : 3); return; }           /* Home -> Aim up / first item */
			if (down)
				press(sc_Home, now);
			return;
		case 107: if (gameplay) { look_hold(sc_kpad_1, down ? 1 : 3); return; }           /* End -> Aim down / last item */
			if (down)
				press(sc_End, now);
			return;
		case 71:  if (gameplay) { look_hold(sc_kpad_7, down ? 1 : 3); return; }           /* KP7 -> Aim up / Home (first item) */
			if (down)
				press(sc_Home, now);
			return;
		case 79:  if (gameplay) { look_hold(sc_kpad_1, down ? 1 : 3); return; }           /* KP1 -> Aim down / End (last item) */
			if (down)
				press(sc_End, now);
			return;
		case 59:                                         /* F1 -> GAME CONTROLS help */
			if (down && gameplay)
				syncduke_help_request = 1;
			return;
		case 60:                                         /* F2 -> Duke save */
			if (down)
				press(sc_F2, now);
			return;
		case 61:                                         /* F3 -> Duke load */
			if (down)
				press(sc_F3, now);
			return;
		case 62:                                         /* F4 -> cycle graphics tier */
			if (down)
				syncduke_tier_cycle();
			return;
		case 63:                                         /* F5 -> quicksave */
			if (down)
				press(sc_F5, now);
			return;
		case 64:                                         /* F6 -> quickload */
			if (down)
				press(sc_F6, now);
			return;
		case 65:                                         /* F7 -> chase view */
			if (down)
				press(sc_F7, now);
			return;
	}

	c = 0;
	switch (code) {                                  /* keypad -> ASCII (assume NumLock; matches kitty PUA folding) */
		case 71: c = '7'; break; case 72: c = '8'; break; case 73: c = '9'; break; case 74: c = '-'; break;
		case 75: c = '4'; break; case 76: c = '5'; break; case 77: c = '6'; break; case 78: c = '+'; break;
		case 79: c = '1'; break; case 80: c = '2'; break; case 81: c = '3'; break; case 82: c = '0'; break;
		case 83: c = '.'; break; case 96: c = '\r'; break; case 98: c = '/'; break;
	}
	if (c == 0) {                                    /* simple ASCII key via the US-QWERTY table */
		/* Shift folds to upper for menu/text entry ONLY -- in gameplay letters stay lowercase so
		 * the WASD/action remap still fires while Shift is held for Run (Shift+W = run forward). */
		int shifted = (g_evdev_mods & TERMGFX_MOD_SHIFT) && !gameplay;
		c = termgfx_evdev_ascii(code, shifted);
		if (c == 0)
			return;
	}
	/* Ctrl + letter -> its control byte (Ctrl-S stats, Ctrl-O mouse, Ctrl-A..G = F1..F7, ...) --
	 * the same fold the kitty path applies, so handle_key's shortcut layer fires identically. */
	if ((g_evdev_mods & TERMGFX_MOD_CTRL) && (c | 0x20) >= 'a' && (c | 0x20) <= 'z')
		c &= 0x1f;
	handle_key(c, gameplay, now, down ? 1 : 3);
}

/* A physical key report (CSI = Pk[;Pk...]K press / k release): apply every coalesced edge.
 * csi_params() skips the leading '=' marker, so it yields just the evdev code list. */
static void evdev_report(int down, int gameplay, int now)
{
	int codes[16], nc, i;

	nc = csi_params(codes, 16);
	for (i = 0; i < nc; i++)
		evdev_edge(codes[i], down, gameplay, now);
}

static termgfx_controller_t controller;
static int                  pad_gameplay;
static termgfx_pad_input_t  controller_input;

static void pad_scancode(int sc, int down)
{
	down = !!down;
	if (pad_down[sc] == down)
		return;
	pad_down[sc] = (uint8_t)down;
	if (!held[sc])
		rawq_emit((uint8_t)(down ? sc : sc | 0x80));
}

static void apply_pad(void)
{
	int           active = !syncduke_node_composing();
	int           play = active && pad_gameplay;
	termgfx_pad_t pad = controller_input.state;
	unsigned      b = pad.buttons & ~controller_input.blocked;
	int           dual_stick = play && pad.has_rx;
	int           turn = dual_stick ? pad.rx : pad.x;
	pad_scancode(sc_UpArrow, active && pad.y < -12000);
	pad_scancode(sc_DownArrow, active && pad.y > 12000);
	pad_scancode(sc_LeftArrow, active && turn < -12000);
	pad_scancode(sc_RightArrow, active && turn > 12000);
	pad_scancode(sc_Comma, dual_stick && pad.x < -12000);
	pad_scancode(sc_Period, dual_stick && pad.x > 12000);
	pad_scancode(sc_kpad_9, play && pad.ry < -12000);
	pad_scancode(sc_kpad_3, play && pad.ry > 12000);
	pad_scancode(sc_LeftControl, play && (b & (TERMGFX_PAD_SOUTH | TERMGFX_PAD_R2)));
	pad_scancode(sc_Space, active && (b & (play ? TERMGFX_PAD_EAST : TERMGFX_PAD_SOUTH)));
	pad_scancode(sc_A, play && (b & TERMGFX_PAD_WEST));
	pad_scancode(sc_Z, play && (b & TERMGFX_PAD_NORTH));
	pad_scancode(sc_LeftShift, play && (b & (TERMGFX_PAD_L | TERMGFX_PAD_L2)));
	pad_scancode(sc_Escape, active && ((b & TERMGFX_PAD_START) || (!play && (b & TERMGFX_PAD_EAST))));
}

static void controller_frame(void *ctx, termgfx_controller_event_t event, size_t slot,
                             const termgfx_controller_t *device)
{
	termgfx_pad_update(ctx, event, slot, device);
	apply_pad();
}

static termgfx_controllers_t controllers = {
	.devices = &controller, .slots = 1, .notify = controller_frame, .user = &controller_input
};

const char *syncduke_controller_restore(void)
{
	return termgfx_controllers_restore(&controllers);
}

/* A CSI/SS3 sequence has terminated with final byte `fin`. */
static void csi_final(char fin, int gameplay, int now)
{
	int p[4];


	switch (fin) {
		case 'J':
			if (!csi_truncated && csi_intro == '[')
				termgfx_controllers_report(&controllers, csi_par, (size_t)csi_len, syncduke_idle_wake);
			return;
		case 'A':                                          /* up arrow   -> forward */
		case 'B':                                          /* down arrow -> back    */
		{       /* same in both modes; under kitty, hold until the explicit key-up */
			int sc = (fin == 'A') ? sc_UpArrow : sc_DownArrow;
			if (syncduke_kitty_active()) {
				int mod, ev;
				kitty_key(&mod, &ev);
				if (ev == 3)
					hold_release(sc);
				else
					hold_press(sc);
			} else
				press(sc, now);
		}
			return;
		case 'C':   /* right arrow */
		case 'D':   /* left arrow */
			/* Adaptive turn (turn_edge): native hold under kitty on a fast link (engine accel ramp),
			 * else the synthetic constant rate -- which is also the byte path (no kitty, so it always
			 * lands on synthetic; the gappy auto-repeat then re-asserts the rate, idle-relaxed).  The
			 * `down` edge is the kitty press/release, or always-press on the byte path. */
			if (gameplay)
				turn_edge(fin == 'C' ? 1 : -1, !kitty_release_event());
			else
				press((fin == 'C') ? sc_RightArrow : sc_LeftArrow, now);   /* menu navigation */
			return;
		/* Look up/down -- two feels, matching the original game's PgUp/PgDn vs Home/End:
		 *   PgUp / PgDn -> one fixed pitch "notch" (syncduke_pitch_step): the view tilts a
		 *     deterministic step and STAYS; tap again to look further, hold (auto-repeat) to ramp.
		 *     Momentary, frame-rate independent, identical in every input mode.  Gated on `gameplay`.
		 *   Home / End -> a HELD, incremental look (the original's Aim_Up/Aim_Down) under NATIVE
		 *     key-up (kitty/evdev): keep looking while held, hold position on release.  On the byte
		 *     path (no key-up) they stay on Center_View -- the notch's reliable "un-look".  In a MENU
		 *     both jump to the first / last item (sc_Home/sc_End -> probeXduke).
		 * SyncTERM/cterm sends PgUp=ESC[V, PgDn=ESC[U, Home=ESC[H, End=ESC[K (src/conio/cterm.c);
		 * we also accept the xterm forms (ESC[5~/6~/1~/4~, ESC[F). */
		case 'V':                                          /* PgUp -> Look up (native) / notch (byte) */
			if (gameplay) {
				if (syncduke_kitty_active()) { int m, e; kitty_key(&m, &e); look_hold(sc_kpad_9, e); return; }
				if (!kitty_release_event())
					syncduke_pitch_step++;                           /* byte path: momentary notch */
			}
			return;
		case 'U':                                          /* PgDn -> Look down (native) / notch (byte) */
			if (gameplay) {
				if (syncduke_kitty_active()) { int m, e; kitty_key(&m, &e); look_hold(sc_kpad_3, e); return; }
				if (!kitty_release_event())
					syncduke_pitch_step--;
			}
			return;
		case 'E':                                          /* numpad-5 with NumLock off = KP_Begin (CSI E) -> Center_View */
			if (gameplay) {                                /* held, like the NumLock-on KP5 (57404) path */
				if (!syncduke_kitty_active())
					press(sc_kpad_5, now);
				else {
					int m, e;
					kitty_key(&m, &e);
					if (e == 3)
						hold_release(sc_kpad_5);
					else
						hold_press(sc_kpad_5);
				}
			}
			return;                                        /* in a menu numpad-5 has no digit meaning here -- ignore */
		case 'H':                                          /* Home -> Aim up (native) / Center (byte) / first item (menu) */
			if (gameplay) {
				if (syncduke_kitty_active()) { int m, e; kitty_key(&m, &e); look_hold(sc_kpad_7, e); return; }
				press(sc_kpad_5, now); return;             /* byte path: Center_View (no key-up to hold) */
			}
			if (!kitty_release_event())
				press(sc_Home, now);                       /* menu: first item */
			return;
		case 'K':                                          /* SyncTERM physical key PRESS report, else End */
			if (syncduke_evdev_active() && csi_len > 0 && csi_par[0] == '=') {
				evdev_report(1, gameplay, now);
				return;
			}
		/* FALLTHROUGH: End (cterm ESC[K) */
		case 'F':                                          /* End -> Aim down (native) / Center (byte) / last item (menu) */
			if (gameplay) {
				if (syncduke_kitty_active()) { int m, e; kitty_key(&m, &e); look_hold(sc_kpad_1, e); return; }
				press(sc_kpad_5, now); return;             /* byte path: Center_View */
			}
			if (!kitty_release_event())
				press(sc_End, now);                        /* menu: last item */
			return;
		case 'k':                                          /* SyncTERM physical key RELEASE report */
			if (syncduke_evdev_active() && csi_len > 0 && csi_par[0] == '=')
				evdev_report(0, gameplay, now);
			return;
		case '~':                                    /* xterm ESC[n~ nav keys */
			/* Delete (3~) = Look_Right (Duke's lean/peek).  A HELD key, so unlike the press-only
			 * nav keys below it must honor the key-up: hold under kitty (real release), press-with-
			 * timeout on the byte path.  Gameplay only.  Insert (2~) is intentionally NOT mapped --
			 * it would collide with SyncTERM's Shift-Insert (paste); Look_Left stays on Kpad0. */
			if (gameplay && csi_params(p, 1) >= 1 && p[0] == 3) {
				int sc = sc_Delete;
				if (syncduke_kitty_active()) {
					int mod, ev;
					kitty_key(&mod, &ev);
					if (ev == 3)
						hold_release(sc);
					else
						hold_press(sc);
				} else
					press(sc, now);
				return;
			}
			/* Look (5~/6~ = PgUp/PgDn) and Aim (1~/7~/4~/8~ = Home/End).  In GAMEPLAY under kitty
			 * (real key-up) drive the engine's native Look_/Aim_ keys (Look auto-centers on release,
			 * Aim holds); the byte path keeps PgUp/PgDn on the notch and Home/End on Center_View.  In
			 * MENUS, Home/End jump to first/last item (PgUp/PgDn do nothing).  Handled above the shared
			 * press-only guard so kitty's release edge survives. */
			if (csi_params(p, 1) >= 1 &&
			    (p[0] == 5 || p[0] == 6 || p[0] == 1 || p[0] == 7 || p[0] == 4 || p[0] == 8)) {
				int up   = (p[0] == 5 || p[0] == 1 || p[0] == 7);
				int look = (p[0] == 5 || p[0] == 6);       /* PgUp/PgDn = Look; else Home/End = Aim */
				if (gameplay) {
					int sc = look ? (up ? sc_kpad_9 : sc_kpad_3) : (up ? sc_kpad_7 : sc_kpad_1);
					if (syncduke_kitty_active()) { int m, e; kitty_key(&m, &e); look_hold(sc, e); return; }
					if (look) { if (!kitty_release_event())
									syncduke_pitch_step += up ? 1 : -1; }                         /* byte: notch */
					else
						press(sc_kpad_5, now);             /* byte path: Center_View */
					return;
				}
				if (!look && !kitty_release_event())       /* menu: Home/End -> first/last item */
					press(up ? sc_Home : sc_End, now);
				return;                                    /* menu PgUp/PgDn: nothing */
			}
			if (kitty_release_event())
				return;                                    /* press-only under kitty */
			if (csi_params(p, 1) >= 1)
				switch (p[0]) {
					case 11:                                      /* F1 -> GAME CONTROLS help */
						if (gameplay)
							syncduke_help_request = 1;
						return;
					case 12: press(sc_F2, now); return;           /* F2 -> Duke save     (xterm 12~) */
					case 13: press(sc_F3, now); return;           /* F3 -> Duke load     (kitty/xterm 13~) */
					case 14:                                      /* F4 -> cycle graphics tier */
						syncduke_tier_cycle();
						return;
					case 15: press(sc_F5, now); return;           /* F5                  (15~) */
					case 17: press(sc_F6, now); return;           /* F6 -> Duke quicksave (17~) */
					case 18: press(sc_F7, now); return;               /* F7 -> chase view    (18~) */
				}
			return;
		case 'u':                                       /* kitty keyboard protocol */
			/* The CSI?u progressive-enhancement REPLY (marker '?') announces support: enable the
			 * protocol and push our flags (1 disambiguate | 2 event-types | 8 all-keys), so every
			 * key now arrives here with a press/repeat/release event.  Otherwise this is a key
			 * event: CSI <codepoint> ; <mods> : <event> u. */
			if (csi_len > 0 && csi_par[0] == '?') {
				char   ks[TERMGFX_KEYMODE_SEQ_MAX];   /* evdev, if negotiated, takes precedence */
				size_t kn = termgfx_keymode_enable_kitty(&g_km, ks, sizeof ks);

				if (kn > 0)
					syncduke_out_put(ks, kn);
				return;
			}
			{
				int mod, ev, cp = kitty_key(&mod, &ev), c;
				if (cp <= 0)
					return;
				if (cp == 57441 || cp == 57447) {       /* kitty L/R Shift (PUA) = Run + Strafe (internal
				                                         * sc_LeftShift + sc_LeftAlt; see evdev note). */
					if (ev == 3) {
						hold_release(sc_LeftShift);
						hold_release(sc_LeftAlt);
					} else {
						hold_press(sc_LeftShift);
						hold_press(sc_LeftAlt);
					}
					return;
				}
				/* Lone Alt is NOT forwarded as Strafe -- SyncTERM reserves Alt+key (see evdev note). */
				/* In a MENU, the NumLock-off nav cluster does its NAV function (like the main
				 * Home/End/PgUp/PgDn), not a digit: numpad Home/End jump to first/last item.  In
				 * GAMEPLAY it is Duke's Aim/Look pair instead, handled just below. */
				if (!gameplay) {
					int msc = (cp == 57423) ? sc_Home :        /* KP_HOME -> first item */
					          (cp == 57424) ? sc_End  : 0;     /* KP_END  -> last item  */
					if (msc) {
						if (ev != 3)                           /* press/repeat only; ignore key-up */
							press(msc, now);
						return;
					}
					if (cp == 57421 || cp == 57422)            /* KP_PgUp/PgDn: nothing in menus, like the main keys */
						return;
				}
				/* NumLock-OFF numpad Home/End/PgUp/PgDn are Duke's Aim/Look controls, NOT digits
				 * -- the SAME mapping the legacy CSI ~/H/F path and the evdev path already use
				 * (look_hold sc_kpad_7/1/9/3). Windows Terminal is the terminal that sends these
				 * FUNCTION codepoints here; foot/Contour were captured NumLock-ON, whose DIGIT
				 * codepoints (57406/57400/57408/57402) correctly fold to weapon-select below --
				 * which is why folding these four to digits (End -> '1' -> holster the pistol) went
				 * unseen. Handle them before kitty_kp_normalize(), which would erase the distinction. */
				if (gameplay) {
					int sc = (cp == 57423) ? sc_kpad_7 :   /* KP_HOME  -> Aim up   */
					         (cp == 57424) ? sc_kpad_1 :   /* KP_END   -> Aim down */
					         (cp == 57421) ? sc_kpad_9 :   /* KP_PGUP  -> Look up  */
					         (cp == 57422) ? sc_kpad_3 : 0; /* KP_PGDN -> Look down */
					if (sc) { look_hold(sc, ev); return; }
				}
				cp = kitty_kp_normalize(cp);            /* NumLock-OFF numpad function -> physical digit-key codepoint */
				/* Numpad ARROWS alias the main arrows: move/turn in gameplay AND navigate menus.
				 * (kitty keypad PUA: KP0=57399, so KP2=57401 KP4=57403 KP6=57405 KP8=57407.) */
				{
					int sc = (cp == 57407) ? sc_UpArrow :
					         (cp == 57401) ? sc_DownArrow :
					         (cp == 57403) ? sc_LeftArrow :
					         (cp == 57405) ? sc_RightArrow : 0;
					if (sc) {
						if (gameplay && (sc == sc_LeftArrow || sc == sc_RightArrow))
							turn_edge(sc == sc_RightArrow ? 1 : -1, ev != 3);   /* adaptive turn */
						else if (ev == 3)
							hold_release(sc);
						else
							hold_press(sc);
						return;
					}
				}
				/* Rest of the keypad = Duke's GAMEPLAY VIEW controls (menus fold to digits):
				 * KP5 (57404) = Center_View, KP0 (57399) = Look_Left, KP. (57409) = Look_Right. */
				if (gameplay) {
					int sc = (cp == 57404) ? sc_kpad_5 :
					         (cp == 57399) ? sc_kpad_0 :
					         (cp == 57409) ? sc_kpad_Period : 0;
					if (sc) {
						if (ev == 3)
							hold_release(sc);
						else
							hold_press(sc);
						return;
					}
				}
				if (cp >= 57399 && cp <= 57414) {
					/* kitty reports the keypad in the Private Use Area (KP_0..9 = 57399.., KP_ENTER
					 * = 57414); fold to ASCII so numpad Enter/digits work like the main keys (menus). */
					static const char kp[] = "0123456789./*-+\r";
					cp = (unsigned char)kp[cp - 57399];
				}
				if ((mod == 5 || mod == 7) && ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z')))
					c = cp & 0x1f;          /* ctrl(+shift)+letter -> its control byte (Ctrl-S = 0x13) */
				else if (cp < 128)
					c = cp;                 /* plain ASCII codepoint (incl. folded keypad) */
				else
					return;                 /* other non-ASCII special key: not in the action map */
				handle_key(c, gameplay, now, ev);
			}
			return;
		case 't':                                       /* window-op reply: 4=text-area px, 6=cell px */
			if (csi_params(p, 4) >= 3) {
				if (p[0] == 4) { g_term_px_h = p[1]; g_term_px_w = p[2]; g_px_exact = 1; }  /* ESC[14t: exact text-area px (authoritative) */
				else if (p[0] == 6) { g_cell_h = p[1]; g_cell_w = p[2]; syncduke_estimate_px(); }  /* ESC[16t: cell px -> refine estimate */
			}
			return;
		case 'R':                                       /* ESC[rows;cols R (cursor-position report) */
			/* The FIRST report (from the startup size probe at 999;999) gives the text
			 * grid, from which we estimate the pixel canvas (cell size x grid, see
			 * syncduke_estimate_px); every report ALSO acks one in-flight frame's DSR
			 * (pacing). Capture the grid once -- later reports sit at the cursor we set. */
			if (csi_params(p, 2) >= 2 && g_grid_rows == 0) {
				g_grid_rows = p[0]; g_grid_cols = p[1];
				syncduke_estimate_px();
			}
			else if (g_vscale_n >= 0 && g_vscale_n < TERMGFX_SIXEL_PROBE_ROWS
			         && csi_params(p, 2) >= 1) {
				g_vscale_rows[g_vscale_n++] = p[0];    /* the sixel probe's reports */
				if (g_vscale_n == TERMGFX_SIXEL_PROBE_ROWS) {
					int v = termgfx_sixel_vscale_verdict(g_vscale_rows,
					                                     TERMGFX_SIXEL_PROBE_ROWS);
					g_vscale_ok   = (v == 1);
					g_vscale_done = 1;
					g_vscale_n    = -1;                /* disarm: later CPRs are frame acks */
					/* The same reports say which mode-80 sequence THIS terminal
					 * reads as draw-at-cursor -- the only way to know on a
					 * terminal that reports no CTerm revision. */
					syncduke_set_sdm_probed(
						termgfx_sixel_sdm_verdict(g_vscale_rows,
						                          TERMGFX_SIXEL_PROBE_ROWS));
				}
			}
			syncduke_pace_ack();
			return;
		case 'c':                                       /* device-attributes reply (DA1 ESC[c / CTDA ESC[<c) */
			/* '<' marker = SyncTERM CTDA; '=' = SyncTERM "CTerm" version. Either means
			 * SyncTERM (xterm's DA1 reply uses '?'), which also implies sixel. Beyond that,
			 * scan the params for 4 (DA1 param 4 / CTDA cap 4 = sixel/pixel ops). Any 'c'
			 * reply marks the terminal as having answered the capability probe. */
			g_probe_replied = 1;
			if (csi_len > 0 && (csi_par[0] == '<' || csi_par[0] == '=')) {
				g_is_syncterm = 1;
				g_have_sixel  = 1;
			}
			{
				int p[32], np = csi_params(p, sizeof(p) / sizeof(p[0])), k;
				if (!csi_truncated && csi_intro == '[' && csi_len) {
					const char *seq = termgfx_controllers_negotiate(&controllers, csi_par[0], p, np);
					if (*seq)
						syncduke_out_put(seq, strlen(seq));
				}
				for (k = 0; k < np; k++) {
					if (p[k] == 4)
						g_have_sixel = 1;
					/* CTDA cap 8 = physical key (evdev) reports.  Prefer it over kitty (a SyncTERM
					 * that advertises it doesn't speak kitty anyway): enable reports (=1h) and
					 * suppress the translated byte stream (=2h), so keys arrive only as the
					 * CSI = <code> K/k edges decoded in evdev_report(). */
					if (p[k] == 8 && csi_par[0] == '<') {
						char   ks[TERMGFX_KEYMODE_SEQ_MAX];
						size_t kn = termgfx_keymode_enable_evdev(&g_km, ks, sizeof ks,
						                                         syncduke_in_now_ms());

						if (kn > 0)
							syncduke_out_put(ks, kn);   /* arms the held-key settle window */
					}
				}
				/* CTerm >= 1.329: enable inline A;LoadBlob audio (the DA1 reply
				 * "ESC[=67;84;101;114;109;MAJ;MIN;...c" carries the version). */
				int cv = termgfx_caps_cterm_version(p, np, (char)csi_par[0]);
				/* The same revision settles the mode-80 polarity the door had to
				 * guess at entry -- see syncduke_set_cterm_ver(). */
				syncduke_set_cterm_ver(cv);
				if (cv >= TERMGFX_CTERM_VER_BLOB) {
					termgfx_audio_set_blob_ok(sd_audio, 1);
					g_img_blob_ok = 1;   /* DrawJXLBlob: inline video frames */
				}
				/* CTerm >= 1.332: the terminal can integer-upscale the image
				 * itself (ZX/ZY), so ship the native 320x200 frame instead of
				 * a door-upscaled one -- same picture, a fraction of the bytes. */
				if (cv >= TERMGFX_CTERM_VER_ZOOM)
					g_img_zoom_ok = 1;
			}
			return;
		case 'P':                                       /* F1 (CSI P / SS3 O P) -> GAME CONTROLS help */
			if (kitty_release_event())
				return;
			if (gameplay)
				syncduke_help_request = 1;
			return;
		case 'Q':                                       /* F2 (CSI Q / SS3 O Q) -> Duke save menu */
			if (kitty_release_event())
				return;
			press(sc_F2, now);
			return;
		case 'S':
			if (csi_intro == 'O') {                     /* SS3 ESC O S = F4 -> cycle graphics tier */
				syncduke_tier_cycle();
				return;
			}
			if (csi_len == 0 || csi_par[0] != '?') {    /* CSI S = F4 (kitty) -> cycle graphics tier */
				if (!kitty_release_event())
					syncduke_tier_cycle();
				return;
			}
			/* XTSMGRAPHICS reply ESC[?2;0;W;HS = the graphics-canvas pixels (what
			 * SyncTERM answers instead of ESC[14t).  Used to scale/center the JXL
			 * image to fill the real canvas. */
			if (csi_params(p, 4) >= 4 && p[0] == 2 && p[1] == 0) {
				g_gfx_w = p[2];
				g_gfx_h = p[3];
			}
			return;
		case 'n':                                       /* CTerm state report; we care about CTQJS */
			/* JXL-support reply to our APC Q;JXL: ESC[=1;{0,1}-n. Reconstruct the raw
			 * sequence and let termgfx's scanner (the same one SyncDoom uses) classify
			 * it -- keeps both doors on one parser. Any 0/1 answer also means SyncTERM. */
			if (csi_len > 0 && csi_par[0] == '=') {
				uint8_t seq[48];
				int     sl = 0, k, r;
				seq[sl++] = 0x1b;
				seq[sl++] = (uint8_t)csi_intro;
				for (k = 0; k < csi_len && sl < (int)sizeof(seq) - 1; k++)
					seq[sl++] = (uint8_t)csi_par[k];
				seq[sl++] = (uint8_t)fin;
				r = termgfx_caps_parse_jxl(seq, sl);
				if (r >= 0) {
					g_is_syncterm  = 1;
					g_jxl_supported = (r == 1);
				}
			}
			return;
		case 'M':                                       /* xterm SGR mouse: ESC[<b;col;row M (press/motion) */
		case 'm':                                       /*                                m (release)        */
			if (csi_len > 0 && csi_par[0] == '<' && csi_params(p, 3) >= 3)
				syncduke_mouse_event(p[0], p[1], p[2], fin == 'm');
			return;
		default: return;                                /* other reports: ignore */
	}
}

/*
 * Feed terminal bytes through the parser: map keystrokes (single bytes + arrow
 * sequences) into the scancode queue, and absorb the terminal's size-probe
 * replies (ESC[4;H;Wt, ESC[r;cR) to learn the pixel canvas -- without delivering
 * those report bytes to the game as keys.
 */
void syncduke_input_pump(int fd, int now, int gameplay)
{
	uint8_t buf[256];
	int     n, i, reads = 0, drained = 0;

	if (fd < 0)
		return;

	if (pad_gameplay != gameplay) {
		controller_input.blocked |= controller_input.state.buttons;  /* release before using the same button in a menu */
		pad_gameplay = gameplay;
	}
	if (controller.ready)
		apply_pad();

	/* Relax mouse steering/fire if the pointer has gone quiet (runs every pump, even a
	 * no-input one -- the report stream stops the instant the pointer stops moving). */
	syncduke_mouse_idle();
	syncduke_key_turn_idle();

	/* Keep crouch asserted while the latch is on (must run even on a no-input pump,
	 * so it sits above the read()-returns-0 early-out below). Only in gameplay -- a
	 * menu/text field should get literal keys. */
	if (g_crouch_toggle && gameplay)
		press(sc_Z, now);

	/* Read until the terminal has nothing left (or the per-pump cap is hit): one read()
	 * per pump leaves the tail of a split sequence queued in the socket while its ESC
	 * ages out below, and a single 256-byte read splits a sequence outright whenever the
	 * mouse-report stream (?1003h) fills the buffer ahead of it. */
	while (reads++ < SYNCDUKE_PUMP_READS) {
		/* On a real door socket, EOF (peer closed) or a hard error means the user
		 * disconnected -> exit and free the node. In dev/tty mode (stdin fallback,
		 * no door socket) a finite piped script hitting EOF is normal, so just stop
		 * reading -- don't exit. "no data yet" (EWOULDBLOCK) leaves quietly. */
#ifdef _WIN32
		n = recv((SOCKET)fd, (char *)buf, (int)sizeof(buf), 0);
		if (n == SOCKET_ERROR) {
			int e = WSAGetLastError();
			if (e == WSAEWOULDBLOCK || e == WSAENOBUFS || e == WSAEINTR) {
				drained = 1;                         /* no input yet / transient */
				break;
			}
			if (syncduke_door_socket() >= 0) {
				char r[48];
				snprintf(r, sizeof r, "input recv error wsa=%d", e);
				syncduke_hangup(r);
			}
			return;
		}
		if (n == 0) {                                    /* peer closed */
			if (syncduke_door_socket() >= 0)
				syncduke_hangup("client closed (input EOF)");
			return;
		}
#else
		n = (int)read(fd, buf, sizeof(buf));
		if (n <= 0) {
			if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
				drained = 1;                         /* no input yet / transient */
				break;
			}
			if (syncduke_door_socket() >= 0) {
				if (n == 0)
					syncduke_hangup("client closed (input EOF)");
				else
					syncduke_hangup("input read error");
			}
			return;
		}
#endif

		termgfx_audio_feed(sd_audio, buf, n); /* resolve the audio cap probe (ESC[=7;100;Xn) */

		/* Capture the DECRQSS reply to the DECSSDT status-line query (pre-door type,
		 * for restore on exit). Raw-byte scan with a small rolling window to bridge a
		 * reply split across reads -- the DCS reply is otherwise swallowed below. */
		if (g_status_type < 0) {
			static uint8_t sacc[32];
			static int     sacclen;
			int            r = termgfx_term_parse_status(buf, n);

			if (r < 0) {
				if (n >= (int)sizeof sacc) {
					memcpy(sacc, buf + (n - (int)sizeof sacc), sizeof sacc);
					sacclen = (int)sizeof sacc;
				} else {
					int keep = (int)sizeof sacc - n;
					if (sacclen > keep) {
						memmove(sacc, sacc + (sacclen - keep), keep);
						sacclen = keep;
					}
					memcpy(sacc + sacclen, buf, n);
					sacclen += n;
				}
				r = termgfx_term_parse_status(sacc, sacclen);
			}
			if (r >= 0)
				g_status_type = r;
		}
		{
			static int sd_prev_tier = -2;   /* log the negotiated audio tier once it resolves */
			int        t = termgfx_audio_tier(sd_audio);
			if (t != sd_prev_tier) {
				sd_prev_tier = t;
				syncduke_log("audio: tier=%d (%s)", t,
				             t == 1 ? "digital -- SFX should play" :
				             t == 0 ? "audio APC without sampled audio" :
				             "no audio APC reply -- old SyncTERM or no audio");
			}
			sd_music_pending_retry();
		}

		for (i = 0; i < n; i++) {
			uint8_t c = buf[i];
			switch (pstate) {
				case P_NORMAL:
					/* ESC begins a sequence (P_ESC); every other byte is a key on the legacy byte
					 * path -- handle_key() does the door shortcuts (Ctrl-S/T/O, Ctrl-A..F = F1..F6,
					 * the SyncTERM <=1.4 fallback), sticky crouch, and the scancode map.  Under the
					 * kitty protocol these same keys instead arrive as CSI-u events (csi_final 'u'),
					 * which route through the same handle_key() with real press/release. */
					if (c == 0x1b) { pstate = P_ESC; g_esc_at_ms = syncduke_in_now_ms(); }
					else
						handle_key(c, gameplay, now, 0);
					break;
				case P_ESC:
					if (c == '[' || c == 'O') { pstate = P_CSI; csi_intro = (char)c; csi_len = csi_truncated = 0; }
					/* String sequences -- APC (_), DCS (P), OSC (]), PM (^) -- end at ST (ESC \)
					 * and carry no keys; swallow them. SyncTERM's C;L cache-list reply is an APC
					 * literally containing "C;L", so passing it through typed stray letters. */
					else if (c == '_' || c == 'P' || c == ']' || c == '^') { pstate = P_APC; apc_len = 0; }
					else { press(sc_Escape, now); pstate = P_NORMAL; i--; } /* lone ESC, reprocess c */
					break;
				case P_APC:
					if (c == 0x1b)
						pstate = P_APC_ESC;                 /* maybe the ST terminator */
					else if (c == 0x07)
						pstate = P_NORMAL;                  /* BEL also ends OSC/strings */
					else if (++apc_len > (1u << 20))
						pstate = P_NORMAL;                  /* unterminated -> bail (no input lockup) */
					break;                                  /* else: swallow body byte */
				case P_APC_ESC:
					pstate = (c == '\\') ? P_NORMAL : P_APC; /* ESC '\' = ST -> done */
					break;
				case P_CSI:
					if (c >= 0x40 && c <= 0x7e) { csi_final((char)c, gameplay, now); pstate = P_NORMAL; }
					else if (csi_len < (int)sizeof(csi_par)) { csi_par[csi_len++] = (char)c; }
					else
						csi_truncated = 1;
					break;
			}
		}

		/* A short read emptied the terminal's queue -- which is the question the lone-ESC
		 * test below is really asking. Reading again only to be told so would block on a
		 * blocking fd (the unit tests feed a plain pipe). */
		if (n < (int)sizeof(buf)) {
			drained = 1;
			break;
		}
	}

	/* Deliver a pending lone ESC once its follow-up window has elapsed (the menu key
	 * shouldn't wait for the next keystroke). Judged only after the reads above found
	 * nothing more: an ESC whose sequence is merely split across reads is NOT lone, and
	 * turning it into an Escape keypress hands the game a menu it was never asked for --
	 * plus the rest of the sequence as literal keys. The window is wall-clock, but a pump
	 * only runs once per presented frame, so a tier slow enough to frame longer than
	 * SYNCDUKE_ESC_MS would otherwise tear every sequence it straddles. */
	if (drained && pstate == P_ESC
	    && (uint32_t)(syncduke_in_now_ms() - g_esc_at_ms) > SYNCDUKE_ESC_MS) {
		press(sc_Escape, now);
		pstate = P_NORMAL;
	}
}

/* Resolve the input fd once: the door socket (SYNCDUKE_SOCK) or stdin, set
 * non-blocking so the game loop never stalls waiting for a key. */
int syncduke_input_fd(void)
{
	static int fd = -2;     /* -2 = not yet resolved */
	int        ds;

	if (fd != -2)
		return fd;
#ifdef _WIN32
	/* The only input source on Windows is the door's Winsock socket (already set
	 * non-blocking in syncduke_io.c). No socket (a dev run) => no input (-1, which
	 * syncduke_input_pump() treats as a no-op). */
	if ((ds = syncduke_door_socket()) >= 0) {
		u_long nb = 1;
		fd = ds;
		ioctlsocket((SOCKET)fd, FIONBIO, &nb);
	} else {
		fd = -1;
	}
#else
	{
		int         fl;
		const char *s;
		if ((ds = syncduke_door_socket()) >= 0)      /* real BBS client socket */
			fd = ds;
		else if ((s = getenv("SYNCDUKE_SOCK")) != NULL)
			fd = atoi(s);
		else
			fd = 0;                            /* default stdin (dev/tty) */
		if ((fl = fcntl(fd, F_GETFL, 0)) != -1)
			fcntl(fd, F_SETFL, fl | O_NONBLOCK);
		/* And the line discipline: a terminal arrives COOKED unless something
		 * raws it, so keystrokes are held back until Enter, echoed over the
		 * frame, and Ctrl-C kills the door instead of reaching it. Some BBSes
		 * raw the pty before exec and some do not, so the door cannot assume
		 * either. A no-op on a socket door; undone by the atexit() it
		 * registers. */
		(void)termgfx_plat_tty_raw(fd);
	}
#endif
	return fd;
}

/* Clear transient input latches/state when a game is loaded (called from loadplayer), so the
 * door's sticky crouch, queued scancodes, synthetic key-holds, and turn/look momentum from the
 * pre-load session don't carry into the restored game. */
void syncduke_input_reset(void)
{
	int i;

	g_crouch_toggle     = 0;
	syncduke_key_turn   = 0;
	syncduke_pitch_step = 0;
	rawq_head = rawq_tail = 0;
	memset(pad_down, 0, sizeof pad_down);
	controller_input.blocked |= controller_input.state.buttons;
	for (i = 0; i < 128; i++) {
		held[i]       = 0;
		release_at[i] = 0;
	}
}
