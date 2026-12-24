/* Bark/WaZOO request normalization and pluggable request providers. */

function FTS1FreqError(message)
{
	this.name = "FTS1FreqError";
	this.message = message;
}

FTS1FreqError.prototype = new Error();

var FTS1Bark = {
	ACK:0x06,
	ETX:0x03,
	ETB:0x17,
	ENQ:0x05,
	CAN:0x18,
	SYN:0x16,

	encode:function(request)
	{
		var body = FTS1Bytes.array(request.filename + " " +
		    (request.timestamp || 0) + (request.password ? " " +
		    request.password : ""));
		var crc = FTS1Bytes.crc16Xmodem(body);

		if (!/^[!-~]{1,12}$/.test(request.filename) ||
		    (request.password && !/^[!-~]{1,8}$/.test(request.password)) ||
		    !/^\d{1,11}$/.test(String(request.timestamp || 0)) || /[ \0\r\n\\\/]/.test(request.filename))
			throw new FTS1FreqError("Request cannot be represented by Bark");
		return FTS1Bytes.concat([this.ACK], body,
		    [this.ETX, crc & 0xff, (crc >>> 8) & 0xff]);
	},

	read:function(stream, timeout)
	{
		var first = stream.readByte(timeout);
		var body = [];
		var byte;
		var crc;
		var fields;
		var timestamp;

		if (first === this.ETB)
			return null;
		if (first !== this.ACK)
			throw new FTS1FreqError("Invalid Bark request header");
		while ((byte = stream.readByte(timeout)) !== this.ETX) {
			if (body.length >= 40 || byte < 0x20 || byte > 0x7e)
				throw new FTS1FreqError("Invalid Bark request body");
			body.push(byte);
		}
		crc = stream.readExact(2, timeout);
		if (FTS1Bytes.crc16Xmodem(body) !== (crc[0] | (crc[1] << 8)))
			throw new FTS1FreqError("Invalid Bark request CRC");
		fields = FTS1Bytes.string(body).split(" ");
		if (fields.length < 2 || fields.length > 3 || fields[0].length > 12 ||
		    !/^\d{1,11}$/.test(fields[1]))
			throw new FTS1FreqError("Malformed Bark request");
		timestamp = Number(fields[1]);
		return {kind:"FileRequest", filename:fields[0],
		    timestamp:timestamp || undefined, password:fields[2] || undefined,
		    source:"Bark"};
	}
};

function FTS1FreqitProvider(options)
	{
	this.protected = options.protected === true;
	this.maximumFiles = options.maximumFiles;
	this.maximumBytes = options.maximumBytes;
	this.config = new FREQITCfg(options.configFile);
	this.config.maxfiles = Math.min(this.config.maxfiles, this.maximumFiles);
	}

FTS1FreqitProvider.prototype.resolve = function(requests)
	{
	var files = [];
	var total = 0;
	var self = this;
	var request;
	var magic;
	var i;

	FREQIT.reset();
	FREQIT.add_file = function(filename)
	{
		var file;
		if (!filename || FREQIT.added[filename] !== undefined ||
		    files.length >= self.maximumFiles)
			return;
		file = new File(filename);
		if (!file.exists || total + file.length > self.maximumBytes)
			return;
		total += file.length;
		files.push({path:filename, name:file_getname(filename), size:file.length,
		    timestamp:file.date});
		FREQIT.added[filename] = true;
		FREQIT.files++;
	};
	for (i = 0; i < requests.length; i++) {
		request = requests[i];
		for (magic in this.config.magic) {
			if (this.config.magic.hasOwnProperty(magic) &&
			    magic === request.filename.toLowerCase()) {
				FREQIT.handle_magic(this.config.magic[magic], null, this.protected,
				    request.password, this.config);
				request = null;
				break;
			}
		}
		if (request)
			FREQIT.handle_regular(request.filename, null, this.protected,
			    request.password, this.config);
	}
	return files;
	};

function FTS1SrifProvider(options)
	{
	this.command = options.command;
	this.directory = options.directory.replace(/[\\\/]?$/, "/");
	this.maximumFiles = options.maximumFiles;
	this.maximumBytes = options.maximumBytes;
	this.protected = options.protected === true;
	this.remoteAddress = options.remoteAddress;
	}

FTS1SrifProvider.prototype.resolve = function(requests)
	{
	var token = time() + "-" + random(0x7fffffff);
	var requestName = this.directory + "srif-" + token + ".req";
	var responseName = this.directory + "srif-" + token + ".rsp";
	var srifName = this.directory + "srif-" + token + ".txt";
	var file;
	var output = [];
	var total = 0;
	var path;
	var candidate;
	var i;

	if (!mkpath(this.directory))
		throw new FTS1FreqError("Unable to create SRIF directory");
	file = new File(requestName);
	if (!file.open("w")) throw new FTS1FreqError("Unable to create SRIF request");
	for (i = 0; i < requests.length; i++)
		file.writeln(requests[i].filename + (requests[i].password ? " !" +
		    requests[i].password : ""));
	file.close();
	file = new File(responseName); file.open("w"); file.close();
	file = new File(srifName);
	if (!file.open("w")) throw new FTS1FreqError("Unable to create SRIF control");
	file.writeln("Sysop " + this.remoteAddress);
	file.writeln("AKA " + this.remoteAddress);
	file.writeln("Baud 0");
	file.writeln("Time -1");
	file.writeln("RequestList " + requestName);
	file.writeln("ResponseList " + responseName);
	file.writeln("RemoteStatus " + (this.protected ? "PROTECTED" : "UNPROTECTED"));
	file.writeln("SystemStatus LISTED");
	file.close();
	try {
		if (system.exec(this.command + " " + quote_path(srifName)) !== 0)
			throw new FTS1FreqError("SRIF processor failed");
		file = new File(responseName);
		if (!file.open("r")) throw new FTS1FreqError("Unable to read SRIF response");
		while ((path = file.readln()) !== null) {
			path = path.replace(/^[+\-=]/, "");
			candidate = new File(path);
			if (!candidate.exists || output.length >= this.maximumFiles ||
			    total + candidate.length > this.maximumBytes)
				continue;
			total += candidate.length;
			output.push({path:path, name:file_getname(path), size:candidate.length,
			    timestamp:candidate.date});
		}
		file.close();
		return output;
	}
	finally {
		file_remove(requestName); file_remove(responseName); file_remove(srifName);
	}
	};

function fts1CreateFreqProvider(config, session)
	{
	var options = {
		protected:session.protected,
		maximumFiles:config.mailer.requestLimit,
		maximumBytes:config.mailer.requestBytes,
		directory:config.mailer.stateDir + "srif/",
		remoteAddress:session.remoteAddress
	};
	if (config.mailer.freqProvider.toLowerCase() === "srif") {
		options.command = config.mailer.srifCommand;
		if (!options.command) throw new FTS1FreqError("SrifCommand is required");
		return new FTS1SrifProvider(options);
	}
	return new FTS1FreqitProvider(options);
	}
