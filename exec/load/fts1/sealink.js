/*
 * XMODEM/CRC, TeLink, and SEAlink transfer engine (FTS-0001 and FTS-0007).
 * SEAlink acknowledgement triplets enable a six-block window. Block
 * zero carries file metadata, overdrive, and restart support.
 */

function FTS1SeaLinkError(message)
{
	this.name = "FTS1SeaLinkError";
	this.message = message;
}

FTS1SeaLinkError.prototype = new Error();

function FTS1SeaLink(options)
{
	this.timeout = options && options.timeout || 30;
	this.retries = options && options.retries || 10;
	this.window = options && options.window || 6;
	this.overdrive = options && options.overdrive === true;
	this.recovery = !options || options.recovery !== false;
	this.program = options && options.program || "Synchronet FTS1";
}

FTS1SeaLink.SOH = 0x01;
FTS1SeaLink.EOT = 0x04;
FTS1SeaLink.ENQ = 0x05;
FTS1SeaLink.ACK = 0x06;
FTS1SeaLink.NAK = 0x15;
FTS1SeaLink.SYN = 0x16;
FTS1SeaLink.SYNC = FTS1SeaLink.SYN;
FTS1SeaLink.epoch = Date.UTC(1979, 0, 1) / 1000;
FTS1SeaLink.CRC = 0x43;
FTS1SeaLink.CAN = 0x18;

FTS1SeaLink.prototype.packet = function(block, data, crcMode, header)
{
	var body = data.slice(0);
	var crc;

	while (body.length < 128) body.push(header ? 0 : 0x1a);
	if (body.length !== 128)
		throw new FTS1SeaLinkError("SEAlink block is larger than 128 bytes");
	if (crcMode) {
		crc = FTS1Bytes.crc16Xmodem(body);
		return FTS1Bytes.concat([FTS1SeaLink.SOH, block & 0xff,
		    (~block) & 0xff], body, [(crc >>> 8) & 0xff, crc & 0xff]);
	}
	return FTS1Bytes.concat([FTS1SeaLink.SOH, block & 0xff,
	    (~block) & 0xff], body, [FTS1Bytes.checksum8(body)]);
};

FTS1SeaLink.prototype.header = function(metadata)
{
	var data = [];
	var name = FTS1Bytes.array(metadata.name || "");
	var program = FTS1Bytes.array(this.program);
	var encoded;
	var i;

	for (i = 0; i < 128; i++) data[i] = 0;
	encoded = FTS1Bytes.u32le(metadata.size || 0);
	for (i = 0; i < 4; i++) data[i] = encoded[i];
	encoded = FTS1Bytes.u32le(Math.max(0, (metadata.timestamp || 0) - FTS1SeaLink.epoch));
	for (i = 0; i < 4; i++) data[4 + i] = encoded[i];
	for (i = 0; i < 16 && i < name.length; i++) data[8 + i] = name[i];
	for (i = 0; i < 14 && i < program.length; i++) data[25 + i] = program[i];
	data[40] = this.overdrive ? 1 : 0;
	data[41] = this.recovery ? 1 : 0;
	return data;
};

FTS1SeaLink.prototype.parseHeader = function(data)
{
	var nameEnd = 8;
	var programEnd = 25;

	while (nameEnd < 25 && data[nameEnd]) nameEnd++;
	while (programEnd < 40 && data[programEnd]) programEnd++;
	return {
		size:FTS1Bytes.readU32le(data, 0),
		timestamp:FTS1Bytes.readU32le(data, 4) ? FTS1SeaLink.epoch + FTS1Bytes.readU32le(data, 4) : 0,
		name:FTS1Bytes.string(data.slice(8, nameEnd)),
		program:FTS1Bytes.string(data.slice(25, programEnd)),
		overdrive:data[40] !== 0,
		recovery:data[41] !== 0
	};
};

// TeLink has its own block zero. Its checksum is independent of the
// CRC/checksum selected for the following XMODEM data blocks.
FTS1SeaLink.prototype.telinkHeader = function(meta, crcMode)
{
	var date = new Date(meta.timestamp * 1000);
	var stamp = 0;
	if (date.getFullYear() >= 1980 && date.getFullYear() < 2108)
		stamp = ((date.getFullYear() - 1980) << 25) |
		    ((date.getMonth() + 1) << 21) | (date.getDate() << 16) |
		    (date.getHours() << 11) | (date.getMinutes() << 5) | (date.getSeconds() >> 1);
	var body = FTS1Bytes.concat(FTS1Bytes.u32le(meta.size), FTS1Bytes.u32le(stamp >>> 0),
	    FTS1Bytes.array((meta.name + "                ").slice(0, 16)), [0],
	    FTS1Bytes.array(this.program.slice(0, 16)));
	while (body.length < 41) body.push(0);
	body.push(crcMode ? 1 : 0);
	var packet = this.packet(0, body, false, true);
	packet[0] = FTS1SeaLink.SYN;
	return packet;
};

