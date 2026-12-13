/* SyncTERM controller input (CTDA capability 9, private mode 6).
 * Own one session and a zero-initialized array of device slots per connection.
 * The first free slot is assigned on attach and stays stable until removal.
 * Devices beyond the supplied capacity are ignored. */
#ifndef TERMGFX_CONTROLLER_H
#define TERMGFX_CONTROLLER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { TERMGFX_EV_KEY = 1, TERMGFX_EV_ABS = 3 };
/* Wire identifiers, including on hosts without Linux input headers. */
enum {
	TERMGFX_BTN_TRIGGER = 288, TERMGFX_BTN_THUMB, TERMGFX_BTN_THUMB2, TERMGFX_BTN_TOP,
	TERMGFX_BTN_TOP2, TERMGFX_BTN_PINKIE, TERMGFX_BTN_BASE, TERMGFX_BTN_BASE2,
	TERMGFX_BTN_BASE3, TERMGFX_BTN_BASE4, TERMGFX_BTN_BASE5, TERMGFX_BTN_BASE6,
	TERMGFX_BTN_SOUTH = 304, TERMGFX_BTN_EAST, TERMGFX_BTN_C, TERMGFX_BTN_NORTH,
	TERMGFX_BTN_WEST, TERMGFX_BTN_Z, TERMGFX_BTN_TL, TERMGFX_BTN_TR,
	TERMGFX_BTN_TL2, TERMGFX_BTN_TR2, TERMGFX_BTN_SELECT, TERMGFX_BTN_START,
	TERMGFX_BTN_MODE, TERMGFX_BTN_THUMBL, TERMGFX_BTN_THUMBR,
	TERMGFX_BTN_DPAD_UP = 544, TERMGFX_BTN_DPAD_DOWN, TERMGFX_BTN_DPAD_LEFT, TERMGFX_BTN_DPAD_RIGHT
};
enum {
	TERMGFX_ABS_X, TERMGFX_ABS_Y, TERMGFX_ABS_Z, TERMGFX_ABS_RX, TERMGFX_ABS_RY, TERMGFX_ABS_RZ,
	TERMGFX_ABS_THROTTLE, TERMGFX_ABS_RUDDER, TERMGFX_ABS_WHEEL, TERMGFX_ABS_GAS, TERMGFX_ABS_BRAKE,
	TERMGFX_ABS_HAT0X = 16, TERMGFX_ABS_HAT0Y, TERMGFX_ABS_HAT1X, TERMGFX_ABS_HAT1Y,
	TERMGFX_ABS_HAT2X, TERMGFX_ABS_HAT2Y, TERMGFX_ABS_HAT3X, TERMGFX_ABS_HAT3Y
};

typedef struct {
	uint32_t type, code;            /* Linux evdev identifiers on every platform */
	int minimum, maximum;
	int value, known, changed;      /* committed by the last frame end */
	int pending, pending_known;     /* private staging */
	int activity_value, wake_blocked; /* last deliberate position, consumed activation */
} termgfx_control_t;

enum { TERMGFX_CONTROLLER_MAX_CONTROLS = 64 };

typedef struct {
	uint32_t id, device_class, source;
	int ready;
	size_t count;
	/* All currently named SyncTERM button, axis and hat codes fit. */
	termgfx_control_t controls[TERMGFX_CONTROLLER_MAX_CONTROLS];
} termgfx_controller_t;

/* Common single-player layout. The first hat or digital pad overrides the
 * primary stick on each active axis. Joystick trigger/thumb buttons occupy
 * the same positions as the first gamepad face buttons. */
enum {
	TERMGFX_PAD_SOUTH = 1, TERMGFX_PAD_EAST = 2, TERMGFX_PAD_WEST = 4, TERMGFX_PAD_NORTH = 8,
	TERMGFX_PAD_L = 16, TERMGFX_PAD_R = 32, TERMGFX_PAD_START = 64, TERMGFX_PAD_SELECT = 128,
	TERMGFX_PAD_L2 = 256, TERMGFX_PAD_R2 = 512
};
typedef struct {
	int16_t x, y, rx, ry; /* full signed range, center zero */
	unsigned buttons;
	int has_rx;  /* distinguishes a centered second stick from a single-stick joystick */
} termgfx_pad_t;

termgfx_pad_t termgfx_controller_pad(const termgfx_controller_t *device);

typedef enum {
	TERMGFX_CONTROLLER_CONNECTED,   /* first committed frame, including capabilities */
	TERMGFX_CONTROLLER_FRAME,       /* subsequent frame with changed values */
	TERMGFX_CONTROLLER_REMOVED,     /* last snapshot, about to be cleared */
	TERMGFX_CONTROLLER_INVENTORY    /* initial enumeration complete, device is NULL */
} termgfx_controller_event_t;

/* Single-slot callback for a door that polls a pad between terminal reads.
 * pressed latches button taps until the door clears them. blocked masks a
 * button held at attach (or consumed by a door overlay) until release. */
typedef struct {
	termgfx_pad_t state;
	unsigned pressed, blocked;
} termgfx_pad_input_t;

void termgfx_pad_update(void *input, termgfx_controller_event_t event, size_t slot,
                        const termgfx_controller_t *device);

typedef void (*termgfx_controller_fn)(void *user, termgfx_controller_event_t event,
                                      size_t slot, const termgfx_controller_t *device);

typedef struct {
	termgfx_controller_t *devices;
	size_t slots;
	termgfx_controller_fn notify;   /* optional, synchronous inside report() */
	void *user;
	int enabled, inventory_complete;
} termgfx_controllers_t;

/* Pass the parsed device attributes and their private marker. Write the
 * returned string to the terminal (empty when no mode change is needed).
 * restore() discards the inventory, including unfinished frames. NULL is
 * valid for a door that does not request controller input. */
const char *termgfx_controllers_negotiate(termgfx_controllers_t *pads, char marker,
                                          const int *params, size_t count);
const char *termgfx_controllers_restore(termgfx_controllers_t *pads);

/* For CSI with final J, pass the parameter bytes including '='. Before
 * publishing deliberate activity, call wake (optional). If it returns 1,
 * consume that frame's activations. Releases still clear held controls.
 * report() returns 1 for deliberate activity, including consumed activity. */
int termgfx_controllers_report(termgfx_controllers_t *pads, const char *params, size_t len,
                               int (*wake)(void));

#ifdef __cplusplus
}
#endif
#endif
