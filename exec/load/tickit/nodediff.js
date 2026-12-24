// FidoNet NODEDIFF. Work with byte strings so high-bit characters survive
// verbatim. The CRC covers CRLFs but excludes the header and DOS EOF.
require("fido.js", "FIDO");

function nodelistRecords(data)
{
	data = data.replace(/\x1a$/, "").replace(/\r\n/g, "\n");
	if (/[\0\r\x1a]/.test(data) || data.slice(-1) !== "\n")
		throw new Error("Invalid or incomplete NODELIST or NODEDIFF records");
	return data.slice(0, -1).split("\n");
}

function verifyNodelist(lines, which, previous)
{
	var header = FIDO.nodelist_header(lines[0]);
	if (!header || lines.length < 2)
		throw new Error("Missing " + which + " nodelist header or body");
	var body = lines.slice(1).join("\r\n") + "\r\n";
	if (crc16_calc(body) !== header.crc)
		throw new Error(which + " nodelist CRC mismatch");
	if (previous) {
		// Without a year, interpret the new issue as the nearest edition
		// on either side of the old one, including New Year's rollover.
		var days = header.daynum - previous.daynum;
		if (header.year && previous.year)
			days = Date.UTC(header.year, 0, header.daynum) - Date.UTC(previous.year, 0, previous.daynum);
		else if (Math.abs(days) > 183)
			days = -days;
		if (days < 0)
			throw new Error("Older nodelist edition");
	}
	return lines[0] + "\r\n" + body + "\x1a";
}

function applyNodeDiff(base, diff)
{
	var old = nodelistRecords(base);
	var edits = nodelistRecords(diff);
	if (old[0] !== edits[0])
		throw new Error("NODEDIFF requires a different base edition");
	verifyNodelist(old, "Base");

	// The identification line is also the first line of the input to
	// the edit script. Only the copy in the difference file is skipped.
	var output = [];
	var pos = 0;
	var i = 1;
	while (i < edits.length) {
		var command = /^([ACD])(\d+)$/.exec(edits[i++]);
		if (!command || Number(command[2]) === 0 || Number(command[2]) > 32767)
			throw new Error("Invalid NODEDIFF command on line " + i);
		var count = Number(command[2]);
		if (command[1] === "A") {
			if (count > edits.length - i)
				throw new Error("Truncated NODEDIFF addition on line " + i);
			while (count--) output.push(edits[i++]);
		} else {
			if (count > old.length - pos)
				throw new Error("NODEDIFF exceeds base on line " + i);
			if (command[1] === "D")
				pos += count;
			else
				while (count--) output.push(old[pos++]);
		}
	}
	if (pos !== old.length)
		throw new Error("NODEDIFF did not consume the entire base");
	if (output[0] === old[0])
		throw new Error("NODEDIFF did not change the edition");
	return verifyNodelist(output, "Updated", FIDO.nodelist_header(old[0]));
}

function installNodelist(ctx, cfg, path)
{
	var domain = cfg.domain;
	function read(path) {
		var file = new File(path);
		if (!file.open("rb"))
			throw new Error("Cannot open " + path);
		try {
			var size = file.length;
			if (!size || size > 16 * 1024 * 1024)
				throw new Error("Invalid nodelist or difference file size for " + path);
			var bytes = file.read(size);
			if (!bytes || bytes.length !== size)
				throw new Error("Short read from " + path);
			return bytes;
		} finally { file.close(); }
	}

	// Reserve the staging file before reading the base. Another TickIT
	// instance must not apply a second diff against the same edition.
	var target = ctx.FIDO.FTNDomains.nodeListFN[domain];
	var stage = new File(target + ".new");
	if (!stage.open("wxb"))
		throw new Error("Cannot reserve " + stage.name);
	var installed = false;
	try {
		var updated = read(path);
		if (cfg.nodediff)
			updated = applyNodeDiff(read(target), updated);
		else if (cfg.verify || (cfg.source && FIDO.nodelist_header(updated.split("\n", 1)[0]))) {
			var previous = file_size(target) > 0 ? FIDO.nodelist_header(read(target).split("\n", 1)[0]) : null;
			updated = verifyNodelist(nodelistRecords(updated), "Incoming", previous);
		}
		if (!stage.write(updated) || !stage.flush() || stage.length !== updated.length)
			throw new Error("Cannot write " + stage.name);
		stage.close();
		if (cfg.source || cfg.verify) {
			var list = ctx.FIDO.parse_nodelist(stage.name, false, domain, true);
			if (!Object.keys(list.entries).length)
				throw new Error("No nodelist entries in " + stage.name);
		}
		if (!file_rename(stage.name, target, true))
			throw new Error("Cannot replace " + target);
		installed = true;
		log(LOG_INFO, (cfg.nodediff ? "Applied NODEDIFF to " : "Installed nodelist ") + target);
	} finally {
		if (stage.is_open) stage.close();
		if (!installed && !file_remove(stage.name))
			log(LOG_ERR, "Cannot remove " + stage.name);
	}
}

0;
