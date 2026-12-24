/* FTS-1024 raw ifcico file transfer for EMSI TCP sessions. */

function FTS1RawIfcicoError(message)
{
	this.name = "FTS1RawIfcicoError";
	this.message = message;
}

FTS1RawIfcicoError.prototype = new Error();

function FTS1RawIfcico(options)
	{
	this.timeout = options && options.timeout || 120;
	this.blockSize = options && options.blockSize || 1024;
	if (this.blockSize < 1 || this.blockSize > 2048)
		throw new FTS1RawIfcicoError("Raw ifcico block size must be 1..2048");
	}

FTS1RawIfcico.COMMAND = 0x87;
FTS1RawIfcico.DATA = 0xe1;

FTS1RawIfcico.prototype.frame = function(type, data)
	{
	if (!data.length || data.length > 2048)
		throw new FTS1RawIfcicoError("Invalid raw ifcico frame size");
	return FTS1Bytes.concat([0xc6, type, (data.length >>> 8) & 0xff,
	    data.length & 0xff], data, [0x6c]);
	};

FTS1RawIfcico.prototype.command = function(stream, value)
	{
	stream.write(this.frame(FTS1RawIfcico.COMMAND, FTS1Bytes.array(value + "\0")));
	};

FTS1RawIfcico.prototype.readFrame = function(stream)
	{
	var byte;
	var header;
	var length;
	var data;
	var end;

	do { byte = stream.readByte(this.timeout); } while (byte !== 0xc6);
	header = stream.readExact(3, this.timeout);
	length = (header[1] << 8) | header[2];
	if (header[0] !== FTS1RawIfcico.COMMAND && header[0] !== FTS1RawIfcico.DATA)
		throw new FTS1RawIfcicoError("Invalid raw ifcico frame type");
	if (!length) {
		stream.readExact(1, this.timeout);
		return {discarded:true};
	}
	if (length > 2048)
		throw new FTS1RawIfcicoError("Raw ifcico frame exceeds 2048 bytes");
	data = stream.readExact(length, this.timeout);
	end = stream.readByte(this.timeout);
	if (end !== 0x6c)
		throw new FTS1RawIfcicoError("Invalid raw ifcico frame terminator");
	if (header[0] === FTS1RawIfcico.COMMAND)
		return {type:"command", value:FTS1Bytes.string(data).replace(/\0.*$/, "")};
	return {type:"data", data:data};
	};

FTS1RawIfcico.prototype.synchronize = function(stream)
	{
	var state = 0;
	var byte;

	stream.write([0xaa, 0x55]);
	while (state < 2) {
		byte = stream.readByte(this.timeout);
		if (state === 0) state = byte === 0xaa ? 1 : 0;
		else if (byte === 0x55) state = 2;
		else state = byte === 0xaa ? 1 : 0;
	}
	};

FTS1RawIfcico.prototype.readCommand = function(stream)
	{
	var frame;
	do { frame = this.readFrame(stream); } while (frame.discarded);
	if (frame.type !== "command")
		throw new FTS1RawIfcicoError("Expected raw ifcico command");
	return frame.value;
	};

FTS1RawIfcico.prototype.sendBatch = function(stream, files, onResult)
	{
	var file;
	var input;
	var size;
	var bytes;
	var count;
	var response;
	var match;
	var offset;
	var position;
	var outcomes = [];
	var i;

	this.synchronize(stream);
	for (i = 0; i < files.length; i++) {
		file = files[i];
		size = file.data ? file.data.length : file.size;
		if (/\s/.test(file.name))
			throw new FTS1RawIfcicoError("Whitespace in raw ifcico filename");
		this.command(stream, "S " + FTS1Bytes.safeFilename(file.name) + " " +
		    size + " " + ((file.timestamp || 0) & ~1));
		response = this.readCommand(stream);
		if (response === "RS") {
			outcomes.push({name:file.name, status:"skipped"});
			if (onResult) onResult(file, outcomes[i]);
			continue;
		}
		if (response === "RN")
			throw new FTS1RawIfcicoError("Receiver refused raw ifcico batch");
		match = /^ROK(?: (\d+))?$/.exec(response);
		if (!match)
			throw new FTS1RawIfcicoError("Invalid raw ifcico receive response");
		offset = match[1] ? Number(match[1]) : 0;
		if (offset > size)
			throw new FTS1RawIfcicoError("Raw ifcico restart exceeds file size");
		input = null;
		if (!file.data) {
			input = new File(file.path);
			if (!input.open("rb")) throw new FTS1RawIfcicoError("Cannot read " + file.path);
			input.position = offset;
		}
		try {
			for (position = offset; position < size; position += this.blockSize) {
				count = Math.min(size - position, this.blockSize);
				bytes = input ? FTS1Bytes.array(input.read(count)) :
				    file.data.slice(position, position + count);
				if (bytes.length !== count)
					throw new FTS1RawIfcicoError("Short read from " + file.path);
				stream.write(this.frame(FTS1RawIfcico.DATA, bytes));
			}
		}
		finally { if (input) input.close(); }
		this.command(stream, "EOF");
		response = this.readCommand(stream);
		outcomes.push({name:file.name, status:response === "FOK" ?
		    "delivered" : "failed"});
		if (onResult) onResult(file, outcomes[i]);
	}
	this.command(stream, "SN");
	if (this.readCommand(stream) !== "RN")
		throw new FTS1RawIfcicoError("Raw ifcico batch close was not acknowledged");
	return outcomes;
	};

FTS1RawIfcico.prototype.receiveBatch = function(stream, receiver)
	{
	var command;
	var match;
	var target;
	var offset;
	var frame;
	var received = [];

	this.synchronize(stream);
	while (true) {
		command = this.readCommand(stream);
		if (command === "SN") {
			this.command(stream, "RN");
			return received;
		}
		match = /^S (\S+) (\d+) (\d+)$/.exec(command);
		if (!match || /[\\\/]/.test(match[1])) {
			this.command(stream, "RN");
			throw new FTS1RawIfcicoError("Invalid raw ifcico send command");
		}
		target = receiver.begin({name:match[1], size:Number(match[2]),
		    timestamp:Number(match[3])});
		if (target === null) {
			this.command(stream, "RS");
			continue;
		}
		offset = target.offset || 0;
		this.command(stream, "ROK" + (offset ? " " + offset : ""));
		while (true) {
			frame = this.readFrame(stream);
			if (frame.type === "data") {
				if (offset + frame.data.length > Number(match[2]))
					throw new FTS1RawIfcicoError("Raw ifcico data exceeds declared size");
				receiver.write(target, frame.data, offset);
				offset += frame.data.length;
				continue;
			}
			if (frame.type === "command" && frame.value === "EOF")
				break;
			throw new FTS1RawIfcicoError("Unexpected frame during raw ifcico file");
		}
		if (offset === Number(match[2]) && receiver.finish(target)) {
			this.command(stream, "FOK");
			received.push(target);
		}
		else {
			this.command(stream, "FERROR");
			throw new FTS1RawIfcicoError("Incomplete file " + match[1]);
		}
	}
	};
