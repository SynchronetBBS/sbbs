// FidoNet NODEDIFF. Work with byte strings so high-bit characters survive
// verbatim. The CRC covers CRLFs but excludes the header and DOS EOF.
function applyNodeDiff(base, diff)
{
	function records(data) {
		data = data.replace(/\x1a$/, "").replace(/\r\n/g, "\n");
		if (/[\0\r\x1a]/.test(data) || data.slice(-1) !== "\n")
			throw new Error("Invalid or incomplete NODELIST or NODEDIFF records");
		return data.slice(0, -1).split("\n");
	}

	function verify(lines, which) {
		var header = /^;A .* : (\d{5})$/.exec(lines[0]);
		if (!header || lines.length < 2)
			throw new Error("Missing " + which + " nodelist header or body");
		var body = lines.slice(1).join("\r\n") + "\r\n";
		if (crc16_calc(body) !== Number(header[1]))
			throw new Error(which + " nodelist CRC mismatch");
		return lines[0] + "\r\n" + body + "\x1a";
	}

	var old = records(base);
	var edits = records(diff);
	if (old[0] !== edits[0])
		throw new Error("NODEDIFF requires a different base edition");
	verify(old, "Base");

	// The identification line is also the first line of the input to
	// the edit script. Only the copy in the difference file is skipped.
	var output = [];
	var pos = 0;
	var i = 1;
	while (i < edits.length) {
		var command = /^([ACD])(\d+)$/.exec(edits[i++]);
		if (!command || Number(command[2]) === 0)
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
	return verify(output, "Updated");
}

function installNodeDiff(ctx, domain, path)
{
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
		var updated = applyNodeDiff(read(target), read(path));
		if (!stage.write(updated) || !stage.flush() || stage.length !== updated.length)
			throw new Error("Cannot write " + stage.name);
		stage.close();
		var list = ctx.FIDO.parse_nodelist(stage.name, false, domain, true);
		if (!Object.keys(list.entries).length)
			throw new Error("No nodelist entries in " + stage.name);
		if (!file_rename(stage.name, target, true))
			throw new Error("Cannot replace " + target);
		installed = true;
		log(LOG_INFO, "Applied NODEDIFF to " + target + ": " + updated.split("\r\n", 1)[0]);
	} finally {
		if (stage.is_open) stage.close();
		if (!installed && !file_remove(stage.name))
			log(LOG_ERR, "Cannot remove " + stage.name);
	}
}

0;
