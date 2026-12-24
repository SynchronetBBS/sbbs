/* Hayes-compatible serial callout. Only local configuration supplies commands. */
require("fts1/tolls.js", "FTS1Tolls");

function FTS1Modem(options, number, canDial, port)
{
	var dial = options.dial || "ATDT%s";
	var init = options.init || "ATZ";
	var timeout = fts1ConfigNumber(options.dialtimeout, 60, 1, 600, "DialTimeout");
	var baud = fts1ConfigNumber(options.baud, 115200, 300, 921600, "Baud");
	if (!options.device || !/^\d{7,15}$/.test(number) || dial.split("%s").length !== 2)
		throw new FTS1ConfigError("Modem requires Device, a phone number and one %s in Dial");
	this.hangup = options.hangup || "";
	this.tolls = new FTS1Tolls(options, number);
	this.port = port || new COM(options.device);
	this.lock = new File(system.data_dir + "fts1-modem.bsy");
	if (!this.lock.open("wxb")) throw new FTS1StreamError("Modem busy");
	try {
		this.port.baud_rate = baud;
		if (!this.port.open()) throw new FTS1StreamError("Cannot open modem " + options.device);
		this.port.dtr = true;
		this.command(init, /^OK$/i, 10);
		if (!canDial()) throw new FTS1StreamError("Modem calling window closed");
		this.tolls.reserve(time());
		if (this.tolls.seconds) this.started = system.timer;
		this.command(dial.replace("%s", number), /^CONNECT(\s|$)/i, timeout);
		this.is_connected = true;
	}
	catch (error) {
		this.close();
		throw error;
	}
}

FTS1Modem.prototype.remaining = function(milliseconds)
{
	if (this.started === undefined) return milliseconds;
	var left = Math.floor((this.tolls.seconds - (system.timer - this.started)) * 1000);
	if (left <= 0) {
		this.port.dtr = false;
		throw new FTS1StreamError("Modem MaxCallSeconds reached");
	}
	return Math.min(milliseconds, left);
};

FTS1Modem.prototype.command = function(command, success, timeout)
{
	var line = "", end = time() + timeout;
	if (!this.port.send(command + "\r")) throw new FTS1StreamError("Modem write failed");
	while (!js.terminated && time() < end) {
		var c = this.port.recv(1, this.remaining(250));
		if (c === null) throw new FTS1StreamError("Modem read failed");
		if (c === "\r" || c === "\n") {
			if (success.test(line)) return;
			if (/^(BUSY|NO (CARRIER|DIAL ?TONE|ANSWER)|ERROR)$/i.test(line))
				throw new FTS1StreamError("Modem reported " + line);
			line = "";
		}
		else if (c && line.length < 256) line += c;
	}
	throw new FTS1StreamError("Modem command timed out");
};

FTS1Modem.prototype.send = function(data)
{
	this.remaining(0);
	return this.port.send(data) ? data.length : 0;
};

FTS1Modem.prototype.recv = function(count, timeout)
{
	// COM.recv passes its timeout to comReadBuf in milliseconds.
	return this.port.recv(count, this.remaining(timeout * 1000));
};

FTS1Modem.prototype.close = function()
{
	this.is_connected = false;
	try {
		if (this.port.is_open) {
			try {
				this.port.dtr = false;
				var elapsed;
				if (this.started !== undefined) elapsed = system.timer - this.started;
				this.started = undefined;
				mswait(500);
				if (this.hangup) {
					this.port.dtr = true;
					this.command(this.hangup, /^OK$/i, 5);
				}
			}
			finally { this.port.close(); }
			if (elapsed !== undefined) this.tolls.settle(elapsed);
		}
	}
	finally {
		this.lock.close();
		this.lock.remove();
	}
};
