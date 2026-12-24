// Policy 4.07 section 2.1.7. Only the sysop can confirm the routing
// agreement, point of entry and permanent failure. Never run on a timer.
load("fts1/bytes.js");
load("fts1/convert.js");
load("fido.js");

function returnNetmail(path, entry, reason)
{
	if (!/\.msg$/i.test(path) || !/^\d+:\d+\/\d+$/.test(entry) ||
	    !/^[ -~]{1,240}$/.test(reason) || !/\S/.test(reason))
		throw new Error('Usage: jsexec return-netmail.js stored.msg zone:net/node "Reason for non-delivery"');
	var file = new File(path);
	if (!file.open("rb")) throw new Error("Cannot open " + path);
	var raw;
	try {
		if (file.length <= 191 || file.length > 1024 * 1024)
			throw new Error("Invalid stored message length");
		raw = file.read(file.length);
		if (!raw || raw.length !== file.length || raw.indexOf("\0", 190) !== raw.length - 1)
			throw new Error("Incomplete stored message");
	} finally { file.close(); }

	// fmsghdr_t (fidodefs.h), with addresses already resolved by SBBSecho.
	function word(n) { return raw.charCodeAt(n) | (raw.charCodeAt(n + 1) << 8); }
	function field(start, size) {
		var text = raw.substr(start, size);
		if (text.indexOf("\0") < 0) throw new Error("Invalid stored header");
		return text.split("\0")[0].replace(/[\x00-\x1f\x7f]/g, " ");
	}
	var origin = word(178) + ":" + word(172) + "/" + word(168);
	var dest = word(176) + ":" + word(174) + "/" + word(166);
	var body = raw.slice(190, -1);
	var subject = field(72, 72);
	// Received, sent, attach, local, requests and return receipts are
	// deliberately outside the scope of this operation.
	if (origin !== entry || !word(178) || !word(176) || !word(172) || !word(174) ||
	    word(182) || word(186) & 0xa91c || /^AREA:/i.test(body) ||
	    /^Undeliverable NetMail/i.test(subject) || /(^|\r)\x01FLAGS .*\bNORET\b/i.test(body))
		throw new Error("Not eligible for return to " + entry);
	var local = system.fido_addr_list.map(function(addr) { return String(addr).split("@")[0]; });
	if (local.indexOf(origin) >= 0 || local.indexOf(dest + (word(180) ? "." + word(180) : "")) >= 0)
		throw new Error("Local mail is not transit mail");
	var source = local.filter(function(addr) {
		return addr.split(":")[0] === String(word(178)) && addr.indexOf(".") < 0;
	})[0];
	if (!source) throw new Error("No local node in the originating zone");
	var addr = FIDO.parse_addr(source);
	if (addr.domain !== "fidonet" || FIDO.parse_addr(dest).domain !== "fidonet")
		throw new Error("Only intra-FidoNet transit mail is supported");
	body.split("\r").forEach(function(line) {
		if (/^\x01INTL /i.test(line) && line !== "\x01INTL " + dest + " " + origin)
			throw new Error("Conflicting INTL addresses");
		if (/^\x01FMPT /i.test(line)) throw new Error("Review point mail manually");
	});

	// Quote all original controls so they cannot reroute the return or
	// turn it into a file request. Never include a packet password.
	var text = "\x01INTL " + origin + " " + source + "\r\x01TZUTC: 0000\r" +
	    "Unable to forward your node's NetMail to " + dest + (word(180) ? "." + word(180) : "") +
	    ".\r" + reason + "\r\r> From: " + field(0, 36) + " (" + origin + ")\r> To: " +
	    field(36, 36) + "\r> Subject: " + subject + "\r> Date: " + field(144, 20) + "\r> " +
	    body.replace(/\r\n?|\n/g, "\r> ").replace(/[\x01-\x0c\x0e-\x1f\x7f]/g, "?") + "\r\0";
	function fixed(value, length) {
		while (value.length < length) value += "\0";
		return value;
	}
	var data = fixed("Synchronet", 36) + fixed("Sysop", 36) + fixed("Undeliverable NetMail", 72) +
	    fixed(FTS1Legacy.formatDate(time(), 0), 20);
	[0, word(168), addr.node, 0, addr.net, word(172), word(178), addr.zone, 0, 0, 0,
	    0x181, 0].forEach(function(value) { data += FTS1Bytes.string(FTS1Bytes.u16le(value)); });
	data += text;

	// Keep the original out of the packer's glob and refuse to overwrite
	// an earlier backup. Run with SBBSecho packing stopped.
	var backup = path + ".unforwarded";
	var installed = false;
	var stage = new File(path + ".new");
	if (!stage.open("wxb")) throw new Error("Cannot reserve " + stage.name);
	try {
		if (!stage.write(data) || !stage.flush() || stage.length !== data.length)
			throw new Error("Cannot stage the return");
		stage.close();
		var saved = new File(backup);
		if (!saved.open("wxb")) throw new Error("Cannot reserve " + backup);
		try {
			if (!saved.write(raw) || !saved.flush() || saved.length !== raw.length)
				throw new Error("Failed to back up original");
		} finally { saved.close(); }
		if (!file_rename(stage.name, path, true))
			throw new Error("Could not install return, original retained");
		installed = true;
	} finally {
		if (stage.is_open) stage.close();
		if (!installed) file_remove(stage.name);
	}
	print("Queued private return to Sysop at " + origin + ". Original saved in " + backup);
}

if (argv.length !== 3) throw new Error('Usage: jsexec return-netmail.js stored.msg zone:net/node "Reason for non-delivery"');
returnNetmail(argv[0], argv[1], argv[2]);