FTS1SeaLink.prototype.parseTelink = function(data)
{
	var stamp = FTS1Bytes.readU32le(data, 4);
	var date = new Date(1980 + (stamp >>> 25), ((stamp >>> 21) & 15) - 1,
	    (stamp >>> 16) & 31, (stamp >>> 11) & 31, (stamp >>> 5) & 63, (stamp & 31) * 2);
	return {
		size:FTS1Bytes.readU32le(data, 0),
		timestamp:stamp ? date.getTime() / 1000 : 0,
		name:FTS1Bytes.string(data.slice(8, 24)).replace(/[ \x00]+$/, ""),
		program:FTS1Bytes.string(data.slice(25, 41)).replace(/\x00+$/, ""),
		crc:data[41] === 1
	};
};

FTS1SeaLink.prototype.readReply = function(stream, timeout)
{
	var code = stream.readByte(timeout);
	var trailer;

	if (code === FTS1SeaLink.SYNC)
		return {code:code, block:this.readSync(stream, timeout)};
	if (code !== FTS1SeaLink.ACK && code !== FTS1SeaLink.NAK &&
	    code !== FTS1SeaLink.CRC)
		return {code:code};
	trailer = stream.read(2, 1);
	if (trailer.length === 1) trailer = trailer.concat(stream.read(1, 1));
	if (trailer.length === 2 && trailer[1] === ((~trailer[0]) & 0xff))
		return {code:code, block:trailer[0], sealink:true};
	if (trailer.length)
		stream.unread(trailer);
	return {code:code, sealink:false};
};

FTS1SeaLink.prototype.readSync = function(stream, timeout)
{
	var digits = [];
	var byte;
	var crc;

	while ((byte = stream.readByte(timeout)) !== 0x03) {
		if (digits.length >= 10 || byte < 0x30 || byte > 0x39)
			throw new FTS1SeaLinkError("Invalid SEAlink restart request");
		digits.push(byte);
	}
	crc = stream.readExact(2, timeout);
	if (!digits.length || FTS1Bytes.crc16Xmodem(digits) !==
	    (crc[0] | (crc[1] << 8)))
		throw new FTS1SeaLinkError("Invalid SEAlink restart CRC");
	return Number(FTS1Bytes.string(digits));
};

FTS1SeaLink.prototype.sendSync = function(stream, block)
	{
	var digits = FTS1Bytes.array(String(block));
	var crc = FTS1Bytes.crc16Xmodem(digits);

	stream.write(FTS1Bytes.concat([FTS1SeaLink.SYNC], digits,
	    [0x03, crc & 0xff, (crc >>> 8) & 0xff]));
	if (stream.readByte(this.timeout) !== FTS1SeaLink.ACK)
		throw new FTS1SeaLinkError("SEAlink restart was not acknowledged");
	};

FTS1SeaLink.prototype.absoluteBlock = function(value, near)
	{
	var block = (near & ~0xff) | (value & 0xff);
	if (block < near - 128) block += 256;
	else if (block > near + 128) block -= 256;
	return block;
	};

