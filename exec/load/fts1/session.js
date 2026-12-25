/* FTS-0001/EMSI/YooHoo session orchestration with the SBBSecho spool. */

function FTS1SessionError(message)
	{
	this.name = "FTS1SessionError";
	this.message = message;
	}

FTS1SessionError.prototype = new Error();

function FTS1Session(stream, config, backend, callout)
	{
	this.stream = stream;
	this.config = config;
	this.backend = backend;
	this.callout = callout === true;
	this.timeout = config.mailer.timeout;
	this.remote = null;
	this.remoteAddress = null;
	this.node = null;
	this.protected = false;
	this.protocol = null;
	this.mode = null;
	this.receivedFiles = [];
	this.sentFiles = [];
	this.processedFiles = 0;
	this.pendingResponses = [];
	this.sealink = new FTS1SeaLink({timeout:this.timeout, recovery:true,
	    overdrive:config.mailer.overdrive !== false, program:"Synchronet FTS1"});
	this.raw = new FTS1RawIfcico({timeout:this.timeout});
	}

FTS1Session.prototype.acceptRequests = function()
	{
	return !this.config.echo.mail_only() &&
	    (this.node ? this.node.allowFreq : this.config.mailer.allowUnknownFreq);
	};

FTS1Session.prototype.localInfo = function(password, selected)
	{
	var source = this.config.mailer;
	return {
		addresses:source.addresses.slice(0), systemName:source.systemName,
		location:source.location, sysop:source.sysop, phone:source.phone,
		flags:source.flags, productCode:0, version:"0.1",
		password:password || "", acceptRequests:this.acceptRequests(),
		protocols:this.serial ? ["SLK"] : ["TCP", "SLK"], selectedProtocol:selected
	};
	};

FTS1Session.prototype.findNode = function(addresses)
	{
	var address;
	var i;
	this.node = null;
	this.protected = false;
	for (i = 0; i < addresses.length; i++) {
		address = this.config.nodeAddress(addresses[i]);
		if (address && (!this.callout || address === this.remoteAddress)) {
			this.remoteAddress = address;
			this.node = this.config.nodes[address];
			return this.node;
		}
	}
	if (this.callout)
		throw new FTS1SessionError("Answer did not identify as " + this.remoteAddress);
	if (!addresses.length) throw new FTS1SessionError("Missing remote address");
	this.remoteAddress = fts1NormalizeAddress(addresses[0]);
	return null;
	};

FTS1Session.prototype.authenticate = function(remote)
	{
	var node = this.findNode(remote.addresses || [remote.address]);
	var received = String(remote.password || "");

	if (node) {
		if (received.toLowerCase() !== node.password.toLowerCase())
			throw new FTS1SessionError("Session password mismatch for " +
			    this.remoteAddress);
		this.protected = !!node.password;
	}
	else {
		if (!this.config.mailer.allowUnknown)
			throw new FTS1SessionError("Unknown FTN peer is not permitted");
		this.protected = false;
	}
	return this.protected;
	};

FTS1Session.prototype.scan = function(markers, timeout)
	{
	var window = "";
	var byte;
	var marker;
	var started = time();
	var i;

	while (time() - started < timeout) {
		byte = this.stream.readByte(Math.max(1, timeout - (time() - started)));
		window = (window + String.fromCharCode(byte & 0xff)).slice(-32);
		for (i = 0; i < markers.length; i++) {
			marker = markers[i];
			if (typeof marker.value === "number") {
				if (byte === marker.value) return marker.name;
			}
			else if (window.substr(-marker.value.length) === marker.value)
				return marker.name;
		}
	}
	throw new FTS1SessionError("Handshake timeout");
	};

FTS1Session.prototype.chooseEmsiProtocol = function(remote)
	{
	var i;
	for (i = 0; i < remote.compatibility.length; i++) {
		if (!this.serial && remote.compatibility[i] === "TCP") return "TCP";
		if (remote.compatibility[i] === "SLK") return "SLK";
	}
	return null;
	};

