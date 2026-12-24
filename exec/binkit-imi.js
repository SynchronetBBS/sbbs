/* Optional SMTP mail processor for FTS-5001 IMI. See docs/fts1mailer.md.
 * The SMTP envelope is a routing hint, never proof of a node's identity. */
"use strict";

function imiError(message)
{
	var file = new File(processing_error_filename);
	if (!file.open("w")) throw new Error("Cannot open SMTP error file");
	try {
		if (!file.writeln(message)) throw new Error("Cannot write SMTP error");
	}
	finally { file.close(); }
}

function imiReject(reason)
{
	throw {smtp:"550 " + reason};
}

function imiEnvelope(local)
{
	if (!fts1Mailbox(local)) throw new Error("Missing or invalid IMIAddress");
	var name = local.split("@")[0];
	if (!system.trashcan("name", name) || system.matchuser(name) ||
	    system.alias(name) !== name || system.alias(local) !== local)
		throw new Error("Reserve an unused IMIAddress in text/name.can");

	var file = new File(recipient_list_filename);
	if (!file.open("r")) throw new Error("Cannot read SMTP recipients");
	try {
		var recipients = file.iniGetAllObjects("number");
		if (recipients.length !== 1 || String(recipients[0].To).toLowerCase() !== local.toLowerCase())
			imiReject("IMI requires a single dedicated recipient");
	}
	finally { file.close(); }

	// The JS global object can span multiple messages in one connection.
	// mailcmdstr expands %r afresh for each SMTP transaction.
	if (argv.length !== 1) throw new Error("Configure binkit-imi.js %r in mailproc.ini");
	var sender = argv[0].replace(/^<([^<>]+)>$/, "$1").toLowerCase();
	var domains = FIDO.FTNDomains.nodeListFN;
	var available = false;
	var listed = fts1Mailbox(sender) && sender !== local.toLowerCase() &&
	    Object.keys(domains).some(function(domain) {
			if (!domains[domain] || !file_exists(domains[domain])) return false;
			var list = FIDO.parse_nodelist(domains[domain], false, domain, true);
			available = true;
			return Object.keys(list.entries).some(function(key) {
				var address = fts1ImiAddress(list.entries[key]);
				return address && address.toLowerCase() === sender;
			});
		});
	if (!listed) {
		if (!available && fts1Mailbox(sender) && sender !== local.toLowerCase())
			throw new Error("No IMI nodelist available");
		imiReject("Unlisted IMI sender");
	}
}

