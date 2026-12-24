// FTS-1025.001 level-one SEAT transport. Exchange .eml files with a
// separately configured mail agent. Never trust email as secure inbound.
load("fts1/bytes.js");

function readSeatFile(path)
{
	var file = new File(path);
	if (!file.open("rb")) throw new Error("Cannot open " + path);
	try {
		var data = file.read() || "";
		if (data.length !== file.length) throw new Error("Short read from " + path);
		return data;
	} finally { file.close(); }
}

function writeSeatFile(directory, name, data)
{
	if (FTS1Bytes.safeFilename(name) !== name || /[. ]$/.test(name))
		throw new Error("Invalid SEAT filename");
	var path = backslash(directory) + name;
	var installed = false;
	var file = new File(path + ".new");
	if (file_exists(path) || !file.open("wxb")) throw new Error("Cannot reserve " + path);
	try {
		if ((data.length && !file.write(data)) || !file.flush() || file.length !== data.length)
			throw new Error("Cannot write " + path);
		file.close();
		if (file_exists(path) || !file_rename(file.name, path)) throw new Error("Cannot install " + path);
		installed = true;
	} finally {
		if (file.is_open) file.close();
		if (!installed) file_remove(file.name);
	}
	print(path);
}

function seatCRC(data)
{
	return format("%08X", crc32_calc(data));
}

function uuencodeSeat(bytes)
{
	function digit(n) { return String.fromCharCode((n & 63) ? (n & 63) + 32 : 96); }
	var result = [];
	for (var pos = 0; pos < bytes.length; pos += 45) {
		var line = digit(Math.min(45, bytes.length - pos));
		for (var j = pos; j < pos + 45 && j < bytes.length; j += 3) {
			var n = (bytes.charCodeAt(j) << 16) | (bytes.charCodeAt(j + 1) << 8) |
			    (bytes.charCodeAt(j + 2) | 0);
			line += digit(n >> 18) + digit(n >> 12) + digit(n >> 6) + digit(n);
		}
		result.push(line);
	}
	result.push(String.fromCharCode(96), "end", "");
	return result.join("\r\n");
}

function decodeSeatPart(text)
{
	var lines = text.split(/\r\n|\n|\r/);
	var i = 0, subject, fields = {};
	while (i < lines.length && lines[i]) {
		if (/^Subject:\s*FTN Mail Transport/i.test(lines[i])) subject = true;
		i++;
	}
	if (!subject) throw new Error("Missing SEAT subject");
	for (; i < lines.length; i++) {
		var line = lines[i];
		if (/^begin [0-7]{3,4} /i.test(line)) break;
		var m = /^Ftn-([a-z0-9-]+): (.+)$/i.exec(line);
		if (!m) {
			if (line && Object.keys(fields).length) throw new Error("Unexpected SEAT text");
			continue;
		}
		var key = m[1].toLowerCase();
		if (fields[key] !== undefined || line.length > 255)
			throw new Error("Invalid SEAT control line");
		fields[key] = m[2];
	}
	var seg = /^(\d+)-(\d+)$/.exec(fields.seg);
	if (!seg || !Number(seg[1]) || Number(seg[1]) > Number(seg[2]) ||
	    !fields.file || !fields["file-id"] || !fields["seg-id"] ||
	    !/^uuencode$/i.test(fields.encoding) || !/^[a-f\d]{1,8}$/i.test(fields.crc32) ||
	    !/^[a-f\d]{1,8}$/i.test(fields["seg-crc32"]) || i >= lines.length)
		throw new Error("Missing or invalid SEAT controls");

	var chunks = [];
	for (i++; i < lines.length; i++) {
		line = lines[i];
		if (!/^[ -\x60]+$/.test(line)) throw new Error("Invalid uuencoded data");
		var length = (line.charCodeAt(0) - 32) & 63;
		if (!length) break;
		if (line.length !== 1 + 4 * Math.ceil(length / 3))
			throw new Error("Incorrect uuencoded line length");
		var data = "";
		for (var j = 1; j < line.length; j += 4) {
			var n = 0;
			for (var k = 0; k < 4; k++) n = (n << 6) | ((line.charCodeAt(j+k) - 32) & 63);
			data += String.fromCharCode(n >> 16, (n >> 8) & 255, n & 255);
		}
		chunks.push(data.slice(0, length));
	}
	var bytes = chunks.join("");
	if (lines[i+1] !== "end" || crc32_calc(bytes) !== parseInt(fields["seg-crc32"], 16))
		throw new Error("Invalid SEAT segment or CRC");
	return {name:fields.file, id:fields["file-id"], crc:parseInt(fields.crc32, 16),
	    number:Number(seg[1]), count:Number(seg[2]), data:bytes};
}

function encodeSeat(from, to, path, directory, limit)
{
	var name = file_getname(path);
	if (!/^[!-~]+@[!-~]+$/.test(from) || !/^[!-~]+@[!-~]+$/.test(to) ||
	    !/^[ -~]{1,245}$/.test(name) || FTS1Bytes.safeFilename(name) !== name ||
	    !(limit >= 1 && limit <= 0x7fffffff && limit === Math.floor(limit)))
		throw new Error("Invalid address, filename or segment size");
	var data = readSeatFile(path);
	var crc = seatCRC(data);
	var id = Date.now() + "." + random(0x7fffffff) + "." + crc;
	var total = Math.max(1, Math.ceil(data.length / limit));
	for (var i = 0; i < total; i++) {
		var bytes = data.substr(i * limit, limit);
		var part = (i+1) + "-" + total;
		var text = ["From: " + from, "To: " + to, "Subject: FTN Mail Transport",
		    "Date: " + new Date().toUTCString(), "Message-ID: <" + id + "." + part + "@" +
		    from.split("@")[1] + ">", "", "Ftn-File: " + name, "Ftn-File-Id: " + id,
		    "Ftn-Crc32: " + crc, "Ftn-Encoding: uuencode", "Ftn-Seg: " + part,
		    "Ftn-Seg-Id: " + id + "." + part, "Ftn-Seg-Crc32: " + seatCRC(bytes),
		    "", "begin 644 " + name, uuencodeSeat(bytes)].join("\r\n");
		writeSeatFile(directory, id + "." + part + ".eml", text);
	}
}

function decodeSeat(directory, paths)
{
	var parts = [], file;
	paths.forEach(function(path) {
		var part = decodeSeatPart(readSeatFile(path));
		if (!file) file = part;
		if (part.count !== paths.length || part.id !== file.id || part.crc !== file.crc ||
		    part.name !== file.name || parts[part.number-1] !== undefined)
			throw new Error("Missing, duplicate or mismatched SEAT parts");
		parts[part.number-1] = part.data;
	});
	var data = parts.join("");
	if (crc32_calc(data) !== file.crc) throw new Error("SEAT whole file CRC mismatch");
	writeSeatFile(directory, file.name, data);
}

if (argv[0] === "encode" && (argv.length === 5 || argv.length === 6))
	encodeSeat(argv[1], argv[2], argv[3], argv[4], argv.length === 6 ? Number(argv[5]) : 32768);
else if (argv[0] === "decode" && argv.length >= 3)
	decodeSeat(argv[1], argv.slice(2));
else throw new Error("Usage: jsexec seat.js encode from to file directory [segment_bytes] or decode directory part.eml [...]");
