#include "controller.h"
#include <string.h>

const char *termgfx_controllers_negotiate(termgfx_controllers_t *pads, char marker,
                                          const int *params, size_t count)
{
	if (!pads || !pads->devices || !pads->slots || pads->enabled ||
	    marker != '<' || count < 2 || params[0] != 0)
		return "";
	for (size_t i = 1; i < count; i++) {
		if (params[i] == 9) {
			pads->enabled = 1;
			return "\x1b[=6h";
		}
	}
	return "";
}

const char *termgfx_controllers_restore(termgfx_controllers_t *pads)
{
	if (!pads || !pads->enabled)
		return "";
	memset(pads->devices, 0, pads->slots * sizeof(*pads->devices));
	pads->enabled = pads->inventory_complete = 0;
	return "\x1b[=6l";
}

static size_t fields(const char *p, size_t len, uint32_t out[6])
{
	size_t i = 1, n = 0;
	if (!len || p[0] != '=')
		return 0;
	while (i < len && n < 6) {
		uint32_t v = 0;
		if (p[i] < '0' || p[i] > '9')
			return 0;
		do {
			unsigned digit = (unsigned)(p[i++] - '0');
			if (v > (UINT32_MAX - digit) / 10)
				return 0;
			v = v * 10 + digit;
		} while (i < len && p[i] >= '0' && p[i] <= '9');
		out[n++] = v;
		if (i == len)
			return n;
		if (p[i++] != ';')
			return 0;
	}
	return 0;
}

static int axis_value(uint32_t wire)
{
	int magnitude = (int)(wire >> 1);
	return (wire & 1) ? -1 - magnitude : magnitude;
}

static void control_report(termgfx_controller_t *d, const uint32_t *p)
{
	uint32_t type = p[2], code = p[3];
	if (type != TERMGFX_EV_KEY && type != TERMGFX_EV_ABS)
		return;
	size_t i;
	for (i = 0; i < d->count; i++)
		if (d->controls[i].type == type && d->controls[i].code == code)
			break;
	if (p[0] == 2) {
		if (d->ready || i != d->count || i == sizeof(d->controls) / sizeof(d->controls[0]))
			return;
		int low = 0, high = 1;
		if (type == TERMGFX_EV_ABS) {
			low = axis_value(p[4]);
			high = axis_value(p[5]);
			if (low > high)
				return;
		} else if (p[4] != 0 || p[5] != 1)
			return;
		termgfx_control_t *c = &d->controls[d->count++];
		c->type = type;
		c->code = code;
		c->minimum = low;
		c->maximum = high;
	} else if (i < d->count) {
		termgfx_control_t *c = &d->controls[i];
		if (type == TERMGFX_EV_KEY && p[4] > 1)
			return;
		int v = type == TERMGFX_EV_KEY ? (int)p[4] : axis_value(p[4]);
		if (v >= c->minimum && v <= c->maximum) {
			c->pending = v;
			c->pending_known = 1;
		}
	}
}

/* Measure travel from the last deliberate position so slow movement adds up.
 * Small changes still reach the game. A single step spans enough of a button
 * or hat's range to count immediately. Use 64 bits for arbitrary wire ranges. */
static int deliberate_change(const termgfx_control_t *c)
{
	int64_t delta = (int64_t)c->pending - c->activity_value;
	int64_t span = (int64_t)c->maximum - c->minimum;
	return c->pending_known && delta != 0 && (delta < 0 ? -delta : delta) * 32 >= span;
}

static int commit_frame(termgfx_controllers_t *pads, size_t slot, int (*wake)(void))
{
	termgfx_controller_t *d = &pads->devices[slot];
	int initial = !d->ready, activity = 0, changed = 0;
	if (!initial) {
		for (size_t j = 0; j < d->count; j++)
			activity |= deliberate_change(&d->controls[j]);
	}
	int consumed = activity && wake && wake();

	for (size_t j = 0; j < d->count; j++) {
		termgfx_control_t *c = &d->controls[j];
		c->changed = 0;
		if (!c->pending_known)
			continue;
		if (initial || deliberate_change(c)) {
			c->activity_value = c->pending;
			c->wake_blocked = 0;
		}
		if (c->pending == 0)
			c->wake_blocked = 0;
		else if (consumed && (!c->known || c->pending != c->value)) {
			c->wake_blocked = 1;
			c->activity_value = c->pending;
		}
		/* Keep the wake press out of both callbacks and polled snapshots.
		 * An unrelated later frame cannot replay it from stored state. */
		int value = c->wake_blocked ? 0 : c->pending;
		c->changed = (!c->known && !c->wake_blocked) || c->value != value;
		if (c->changed) {
			c->value = value;
			c->known = changed = 1;
		}
		c->pending_known = 0;
	}
	d->ready = 1;
	if ((initial || changed) && pads->notify)
		pads->notify(pads->user, initial ? TERMGFX_CONTROLLER_CONNECTED : TERMGFX_CONTROLLER_FRAME, slot, d);
	return activity;
}