// Read just the EmailPKT multipart profile. Compare delimiters literally,
// stream Base64 into a temporary file, and commit only at the final delimiter.
function imiReceive(file, backend)
{
	function line() {
		var s = file.readln(1024);
		if (typeof s !== "string" || s.length >= 1023)
			imiReject("Truncated IMI message or overlong line");
		return s.replace(/[ \t]+$/, "");
	}
	function headers() {
		var fields = {}, last, size = 0, s;
		while ((s = line()) !== "") {
			size += s.length;
			if (size > 65536) imiReject("IMI headers too large");
			if (/^[ \t]/.test(s)) {
				if (last) fields[last] += " " + s.trim();
				continue;
			}
			last = null;
			var m = /^(Content-Type|Content-Disposition|Content-Transfer-Encoding):\s*(.*)$/i.exec(s);
			if (m) {
				last = m[1].toLowerCase();
				if (fields[last] !== undefined) imiReject("Duplicate IMI header");
				fields[last] = m[2];
			}
		}
		return fields;
	}
	function parameter(header, key) {
		var parts = (header || "").split(";"), value;
		for (var i = 1; i < parts.length; ++i) {
			var eq = parts[i].indexOf("=");
			if (eq < 0 || parts[i].slice(0, eq).trim().toLowerCase() !== key) continue;
			if (value !== undefined) imiReject("Duplicate IMI parameter");
			value = parts[i].slice(eq + 1).trim().replace(/^"([^"]*)"$/, "$1");
		}
		return value;
	}
	if (file.length > 12 * 1024 * 1024) imiReject("IMI message too large");
	var type = headers()["content-type"] || "";
	var boundary = parameter(type, "boundary");
	if (!/^multipart\/mixed\s*;/i.test(type) || !boundary || !/^[!-~]{1,70}$/.test(boundary))
		imiReject("Expected multipart/mixed IMI message");
	var marker = "--" + boundary;
	function part(callback) {
		for (;;) {
			var s = line();
			if (s === marker) return true;
			if (s === marker + "--") return false;
			if (callback) callback(s);
		}
	}
	if (!part()) imiReject("Empty IMI message");
	var fields = headers();
	if (/^text\/plain\s*(;|$)/i.test(fields["content-type"]) &&
	    !fields["content-disposition"] && !parameter(fields["content-type"], "name")) {
		if (!part()) imiReject("Missing IMI attachment");
		fields = headers();
	}
	type = fields["content-type"] || "";
	if (!/^application\/octet-stream\s*(;|$)/i.test(type) ||
	    !/^base64$/i.test(fields["content-transfer-encoding"]))
		imiReject("Expected a Base64 IMI attachment");
	var name = parameter(fields["content-disposition"], "filename");
	var alternate = parameter(type, "name");
	if ((!name && !alternate) || (name && alternate && name !== alternate))
		imiReject("Missing or conflicting IMI filenames");
	try { name = fts1ImiFilename(name || alternate); }
	catch (e) { imiReject("Invalid IMI filename"); }

	var target = backend.begin({name:name, size:0}, false);
	var encoded = "", padded = false;
	function flush(length) {
		if (!length) return;
		var chunk = encoded.slice(0, length);
		var data = base64_decode(chunk);
		if (!data || base64_encode(data) !== chunk) imiReject("Invalid IMI Base64");
		target.size += data.length;
		if (target.size > IMI_MAX_BYTES) imiReject("IMI attachment too large");
		if (!target.output.write(data)) throw new Error("IMI write failed");
		encoded = encoded.slice(length);
	}
	if (part(function(s) {
		if (!/^[a-z0-9+/]*={0,2}$/i.test(s) || (s && padded))
			imiReject("Invalid IMI Base64");
		encoded += s;
		if (/=/.test(s)) padded = true;
		if (encoded.length >= 16384) flush(16384);
	})) imiReject("Expected only one IMI attachment");
	flush(encoded.length);
	backend.finish(target);
}

function imiProcess()
{
	require("fidocfg.js", "BinkITCfg");
	require("fts1/routes.js", "fts1ImiAddress");
	require("fts1/imi.js", "fts1ImiFilename");
	require("fts1/bytes.js", "FTS1Bytes");
	require("fts1/bso.js", "FTS1BsoBackend");
	imiEnvelope(new BinkITCfg().imiAddress);
	var echo = new SBBSEchoCfg();
	if (!echo.inbound || !echo.secure_inbound ||
	    fullpath(echo.inbound).toLowerCase() === fullpath(echo.secure_inbound).toLowerCase())
		throw new Error("IMI requires separate nonsecure and secure inbound directories");
	var backend = new FTS1BsoBackend({echo:echo, mailer:{inbound:echo.inbound,
	    secureInbound:echo.secure_inbound, addresses:system.fido_addr_list}});
	var file = new File(message_text_filename);
	if (!file.open("rb")) throw new Error("Cannot open SMTP message");
	try { imiReceive(file, backend); }
	finally {
		file.close();
		backend.close();
	}
}

// PassThru=false consumes the message even if the script terminates early.
imiError("451 IMI processing unavailable, please retry later");
try {
	imiProcess();
	if (!file_remove(processing_error_filename)) throw new Error("Cannot clear SMTP error");
}
catch (error) {
	if (error.smtp) imiError(error.smtp);
	else log(LOG_WARNING, "BinkIT IMI: " + error);
}
