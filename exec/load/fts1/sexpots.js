/* Local SEXPOTS callout client. Keep control traffic off the raw modem stream.
 * See docs/sexpots-callout.md. Neither socket may log authentication lines. */
function FTS1Sexpots(options)
{
	this.statusPort = fts1ConfigNumber(options.statusport, 15200, 1, 65535, "StatusPort");
	this.dataPort = fts1ConfigNumber(options.dataport, 15201, 1, 65535, "DataPort");
	this.wait = fts1ConfigNumber(options.busytimeout, 0, 0, 600, "BusyTimeout");
	if (this.statusPort === this.dataPort)
		throw new FTS1ConfigError("SEXPOTS StatusPort and DataPort must differ");
}

FTS1Sexpots.prototype.write = function(socket, bytes)
{
	while (bytes.length) {
		var sent = socket.send(bytes);
		if (!(sent > 0)) throw new FTS1StreamError("SEXPOTS write failed");
		bytes = bytes.slice(sent);
	}
};

// Read exactly through CRLF. The data socket may already contain modem bytes.
FTS1Sexpots.prototype.request = function(socket, command, timeout)
{
	this.write(socket, command + "\r\n");
	var line = "", end = system.timer + timeout;
	while (line.length < 127 && !js.terminated) {
		var left = end - system.timer;
		if (left <= 0 || socket.poll(left) <= 0)
			throw new FTS1StreamError("SEXPOTS reply timeout");
		var c = socket.recv(1, 0);
		if (!c && socket === this.data && !line.length) return null;
		if (!c) throw new FTS1StreamError("SEXPOTS disconnected");
		if (c === "\n" && line.slice(-1) === "\r") return line.slice(0, -1);
		line += c;
	}
	throw new FTS1StreamError("Invalid SEXPOTS reply");
};

FTS1Sexpots.prototype.open = function(canDial)
{
	// The status listener reads the same root key. Never copy it to fts1.ini.
	var main = new File(system.ctrl_dir + "main.ini");
	if (!main.open("r")) throw new FTS1ConfigError("Cannot open main.ini for SEXPOTS");
	var password;
	try { password = main.iniGetValue(null, "Password", ""); }
	finally { main.close(); }
	if (!password || password.length > 40 || /[\0\r\n]/.test(password))
		throw new FTS1ConfigError("SEXPOTS requires a system password of 1-40 bytes");

	// The protocol sends the system password in clear text. Use local
	// forwarded ports for a remote modem, never a nodelist-supplied host.
	function connect(port) {
		return new ConnectedSocket("127.0.0.1", port, {timeout:5, protocol:"sexpots"});
	}
	this.status = connect(this.statusPort);
	var reply = this.request(this.status, "AUTH " + password, 5);
	var deadline = system.timer + this.wait;
	for (;;) {
		if (reply !== "BUSY") {
			if (!/^OK [0-9a-f]{64}$/.test(reply))
				throw new FTS1StreamError("SEXPOTS status authentication or acquisition failed");
			this.data = connect(this.dataPort);
			var activation = this.request(this.data, "AUTH " + reply.slice(3), 15);
			if (activation === "OK") {
				this.active = true;
				return;
			}
			this.data.close();
			this.data = null;
			if (activation !== "BUSY" && activation !== "ERROR" && activation !== null)
				throw new FTS1StreamError("Invalid SEXPOTS activation reply");
			// A ring can revoke the token between status and data AUTH.
			if (activation !== "BUSY" && !/^OK .*?\bSTATE=(BUSY|IDLE)\b/.test(
			    this.request(this.status, "STATUS", 5)))
				throw new FTS1StreamError("SEXPOTS data authentication failed");
		}
		if (system.timer >= deadline)
			throw new FTS1ModemDeferred("SEXPOTS line busy");
		mswait(Math.min(500, Math.max(0, Math.ceil((deadline - system.timer) * 1000))));
		if (js.terminated || !canDial())
			throw new FTS1ModemDeferred("Modem calling window closed");
		if (system.timer >= deadline)
			throw new FTS1ModemDeferred("SEXPOTS line busy");
		reply = this.request(this.status, "ACQUIRE", 5);
	}
};

FTS1Sexpots.prototype.connected = function()
{
	this.online = true;
	this.nextCheck = 0;
	this.checkCarrier();
};

FTS1Sexpots.prototype.checkStatus = function()
{
	if (this.status.poll(0) !== 0) {
		this.active = false;
		throw new FTS1StreamError("SEXPOTS status connection lost");
	}
};

FTS1Sexpots.prototype.checkCarrier = function()
{
	this.checkStatus();
	if (this.online && system.timer >= this.nextCheck) {
		if (this.request(this.status, "DCD", 3) !== "OK 1") {
			this.active = false;
			throw new FTS1StreamError("SEXPOTS carrier lost");
		}
		this.nextCheck = system.timer + 1;
	}
};

FTS1Sexpots.prototype.send = function(bytes)
{
	this.checkCarrier();
	this.write(this.data, bytes);
	return true;
};

FTS1Sexpots.prototype.recv = function(count, milliseconds)
{
	var end = system.timer + milliseconds / 1000;
	do {
		// Only data EOF ends input. A DCD reply on the independent
		// status socket can overtake the last bytes of a transfer.
		var ready = this.data.poll(Math.max(0, Math.min(1, end - system.timer)));
		if (ready !== 0) {
			var bytes = ready > 0 && this.data.recv(count, 0);
			if (!bytes) {
				this.active = false;
				throw new FTS1StreamError(this.online ? "SEXPOTS carrier lost" : "SEXPOTS data connection lost");
			}
			return bytes;
		}
		this.checkStatus();
	} while (!js.terminated && system.timer < end);
	return "";
};

FTS1Sexpots.prototype.close = function(deadline)
{
	try {
		if (!this.active) return;
		var left = deadline - system.timer;
		if (this.online && !js.terminated && left > 0) {
			// SHUT_WR orders EOF after every modem byte. DRAIN can arrive
			// on either side of EOF and replies only after hangup.
			this.data.is_writable = false;
			if (this.request(this.status, "DRAIN", Math.min(15, left)) !== "OK")
				throw new FTS1StreamError("SEXPOTS drain failed");
		} else if (this.request(this.status, "HANGUP", 3) !== "OK")
			throw new FTS1StreamError("SEXPOTS did not acknowledge hangup");
	}
	finally {
		this.active = false;
		if (this.data) this.data.close();
		if (this.status) this.status.close();
		this.data = this.status = null;
	}
};