FTS1Session.prototype.negotiateInbound = function()
	{
	var detected;
	var selected;
	var password;

	if (!this.greeted)
		this.stream.write(FTS1Bytes.array("Synchronet FTS1 mailer\r\n" +
		    FTS1Emsi.sequences.REQ));
	while (true) {
		detected = this.scan([
			{name:"emsi-inq", value:"**EMSI_INQ"},
			{name:"emsi-dat", value:"**EMSI_DAT"},
			{name:"yoohoo", value:FTS1YooHoo.YOOHOO},
			{name:"fts1", value:FTS1YooHoo.TSYNC}
		], this.timeout);
		if (detected === "emsi-inq") {
			this.stream.write(FTS1Bytes.array(FTS1Emsi.sequences.REQ));
			continue;
		}
		if (detected === "emsi-dat") {
			this.stream.unread(FTS1Bytes.array("**EMSI_DAT"));
			this.remote = FTS1Emsi.receiveData(this.stream, this.timeout);
			this.authenticate(this.remote);
			selected = this.chooseEmsiProtocol(this.remote);
			if (!selected)
				throw new FTS1SessionError("No common EMSI transfer protocol");
			password = this.node ? this.node.password : "";
			FTS1Emsi.sendData(this.stream, this.localInfo(password, selected),
			    true, this.timeout);
			if (selected === "SLK") {
				// EMSI sends ACK twice. SEAlink interprets leftover bytes
				// as damaged blocks and sends spurious retries.
				var extra = this.stream.read(1, 1);
				if (extra[0] === 42)
					extra = extra.concat(this.stream.readExact(FTS1Emsi.sequences.ACK.length - 1, this.timeout));
				if (FTS1Bytes.string(extra) !== FTS1Emsi.sequences.ACK)
					this.stream.unread(extra);
			}
			this.protocol = selected;
			this.mode = "emsi";
			return;
		}
		if (detected === "yoohoo") {
			this.remote = FTS1YooHoo.receive(this.stream, this.timeout, true);
			this.remote.addresses = [this.remote.address];
			this.authenticate(this.remote);
			password = this.node ? this.node.password : "";
			if (this.scan([{name:"enq", value:FTS1YooHoo.ENQ}], this.timeout) !==
			    "enq")
				throw new FTS1SessionError("YooHoo caller did not request 2U2 hello");
			FTS1YooHoo.send(this.stream, this.localInfo(password), this.timeout);
			if (!this.remote.dietIfna)
				throw new FTS1SessionError("No supported YooHoo capability");
			this.protocol = "SLK";
			this.mode = "yoohoo";
			return;
		}
		this.protocol = "FTS1";
		this.mode = "fts1";
		return;
	}
	};

// FTS-0001 S2-S4. A 'C' in a BBS banner is not an XMODEM poll.
// Socket.recv uses whole seconds, so allow a full second of silence.
FTS1Session.prototype.classicWakeup = function()
	{
	var limit = Math.min(this.timeout, 30) * 1000;
	var end = Date.now() + limit;
	var input;
	mswait(1000);
	do {
		this.stream.write([13, 32, 13, 32]);
		input = this.stream.read(256, 1);
		if (input.indexOf(13) !== -1) break;
		if (Date.now() >= end)
			throw new FTS1SessionError("No classic mailer sign-on");
	} while (!js.terminated);

	end = Date.now() + Math.min(this.timeout, 60) * 1000;
	while (this.stream.read(256, 1).length) {
		if (Date.now() >= end || js.terminated)
			throw new FTS1SessionError("Line did not clear after sign-on");
	}
	return this.classicSync();
	};

FTS1Session.prototype.classicSync = function()
	{
	var end = Date.now() + Math.min(this.timeout, 30) * 1000;
	do {
		this.stream.write([FTS1YooHoo.TSYNC]);
		try {
			return this.scan([
				{name:"fts1-crc", value:FTS1SeaLink.CRC},
				{name:"fts1-nak", value:FTS1SeaLink.NAK}
			], 2);
		} catch (error) {
			if (this.stream.socket && !this.stream.socket.is_connected) throw error;
		}
	} while (Date.now() < end && !js.terminated);
	throw new FTS1SessionError("No response to TSYNC");
	};

