// SyncTERM controller reports (CTDA 9, private mode 6) for Lightbar menus.
require("cterm_lib.js", "supports_controllers");

function LightbarGamepad()
{
	this.enabled = false;
}

LightbarGamepad.prototype.start = function()
{
	if (this.enabled || !bbs.online || !supports_controllers())
		return;
	this.devices = {};
	this.enabled = true;
	console.write('\x1b[=6h');
};

LightbarGamepad.prototype.stop = function()
{
	if (!this.enabled)
		return;
	this.enabled = false;
	delete this.devices;
	if (!bbs.online)
		return;

	// Disable has no acknowledgement. Query the mode to delimit reports
	// already in flight so they can't type into a prompt or the next door.
	console.write('\x1b[=6l\x1b[=6$p');
	var input = '';
	var until = Date.now() + 1000;
	var remaining;
	while (bbs.online && (remaining = until - Date.now()) > 0) {
		var ch = console.inkey(K_CTRLKEYS | K_UTF8, remaining);
		if (!ch)
			break;
		input += ch;
		if (ch === 'y' && /^\x1b\[=6;[012]\$y$/.test(input.slice(-8))) {
			input = input.slice(0, -8);
			break;
		}
	}
	// Also discard a partial report if the mode query timed out.
	input = input.replace(/\x1b\[=[0-9;]+(?:J|$)/g, '');
	if (input)
		console.ungetkeys(input, false);
};

// Map the south/east face buttons (joystick trigger/thumb) to select/back,
// shoulders to page up/down, and the D-pad to the corresponding arrow keys.
// The wire codes are evdev numbers on every platform.
LightbarGamepad.prototype.buttons = {
	288:'\r', 289:KEY_ESC, 304:'\r', 305:KEY_ESC,
	310:KEY_PAGEUP, 311:KEY_PAGEDN,
	544:KEY_UP, 545:KEY_DOWN, 546:KEY_LEFT, 547:KEY_RIGHT
};

LightbarGamepad.prototype.key = function(report, menu)
{
	// Device, capability, value, frame end, removal and inventory end.
	var arity = [0, 4, 6, 5, 2, 2, 1];
	if (!/^[0-9]{1,10}(;[0-9]{1,10}){0,5}$/.test(report))
		return;
	var p = report.split(';');
	for (var i = 0; i < p.length; i++) {
		p[i] = Number(p[i]);
		if (p[i] > 0xffffffff)
			return;
	}
	var op = p[0], id = p[1], type = p[2], code = p[3];
	if (arity[op] !== p.length || !id)
		return;
	var device = this.devices[id];
	if (op === 1) {
		if (!device && Object.keys(this.devices).length < 16)
			this.devices[id] = {controls:{}, held:null};
		return;
	}
	if (!device)
		return;
	if (op === 5) {
		delete this.devices[id];
		return;
	}

	var controls = device.controls;
	if (op === 2 && !device.held && !controls[code]) {
		// Only track mapped buttons, the primary stick and the first hat.
		if (type === 1 && this.buttons[code] && p[4] === 0 && p[5] === 1)
			controls[code] = {button:this.buttons[code]};
		if (type === 3 && (code === 0 || code === 1) && p[4] === 65535 && p[5] === 65534)
			controls[code] = {hat:false};
		if (type === 3 && (code === 16 || code === 17) && p[4] === 1 && p[5] === 2)
			controls[code] = {hat:true};
		return;
	}
	if (op === 3) {
		var control = controls[code];
		if (!control)
			return;
		if (type === 1 && control.button && p[4] <= 1)
			control.pending = p[4] ? control.button : '';
		if (type === 3 && !control.button && p[4] <= (control.hat ? 2 : 65535)) {
			// Zigzag-encoded signed axes. Engage a stick at half travel,
			// release below a quarter to avoid repeated moves from jitter.
			var value = (p[4] >>> 1) ^ -(p[4] & 1);
			var threshold = control.hat ? 1 : (control.key ? 8192 : 16384);
			if (Math.abs(value) < threshold)
				control.pending = '';
			else if (code % 2)
				control.pending = value < 0 ? KEY_UP : KEY_DOWN;
			else
				control.pending = value < 0 ? KEY_LEFT : KEY_RIGHT;
		}
		return;
	}
	if (op === 4)
		return this.commit(device, menu);
};

LightbarGamepad.prototype.commit = function(device, menu)
{
	// Commit one frame at a time. The first is a snapshot, not a press.
	// Coalesce duplicate hat and D-pad reports and prefer the menu's axis
	// for diagonals so one gesture cannot open and select a submenu.
	var previous = device.held;
	var held = device.held = {};
	for (var name in device.controls) {
		var c = device.controls[name];
		if (c.pending !== undefined)
			c.key = c.pending;
		if (c.key)
			held[c.key] = true;
	}
	if (!previous)
		return;
	var keys = menu.direction ? [KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN]
		: [KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT];
	// Page Up is also Ctrl-P (messages) in non-scrolling shell menus.
	if (!menu.direction && menu.max_height > 0)
		keys.push(KEY_PAGEUP, KEY_PAGEDN);
	keys.push(KEY_ESC, '\r');
	for (var i = 0; i < keys.length; i++) {
		if (held[keys[i]] && !previous[keys[i]])
			return keys[i];
	}
};

LightbarGamepad;
