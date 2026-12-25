/* FTN packet, REQ and TIC encoding and decoding. */
if (typeof FidoPkt === "undefined") load("fidopkt.js");

function FTS1ConversionError(message)
{
	this.name = "FTS1ConversionError";
	this.message = message;
}

FTS1ConversionError.prototype = new Error();

var FTS1LegacyCodepages = {
	CP437:"\u00c7\u00fc\u00e9\u00e2\u00e4\u00e0\u00e5\u00e7\u00ea\u00eb\u00e8\u00ef\u00ee\u00ec\u00c4\u00c5\u00c9\u00e6\u00c6\u00f4\u00f6\u00f2\u00fb\u00f9\u00ff\u00d6\u00dc\u00a2\u00a3\u00a5\u20a7\u0192\u00e1\u00ed\u00f3\u00fa\u00f1\u00d1\u00aa\u00ba\u00bf\u2310\u00ac\u00bd\u00bc\u00a1\u00ab\u00bb\u2591\u2592\u2593\u2502\u2524\u2561\u2562\u2556\u2555\u2563\u2551\u2557\u255d\u255c\u255b\u2510\u2514\u2534\u252c\u251c\u2500\u253c\u255e\u255f\u255a\u2554\u2569\u2566\u2560\u2550\u256c\u2567\u2568\u2564\u2565\u2559\u2558\u2552\u2553\u256b\u256a\u2518\u250c\u2588\u2584\u258c\u2590\u2580\u03b1\u00df\u0393\u03c0\u03a3\u03c3\u00b5\u03c4\u03a6\u0398\u03a9\u03b4\u221e\u03c6\u03b5\u2229\u2261\u00b1\u2265\u2264\u2320\u2321\u00f7\u2248\u00b0\u2219\u00b7\u221a\u207f\u00b2\u25a0\u00a0",
	CP850:"\u00c7\u00fc\u00e9\u00e2\u00e4\u00e0\u00e5\u00e7\u00ea\u00eb\u00e8\u00ef\u00ee\u00ec\u00c4\u00c5\u00c9\u00e6\u00c6\u00f4\u00f6\u00f2\u00fb\u00f9\u00ff\u00d6\u00dc\u00f8\u00a3\u00d8\u00d7\u0192\u00e1\u00ed\u00f3\u00fa\u00f1\u00d1\u00aa\u00ba\u00bf\u00ae\u00ac\u00bd\u00bc\u00a1\u00ab\u00bb\u2591\u2592\u2593\u2502\u2524\u00c1\u00c2\u00c0\u00a9\u2563\u2551\u2557\u255d\u00a2\u00a5\u2510\u2514\u2534\u252c\u251c\u2500\u253c\u00e3\u00c3\u255a\u2554\u2569\u2566\u2560\u2550\u256c\u00a4\u00f0\u00d0\u00ca\u00cb\u00c8\u0131\u00cd\u00ce\u00cf\u2518\u250c\u2588\u2584\u00a6\u00cc\u2580\u00d3\u00df\u00d4\u00d2\u00f5\u00d5\u00b5\u00fe\u00de\u00da\u00db\u00d9\u00fd\u00dd\u00af\u00b4\u00ad\u00b1\u2017\u00be\u00b6\u00a7\u00f7\u00b8\u00b0\u00a8\u00b7\u00b9\u00b3\u00b2\u25a0\u00a0",
	CP866:"\u0410\u0411\u0412\u0413\u0414\u0415\u0416\u0417\u0418\u0419\u041a\u041b\u041c\u041d\u041e\u041f\u0420\u0421\u0422\u0423\u0424\u0425\u0426\u0427\u0428\u0429\u042a\u042b\u042c\u042d\u042e\u042f\u0430\u0431\u0432\u0433\u0434\u0435\u0436\u0437\u0438\u0439\u043a\u043b\u043c\u043d\u043e\u043f\u2591\u2592\u2593\u2502\u2524\u2561\u2562\u2556\u2555\u2563\u2551\u2557\u255d\u255c\u255b\u2510\u2514\u2534\u252c\u251c\u2500\u253c\u255e\u255f\u255a\u2554\u2569\u2566\u2560\u2550\u256c\u2567\u2568\u2564\u2565\u2559\u2558\u2552\u2553\u256b\u256a\u2518\u250c\u2588\u2584\u258c\u2590\u2580\u0440\u0441\u0442\u0443\u0444\u0445\u0446\u0447\u0448\u0449\u044a\u044b\u044c\u044d\u044e\u044f\u0401\u0451\u0404\u0454\u0407\u0457\u040e\u045e\u00b0\u2219\u00b7\u221a\u2116\u00a4\u25a0\u00a0",
	CP895:"\u010c\u00fc\u00e9\u010f\u00e4\u010e\u0164\u010d\u011b\u011a\u0139\u00cd\u013e\u013a\u00c4\u00c1\u00c9\u017e\u017d\u00f4\u00f6\u00d3\u016f\u00da\u00fd\u00d6\u00dc\u0160\u013d\u00dd\u0158\u0165\u00e1\u00ed\u00f3\u00fa\u0148\u0147\u016e\u00d4\u0161\u0159\u0155\u0154\u00bc\u00a7\u00ab\u00bb\u2591\u2592\u2593\u2502\u2524\u2561\u2562\u2556\u2555\u2563\u2551\u2557\u255d\u255c\u255b\u2510\u2514\u2534\u252c\u251c\u2500\u253c\u255e\u255f\u255a\u2554\u2569\u2566\u2560\u2550\u256c\u2567\u2568\u2564\u2565\u2559\u2558\u2552\u2553\u256b\u256a\u2518\u250c\u2588\u2584\u258c\u2590\u2580\u03b1\u00df\u0393\u03c0\u03a3\u03c3\u00b5\u03c4\u03a6\u0398\u03a9\u03b4\u221e\u03c6\u03b5\u2229\u2261\u00b1\u2265\u2264\u2320\u2321\u00f7\u2248\u00b0\u2219\u00b7\u221a\u207f\u00b2\u25a0\u00a0"
};