FTS1Session.prototype.negotiateCallout = function(address)
	{
	var detected;
	var password;
	var selected;

	this.remoteAddress = this.config.nodeAddress(address);
	this.node = this.config.nodes[this.remoteAddress];
	if (!this.node)
		throw new FTS1SessionError("Callout node is not configured: " + address);
	password = this.node.password;
	if (this.node.protocol === "fts1") {
		detected = this.classicWakeup();
	}
	else if (this.node.protocol === "yoohoo") {
		this.stream.write([FTS1YooHoo.YOOHOO, FTS1YooHoo.TSYNC]);
		detected = this.scan([{name:"yoohoo", value:FTS1YooHoo.ENQ}],
		    this.timeout);
	}
	else {
		this.stream.write(FTS1Bytes.array(FTS1Emsi.sequences.INQ));
		if (this.node.protocol === "emsi")
			detected = this.scan([{name:"emsi", value:"**EMSI_REQ"}], this.timeout);
		else {
			var markers = [
				{name:"emsi", value:"**EMSI_REQ"},
				{name:"yoohoo", value:FTS1YooHoo.ENQ},
				{name:"fts1-crc", value:FTS1SeaLink.CRC},
				{name:"fts1-nak", value:FTS1SeaLink.NAK}
			];
			try { detected = this.scan(markers, Math.min(10, this.timeout)); }
			catch (error) {
				this.stream.write([FTS1YooHoo.YOOHOO, FTS1YooHoo.TSYNC]);
				detected = this.scan(markers, Math.min(10, this.timeout));
			}
		}
	}
	if (detected === "emsi") {
		FTS1Emsi.sendData(this.stream, this.localInfo(password), false,
		    this.timeout);
		this.remote = FTS1Emsi.receiveData(this.stream, this.timeout);
		this.authenticate(this.remote);
		selected = this.chooseEmsiProtocol(this.remote);
		if (!selected) throw new FTS1SessionError("No common EMSI protocol");
		this.protocol = selected;
		this.mode = "emsi";
		return;
	}
	if (detected === "yoohoo") {
		FTS1YooHoo.send(this.stream, this.localInfo(password), this.timeout);
		this.remote = FTS1YooHoo.receive(this.stream, this.timeout, false);
		this.remote.addresses = [this.remote.address];
		this.authenticate(this.remote);
		this.protocol = "SLK";
		this.mode = "yoohoo";
		return;
	}
	if (this.node.protocol !== "fts1")
		throw new FTS1SessionError("Classic send-first pickup requires explicit Protocol=fts1");
	this.stream.unread([detected === "fts1-crc" ? FTS1SeaLink.CRC :
	    FTS1SeaLink.NAK]);
	this.protocol = "FTS1";
	this.mode = "fts1";
	};

FTS1Session.prototype.claimOutbound = function()
	{
	// Classic FTS-0001 sends first, before the called system identifies
	// itself. Only an explicitly configured classic call may do this.
	var sendFirst = this.callout && this.mode === "fts1" && this.node &&
	    this.node.protocol === "fts1";
	// A passwordless BinkIT call may only send to its identified target.
	var publicCall = this.callout && this.node && this.node.publicCall &&
	    this.remote && this.mode !== "fts1";
	if (!this.remoteAddress || !(this.protected || sendFirst || publicCall)) return null;
	var sendRequests = this.callout && this.remote && (this.mode === "emsi" ?
	    this.remote.compatibility.indexOf("NRQ") < 0 : this.remote.acceptRequests);
	var bark = sendFirst && this.node.barkRequests;
	var claim = this.backend.claimOutbound(this.remoteAddress, this.callout, sendRequests || bark, bark);
	if (claim && bark && claim.items.length) {
		// The BSO request is last. Never send it as a classic attachment.
		var last = claim.items[claim.items.length - 1];
		if (!last.flow && last.path === this.backend.prefix(this.remoteAddress) + "req")
			claim.bark = claim.items.pop();
	}
	return claim;
	};

