/* FSC-0056 EMSI-I plus FSC-0088 EMSI-II negotiation data. */

function FTS1EmsiError(message)
{
	this.name = "FTS1EmsiError";
	this.message = message;
}

FTS1EmsiError.prototype = new Error();

var FTS1Emsi = {
	sequences:{
		INQ:"**EMSI_INQC816\r",
		REQ:"**EMSI_REQA77E\r",
		ACK:"**EMSI_ACKA490\r",
		NAK:"**EMSI_NAKEEC3\r",
		HBT:"**EMSI_HBTEAEE\r"
	},

	escape:function(value, close)
	{
		var output = "";
		var code;
		var hex = "0123456789ABCDEF";
		var i;

		for (i = 0; i < value.length; i++) {
			code = value.charCodeAt(i);
			if (code === close.charCodeAt(0)) output += close + close;
			else if (code === 92) output += "\\\\";
			else if (code < 32 || code > 126)
				output += "\\" + hex.charAt((code >>> 4) & 15) +
				    hex.charAt(code & 15);
			else output += value.charAt(i);
		}
		return output;
	},

	field:function(value)
	{
		return "{" + this.escape(String(value), "}") + "}";
	},

	subfield:function(value)
	{
		return "[" + this.escape(String(value), "]") + "]";
	},

	decodeEscapes:function(value)
	{
		var output = "";
		var i = 0;
		var hex;

		while (i < value.length) {
			if (value.charAt(i) !== "\\") {
				output += value.charAt(i++);
				continue;
			}
			if (value.charAt(i + 1) === "\\") {
				output += "\\";
				i += 2;
				continue;
			}
			hex = value.substr(i + 1, 2);
			if (!/^[0-9A-Fa-f]{2}$/.test(hex))
				throw new FTS1EmsiError("Invalid EMSI escape");
			output += String.fromCharCode(parseInt(hex, 16));
			i += 3;
		}
		return output;
	},

	parseDelimited:function(value, open, close)
	{
		var output = [];
		var field;
		var at = 0;
		var character;

		while (at < value.length) {
			if (value.charAt(at++) !== open)
				throw new FTS1EmsiError("Invalid EMSI field delimiter");
			field = "";
			while (at < value.length) {
				character = value.charAt(at++);
				if (character === close) {
					if (value.charAt(at) === close) {
						field += close;
						at++;
						continue;
					}
					break;
				}
				field += character;
			}
			if (character !== close)
				throw new FTS1EmsiError("Unterminated EMSI field");
			output.push(this.decodeEscapes(field));
		}
		return output;
	},

	buildData:function(info, answering)
	{
		var links = info.linkCodes ? info.linkCodes.slice(0) : [];
		var compatibility = info.selectedProtocol ? [info.selectedProtocol] :
		    (info.protocols ? info.protocols.slice(0) : ["SLK"]);
		var body;
		var ident;

		compatibility.push("EII", "DFB");
		if (info.acceptRequests) compatibility.push("FRQ");
		else compatibility.push("NRQ");
		if (!links.length)
			links.push(info.addresses.length > 1 ? "PUA" : "8N1");
		body = this.field("EMSI") + this.field(info.addresses.join(" ")) +
		    this.field(info.password || "") + this.field(links.join(",")) +
		    this.field(compatibility.join(",")) + this.field("00") +
		    this.field("Synchronet FTS1") + this.field(info.version || "0.1") +
		    this.field("JavaScript");
		ident = this.subfield(info.systemName || "") +
		    this.subfield(info.location || "") + this.subfield(info.sysop || "") +
		    this.subfield(info.phone || "-Unpublished-") + this.subfield("0") +
		    this.subfield(info.flags || (info.acceptRequests ? "CM,XA" : "CM"));
		body += this.field("IDENT") + this.field(ident);
		return body;
	},

	packet:function(data)
	{
		var length = ("0000" + data.length.toString(16).toUpperCase()).slice(-4);
		var protectedPart = "EMSI_DAT" + length + data;
		var crc = ("0000" + FTS1Bytes.crc16Xmodem(
		    FTS1Bytes.array(protectedPart)).toString(16).toUpperCase()).slice(-4);

		if (data.length > 0xffff)
			throw new FTS1EmsiError("EMSI_DAT exceeds 65535 bytes");
		return "**" + protectedPart + crc + "\r";
	},

	parseData:function(packet)
	{
		var match = /^\*\*EMSI_DAT([0-9A-Fa-f]{4})([\s\S]*)([0-9A-Fa-f]{4})\r$/.exec(packet);
		var length;
		var expected;
		var fields;
		var result;
		var i;
		var addon;

		if (!match)
			throw new FTS1EmsiError("Malformed EMSI_DAT packet");
		length = parseInt(match[1], 16);
		if (match[2].length !== length)
			throw new FTS1EmsiError("Incorrect EMSI_DAT length");
		expected = FTS1Bytes.crc16Xmodem(FTS1Bytes.array("EMSI_DAT" +
		    match[1] + match[2]));
		if (expected !== parseInt(match[3], 16))
			throw new FTS1EmsiError("Incorrect EMSI_DAT CRC");
		fields = this.parseDelimited(match[2], "{", "}");
		if (fields.length < 9 || fields[0] !== "EMSI")
			throw new FTS1EmsiError("Invalid EMSI_DAT fingerprint or fields");
		result = {
			addresses:fields[1].split(/ +/), password:fields[2],
			linkCodes:fields[3] ? fields[3].split(",") : [],
			compatibility:fields[4] ? fields[4].split(",") : [],
			productCode:fields[5], mailer:fields[6], version:fields[7],
			serial:fields[8], addons:{}
		};
		for (i = 9; i + 1 < fields.length; i += 2) {
			addon = this.parseDelimited(fields[i + 1], "[", "]");
			result.addons[fields[i]] = addon;
		}
		return result;
	},

	readPacket:function(stream, timeout)
	{
		var window = "";
		var byte;
		var length;
		var rest;

		while (true) {
			byte = stream.readByte(timeout) & 0x7f;
			window = (window + String.fromCharCode(byte)).slice(-10);
			if (window === "**EMSI_DAT") {
				length = FTS1Bytes.string(stream.readExact(4, timeout));
				if (!/^[0-9A-Fa-f]{4}$/.test(length))
					throw new FTS1EmsiError("Invalid EMSI_DAT length field");
				rest = FTS1Bytes.string(stream.readExact(parseInt(length, 16) + 5,
				    timeout));
				return this.parseData("**EMSI_DAT" + length + rest);
			}
		}
	},

	sendData:function(stream, info, answering, timeout)
	{
		var packet = this.packet(this.buildData(info, answering));
		var response = "";
		var attempts;
		var started;

		for (attempts = 0; attempts < 6; attempts++) {
			stream.write(FTS1Bytes.array(packet));
			// The peer may still have a banner, REQ or a second ACK in flight.
			started = time();
			while (time() - started < timeout) {
				response = (response + String.fromCharCode(
				    stream.readByte(timeout - (time() - started)) & 0x7f)).slice(-this.sequences.ACK.length);
				if (response === this.sequences.ACK)
					return true;
				if (response === this.sequences.NAK)
					break;
			}
			response = "";
		}
		throw new FTS1EmsiError("Remote did not acknowledge EMSI_DAT");
	},

	receiveData:function(stream, timeout)
	{
		var data;
		try {
			data = this.readPacket(stream, timeout);
			stream.write(FTS1Bytes.array(this.sequences.ACK + this.sequences.ACK));
			return data;
		}
		catch (error) {
			stream.write(FTS1Bytes.array(this.sequences.NAK));
			throw error;
		}
	}
};
