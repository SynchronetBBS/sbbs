/* Native SBBSecho spool. Keep the BSO files themselves as the retry queue. */
function FTS1BsoError(code, message)
{
	this.name = "FTS1BsoError";
	this.code = code;
	this.message = message;
}

FTS1BsoError.prototype = new Error();

function FTS1BsoBackend(config, locks, outbox)
{
	this.config = config;
	this.locks = locks || [];
	this.outbox = outbox;
	this.primary = FIDO.parse_addr(system.fido_addr_list[0] || config.mailer.addresses[0]);
	this.events = {};
	this.partial = null;
}

FTS1BsoBackend.prototype.capabilities = function()
{
	var mailer = this.config.mailer;
	return {inbound:fullpath(mailer.inbound), secureInbound:fullpath(mailer.secureInbound),
	    outbound:fullpath(mailer.outbound), defaultZone:this.primary.zone};
};

FTS1BsoBackend.prototype.prefix = function(peer)
{
	var addr = FIDO.parse_addr(peer);
	var root = this.config.mailer.outbound;
	if (this.config.mailer.useDomainRoots && FIDO.FTNDomains.outboundMap[addr.domain])
		root = FIDO.FTNDomains.outboundMap[addr.domain];
	return fullpath(root).replace(/[\\\/]$/, "") + addr.flo_outbound(this.primary.zone);
};

FTS1BsoBackend.prototype.claimOutbound = function(peer, callout, sendRequests, bark)
{
	var prefix = this.prefix(peer);
	var directoryName = prefix.slice(0, -file_getname(prefix).length);
	var busy = new File(prefix + "bsy");
	var claim = {busy:busy, items:[], flows:[]};
	var mailOnly = this.config.echo.mail_only();
	var flavors = callout ? "icdo" : "icdoh";
	var path;
	var i;

	if (!file_isdir(directoryName)) return null;
	// BinkIT holds this exact BSO lock across all transport attempts.
	claim.borrowed = this.locks.some(function(lock) {
		return lock.bsy.is_open && fullpath(lock.bsy.name) === fullpath(busy.name);
	});
	if (!claim.borrowed && !busy.open("wxb"))
		throw new FTS1BsoError("Busy", "Cannot lock " + busy.name);
	try {
		if (!claim.borrowed) {
			busy.writeln("Synchronet fts1mailer");
			busy.flush();
		}
		for (i = 0; i < flavors.length; i++) {
			path = prefix + flavors.charAt(i) + "ut";
			if (file_exists(path) && (!mailOnly || this.config.echo.netmail_packet(path)))
				this.enqueue(claim, path, "^", format("%04x%04x.pkt", random(65536), random(65536)));
		}
		if (mailOnly) return claim;
		for (i = 0; i < flavors.length; i++) {
			path = prefix + (flavors.charAt(i) === "o" ? "f" : flavors.charAt(i)) + "lo";
			if (file_exists(path)) this.readFlow(claim, path);
		}
		if (callout && this.outbox) {
			directory(backslash(this.outbox) + "*").forEach(function(file) {
				if (!file_isdir(file) && !claim.items.some(function(item) {
					return fullpath(item.path) === fullpath(file);
				})) this.enqueue(claim, file, "^", file_getname(file));
			}, this);
		}
		// Only the caller can get a WaZOO response in the return batch.
		path = prefix + "req";
		if (sendRequests && file_exists(path)) {
			if (FTNRequest.canSend(path, this.nodelistEntry, bark))
				this.enqueue(claim, path, "^", file_getname(path));
			else
				log(LOG_INFO, "Leaving unsupported " + (bark ? "Bark" : "WaZOO") +
				    " requests queued for " + peer);
		}
		return claim;
	}
	catch (error) {
		this.releaseClaim(claim, "failed");
		throw error;
	}
};

FTS1BsoBackend.prototype.enqueue = function(claim, path, action, name, flow, offset)
{
	var size = file_size(path);
	if (size < 0 || file_isdir(path)) {
		log(LOG_WARNING, "FTS1 leaving missing attachment queued: " + path);
		return;
	}
	claim.items.push({name:FTS1Bytes.safeFilename(name), path:path, size:size,
	    timestamp:file_date(path), action:action, flow:flow, offset:offset});
};