var FTS1Legacy = {
	readCString:function(data, offset, maximum)
	{
		var end = offset;

		while (end < data.length && end - offset < maximum && data[end] !== 0)
			end++;
		if (end >= data.length || end - offset >= maximum)
			throw new FTS1ConversionError("Missing bounded legacy NUL");
		return {bytes:data.slice(offset, end), next:end + 1};
	},

	putCString:function(value, maximum)
	{
		var bytes = FTS1Bytes.utf8(value);
		if (bytes.length + 1 > maximum)
			throw new FTS1ConversionError("Legacy string exceeds fixed limit");
		return FTS1Bytes.concat(bytes, [0]);
	},

	decodeText:function(bytes, charset)
	{
		var value = FTS1Bytes.string(bytes);
		var table;
		var i;
		var output = "";

		charset = (charset || "ASCII").toUpperCase().split(/[ \t]/)[0];
		if (charset === "UTF-8") {
			try { return FTS1Bytes.fromUtf8(bytes); }
			catch (error) { throw new FTS1ConversionError("Invalid legacy UTF-8"); }
		}
		if (charset === "ASCII") {
			for (i = 0; i < bytes.length; i++) {
				if (bytes[i] === 0x8d) continue;
				if (bytes[i] > 0x7f)
					throw new FTS1ConversionError("Non-ASCII byte without CHRS");
				output += String.fromCharCode(bytes[i]);
			}
			return output;
		}
		if (charset === "LATIN-1" || charset === "ISO-8859-1") {
			for (i = 0; i < bytes.length; i++)
				output += utf8_encode(bytes[i]);
			return FTS1Bytes.fromUtf8(FTS1Bytes.array(output));
		}
		if (charset === "PC-8") charset = "CP437";
		if (charset === "+7_FIDO") charset = "CP866";
		table = FTS1LegacyCodepages[charset];
		if (table) {
			for (i = 0; i < bytes.length; i++)
				output += bytes[i] < 0x80 ? String.fromCharCode(bytes[i]) :
				    table.charAt(bytes[i] - 0x80);
			return output;
		}
		throw new FTS1ConversionError("Unsupported legacy charset " + charset);
	},

	parseDate:function(value, offsetSeconds)
	{
		var months = {Jan:0, Feb:1, Mar:2, Apr:3, May:4, Jun:5,
		    Jul:6, Aug:7, Sep:8, Oct:9, Nov:10, Dec:11};
		var match = /^(\d{2}) ([A-Z][a-z]{2}) (\d{2})  (\d{2}):(\d{2}):(\d{2})$/.exec(value);
		var year;
		var stamp;
		var check;

		if (!match || months[match[2]] === undefined)
			throw new FTS1ConversionError("Invalid packed-message DateTime");
		year = Number(match[3]);
		year += year >= 70 ? 1900 : 2000;
		stamp = Date.UTC(year, months[match[2]], Number(match[1]),
		    Number(match[4]), Number(match[5]), Number(match[6])) / 1000;
		check = new Date(stamp * 1000);
		if (check.getUTCFullYear() !== year || check.getUTCMonth() !== months[match[2]] ||
		    check.getUTCDate() !== Number(match[1]) || check.getUTCHours() !==
		    Number(match[4]) || check.getUTCMinutes() !== Number(match[5]) ||
		    check.getUTCSeconds() !== Number(match[6]))
			throw new FTS1ConversionError("Impossible packed-message DateTime");
		return stamp - offsetSeconds;
	},

	formatDate:function(timestamp, offsetSeconds)
	{
		var months = ["Jan", "Feb", "Mar", "Apr", "May", "Jun",
		    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
		var date = new Date((timestamp + offsetSeconds) * 1000);
		function two(value) { return ("0" + value).slice(-2); }
		if (date.getUTCFullYear() < 1970 || date.getUTCFullYear() > 2069)
			throw new FTS1ConversionError("Timestamp cannot use a two-digit year");
		return two(date.getUTCDate()) + " " + months[date.getUTCMonth()] + " " +
		    two(date.getUTCFullYear() % 100) + "  " + two(date.getUTCHours()) +
		    ":" + two(date.getUTCMinutes()) + ":" + two(date.getUTCSeconds());
	},

	parseAddress:function(value, domain)
	{
		var parts = this.addressParts(value);
		domain = parts.domain || domain;
		return parts.zone + ":" + parts.net + "/" + parts.node +
		    (parts.point ? "." + parts.point : "") + (domain ? "@" + domain : "");
	},

	parseBody:function(bytes, context, header)
	{
		var paragraphs = [];
		var current = [];
		var i;
		var controls = [];
		var user = [];
		var value;
		var match;
		var charset = context.defaultCharset || "ASCII";
		var area;
		var tear;
		var originLine;
		var seen = [];
		var paths = [];
		var additional = [];
		var declaredCharset;
		var codepage;

		for (i = 0; i < bytes.length; i++) {
			if (bytes[i] === 0x0a)
				continue;
			if (bytes[i] === 0x0d) {
				paragraphs.push(current);
				current = [];
			}
			else current.push(bytes[i]);
		}
		if (current.length) paragraphs.push(current);
		for (i = 0; i < paragraphs.length; i++) {
			if (paragraphs[i][0] !== 1) continue;
			value = FTS1Bytes.string(paragraphs[i].slice(1));
			match = /^(?:CHRS|CHARSET): ?(.+)$/.exec(value);
			if (match) {
				if (declaredCharset !== undefined && declaredCharset !== match[1])
					throw new FTS1ConversionError("Conflicting character set controls");
				declaredCharset = match[1];
				charset = match[1];
			}
			match = /^CODEPAGE: ?(\d+)$/.exec(value);
			if (match) {
				if (codepage !== undefined && codepage !== match[1])
					throw new FTS1ConversionError("Conflicting CODEPAGE controls");
				codepage = match[1];
			}
		}
		if (charset.toUpperCase().split(/[ \t]/)[0] === "IBMPC")
			charset = codepage ? "CP" + codepage : context.ibmCodepage;
		if (!charset)
			throw new FTS1ConversionError("IBMPC requires a configured code page");
		for (i = 0; i < paragraphs.length; i++) {
			value = this.decodeText(paragraphs[i], charset);
			if (i === 0 && /^AREA:/.test(value)) {
				area = value.substr(5);
				continue;
			}
			if (paragraphs[i][0] === 1) {
				value = this.decodeText(paragraphs[i].slice(1), charset);
				controls.push(value);
				if (/^(CHRS|CHARSET):/.test(value)) continue;
				if (/^(MSGID|REPLY|MSGTO|INTL|TOPT|FMPT|TZUTC|TZUTCINFO)(?::| )/.test(value))
					continue;
				if (/^(PATH|SPTH):/.test(value)) { paths.push(value); continue; }
				additional.push(value);
				continue;
			}
			if (/^--- /.test(value)) { tear = value.substr(4); continue; }
			if (/^ \* Origin: /.test(value)) { originLine = value.substr(11); continue; }
			if (/^SEEN-BY: /.test(value)) { seen.push(value.substr(9)); continue; }
			user.push(value + "\n");
		}
		return {charset:charset, originalCharset:declaredCharset,
		    controls:controls, messageText:user.join(""),
		    area:area, tearLine:tear, originLine:originLine, seenBy:seen,
		    paths:paths, additional:additional};
	},

	controlValue:function(controls, name)
	{
		var prefixColon = name + ":";
		var prefixSpace = name + " ";
		var found;
		var value;
		var i;

		for (i = 0; i < controls.length; i++) {
			if (controls[i].substr(0, prefixColon.length) === prefixColon)
				value = controls[i].substr(prefixColon.length).replace(/^ /, "");
			else if (controls[i].substr(0, prefixSpace.length) === prefixSpace)
				value = controls[i].substr(prefixSpace.length);
			else continue;
			if (found !== undefined && found !== value)
				throw new FTS1ConversionError("Conflicting " + name + " controls");
			found = value;
		}
		return found;
	},

	parsePackedMessage:function(data, offset, packet, context)
	{
		var header = data.slice(offset, offset + 34);
		var cursor = offset + 34;
		var to = this.readCString(data, cursor, 36); cursor = to.next;
		var from = this.readCString(data, cursor, 36); cursor = from.next;
		var subject = this.readCString(data, cursor, 72); cursor = subject.next;
		var body = this.readCString(data, cursor, data.length - cursor); cursor = body.next;
		var parsedBody = this.parseBody(body.bytes, context, header);
		var controls = parsedBody.controls;
		var intl = this.controlValue(controls, "INTL");
		var msgto = this.controlValue(controls, "MSGTO");
		var msgid = this.controlValue(controls, "MSGID");
		var topt = this.controlValue(controls, "TOPT");
		var fmpt = this.controlValue(controls, "FMPT");
		var tz = this.controlValue(controls, "TZUTC") ||
		    this.controlValue(controls, "TZUTCINFO");
		var offsetSeconds = context.offsetSeconds;
		var origin;
		var destination;
		var match;
		var attributes = FTS1Bytes.readU16le(header, 10);
		var legacyAttributes = attributes & ((1 << 0) | (1 << 1) |
		    (1 << 12) | (1 << 13) | (1 << 14));
		var item;

		if (tz) {
			match = /^(-?)(\d{2})(\d{2})$/.exec(tz);
			if (!match || Number(match[3]) > 59)
				throw new FTS1ConversionError("Invalid TZUTC control");
			offsetSeconds = (Number(match[2]) * 60 + Number(match[3])) * 60 *
			    (match[1] ? -1 : 1);
			if (offsetSeconds === 0) offsetSeconds = 0;
		}
		if (offsetSeconds === undefined)
			throw new FTS1ConversionError("Legacy timestamp offset is ambiguous");
		if (msgto)
			destination = this.parseAddress(msgto, context.domain);
		if (msgid) {
			match = /^(\S+)\s+(.+)$/.exec(msgid);
			if (match) origin = this.parseAddress(match[1], context.domain);
		}
		if (intl) {
			match = /^(\d+:\d+\/\d+) (\d+:\d+\/\d+)$/.exec(intl);
			if (!match) throw new FTS1ConversionError("Invalid INTL control");
			if (!destination) destination = this.parseAddress(match[1] +
			    (topt ? "." + topt : ""), context.domain);
			if (!origin) origin = this.parseAddress(match[2] +
			    (fmpt ? "." + fmpt : ""), context.domain);
		}
		if (!origin)
			origin = this.parseAddress(packet.originZone + ":" +
			    FTS1Bytes.readU16le(header, 6) + "/" +
			    FTS1Bytes.readU16le(header, 2) + (fmpt ? "." + fmpt : ""),
			    context.domain);
		if (!destination)
			destination = this.parseAddress(packet.destinationZone + ":" +
			    FTS1Bytes.readU16le(header, 8) + "/" +
			    FTS1Bytes.readU16le(header, 4) + (topt ? "." + topt : ""),
			    context.domain);
		item = {
			kind:parsedBody.area ? "EchoMail" : "NetMail",
			origin:origin, destination:destination,
			toUser:this.decodeText(to.bytes, parsedBody.charset),
			fromUser:this.decodeText(from.bytes, parsedBody.charset),
			subject:this.decodeText(subject.bytes, parsedBody.charset),
			timestamp:this.parseDate(this.decodeText(header.slice(14, 33),
			    parsedBody.charset), offsetSeconds),
			timestampOffset:offsetSeconds || undefined,
			messageText:parsedBody.messageText, area:parsedBody.area,
			tearLine:parsedBody.tearLine, originLine:parsedBody.originLine,
			messageId:msgid, replyTo:this.controlValue(controls, "REPLY"),
			legacyAttributes:legacyAttributes || undefined,
			additionalKludgeLines:parsedBody.additional,
			seenBy:parsedBody.seenBy, legacyPaths:parsedBody.paths,
			originalCharacterSet:parsedBody.originalCharset
		};
		if (attributes & (1 << 4)) {
			item.attachments = item.subject.split(/,? +|,/);
			item.subject = "";
		}
		return {item:item, next:cursor};
	},

	packetHeader:function(data, defaultZone)
	{
		var header = FTS1Bytes.string(data.slice(0, 58));
		var type = FidoPkt.detect(header);
		var packet;

		function domain(offset)
		{
			var name = header.substr(offset, 8).replace(/\x00.*$/, "").replace(/ +$/, "");
			if (!/^[A-Za-z0-9.-]*$/.test(name))
				throw new FTS1ConversionError("Invalid Type-2.2 domain");
			return name.toLowerCase();
		}

		if (data.length < 60 || type === undefined)
			throw new FTS1ConversionError("Invalid Type-2 packet");
		packet = {
			originZone:FTS1Bytes.readU16le(data, 34),
			destinationZone:FTS1Bytes.readU16le(data, 36),
			originNet:FTS1Bytes.readU16le(data, 20),
			destinationNet:FTS1Bytes.readU16le(data, 22),
			originNode:FTS1Bytes.readU16le(data, 0),
			destinationNode:FTS1Bytes.readU16le(data, 2),
			password:header.substr(26, 8).replace(/\0.*$/, "")
		};
		if (type === FidoPkt.type.TWO_TWO) {
			packet.originPoint = FTS1Bytes.readU16le(data, 4);
			packet.destinationPoint = FTS1Bytes.readU16le(data, 6);
			packet.originDomain = domain(38);
			packet.destinationDomain = domain(46);
			return packet;
		}
		if (type === FidoPkt.type.TWO) {
			// Only spool sessions accept original Type-2 packets. Keep
			// rejecting damaged Type-2+ capability words in this path.
			if (defaultZone === undefined || FTS1Bytes.readU16le(data, 44) ||
			    FTS1Bytes.readU16le(data, 40))
				throw new FTS1ConversionError("Invalid Type-2+ capability validation");
			packet.originZone = packet.originZone || defaultZone;
			packet.originPoint = packet.destinationPoint = 0;
			return packet;
		}
		if (packet.originZone !== FTS1Bytes.readU16le(data, 46) ||
		    packet.destinationZone !== FTS1Bytes.readU16le(data, 48))
			throw new FTS1ConversionError("Contradictory Type-2+ zones");
		packet.originPoint = FTS1Bytes.readU16le(data, 50);
		packet.destinationPoint = FTS1Bytes.readU16le(data, 52);
		if (packet.originNet === 0xffff) {
			packet.originNet = FTS1Bytes.readU16le(data, 38);
			if (packet.originPoint && !packet.originNet)
				throw new FTS1ConversionError("Type-2+ point packet lacks auxiliary net");
		}
		return packet;
	},

	parsePacket:function(input, context)
	{
		var data = FTS1Bytes.array(input);
		var packet = this.packetHeader(data);
		var offset = 58;
		var record;
		var messages = [];

		if (context.packetPassword !== undefined &&
		    packet.password.toLowerCase() !== context.packetPassword.toLowerCase())
			throw new FTS1ConversionError("FTN packet password mismatch");
		while (offset + 2 <= data.length) {
			if (FTS1Bytes.readU16le(data, offset) === 0) {
				offset += 2;
				while (offset < data.length && data[offset] === 0x1a) offset++;
				if (offset !== data.length)
					throw new FTS1ConversionError(
					    "Non-XMODEM bytes follow packet terminator");
				return {packet:packet, messages:messages};
			}
			if (FTS1Bytes.readU16le(data, offset) !== 2)
				throw new FTS1ConversionError("Invalid packed-message record type");
			record = this.parsePackedMessage(data, offset, packet, context);
			messages.push(record.item);
			offset = record.next;
		}
		throw new FTS1ConversionError("FTN packet lacks terminator");
	},

	addressParts:function(address)
	{
		var match = /^(\d+):(\d+)\/(\d+)(?:\.(\d+))?(?:@([A-Za-z0-9.-]+))?$/.exec(address);
		if (!match)
			throw new FTS1ConversionError("Invalid FTN address " + address);
		return {zone:Number(match[1]), net:Number(match[2]), node:Number(match[3]),
		    point:Number(match[4] || 0), domain:match[5] || ""};
	},

	fixedString:function(value, length, fullWidth)
	{
		var bytes = FTS1Bytes.utf8(value || "");
		var output = [];
		var i;
		if (bytes.length > length || (!fullWidth && bytes.length === length))
			throw new FTS1ConversionError("Legacy fixed string is too long");
		for (i = 0; i < length; i++) output[i] = i < bytes.length ? bytes[i] : 0;
		return output;
	},

	buildBody:function(item, context)
	{
		var origin = this.addressParts(item.origin);
		var destination = this.addressParts(item.destination || context.destination);
		var controls = [];
		var body = [];
		var offset = item.timestampOffset || 0;
		var sign;
		var hours;
		var minutes;
		var i;

		if (item.kind === "EchoMail")
			body.push(FTS1Bytes.array("AREA:" + item.area + "\r"));
		controls.push("CHRS: UTF-8 4");
		if (item.messageId) controls.push("MSGID: " + item.messageId);
		if (item.replyTo) controls.push("REPLY: " + item.replyTo);
		if (item.kind !== "EchoMail") {
			controls.push("MSGTO: " + this.parseAddress(item.destination));
			controls.push("INTL " + destination.zone + ":" + destination.net + "/" +
			    destination.node + " " + origin.zone + ":" + origin.net + "/" +
			    origin.node);
			if (destination.point) controls.push("TOPT " + destination.point);
			if (origin.point) controls.push("FMPT " + origin.point);
		}
		sign = offset < 0 ? "-" : "";
		offset = Math.abs(offset);
		if (offset % 60)
			throw new FTS1ConversionError("Timestamp offset is not whole minutes");
		hours = Math.floor(offset / 3600);
		minutes = Math.floor((offset % 3600) / 60);
		if (hours > 99)
			throw new FTS1ConversionError("Timestamp offset is not representable");
		controls.push("TZUTC: " + sign + ("0" + hours).slice(-2) +
		    ("0" + minutes).slice(-2));
		if (item.additionalKludgeLines) {
			for (i = 0; i < item.additionalKludgeLines.length; i++) {
				if (/[\0\r\n]/.test(item.additionalKludgeLines[i]))
					throw new FTS1ConversionError("Unsafe additional kludge line");
				controls.push(item.additionalKludgeLines[i]);
			}
		}
		for (i = 0; i < controls.length; i++)
			body.push(FTS1Bytes.utf8("\x01" + controls[i] + "\r"));
		if (item.messageText) {
			if (item.messageText.indexOf("\0") >= 0 ||
			    (item.messageText.length && !/\n$/.test(item.messageText)))
				throw new FTS1ConversionError("MessageText is not canonical");
			body.push(FTS1Bytes.utf8(item.messageText.replace(/\n/g, "\r")));
		}
		if (item.kind === "EchoMail") {
			if (item.tearLine) body.push(FTS1Bytes.utf8("--- " + item.tearLine + "\r"));
			if (item.originLine) body.push(FTS1Bytes.utf8(" * Origin: " +
			    item.originLine + "\r"));
			if (item.seenBy) {
				for (i = 0; i < item.seenBy.length; i++)
					body.push(FTS1Bytes.utf8("SEEN-BY: " + item.seenBy[i] + "\r"));
			}
		}
		body.push([0]);
		return FTS1Bytes.concat.apply(FTS1Bytes, body);
	},

	buildPackedMessage:function(item, context)
	{
		var origin = this.addressParts(item.origin);
		var destination = this.addressParts(item.destination || context.destination);
		var attributes = item.legacyAttributes || 0;
		var subject = item.subject || "";
		var date = this.formatDate(item.timestamp, item.timestampOffset || 0);
		var header = [];
		var words;
		var i;

		if (item.attachments && item.attachments.length) {
			attributes |= 1 << 4;
			subject = item.attachments.join(" ");
		}
		words = [2, origin.node, destination.node, origin.net, destination.net,
		    attributes, 0];
		for (i = 0; i < words.length; i++)
			header = FTS1Bytes.concat(header, FTS1Bytes.u16le(words[i]));
		header = FTS1Bytes.concat(header, this.fixedString(date, 20));
		return FTS1Bytes.concat(header, this.putCString(item.toUser || "", 36),
		    this.putCString(item.fromUser || "", 36), this.putCString(subject, 72),
		    this.buildBody(item, context));
	},

	buildPacket:function(items, context)
	{
		var origin = this.addressParts(context.origin);
		var destination = this.addressParts(context.destination);
		var type = context.packetType || "2+";
		var header = [];
		var fields = [origin.node, destination.node];
		var body = [];
		var i;

		if (type === "2.2") {
			fields.push(origin.point, destination.point, 0, 0, 0, 0, 2);
		}
		else {
			if (type !== "2" && type !== "2e" && type !== "2+")
				throw new FTS1ConversionError("Unknown PacketType " + type);
			if (type === "2" && (origin.point || destination.point))
				throw new FTS1ConversionError("PacketType 2 cannot address points");
			var date = new Date((context.created || time()) * 1000);
			fields.push(date.getUTCFullYear(), date.getUTCMonth(), date.getUTCDate(),
			    date.getUTCHours(), date.getUTCMinutes(), date.getUTCSeconds(), 0);
		}
		fields.push(2, type === "2+" && origin.point ? 0xffff : origin.net, destination.net);
		for (i = 0; i < fields.length; i++)
			header = FTS1Bytes.concat(header, FTS1Bytes.u16le(fields[i]));
		header.push(0, 0);
		header = FTS1Bytes.concat(header, this.fixedString(context.packetPassword, 8, true),
		    FTS1Bytes.u16le(origin.zone), FTS1Bytes.u16le(destination.zone));
		if (type === "2.2") {
			var domains = context.domainMap || {};
			header = FTS1Bytes.concat(header,
			    this.fixedString(origin.domain || domains[origin.zone], 8, true),
			    this.fixedString(destination.domain || domains[destination.zone], 8, true));
		}
		else if (type !== "2") {
			// SBBSecho writes AuxNet for explicit Type-2+. Leave the
			// original unconfigured non-point greeting unchanged.
			var auxNet = type === "2+" && (origin.point || context.packetType) ? origin.net : 0;
			header = FTS1Bytes.concat(header, FTS1Bytes.u16le(auxNet), [0, 1, 0, 0],
			    FTS1Bytes.u16le(1), FTS1Bytes.u16le(origin.zone),
			    FTS1Bytes.u16le(destination.zone), FTS1Bytes.u16le(origin.point),
			    FTS1Bytes.u16le(destination.point));
		}
		// Unused Type-2 fields and the product-specific tail are zero.
		header = FTS1Bytes.concat(header, this.fixedString("", type === "2" ? 20 : 4));
		if (header.length !== 58)
			throw new FTS1ConversionError("Internal packet header size error");
		body.push(header);
		for (i = 0; i < items.length; i++)
			body.push(this.buildPackedMessage(items[i], context));
		body.push([0, 0]);
		return FTS1Bytes.concat.apply(FTS1Bytes, body);
	},

	parseReq:function(input)
	{
		var text = FTS1Bytes.string(FTS1Bytes.array(input));
		var lines = text.split(/\r\n|\r|\n/);
		var requests = [];
		var unsupported = [];
		var match;
		var i;

		for (i = 0; i < lines.length; i++) {
			if (!lines[i]) continue;
			match = /^(\S+)(?: +!(\S+))?(?: +([+-])(\d+))?$/.exec(lines[i]);
			if (!match || /[\\\/\0]/.test(match[1]) || /^[+!-]/.test(match[1]))
				throw new FTS1ConversionError("Invalid WaZOO REQ action");
			if (match[3] === "-") {
				unsupported.push(lines[i]);
				continue;
			}
			requests.push({kind:"FileRequest", filename:match[1],
			    password:match[2] || undefined,
			    timestamp:match[4] === undefined ? undefined : Number(match[4])});
		}
		return {requests:requests, unsupported:unsupported};
	},

	encodeReq:function(requests)
	{
		var output = "";
		var request;
		var i;

		for (i = 0; i < requests.length; i++) {
			request = requests[i];
			if (!request.filename || /[\\\/\0\r\n ]/.test(request.filename) ||
			    /^[+!-]/.test(request.filename))
				throw new FTS1ConversionError("FileRequest filename is not WaZOO-safe");
			output += request.filename;
			if (request.timestamp !== undefined)
				output += " +" + request.timestamp;
			output += "\r";
		}
		return FTS1Bytes.array(output);
	},

	parseTic:function(input, companion, context)
	{
		var text = FTS1Bytes.string(FTS1Bytes.array(input));
		var lines = text.split(/\r\n|\r|\n/);
		var singletons = {};
		var repeated = {ldesc:[], path:[], seenby:[]};
		var unknown = [];
		var match;
		var key;
		var value;
		var i;
		var required = ["area", "origin", "from", "file", "crc"];
		var contents = FTS1Bytes.array(companion);

		for (i = 0; i < lines.length; i++) {
			if (!lines[i]) continue;
			match = /^(\S+) (.*)$/.exec(lines[i]);
			if (!match) throw new FTS1ConversionError("Invalid TIC line");
			key = match[1].toLowerCase(); value = match[2];
			if (key === "fullname") key = "lfile";
			if (repeated[key]) repeated[key].push(value);
			else if (/^(area|areadesc|origin|from|to|file|lfile|size|date|desc|created|magic|replaces|crc|pw)$/.test(key)) {
				if (singletons[key] !== undefined)
					throw new FTS1ConversionError("Duplicate TIC " + key);
				singletons[key] = value;
			}
			else unknown.push(lines[i]);
		}
		for (i = 0; i < required.length; i++) {
			if (singletons[required[i]] === undefined)
				throw new FTS1ConversionError("TIC lacks " + required[i]);
		}
		if (!/^[0-9A-Fa-f]{8}$/.test(singletons.crc) ||
		    parseInt(singletons.crc, 16) !== FTS1Bytes.crc32(contents))
			throw new FTS1ConversionError("TIC companion CRC mismatch");
		if (!/^[^\\\/\0\r\n]+$/.test(singletons.file) ||
		    (singletons.lfile !== undefined &&
		    !/^[^\\\/\0\r\n]+$/.test(singletons.lfile)))
			throw new FTS1ConversionError("Unsafe TIC filename");
		if (singletons.size !== undefined && (!/^\d+$/.test(singletons.size) ||
		    Number(singletons.size) !== contents.length))
			throw new FTS1ConversionError("TIC companion size mismatch");
		if (singletons.date !== undefined && !/^\d+$/.test(singletons.date))
			throw new FTS1ConversionError("Invalid TIC Date");
		this.parseAddress(singletons["from"], context.domain);
		if (singletons.to !== undefined)
			this.parseAddress(singletons.to, context.domain);
		if (singletons.pw !== undefined && context.password !== undefined &&
		    singletons.pw.toLowerCase() !== context.password.toLowerCase())
			throw new FTS1ConversionError("TIC password mismatch");
		return {
			item:{kind:"File", area:singletons.area, areaDescription:singletons.areadesc,
			    origin:this.parseAddress(singletons.origin, context.domain),
			    filename:singletons.lfile || singletons.file, timestamp:singletons.date ===
			    undefined ? undefined : Number(singletons.date),
			    shortDescription:singletons.desc,
			    longDescriptionLines:repeated.ldesc, tearLine:singletons.created,
			    magicWord:singletons.magic, replaces:singletons.replaces,
			    contents:contents, legacyPaths:repeated.path, seenBy:repeated.seenby},
			unknown:unknown
		};
	},

	encodeTic:function(item, context)
	{
		var contents = FTS1Bytes.array(item.contents);
		var filename = FTS1Bytes.safeFilename(item.filename);
		var match = /^([A-Za-z0-9_]{1,8})(?:\.([A-Za-z0-9_]{1,3}))?$/.exec(filename);
		var crc = ("00000000" + FTS1Bytes.crc32(contents).toString(16)
		    .toUpperCase()).slice(-8);
		var stem;
		var extension;
		var transfer;
		var lines = [];
		var i;

		if (!item.area || !item.origin)
			throw new FTS1ConversionError("Distribution File lacks Area or Origin");
		if (match) transfer = filename.toUpperCase();
		else {
			stem = filename.replace(/\.[^.]*$/, "").replace(/[^A-Za-z0-9]/g,
			    "_").toUpperCase();
			extension = (/\.([^.]+)$/.exec(filename) || [0, "BIN"])[1]
			    .replace(/[^A-Za-z0-9]/g, "_").substr(0, 3).toUpperCase();
			transfer = (stem.substr(0, 4) + crc.substr(0, 4)).substr(0, 8) +
			    "." + extension;
		}
		function add(name, value) {
			if (value !== undefined && value !== null && value !== "") {
				if (/[\0\r\n]/.test(String(value)))
					throw new FTS1ConversionError("TIC value contains framing bytes");
				lines.push(name + " " + value);
			}
		}
		add("Area", item.area);
		add("Areadesc", item.areaDescription);
		add("Origin", this.parseAddress(item.origin));
		add("From", this.parseAddress(context.origin));
		add("To", this.parseAddress(context.destination));
		add("File", transfer);
		if (filename !== transfer) add("Lfile", filename);
		add("Size", contents.length);
		add("Date", item.timestamp);
		add("Desc", item.shortDescription);
		for (i = 0; item.longDescriptionLines &&
		    i < item.longDescriptionLines.length; i++)
			add("Ldesc", item.longDescriptionLines[i]);
		add("Created", item.tearLine);
		add("Magic", item.magicWord);
		add("Replaces", item.replaces);
		add("Crc", crc);
		for (i = 0; item.legacyPaths && i < item.legacyPaths.length; i++)
			add("Path", item.legacyPaths[i]);
		for (i = 0; item.seenBy && i < item.seenBy.length; i++)
			add("Seenby", item.seenBy[i]);
		add("Pw", context.password);
		return {name:transfer.replace(/\.[^.]*$/, "") + ".TIC",
		    companionName:transfer, data:FTS1Bytes.array(lines.join("\r\n") +
		    "\r\n")};
	}
};