FTS1Session.prototype.readFile = function(path)
	{
	var file = new File(path);
	var value;
	if (!file.open("rb"))
		throw new FTS1SessionError("Unable to read outbound file " + path);
	try {
		value = FTS1Bytes.array(file.read());
		if (value.length !== file.length)
			throw new FTS1SessionError("Short read from " + path);
		return value;
	}
	finally { file.close(); }
	};

FTS1Session.prototype.writeInbound = function(file)
	{
	file.size = file.data.length;
	var target = this.backend.begin(file, this.protected);
	this.backend.write(target, file.data);
	this.receivedFiles.push(this.backend.finish(target));
	return target;
	};

FTS1Session.prototype.receiveSeaBatch = function(classic)
	{
	var self = this;
	var name;
	var files = [];
	function finish(metadata, data) {
		files.push(self.writeInbound({name:metadata.name || name,
		    data:data, timestamp:metadata.timestamp}));
	}
	while (true) {
		if (classic) {
			name = FTS1Modem7.receive(this.stream, this.timeout);
			if (name === null) break;
		}
		var options = {name:name, finish:finish};
		var recovery = this.protected && this.config.mailer.seaRestart &&
		    this.backend.seaRecovery(this.remoteAddress, options);
		var complete = false;
		try {
			if (this.sealink.receive(this.stream, options) === null) break;
			complete = true;
		} finally {
			if (recovery) recovery(complete);
		}
	}
	return files;
	};

FTS1Session.prototype.sendSeaBatch = function(files, classic)
	{
	var reply;
	var i;
	for (i = 0; i < files.length; i++) {
		if (files[i].name.length > 16)
			throw new FTS1SessionError("Filename too long for SEAlink: " + files[i].name);
		// FTS-0007 BS1. A direct C poll selects SEAlink without MODEM7.
		var telink = classic && FTS1Modem7.send(this.stream, files[i].name, this.timeout);
		this.sealink.send(this.stream, files[i].data || this.readFile(files[i].path),
		    {name:files[i].name, timestamp:files[i].timestamp, telink:telink});
		this.backend.delivered(files[i]);
		this.sentFiles.push(files[i]);
	}
	if (classic)
		FTS1Modem7.endBatch(this.stream, this.timeout);
	else {
		try { this.stream.readByte(this.timeout); }
		catch (error) {}
		this.stream.write([FTS1SeaLink.EOT]);
		reply = this.stream.readByte(this.timeout);
		if (reply !== FTS1SeaLink.ACK)
			throw new FTS1SessionError("SEAlink batch close was not acknowledged");
	}
	};

FTS1Session.prototype.rawReceiver = function()
	{
	var self = this;
	return {
		begin:function(metadata) {
			if (self.config.echo.mail_only() && !/\.pkt$/i.test(metadata.name)) return null;
			return self.backend.begin(metadata, self.protected);
		},
		write:function(target, data) { self.backend.write(target, data); },
		finish:function(target) {
			self.receivedFiles.push(self.backend.finish(target));
			return true;
		}
	};
};

FTS1Session.prototype.authenticatePacket = function(data)
	{
	var packet = FTS1Legacy.packetHeader(data, this.backend.primary.zone);
	var address = packet.originZone + ":" + packet.originNet + "/" +
	    packet.originNode + (packet.originPoint ? "." + packet.originPoint : "") +
	    (packet.originDomain ? "@" + packet.originDomain : "");
	var node = this.findNode([address]);

	if (node) {
		if (packet.password.toLowerCase() !== this.packetPassword().toLowerCase())
			throw new FTS1SessionError("FTS-0001 packet password mismatch");
		this.protected = true;
	}
	else if (!this.config.mailer.allowUnknown)
		throw new FTS1SessionError("Unknown FTS-0001 peer is not permitted");
	return packet;
};

FTS1Session.prototype.packetPassword = function()
{
	if (!this.node) return "";
	return this.config.echo.get_pw(this.remoteAddress) || this.node.password;
};

