/* FTS-0006 YooHoo/YooHoo-2U2 hello packet. */

function FTS1YooHooError(message)
{
	this.name = "FTS1YooHooError";
	this.message = message;
}

FTS1YooHooError.prototype = new Error();

var FTS1YooHoo = {
	YOOHOO:0xf1,
	TSYNC:0xae,
	ENQ:0x05,
	ACK:0x06,
	HEADER:0x1f,
	ERROR:0x3f,
	DIETIFNA:0x0001,
	DOMAIN:0x2000,
	FREQ:0x8000,

	putString:function(data, offset, length, value)
	{
		var bytes = FTS1Bytes.array(value);
		var i;
		for (i = 0; i < length; i++) data[offset + i] =
		    i < bytes.length ? bytes[i] : 0;
	},

	getString:function(data, offset, length)
	{
		var end = offset;
		while (end < offset + length && data[end]) end++;
		return FTS1Bytes.string(data.slice(offset, end));
	},

	build:function(info)
	{
		var data = [];
		var address = /^([0-9]+):([0-9]+)\/([0-9]+)(?:\.([0-9]+))?/.exec(
		    info.addresses[0]);
		var capabilities = this.DIETIFNA |
		    (info.acceptRequests ? this.FREQ : 0);
		var domainMatch = /@([A-Za-z0-9.-]+)$/.exec(info.addresses[0]);
		var name;
		var domain;
		var i;

		if (!address)
			throw new FTS1YooHooError("YooHoo requires a numeric FTN address");
		for (i = 0; i < 128; i++) data[i] = 0;
		data[0] = 0x6f; data[1] = 0;
		data[2] = 1; data[3] = 0;
		data[4] = info.productCode || 0; data[5] = 0;
		data[6] = 0; data[7] = 0; data[8] = 1; data[9] = 0;
		if (domainMatch) {
			domain = FTS1Bytes.array(domainMatch[1]);
			name = FTS1Bytes.array(info.systemName || "Synchronet");
			name = name.slice(0, Math.max(0, 58 - domain.length));
			this.putString(data, 10, 60, FTS1Bytes.string(
			    FTS1Bytes.concat(name, [0], domain)));
			capabilities |= this.DOMAIN;
		}
		else this.putString(data, 10, 60, info.systemName || "Synchronet");
		this.putString(data, 70, 20, info.sysop || "Sysop");
		data[90] = Number(address[1]) & 0xff; data[91] = (Number(address[1]) >>> 8) & 0xff;
		data[92] = Number(address[2]) & 0xff; data[93] = (Number(address[2]) >>> 8) & 0xff;
		data[94] = Number(address[3]) & 0xff; data[95] = (Number(address[3]) >>> 8) & 0xff;
		data[96] = Number(address[4] || 0) & 0xff; data[97] = (Number(address[4] || 0) >>> 8) & 0xff;
		this.putString(data, 98, 8, (info.password || "").substr(0, 8));
		data[114] = capabilities & 0xff; data[115] = capabilities >>> 8;
		return data;
	},

	parse:function(data)
	{
		var capabilities;
		var nameEnd = 10;
		var domainEnd;
		var domain = "";

		if (data.length !== 128 || FTS1Bytes.readU16le(data, 0) !== 0x006f ||
		    FTS1Bytes.readU16le(data, 2) !== 1)
			throw new FTS1YooHooError("Invalid YooHoo hello packet");
		capabilities = FTS1Bytes.readU16le(data, 114);
		while (nameEnd < 70 && data[nameEnd]) nameEnd++;
		if ((capabilities & this.DOMAIN) && nameEnd < 69) {
			domainEnd = nameEnd + 1;
			while (domainEnd < 70 && data[domainEnd]) domainEnd++;
			domain = FTS1Bytes.string(data.slice(nameEnd + 1, domainEnd));
			if (!/^[A-Za-z0-9.-]+$/.test(domain))
				throw new FTS1YooHooError("Invalid YooHoo domain");
		}
		return {
			productCode:FTS1Bytes.readU16le(data, 4),
			productMajor:FTS1Bytes.readU16le(data, 6),
			productMinor:FTS1Bytes.readU16le(data, 8),
			systemName:FTS1Bytes.string(data.slice(10, nameEnd)),
			sysop:this.getString(data, 70, 20),
			address:FTS1Bytes.readU16le(data, 90) + ":" +
			    FTS1Bytes.readU16le(data, 92) + "/" +
			    FTS1Bytes.readU16le(data, 94) +
			    (FTS1Bytes.readU16le(data, 96) ? "." +
			    FTS1Bytes.readU16le(data, 96) : "") +
			    (domain ? "@" + domain : ""),
			domain:domain || undefined,
			password:this.getString(data, 98, 8),
			capabilities:capabilities,
			dietIfna:!!(capabilities & this.DIETIFNA),
			acceptRequests:!!(capabilities & this.FREQ)
		};
	},

	send:function(stream, info, timeout)
	{
		var hello = this.build(info);
		var packet = FTS1Bytes.concat([this.HEADER], hello,
		    [(FTS1Bytes.crc16Xmodem(hello) >>> 8) & 0xff,
		    FTS1Bytes.crc16Xmodem(hello) & 0xff]);
		var attempts;
		var response;

		for (attempts = 0; attempts < 10; attempts++) {
			stream.write(packet);
			response = stream.readByte(timeout);
			if (response === this.ACK) return true;
			if (response !== this.ERROR && response !== this.ENQ)
				continue;
		}
		throw new FTS1YooHooError("YooHoo hello was not acknowledged");
	},

	receive:function(stream, timeout, announce)
	{
		var byte;
		var data;
		var crc;
		var attempts;

		for (attempts = 0; attempts < 10; attempts++) {
			stream.write([this.ENQ]);
			try {
				do { byte = stream.readByte(timeout); }
				while (byte !== this.HEADER);
				data = stream.readExact(128, timeout);
				crc = stream.readExact(2, timeout);
				if (FTS1Bytes.crc16Xmodem(data) !== ((crc[0] << 8) | crc[1])) {
					stream.write([this.ERROR]);
					continue;
				}
				stream.write(announce ? [this.ACK, this.YOOHOO] : [this.ACK]);
				return this.parse(data);
			}
			catch (error) {
				stream.write([this.ERROR]);
			}
		}
		throw new FTS1YooHooError("Unable to receive YooHoo hello");
	}
};
