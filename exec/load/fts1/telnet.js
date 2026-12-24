/* Binary Telnet for ITN. Keep negotiation and IAC quoting out of the mailer. */
function FTS1Telnet(socket, timeout)
{
	this.socket = socket;
	this.is_connected = true;
	this.state = 0;
	this.binaryIn = this.binaryOut = false;
	this.pending = "";
	var end = time() + timeout;
	// WILL/DO BINARY and WILL/DO SUPPRESS-GO-AHEAD.
	this.raw("\xff\xfb\x00\xff\xfd\x00\xff\xfb\x03\xff\xfd\x03");
	while (!this.binaryIn || !this.binaryOut) {
		if (this.pending.length > 4096 || !this.pump(end))
			throw new FTS1StreamError("Telnet binary negotiation failed");
	}
}

FTS1Telnet.prototype.raw = function(data)
{
	var sent;
	while (data.length) {
		sent = this.socket.send(data);
		if (!(sent > 0)) throw new FTS1StreamError("Telnet write failed");
		data = data.substr(sent);
	}
};

FTS1Telnet.prototype.send = function(data)
{
	this.raw(data.replace(/\xff/g, "\xff\xff"));
	return data.length;
};

FTS1Telnet.prototype.pump = function(end)
{
	var remaining = end - time();
	if (remaining <= 0) return false;
	var data = this.socket.recv(4096, remaining);
	if (!data) return false;
	for (var i = 0; i < data.length; i++) {
		var ch = data.charCodeAt(i);
		switch (this.state) {
			case 0:
				if (ch === 255) this.state = 255;
				else this.pending += data[i];
				break;
			case 255:
				if (ch === 255) this.pending += data[i];
				this.state = ch >= 250 && ch <= 254 ? ch : 0;
				break;
			case 250: // SB ... IAC SE, possibly split over reads.
				if (ch === 255) this.state = 240;
				break;
			case 240:
				this.state = ch === 240 ? 0 : 250;
				break;
			default: // WILL/WONT/DO/DONT
				if (ch === 0) {
					if (this.state === 251) this.binaryIn = true;
					else if (this.state === 253) this.binaryOut = true;
					else throw new FTS1StreamError("Peer refused Telnet binary mode");
				}
				else if (ch !== 3 && (this.state === 251 || this.state === 253))
					this.raw(String.fromCharCode(255, this.state === 251 ? 254 : 252, ch));
				this.state = 0;
		}
	}
	return true;
};

FTS1Telnet.prototype.recv = function(count, timeout)
{
	var end = time() + timeout;
	while (!this.pending.length)
		if (!this.pump(end)) return "";
	var data = this.pending.substr(0, count);
	this.pending = this.pending.substr(data.length);
	return data;
};

FTS1Telnet.prototype.close = function()
{
	this.is_connected = false;
	this.socket.close();
};