int termgfx_controllers_report(termgfx_controllers_t *pads, const char *params, size_t len,
                               int (*wake)(void))
{
	static const unsigned arity[] = {0, 4, 6, 5, 2, 2, 1};
	uint32_t p[6];
	if (!pads || !pads->enabled)
		return 0;
	size_t n = fields(params, len, p);
	if (!n || p[0] >= sizeof(arity) / sizeof(arity[0]) || n != arity[p[0]])
		return 0;
	if (p[0] == 6) {
		if (!pads->inventory_complete) {
			pads->inventory_complete = 1;
			if (pads->notify)
				pads->notify(pads->user, TERMGFX_CONTROLLER_INVENTORY, 0, NULL);
		}
		return 0;
	}
	if (p[1] == 0)
		return 0;
	size_t i, free_slot = pads->slots;
	for (i = 0; i < pads->slots; i++) {
		if (pads->devices[i].id == p[1])
			break;
		if (!pads->devices[i].id && free_slot == pads->slots)
			free_slot = i;
	}
	if (p[0] == 1) {
		if (i == pads->slots && free_slot < pads->slots) {
			termgfx_controller_t *d = &pads->devices[free_slot];
			d->id = p[1];
			d->device_class = p[2];
			d->source = p[3];
		}
		return 0;
	}
	if (i == pads->slots)
		return 0;
	termgfx_controller_t *d = &pads->devices[i];
	if (p[0] == 5) {
		if (d->ready && pads->notify)
			pads->notify(pads->user, TERMGFX_CONTROLLER_REMOVED, i, d);
		memset(d, 0, sizeof(*d));
		return 0;
	}
	if (p[0] != 4) {
		control_report(d, p);
		return 0;
	}
	return commit_frame(pads, i, wake);
}

termgfx_pad_t termgfx_controller_pad(const termgfx_controller_t *device)
{
	termgfx_pad_t pad = {0};
	int           left = 0, right = 0, up = 0, down = 0;
	if (!device || !device->ready)
		return pad;
	for (size_t i = 0; i < device->count; ++i) {
		const termgfx_control_t *c = &device->controls[i];
		if (c->type == TERMGFX_EV_ABS && c->code == TERMGFX_ABS_RX)
			pad.has_rx = 1;
		if (!c->known || c->wake_blocked)
			continue;
		if (c->type == TERMGFX_EV_ABS) {
			if (c->value < INT16_MIN || c->value > INT16_MAX)
				continue;
			switch (c->code) {
				case TERMGFX_ABS_X: pad.x = (int16_t)c->value; break;
				case TERMGFX_ABS_Y: pad.y = (int16_t)c->value; break;
				case TERMGFX_ABS_RX: pad.rx = (int16_t)c->value; break;
				case TERMGFX_ABS_RY: pad.ry = (int16_t)c->value; break;
				case TERMGFX_ABS_Z: if (c->value >= 16384)
						pad.buttons |= TERMGFX_PAD_L2; break;
				case TERMGFX_ABS_RZ: if (c->value >= 16384)
						pad.buttons |= TERMGFX_PAD_R2; break;
				case TERMGFX_ABS_HAT0X: left |= c->value < 0; right |= c->value > 0; break;
				case TERMGFX_ABS_HAT0Y: up |= c->value < 0; down |= c->value > 0; break;
			}
		} else if (c->type == TERMGFX_EV_KEY && c->value) {
			switch (c->code) {
				case TERMGFX_BTN_TRIGGER: case TERMGFX_BTN_SOUTH: pad.buttons |= TERMGFX_PAD_SOUTH; break;
				case TERMGFX_BTN_THUMB: case TERMGFX_BTN_EAST: pad.buttons |= TERMGFX_PAD_EAST; break;
				case TERMGFX_BTN_THUMB2: case TERMGFX_BTN_WEST: pad.buttons |= TERMGFX_PAD_WEST; break;
				case TERMGFX_BTN_TOP: case TERMGFX_BTN_NORTH: pad.buttons |= TERMGFX_PAD_NORTH; break;
				case TERMGFX_BTN_TL: pad.buttons |= TERMGFX_PAD_L; break;
				case TERMGFX_BTN_TR: pad.buttons |= TERMGFX_PAD_R; break;
				case TERMGFX_BTN_TL2: pad.buttons |= TERMGFX_PAD_L2; break;
				case TERMGFX_BTN_TR2: pad.buttons |= TERMGFX_PAD_R2; break;
				case TERMGFX_BTN_START: pad.buttons |= TERMGFX_PAD_START; break;
				case TERMGFX_BTN_SELECT: pad.buttons |= TERMGFX_PAD_SELECT; break;
				case TERMGFX_BTN_DPAD_LEFT: left = 1; break;
				case TERMGFX_BTN_DPAD_RIGHT: right = 1; break;
				case TERMGFX_BTN_DPAD_UP: up = 1; break;
				case TERMGFX_BTN_DPAD_DOWN: down = 1; break;
			}
		}
	}
	if (left || right)
		pad.x = left == right ? 0 : left ? INT16_MIN : INT16_MAX;
	if (up || down)
		pad.y = up == down ? 0 : up ? INT16_MIN : INT16_MAX;
	return pad;
}

void termgfx_pad_update(void *user, termgfx_controller_event_t event, size_t slot,
                        const termgfx_controller_t *device)
{
	termgfx_pad_input_t *input = user;
	(void)slot;
	if (event == TERMGFX_CONTROLLER_INVENTORY)
		return;
	if (event == TERMGFX_CONTROLLER_REMOVED) {
		memset(input, 0, sizeof(*input));
		return;
	}
	termgfx_pad_t next = termgfx_controller_pad(device);
	if (event == TERMGFX_CONTROLLER_CONNECTED)
		input->blocked = next.buttons;
	input->blocked &= next.buttons;
	next.buttons &= ~input->blocked;
	input->pressed |= next.buttons & ~input->state.buttons;
	input->state = next;
}
