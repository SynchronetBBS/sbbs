/*
 * Binary helpers for the FTS-0001 mailer.
 * Arrays contain unsigned octets.  Wire strings use one JS character per
 * octet because that is the representation accepted by Synchronet sockets.
 */

function FTS1ByteError(message)
{
	this.name = "FTS1ByteError";
	this.message = message;
}

FTS1ByteError.prototype = new Error();

var FTS1Bytes = {
	array:function(value)
	{
		var ret = [];
		var i;

		if (value === undefined || value === null)
			return ret;
		if (typeof value === "string") {
			for (i = 0; i < value.length; i++)
				ret.push(value.charCodeAt(i) & 0xff);
			return ret;
		}
		for (i = 0; i < value.length; i++)
			ret.push(value[i] & 0xff);
		return ret;
	},

	string:function(value)
	{
		var ret = "";
		var i;

		for (i = 0; i < value.length; i++)
			ret += String.fromCharCode(value[i] & 0xff);
		return ret;
	},

	utf8:function(value)
	{
		return this.array(unescape(encodeURIComponent(value)));
	},

	fromUtf8:function(value)
	{
		return decodeURIComponent(escape(this.string(value)));
	},

	concat:function()
	{
		var ret = [];
		var i;
		var j;

		for (i = 0; i < arguments.length; i++) {
			for (j = 0; j < arguments[i].length; j++)
				ret.push(arguments[i][j] & 0xff);
		}
		return ret;
	},

	equal:function(left, right)
	{
		var different;
		var length;
		var i;

		if (left === undefined || right === undefined)
			return false;
		length = Math.max(left.length, right.length);
		different = left.length ^ right.length;
		for (i = 0; i < length; i++)
			different |= (i < left.length ? left[i] : 0) ^
			    (i < right.length ? right[i] : 0);
		return different === 0;
	},

	u16le:function(value)
	{
		return [value & 0xff, (value >>> 8) & 0xff];
	},

	u32le:function(value)
	{
		return [value & 0xff, (value >>> 8) & 0xff,
		    (value >>> 16) & 0xff, (value >>> 24) & 0xff];
	},

	readU16le:function(value, offset)
	{
		return value[offset] | (value[offset + 1] << 8);
	},

	readU32le:function(value, offset)
	{
		return (value[offset] | (value[offset + 1] << 8) |
		    (value[offset + 2] << 16) | (value[offset + 3] << 24)) >>> 0;
	},

	/* Unsigned 64-bit values are {lo:uint32, hi:uint32}. */
	crc16Xmodem:function(value)
	{
		var crc = 0;
		var i;
		var bit;

		for (i = 0; i < value.length; i++) {
			crc ^= value[i] << 8;
			for (bit = 0; bit < 8; bit++)
				crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) :
				    (crc << 1);
			crc &= 0xffff;
		}
		return crc;
	},

	crc16Emsi:function(value)
	{
		var crc = 0;
		var i;
		var bit;

		for (i = 0; i < value.length; i++) {
			crc ^= value[i];
			for (bit = 0; bit < 8; bit++)
				crc = (crc & 1) ? ((crc >>> 1) ^ 0xa001) :
				    (crc >>> 1);
		}
		return crc & 0xffff;
	},

	checksum8:function(value)
	{
		var sum = 0;
		var i;

		for (i = 0; i < value.length; i++)
			sum = (sum + value[i]) & 0xff;
		return sum;
	},

	crc32:function(value)
	{
		var crc = 0xffffffff;
		var i;
		var bit;

		for (i = 0; i < value.length; i++) {
			crc ^= value[i];
			for (bit = 0; bit < 8; bit++)
				crc = (crc >>> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
		}
		return (~crc) >>> 0;
	},

	safeFilename:function(value)
	{
		var name = value.replace(/\\/g, "/");

		name = name.substr(name.lastIndexOf("/") + 1);
		if (!name.length || name === "." || name === ".." ||
		    /[\x00-\x1f\x7f:*?"<>|]/.test(name))
			throw new FTS1ByteError("Unsafe transfer filename");
		return name;
	},

	clone:function(value)
	{
		return this.array(value);
	}
};
