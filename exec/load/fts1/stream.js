/* Byte-preserving stream adapters used by live sockets and unit tests. */

function FTS1StreamError(message)
{
	this.name = "FTS1StreamError";
	this.message = message;
}

FTS1StreamError.prototype = new Error();

function FTS1SocketStream(socket, options)
{
	this.socket = socket;
	this.timeout = options && options.timeout !== undefined ?
	    options.timeout : 30;
	this.pushback = [];
}

FTS1SocketStream.prototype.read = function(count, timeout)
{
	var ret = [];
	var wanted = count;
	var data;
	var i;

	while (wanted && this.pushback.length) {
		ret.push(this.pushback.shift());
		wanted--;
	}
	if (!wanted)
		return ret;
	data = this.socket.recv(wanted,
	    timeout === undefined ? this.timeout : timeout);
	if (data === null || data === undefined || data === "")
		return ret;
	data = FTS1Bytes.array(data);
	for (i = 0; i < data.length; i++)
		ret.push(data[i]);
	return ret;
};

FTS1SocketStream.prototype.readExact = function(count, timeout)
{
	var ret = [];
	var data;
	var i;
	var started = time();
	var remaining;

	while (ret.length < count) {
		remaining = timeout === undefined ? this.timeout : timeout;
		remaining -= time() - started;
		if (remaining <= 0)
			throw new FTS1StreamError("Timed out reading " + count + " bytes");
		data = this.read(count - ret.length, remaining);
		if (!data.length)
			throw new FTS1StreamError("Connection closed reading " + count + " bytes");
		for (i = 0; i < data.length; i++)
			ret.push(data[i]);
	}
	return ret;
};

FTS1SocketStream.prototype.readByte = function(timeout)
{
	return this.readExact(1, timeout)[0];
};

FTS1SocketStream.prototype.unread = function(value)
{
	var i;

	for (i = value.length - 1; i >= 0; i--)
		this.pushback.unshift(value[i] & 0xff);
};

FTS1SocketStream.prototype.write = function(value)
{
	var data = FTS1Bytes.string(value);
	var offset = 0;
	var sent;

	while (offset < data.length) {
		sent = this.socket.send(data.substr(offset));
		if (!(sent > 0))
			throw new FTS1StreamError("Socket write failed");
		offset += sent;
	}
	return offset;
};

FTS1SocketStream.prototype.close = function()
{
	if (this.socket && this.socket.is_connected)
		this.socket.close();
};

function FTS1MemoryStream(input)
{
	this.input = FTS1Bytes.array(input || []);
	this.output = [];
	this.offset = 0;
	this.closed = false;
}

FTS1MemoryStream.prototype.read = function(count)
{
	var ret = this.input.slice(this.offset, this.offset + count);

	this.offset += ret.length;
	return ret;
};

FTS1MemoryStream.prototype.readExact = FTS1SocketStream.prototype.readExact;
FTS1MemoryStream.prototype.readByte = FTS1SocketStream.prototype.readByte;

FTS1MemoryStream.prototype.unread = function(value)
{
	var tail = this.input.slice(this.offset);

	this.input = FTS1Bytes.concat(value, tail);
	this.offset = 0;
};

FTS1MemoryStream.prototype.write = function(value)
{
	this.output = FTS1Bytes.concat(this.output, value);
	return value.length;
};

FTS1MemoryStream.prototype.feed = function(value)
{
	this.input = FTS1Bytes.concat(this.input, value);
};

FTS1MemoryStream.prototype.close = function()
{
	this.closed = true;
};