FTS1BsoBackend.prototype.readFlow = function(claim, path)
{
	var input = new File(path);
	var flow = {path:path, pending:0};
	var lines = /[^\r\n]+/g;
	var match;
	var line;
	var action;
	var filename;

	if (!input.open("rb")) throw new FTS1BsoError("IO", "Cannot read " + path);
	try {
		flow.text = input.read() || "";
		if (flow.text.length !== input.length)
			throw new FTS1BsoError("IO", "Short read from " + path);
	}
	finally { input.close(); }
	claim.flows.push(flow);
	while ((match = lines.exec(flow.text)) !== null) {
		line = match[0];
		if (/^[~!]/.test(line)) continue;
		action = /^[#^@-]/.test(line) ? line.charAt(0) : "";
		filename = line.substr(action.length);
		flow.pending++;
		if (filename)
			this.enqueue(claim, filename, action, file_getname(filename), flow, match.index);
	}
};

// Mark the exact acknowledged line in place, preserving unprocessed lines,
// line endings, and the original file if the transfer fails.
FTS1BsoBackend.prototype.delivered = function(item)
{
	var file;
	var flow = item.flow;
	if (!item.action && !flow) return; // Generated packet or FREQ response
	if (file_size(item.path) !== item.size || file_date(item.path) !== item.timestamp)
		throw new FTS1BsoError("Changed", "Outbound changed: " + item.path);
	if (flow) {
		file = new File(flow.path);
		if (!file.open("r+b")) throw new FTS1BsoError("IO", "Cannot update " + flow.path);
		try {
			if (file.read() !== flow.text)
				throw new FTS1BsoError("Changed", "Flow changed: " + flow.path);
			file.position = item.offset;
			if (!file.write("~") || !file.flush())
				throw new FTS1BsoError("IO", "Cannot mark " + flow.path);
			flow.text = flow.text.slice(0, item.offset) + "~" + flow.text.slice(item.offset + 1);
			flow.pending--;
		}
		finally { file.close(); }
	}
	if (item.action === "#") {
		file = new File(item.path);
		if (!file.open("wb")) throw new FTS1BsoError("IO", "Cannot truncate " + item.path);
		file.close();
	}
	else if ((item.action === "^" || item.action === "-") && !file_remove(item.path))
		throw new FTS1BsoError("IO", "Cannot remove " + item.path);
};

FTS1BsoBackend.prototype.releaseClaim = function(claim, outcome)
{
	try {
		claim.flows.forEach(function(flow) {
			if (flow.pending || outcome !== "delivered") return;
			var file = new File(flow.path);
			if (!file.open("rb")) return;
			var unchanged = (file.read() || "") === flow.text;
			file.close();
			if (unchanged && !file_remove(flow.path))
				throw new FTS1BsoError("IO", "Cannot remove " + flow.path);
		});
	}
	finally {
		if (!claim.borrowed) {
			claim.busy.close();
			if (!file_remove(claim.busy.name))
				log(LOG_ERROR, "FTS1 cannot remove " + claim.busy.name);
		}
	}
};

// Save complete blocks only for authenticated SEAlink peers. RESYNC
// identifies a file by peer, name, length and timestamp, not by contents.
FTS1BsoBackend.prototype.seaRecovery = function(peer, options)
{
	var dir = backslash(this.config.mailer.stateDir) + "sealink/";
	var saved;
	var prefix;
	var output;
	var size;
	options.resume = function(meta) {
		if (!meta.timestamp || meta.size <= 128 || !mkpath(dir)) return 1;
		var name = FTS1Bytes.safeFilename(meta.name);
		if (name !== meta.name) throw new FTS1BsoError("Name", "Invalid restart filename");
		var path = dir + encodeURIComponent(peer) + "-" + meta.size + "-" + meta.timestamp +
		    "-" + encodeURIComponent(name) + ".part";
		var file = new File(path);
		if (!file.open(file.exists ? "r+b" : "w+xb"))
			throw new FTS1BsoError("Busy", "Cannot reserve " + path);
		saved = file;
		size = meta.size;
		// Always replay the last block if the transfer failed at EOT.
		var count = Math.floor(Math.min(size - 1, file.length) / 128);
		if (count > 0) {
			prefix = file.read(count * 128);
			if (!prefix || prefix.length !== count * 128)
				throw new FTS1BsoError("IO", "Short read of " + path);
		}
		return count + 1;
	};
	options.prefix = function() { return prefix; };
	options.started = function(data) { output = data; };
	return function(complete) {
		if (!saved) return;
		try {
			if (!complete && output) {
				var bytes = Math.floor(Math.min(size - 1, output.length) / 128) * 128;
				var start = prefix ? prefix.length : 0;
				if (bytes > start) {
					saved.position = start;
					if (!saved.write(FTS1Bytes.string(output.slice(start, bytes))) || !saved.flush())
						log(LOG_WARNING, "Cannot save SEAlink restart data " + saved.name);
				}
			}
		} finally { saved.close(); }
		if ((complete || !file_size(saved.name)) && !file_remove(saved.name))
			log(LOG_WARNING, "Cannot remove SEAlink restart data " + saved.name);
	};
};

// Stage beside the destination so SBBSecho never sees a partial packet.
FTS1BsoBackend.prototype.begin = function(metadata, secure)
{
	var directoryName = backslash(secure ? this.config.mailer.secureInbound :
	    this.config.mailer.inbound);
	var name = FTS1Bytes.safeFilename(metadata.name);
	var restricted = this.config.echo.mail_only();
	if (restricted && !/\.pkt$/i.test(name))
		throw new FTS1BsoError("Deferred", "Only packets accepted during MailOnlyUTC");
	var path;
	var file;
	var n;
	if (!mkpath(directoryName))
		throw new FTS1BsoError("IO", "Cannot create " + directoryName);
	if (/\.part$/i.test(name)) throw new FTS1BsoError("Name", "Reserved transfer suffix");
	for (n = 0; n < 10000; n++) {
		path = directoryName + (n ? n + "-" : "") + name;
		if (file_exists(path)) continue;
		file = new File(path + ".part");
		if (file.open("wxb")) {
			this.partial = {verify:restricted && this.config.echo.verify_mail_only,
			    output:file, path:path, wireName:name, name:file_getname(path),
			    timestamp:metadata.timestamp, size:metadata.size};
			return this.partial;
		}
		if (!file_exists(file.name)) break;
	}
	throw new FTS1BsoError("IO", "Cannot stage " + name);
};

FTS1BsoBackend.prototype.write = function(target, data)
{
	if (!target.output.write(FTS1Bytes.string(data)))
		throw new FTS1BsoError("IO", "Cannot write " + target.path);
};

FTS1BsoBackend.prototype.finish = function(target)
{
	var file = target.output;
	if (!file.flush() || file.length !== target.size)
		throw new FTS1BsoError("IO", "Incomplete inbound " + target.path);
	file.close();
	if (target.verify && !this.config.echo.netmail_packet(file.name, true))
		throw new FTS1BsoError("Deferred", "Non-netmail packet during MailOnlyUTC");
	if (target.timestamp) file_utime(file.name, time(), target.timestamp);
	if (file_exists(target.path) || !file_rename(file.name, target.path))
		throw new FTS1BsoError("IO", "Cannot install " + target.path);
	this.partial = null;
	delete target.output;
	if (/\.(pkt|su.|mo.|tu.|we.|th.|fr.|sa.)$/i.test(target.name))
		this.events["fidoin.now"] = true;
	if (/\.tic$/i.test(target.name)) this.events["tickit.now"] = true;
	return target;
};

FTS1BsoBackend.prototype.close = function()
{
	if (this.partial) {
		this.partial.output.close();
		file_remove(this.partial.output.name);
		this.partial = null;
	}
	Object.keys(this.events).forEach(function(name) {
		if (!file_touch(system.data_dir + name))
			log(LOG_ERROR, "FTS1 cannot signal " + name);
	});
};