FTS1Session.prototype.classicSendDirection = function(files)
	{
	var packet;
	var empty;
	// When SBBSecho has no PacketPwd, send a separate authenticated
	// greeting and leave its queued packet bytes intact.
	if (files.length && /\.PKT$/i.test(files[0].name) &&
	    this.node && this.config.echo.get_pw(this.remoteAddress))
		packet = files.shift();
	else {
		empty = FTS1Legacy.buildPacket([], {
			origin:this.config.mailer.addresses[0], destination:this.remoteAddress,
			packetType:this.config.echo.get_packet_type(this.remoteAddress),
			domainMap:FIDO.FTNDomains.domainMap,
			packetPassword:this.packetPassword(), offsetSeconds:0
		});
		packet = {name:"MAIL.PKT", data:empty, timestamp:time()};
	}
	this.sealink.send(this.stream, packet.data || this.readFile(packet.path),
	    {name:"MAIL.PKT", noHeader:true});
	this.backend.delivered(packet);
	this.sentFiles.push(packet);
	this.sendSeaBatch(files, true);
	};

FTS1Session.prototype.classicReceiveDirection = function()
	{
	var self = this;
	var packetTransfer = this.sealink.receive(this.stream, {
		name:"MAIL.PKT",
		finish:function(metadata, data) {
			self.authenticatePacket(data);
			// Headerless XMODEM pads the final 128-byte block with SUB.
			while (data.length > 60 && data[data.length - 1] === 0x1a)
				data.pop();
			if (data[data.length - 1] || data[data.length - 2])
				throw new FTS1SessionError("Unterminated classic mail packet");
			self.writeInbound({name:"MAIL.PKT", data:data});
		}
	});
	if (!packetTransfer)
		throw new FTS1SessionError("Classic peer did not send a mail packet");
	this.receiveSeaBatch(true);
	};

FTS1Session.prototype.serveBark = function()
	{
	var request;
	var responses;

	this.stream.write([FTS1Bark.ENQ]);
	while ((request = FTS1Bark.read(this.stream, this.timeout)) !== null) {
		this.stream.write([FTS1Bark.ACK]);
		responses = this.handleRequests([request]);
		this.sendSeaBatch(responses, true);
		this.stream.write([FTS1Bark.ENQ]);
	}
	};

// FTS-0008 SB0-SB3. Keep the entire REQ until every response batch
// has completed. A disconnected or unwilling peer can be retried later.
FTS1Session.prototype.sendBark = function(item)
	{
	var parsed = FTS1Legacy.parseReq(this.readFile(item.path));
	if (parsed.unsupported.length || !parsed.requests.length)
		throw new FTS1SessionError("Cannot represent request file in Bark");
	var packets = parsed.requests.map(function(request) { return FTS1Bark.encode(request); });
	for (var i = 0; i < packets.length; i++) {
		if (this.config.echo.mail_only()) return;
		var attempts;
		for (attempts = 0; attempts < 6 && !js.terminated; attempts++) {
			this.stream.write(packets[i]);
			var answer = this.stream.read(1, 10);
			if (answer[0] === FTS1Bark.ACK) break;
			if (answer[0] === FTS1Bark.CAN)
				throw new FTS1SessionError("Bark cancelled");
		}
		if (attempts >= 6 || js.terminated)
			throw new FTS1SessionError("Bark request was not acknowledged");
		this.receiveSeaBatch(true);
		var end = Date.now() + 45000;
		while (true) {
			var poll = this.stream.read(1, 5);
			if (poll[0] === FTS1Bark.ENQ) break;
			if (Date.now() >= end || js.terminated ||
			    (this.stream.socket && !this.stream.socket.is_connected))
				throw new FTS1SessionError("No Bark poll after response");
			if (!poll.length) this.stream.write([0x1a]);
		}
	}
	this.backend.delivered(item);
	this.sentFiles.push(item);
	};