FTS1SeaLink.prototype.send = function(stream, bytes, metadata)
	{
	var data = FTS1Bytes.array(bytes);
	var meta = metadata || {};
	var reply;
	var crcMode;
	var attempts = 0;
	var nextBlock = 0;
	var acknowledged = -1;
	var lastBlock = Math.ceil(data.length / 128);
	var window = 1;
	var block;
	var packet;
	var absolute;
	var ackless;

	var classic = meta.noHeader || meta.telink;
	var self = this;
	function response() {
		// Classic ACKs have no SEAlink trailer. Peeking for it adds a
		// second to each block and can consume the next MODEM7 poll.
		return classic ? {code:stream.readByte(self.timeout)} : self.readReply(stream, self.timeout);
	}
	function restart(number) {
		if (!self.recovery || number < 1 || number > lastBlock + 1 ||
		    (nextBlock && number > nextBlock + 1))
			throw new FTS1SeaLinkError("Invalid requested restart block");
		nextBlock = number - 1;
		acknowledged = nextBlock - 1;
		window = self.window;
		stream.write([FTS1SeaLink.ACK]);
	}
	meta.size = data.length;
	while (attempts++ < this.retries) {
		reply = response();
		if (reply.code === FTS1SeaLink.CRC || reply.code === FTS1SeaLink.NAK)
			break;
	}
	if (attempts > this.retries)
		throw new FTS1SeaLinkError("Receiver did not start transfer");
	crcMode = reply.code === FTS1SeaLink.CRC;
	if (meta.telink) {
		for (attempts = 0; attempts < 2; attempts++) {
			stream.write(this.telinkHeader(meta, crcMode));
			reply = response();
			if (reply.code === FTS1SeaLink.ACK) break;
			if (reply.code !== FTS1SeaLink.NAK && reply.code !== FTS1SeaLink.CRC)
				throw new FTS1SeaLinkError("Invalid TeLink response");
			crcMode = reply.code === FTS1SeaLink.CRC;
		}
		// Two negative replies select plain XMODEM, starting at block 1.
	}
	else if (!meta.noHeader) {
		for (attempts = 0; attempts < this.retries; attempts++) {
			stream.write(this.packet(0, this.header(meta), crcMode, true));
			reply = response();
			if (reply.code !== FTS1SeaLink.NAK && reply.code !== FTS1SeaLink.CRC) break;
		}
		if (reply.code === FTS1SeaLink.SYNC)
			restart(reply.block);
		else if (reply.code !== FTS1SeaLink.ACK)
			throw new FTS1SeaLinkError("SEAlink header was not acknowledged");
		else window = reply.sealink ? this.window : 1;
	}
	ackless = this.overdrive && !classic && (reply.sealink || reply.code === FTS1SeaLink.SYNC);
	var acknowledgments = 0;
	var eot = false;
	attempts = 0;
	while (attempts < this.retries) {
		while (nextBlock < lastBlock && (ackless || nextBlock - acknowledged <= window)) {
			// A streaming receiver may ask for recovery before the last
			// block. Avoid filling both sockets with data and replies.
			if (ackless && stream.socket && stream.socket.data_waiting) break;
			block = nextBlock + 1;
			packet = this.packet(block, data.slice(nextBlock * 128,
			    nextBlock * 128 + 128), crcMode, false);
			stream.write(packet);
			nextBlock++;
		}
		if (!eot && nextBlock === lastBlock && (ackless || acknowledged === lastBlock - 1)) {
			stream.write([FTS1SeaLink.EOT]);
			eot = true;
		}
		reply = response();
		if (reply.code === FTS1SeaLink.SYNC) {
			restart(reply.block);
			eot = false;
			attempts++;
			continue;
		}
		if (reply.code === FTS1SeaLink.ACK) {
			if (eot && (!reply.sealink || reply.block === ((lastBlock + 1) & 255)))
				return {bytes:data.length, blocks:lastBlock, overdrive:!!ackless};
			if (reply.sealink) {
				absolute = this.absoluteBlock(reply.block, nextBlock);
				if (absolute <= acknowledged + 1 || absolute > nextBlock) {
					attempts++;
					continue;
				}
				acknowledged = absolute - 1;
				if (++acknowledgments >= 10) ackless = false;
			}
			else if (acknowledged + 1 < nextBlock) acknowledged++;
			attempts = 0;
			continue;
		}
		attempts++;
		if (reply.code === FTS1SeaLink.NAK || reply.code === FTS1SeaLink.CRC) {
			absolute = reply.sealink ? this.absoluteBlock(reply.block, nextBlock) :
			    (eot && !ackless ? lastBlock + 1 : acknowledged + 2);
			if (absolute < 1 || absolute > nextBlock + 1)
				throw new FTS1SeaLinkError("Invalid SEAlink NAK");
			nextBlock = absolute - 1;
			acknowledged = nextBlock - 1;
			window = reply.sealink ? this.window : 1;
			eot = false;
			ackless = false;
		}
	}
	throw new FTS1SeaLinkError("Too many SEAlink retransmissions");
	};

FTS1SeaLink.prototype.readBlock = function(stream, crcMode, first, timeout)
	{
	var start = first === undefined ? stream.readByte(timeout) : first;
	var header;
	var data;
	var check;
	var valid;

	if (start === FTS1SeaLink.EOT)
		return {eot:true};
	if (start !== FTS1SeaLink.SOH && start !== FTS1SeaLink.SYN)
		throw new FTS1SeaLinkError("Unexpected SEAlink block marker");
	if (start === FTS1SeaLink.SYN) crcMode = false;
	header = stream.readExact(2, timeout);
	data = stream.readExact(128, timeout);
	check = stream.readExact(crcMode ? 2 : 1, timeout);
	valid = header[1] === ((~header[0]) & 0xff) &&
	    (start !== FTS1SeaLink.SYN || header[0] === 0);
	if (crcMode)
		valid = valid && FTS1Bytes.crc16Xmodem(data) ===
		    ((check[0] << 8) | check[1]);
	else
		valid = valid && FTS1Bytes.checksum8(data) === check[0];
	return {block:header[0], data:data, valid:valid, telink:start === FTS1SeaLink.SYN};
	};

