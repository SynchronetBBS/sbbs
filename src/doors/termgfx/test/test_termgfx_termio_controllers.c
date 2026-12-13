/* Exercise opt-in controller reports through the public termio socket API. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "termgfx_termio.h"

static int drain(int fd, char *buf, size_t cap)
{
	ssize_t n, total = 0;
	while ((n = recv(fd, buf + total, cap - 1 - total, MSG_DONTWAIT)) > 0)
		total += n;
	buf[total] = 0;
	return (int)total;
}

static int frames;
static void observe(void *user, termgfx_controller_event_t event, size_t slot, const termgfx_controller_t *device)
{
	if (event == TERMGFX_CONTROLLER_FRAME) {
		assert(slot == 0 && user == device);
		frames++;
	}
}

static void test_single_pad(void)
{
	termgfx_controller_t device = {.ready = 1, .count = 6, .controls = {
									   {.type = TERMGFX_EV_ABS, .code = TERMGFX_ABS_X, .value = -21000, .known = 1},
									   {.type = TERMGFX_EV_ABS, .code = TERMGFX_ABS_RX}, /* advertised but still unknown */
									   {.type = TERMGFX_EV_ABS, .code = TERMGFX_ABS_HAT0Y, .value = -1, .known = 1},
									   {.type = TERMGFX_EV_KEY, .code = TERMGFX_BTN_DPAD_RIGHT, .value = 1, .known = 1},
									   {.type = TERMGFX_EV_KEY, .code = TERMGFX_BTN_TRIGGER, .value = 1, .known = 1},
									   {.type = TERMGFX_EV_ABS, .code = TERMGFX_ABS_RZ, .value = 16383, .known = 1}
								   }};
	termgfx_pad_input_t  pad = {0};
	termgfx_pad_update(&pad, TERMGFX_CONTROLLER_CONNECTED, 0, &device);
	assert(pad.state.x == INT16_MAX && pad.state.y == INT16_MIN);
	assert(pad.state.has_rx && !pad.state.rx && !pad.state.buttons && !pad.pressed);
	device.controls[3].value = 0;
	device.controls[4].value = 0;
	termgfx_pad_update(&pad, TERMGFX_CONTROLLER_FRAME, 0, &device);
	assert(pad.state.x == -21000);
	device.controls[4].value = 1;
	device.controls[5].value = 16384;
	termgfx_pad_update(&pad, TERMGFX_CONTROLLER_FRAME, 0, &device);
	assert(pad.state.buttons == (TERMGFX_PAD_SOUTH | TERMGFX_PAD_R2));
	device.controls[4].value = device.controls[5].value = 0;
	termgfx_pad_update(&pad, TERMGFX_CONTROLLER_FRAME, 0, &device);
	assert(!pad.state.buttons && pad.pressed == (TERMGFX_PAD_SOUTH | TERMGFX_PAD_R2));
	termgfx_pad_update(&pad, TERMGFX_CONTROLLER_REMOVED, 0, &device);
	assert(!pad.pressed && !pad.state.x && !pad.state.y && !pad.state.has_rx);
}

int main(void)
{
	test_single_pad();
	int sv[2];
	char out[4096];
	assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
	char fdarg[32];
	snprintf(fdarg, sizeof(fdarg), "-s%d", sv[1]);
	char *argv[] = { (char *)"test_termgfx_termio", fdarg, (char *)"-i30", NULL };

	termgfx_controller_t device = {0};
	termgfx_controllers_t pads = {.devices = &device, .slots = 1, .notify = observe, .user = &device};
	termgfx_termio_set_controllers(&pads);
	assert(termgfx_termio_init(3, argv) == 1);
	assert(termgfx_termio_active() == 1);
	termgfx_termio_flush();
	drain(sv[0], out, sizeof(out));
	/* The door first requests device attributes. */
	assert(strstr(out, "\x1b[<c"));

	/* No controller traffic before capability negotiation. DA1 and SS3
	 * aren't CTDA. Allow a zero-device inventory followed by hotplug. */
	assert(strstr(out, "\x1b[=6h") == NULL);
	const char other[] = "\x1b[?0;9c\x1bO<0;9c\x1b[<0;7c\x1b[=6J";
	assert(send(sv[0], other, sizeof other - 1, 0) == sizeof other - 1);
	termgfx_termio_pump();
	assert(!pads.enabled && !pads.inventory_complete);
	const char enable[] = "\x1b[<0;9c\x1b[<0;9c\x1b[=6J";
	assert(send(sv[0], enable, sizeof enable - 1, 0) == sizeof enable - 1);
	termgfx_termio_pump();
	drain(sv[0], out, sizeof(out));
	const char *mode = strstr(out, "\x1b[=6h");
	assert(mode && !strstr(mode + 1, "\x1b[=6h") && pads.inventory_complete);

	const char attach[] = "\x1b[=1;4294967295;2;3J\x1b[=2;4294967295;3;0;65535;65534J"
	                      "\x1b[=2;4294967295;1;304;0;1J\x1b[=3;4294967295;1;304;0J"
	                      "\x1b[=3;4294967295;3;0;65535J\x1b[=4;42949";
	assert(send(sv[0], attach, sizeof attach - 1, 0) == sizeof attach - 1);
	termgfx_termio_pump();
	assert(!device.ready && !device.controls[0].known);
	const char finish[] = "67295J";
	assert(send(sv[0], finish, sizeof finish - 1, 0) == sizeof finish - 1);
	termgfx_termio_pump();
	assert(device.ready && device.id == UINT32_MAX && device.device_class == 2 && device.source == 3);
	assert(device.count == 2 && device.controls[0].known && device.controls[0].value == -32768);
	assert(device.controls[0].minimum == -32768 && device.controls[0].maximum == 32767);

	/* -i30 falls within the default 60-second warning immediately. Axis
	 * jitter reaches the game, but leaves the warning up to eat the button.
	 * Send everything in one pump so it cannot re-arm between reports. */
	const char wake[] = "\x1b[=3;4294967295;3;0;65533J\x1b[=4;4294967295J"
	                    "\x1b[=3;4294967295;1;304;1J\x1b[=4;4294967295J";
	assert(send(sv[0], wake, sizeof wake - 1, 0) == sizeof wake - 1);
	termgfx_termio_pump();
	assert(frames == 1 && device.controls[0].value == -32767 && device.controls[1].value == 0);
	const char release[] = "\x1b[=3;4294967295;1;304;0J\x1b[=4;4294967295J"
	                       "\x1b[=3;4294967295;1;304;1J\x1b[=4;4294967295J";
	assert(send(sv[0], release, sizeof release - 1, 0) == sizeof release - 1);
	termgfx_termio_pump();
	assert(frames == 2 && device.controls[1].value == 1);

	termgfx_termio_shutdown();
	drain(sv[0], out, sizeof(out));
	assert(strstr(out, "\x1b[=6l") && !pads.enabled && !device.id);
	close(sv[0]);
	close(sv[1]);
	return 0;
}
