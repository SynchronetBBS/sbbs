/* FTS-0001 MODEM7 8.3 filename exchange for classic batch sessions. */

function FTS1Modem7Error(message)
	{
	this.name = "FTS1Modem7Error";
	this.message = message;
	}

FTS1Modem7Error.prototype = new Error();

var FTS1Modem7 = {
	ACK:0x06,
	NAK:0x15,
	EOT:0x04,
	SUB:0x1a,
	CRC:0x43,
	RETRY:0x75,

	format:function(name)
	{
		var safe = FTS1Bytes.safeFilename(name).toUpperCase();
		var dot = safe.lastIndexOf(".");
		var base = dot < 0 ? safe : safe.substr(0, dot);
		var extension = dot < 0 ? "" : safe.substr(dot + 1);

		base = base.replace(/[^A-Z0-9]/g, "_").substr(0, 8);
		extension = extension.replace(/[^A-Z0-9]/g, "_").substr(0, 3);
		while (base.length < 8) base += " ";
		while (extension.length < 3) extension += " ";
		return base + extension;
	},

	unformat:function(value)
	{
		var base = value.substr(0, 8).replace(/ +$/, "");
		var extension = value.substr(8, 3).replace(/ +$/, "");
		if (!base || !/^[A-Z0-9_]+$/.test(base) ||
		    (extension && !/^[A-Z0-9_]+$/.test(extension)))
			throw new FTS1Modem7Error("Unsafe MODEM7 filename");
		return base + (extension ? "." + extension : "");
	},

	send:function(stream, name, timeout)
	{
		var formatted = this.format(name);
		var bytes = FTS1Bytes.array(formatted);
		var checksum = this.SUB;
		var response;
		var attempts;
		var i;

		for (i = 0; i < bytes.length; i++) checksum = (checksum + bytes[i]) & 0xff;
		for (attempts = 0; attempts < 20; attempts++) {
			response = stream.readByte(timeout);
			if (response === this.CRC) {
				stream.unread([response]);
				return false;
			}
			if (response !== this.NAK)
				continue;
			stream.write([this.ACK, bytes[0]]);
			for (i = 1; i < bytes.length; i++) {
				if (stream.readByte(timeout) !== this.ACK) break;
				stream.write([bytes[i]]);
			}
			if (i !== bytes.length) { stream.write([this.RETRY]); continue; }
			if (stream.readByte(timeout) !== this.ACK) {
				stream.write([this.RETRY]); continue;
			}
			stream.write([this.SUB]);
			if (stream.readByte(timeout) !== checksum) {
				stream.write([this.RETRY]); continue;
			}
			stream.write([this.ACK]);
			return true;
		}
		throw new FTS1Modem7Error("Unable to send MODEM7 filename");
	},

	receive:function(stream, timeout)
	{
		var bytes;
		var checksum;
		var byte;
		var attempts;

		for (attempts = 0; attempts < 20; attempts++) {
			bytes = [];
			checksum = this.SUB;
			stream.write([this.NAK]);
			byte = stream.readByte(timeout);
			if (byte === this.EOT) return null;
			if (byte !== this.ACK) continue;
			while (bytes.length < 11) {
				byte = stream.readByte(timeout);
				if (byte === this.RETRY) break;
				bytes.push(byte);
				checksum = (checksum + byte) & 0xff;
				stream.write([this.ACK]);
			}
			if (bytes.length !== 11) continue;
			if (stream.readByte(timeout) !== this.SUB) continue;
			stream.write([checksum]);
			if (stream.readByte(timeout) !== this.ACK) continue;
			return this.unformat(FTS1Bytes.string(bytes));
		}
		throw new FTS1Modem7Error("Unable to receive MODEM7 filename");
	},

	endBatch:function(stream, timeout)
	{
		try { stream.readByte(timeout); }
		catch (error) {}
		stream.write([this.EOT]);
	}
};