FTS1SeaLink.prototype.reply = function(stream, code, block)
	{
	stream.write([code, block & 0xff, (~block) & 0xff]);
	};

FTS1SeaLink.prototype.receive = function(stream, options)
	{
	var crcMode = true;
	var expected = 0;
	var metadata;
	var output = [];
	var received;
	var attempts = 0;
	var restart = 1;
	var first;
	var block;
	var overdrive = false;
	var i;

	options = options || {};
	while (attempts < this.retries) {
		stream.write([crcMode ? FTS1SeaLink.CRC : FTS1SeaLink.NAK]);
		try {
			first = stream.readByte(this.timeout);
			if (first === FTS1SeaLink.EOT) {
				stream.write([FTS1SeaLink.ACK]);
				return null;
			}
			block = this.readBlock(stream, crcMode, first, this.timeout);
			if (!block.valid || block.block > 1) throw new FTS1SeaLinkError("Bad initial block");
			break;
		}
		catch (error) {
			attempts++;
			if (attempts === 3) crcMode = false;
		}
	}
	if (attempts >= this.retries)
		throw new FTS1SeaLinkError("Unable to receive initial block");
	var hasHeader = block.block === 0;
	var simple = block.telink || !hasHeader;
	var self = this;
	function respond(code, number) {
		if (simple) stream.write([code]);
		else self.reply(stream, code, number);
	}
	if (block.block === 0) {
		metadata = block.telink ? this.parseTelink(block.data) : this.parseHeader(block.data);
		if (block.telink) crcMode = metadata.crc;
		overdrive = metadata.overdrive && this.overdrive;
		if (!metadata.name) {
			respond(FTS1SeaLink.ACK, 0);
			return null;
		}
		if (this.recovery && metadata.recovery && options.resume)
			restart = options.resume(metadata) || 1;
		if (restart > 1) {
			if (!options.prefix || (restart - 1) * 128 > metadata.size)
				throw new FTS1SeaLinkError("Missing or invalid restart prefix");
			output = FTS1Bytes.array(options.prefix(metadata, restart) || []);
			if (output.length !== (restart - 1) * 128)
				throw new FTS1SeaLinkError("Wrong restart prefix size");
			this.sendSync(stream, restart);
			expected = restart;
		}
		else {
			respond(FTS1SeaLink.ACK, 0);
			expected = 1;
		}
	}
	else {
		metadata = {name:options.name || "", size:0, timestamp:0,
		    recovery:false, overdrive:false};
		expected = 1;
		stream.unread(this.packet(block.block, block.data, crcMode, false));
	}
	if (options.started) options.started(output);
	attempts = 0;
	while (attempts < this.retries) {
		try {
			block = this.readBlock(stream, crcMode, undefined, this.timeout);
			if (block.eot) {
				if (!hasHeader || output.length >= metadata.size) break;
				throw new FTS1SeaLinkError("Premature end of file");
			}
			if (!block.valid) {
				overdrive = false;
				respond(FTS1SeaLink.NAK, expected);
				attempts++;
				continue;
			}
			if (block.block === ((expected - 1) & 0xff)) {
				if (!overdrive)
					respond(FTS1SeaLink.ACK, expected - 1);
				continue;
			}
			if (block.block !== (expected & 0xff))
				throw new FTS1SeaLinkError("Unexpected SEAlink block number");
			if (hasHeader && output.length >= metadata.size)
				throw new FTS1SeaLinkError("Data exceeds declared size");
			for (i = 0; i < block.data.length; i++) output.push(block.data[i]);
			if (!overdrive) respond(FTS1SeaLink.ACK, expected);
			expected++;
			attempts = 0;
		}
		catch (error) {
			overdrive = false;
			respond(FTS1SeaLink.NAK, expected);
			attempts++;
		}
	}
	if (attempts >= this.retries)
		throw new FTS1SeaLinkError("Too many receive errors");
	if (hasHeader && output.length > metadata.size)
		output.length = metadata.size;
	// The sender may retire its only copy as soon as it sees the EOT ACK.
	// Do not retry a failed local commit as if it were a bad wire block.
	if (options.finish) options.finish(metadata, output);
	stream.write([FTS1SeaLink.ACK]);
	return {data:output, metadata:metadata};
	};