FTS1Session.prototype.classicCallerTail = function(bark)
	{
	var action;
	while (true) {
		try {
			action = this.scan([
				{name:"pickup", value:FTS1YooHoo.TSYNC},
				{name:"serve-bark", value:FTS1Bark.SYN},
				{name:"request-bark", value:FTS1Bark.ENQ},
				{name:"empty", value:FTS1SeaLink.CRC},
				{name:"empty", value:FTS1SeaLink.NAK}
			], 45);
		}
		catch (error) { return; }
		if (action === "pickup") {
			this.receiveBatch();
		}
		else if (action === "serve-bark") this.serveBark();
		else if (action === "request-bark") {
			try {
				if (bark && !this.config.echo.mail_only()) this.sendBark(bark);
			} finally { this.stream.write([FTS1Bark.ETB]); }
			return;
		}
		else this.stream.write([FTS1SeaLink.EOT]);
	}
	};

FTS1Session.prototype.rawSendBatch = function(files)
	{
	var self = this;
	this.raw.sendBatch(this.stream, files, function(file, outcome) {
		if (outcome.status !== "delivered")
			throw new FTS1SessionError("Raw ifcico receiver " + outcome.status + " " + file.name);
		self.backend.delivered(file);
		self.sentFiles.push(file);
	});
	};

FTS1Session.prototype.receiveBatch = function()
	{
	if (this.protocol === "TCP")
		this.raw.receiveBatch(this.stream, this.rawReceiver());
	else if (this.mode === "fts1")
		this.classicReceiveDirection();
	else
		this.receiveSeaBatch(false);
	this.processRequests();
	};

FTS1Session.prototype.transfer = function()
	{
	var claim;
	var outbound;
	var outcome = "failed";

	try {
		if (!this.callout) this.receiveBatch();
		claim = this.claimOutbound();
		outbound = (claim ? claim.items : []).concat(this.config.echo.mail_only() ? [] : this.pendingResponses);
		this.pendingResponses = [];
		if (this.protocol === "TCP")
			this.rawSendBatch(outbound);
		else if (this.mode === "fts1") {
			if (this.callout) {
				this.classicSendDirection(outbound);
				this.classicCallerTail(claim && claim.bark);
			}
			else {
				if (outbound.length) {
					this.stream.write([FTS1YooHoo.TSYNC]);
					this.classicSendDirection(outbound);
				}
				if (this.acceptRequests())
					this.serveBark();
			}
		}
		else this.sendSeaBatch(outbound, false);
		if (this.callout && this.mode !== "fts1") this.receiveBatch();
		outcome = "delivered";
	}
	finally {
		if (claim) this.backend.releaseClaim(claim, outcome);
	}
	};

FTS1Session.prototype.processRequests = function()
	{
	var file;
	var parsed;
	// SBBSecho and TickIT own packet and TIC validation. Only requests
	// need to be interpreted during the session.
	while (this.processedFiles < this.receivedFiles.length) {
		file = this.receivedFiles[this.processedFiles++];
		if (!/\.req$/i.test(file.name)) continue;
		if (this.config.echo.mail_only()) continue;
		parsed = FTS1Legacy.parseReq(this.readFile(file.path));
		this.pendingResponses = this.pendingResponses.concat(this.handleRequests(parsed.requests));
		if (!file_remove(file.path))
			log(LOG_WARNING, "FTS1 cannot remove " + file.path);
	}
	};

FTS1Session.prototype.handleRequests = function(requests)
	{
	var provider;
	var files;
	var i;
	if (!requests.length || this.config.echo.mail_only() || (!this.protected &&
	    !this.config.mailer.allowUnknownFreq) || (this.node && !this.node.allowFreq))
		return [];
	provider = fts1CreateFreqProvider(this.config, this);
	files = provider.resolve(requests);
	for (i = 0; i < files.length; i++) files[i].data = this.readFile(files[i].path);
	return files;
	};

FTS1Session.prototype.run = function(address)
	{
	try {
		if (this.callout) this.negotiateCallout(address);
		else this.negotiateInbound();
		this.transfer();
		return {mode:this.mode, protocol:this.protocol,
		    remoteAddress:this.remoteAddress, protected:this.protected,
		    received:this.receivedFiles.length, sent:this.sentFiles.length};
	}
	finally {
		try { this.stream.close(); }
		finally { this.backend.close(); }
	}
	};
