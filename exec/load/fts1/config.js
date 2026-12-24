/* Configuration loader for ctrl/fts1.ini. */

function FTS1ConfigError(message)
{
	this.name = "FTS1ConfigError";
	this.message = message;
}

FTS1ConfigError.prototype = new Error();

function fts1ConfigBool(value, fallback)
{
	if (value === undefined || value === null || value === "")
		return fallback;
	if (value === true || value === 1 || /^(true|yes|on|1)$/i.test(value))
		return true;
	if (value === false || value === 0 || /^(false|no|off|0)$/i.test(value))
		return false;
	throw new FTS1ConfigError("Invalid boolean value: " + value);
}

function fts1ConfigNumber(value, fallback, minimum, maximum, label)
{
	var ret;

	if (value === undefined || value === null || value === "")
		return fallback;
	ret = Number(value);
	if (!isFinite(ret) || Math.floor(ret) !== ret || ret < minimum ||
	    ret > maximum)
		throw new FTS1ConfigError("Invalid " + label + ": " + value);
	return ret;
}

function fts1NormalizeAddress(value)
{
	var match = /^([0-9]+):([0-9]+)\/([0-9]+)(?:\.([0-9]+))?(?:@([A-Za-z0-9.-]+))?$/.exec(value);

	if (!match || Number(match[1]) > 65535 || Number(match[2]) > 65535 ||
	    Number(match[3]) > 65535 || Number(match[4]) > 65535)
		throw new FTS1ConfigError("Invalid FTN address: " + value);
	return Number(match[1]) + ":" + Number(match[2]) + "/" +
	    Number(match[3]) + (Number(match[4]) ? "." + Number(match[4]) : "") +
	    (match[5] ? "@" + match[5].toLowerCase() : "");
}

function fts1SplitList(value)
{
	var ret = [];
	var parts;
	var i;

	if (value === undefined || value === null || value === "")
		return ret;
	if (value instanceof Array)
		parts = value;
	else
		parts = String(value).split(/[ ,]+/);
	for (i = 0; i < parts.length; i++) {
		if (String(parts[i]).length)
			ret.push(String(parts[i]));
	}
	return ret;
}

function FTS1Config(filename, binkit)
{
	var file;

	this.filename = filename || file_cfgname(system.ctrl_dir, "fts1.ini");
	this.mailer = {
		addresses:[],
		systemName:system.name,
		location:system.location,
		sysop:system.operator,
		phone:"-Unpublished-",
		flags:"CM,XA",
		legacyDomain:"fidonet",
		productCode:0,
		stateDir:system.data_dir + "fts1mailer/",
		timeout:30,
		answerTimeout:8,
		requestLimit:20,
		requestBytes:104857600,
		allowUnknown:false,
		allowUnknownFreq:false,
		freqProvider:"freqit",
		srifCommand:""
	};
	this.nodes = {};
	this.modem = {};
	this.echo = binkit && binkit.echo;
	file = new File(this.filename);
	if (binkit && !file.exists) {
		this.read(null, binkit);
		return;
	}
	if (!file.open("r"))
		throw new FTS1ConfigError("Unable to open " + this.filename +
		    ": " + file.error);
	// Read strings to preserve leading zeroes in passwords.
	try {
		this.read(file, binkit);
	}
	finally { file.close(); }
}

FTS1Config.prototype.read = function(file, binkit)
{
	var sections;
	var section;
	var object;
	var address;
	var i;
	var selected;
	object = (file && file.iniGetObject("Mailer", true, false, true)) || {};
	if (binkit) {
		object.addresses = binkit.addresses;
		object.inbound = object.secureinbound = object.outbound = null;
		if (file) {
			this.modem = file.iniGetObject("Modem", true, false, true) || {};
			if (/^voipms$/i.test(this.modem.rateprovider))
				this.modem.voipms = file.iniGetObject("VoIPms", true, false, true);
		}
	}
	this.mailer.addresses = fts1SplitList(object.addresses || system.fido_addr_list);
	for (i = 0; i < this.mailer.addresses.length; i++)
		this.mailer.addresses[i] = fts1NormalizeAddress(this.mailer.addresses[i]);
	if (!this.mailer.addresses.length)
		throw new FTS1ConfigError("[Mailer] Addresses is required");
	this.mailer.legacyDomain = object.legacydomain ||
	    ((/@([A-Za-z0-9.-]+)$/.exec(this.mailer.addresses[0]) ||
	    [0, this.mailer.legacyDomain])[1]);
	if (!/^[A-Za-z][A-Za-z0-9.-]*$/.test(this.mailer.legacyDomain))
		throw new FTS1ConfigError("Invalid LegacyDomain");
	this.mailer.systemName = object.systemname ||
	    this.mailer.systemName;
	this.mailer.location = object.location ||
	    this.mailer.location;
	this.mailer.sysop = object.sysop || this.mailer.sysop;
	this.mailer.phone = object.phone || this.mailer.phone;
	this.mailer.flags = object.flags || this.mailer.flags;
	this.mailer.stateDir = object.statedir ||
	    this.mailer.stateDir;
	this.mailer.timeout = fts1ConfigNumber(object.timeout,
	    this.mailer.timeout, 5, 3600, "session timeout");
	this.mailer.answerTimeout = fts1ConfigNumber(object.answertimeout,
	    this.mailer.answerTimeout, 1, 120, "SEXPOTS answer timeout");
	this.mailer.requestLimit = fts1ConfigNumber(object.requestlimit, this.mailer.requestLimit, 0, 10000,
	    "request limit");
	this.mailer.requestBytes = fts1ConfigNumber(object.requestbytes, this.mailer.requestBytes, 0, 4294967295,
	    "request byte limit");
	this.mailer.seaRestart = fts1ConfigBool(object.searestart, false);
	this.mailer.overdrive = fts1ConfigBool(object.overdrive, true);
	this.mailer.allowUnknown = fts1ConfigBool(object.allowunknown, this.mailer.allowUnknown);
	this.mailer.allowUnknownFreq = fts1ConfigBool(object.allowunknownfreq, this.mailer.allowUnknownFreq);
	this.mailer.freqProvider = object.freqprovider ||
	    this.mailer.freqProvider;
	this.mailer.srifCommand = object.srifcommand || "";

	if (!this.echo) this.echo = new SBBSEchoCfg();
	if (!this.echo.is_flo)
		throw new FTS1ConfigError("Enable BinkleyStyleOutbound in sbbsecho.ini");
	this.mailer.inbound = object.inbound || this.echo.inbound;
	this.mailer.secureInbound = object.secureinbound || this.echo.secure_inbound;
	this.mailer.outbound = object.outbound || this.echo.outbound;
	this.mailer.useDomainRoots = !object.outbound;
	if (!file) return;
	sections = file.iniGetSections();
	for (i = 0; i < sections.length; i++) {
		section = sections[i];
		if (section.substr(0, 5).toLowerCase() !== "node:") {
			// An old configuration must not silently switch to the real spool.
			selected = file.iniGetValue(section, "Backend", "");
			if (selected && selected.toLowerCase() !== "sbbsecho")
				throw new FTS1ConfigError("Only SBBSecho is supported. Check [" + section + "] Backend");
			continue;
		}
		address = fts1NormalizeAddress(section.substr(5));
		object = file.iniGetObject(section, true, false, true) || {};
		if (this.nodes[address])
			throw new FTS1ConfigError("Duplicate node " + address);
		this.nodes[address] = {
			password:String(object.password || ""),
			host:String(object.host || ""),
			port:fts1ConfigNumber(object.port, 60179,
			    1, 65535, "node port"),
			protocol:String(object.protocol || "auto").toLowerCase(),
			barkRequests:fts1ConfigBool(object.barkrequests, false),
			allowFreq:fts1ConfigBool(object.allowfreq, true)
		};
		if (!/^[\x21-\x7e]{1,8}$/.test(this.nodes[address].password))
			throw new FTS1ConfigError("[" + section +
			    "] Password must contain 1..8 printable ASCII bytes");
		if (!/^(auto|emsi|yoohoo|fts1)$/.test(this.nodes[address].protocol))
			throw new FTS1ConfigError("[" + section + "] invalid Protocol");
	}
};

FTS1Config.prototype.node = function(address)
{
	return this.nodes[this.nodeAddress(address)];
};

// Match unqualified addresses only when there is one unambiguous peer.
FTS1Config.prototype.nodeAddress = function(value)
{
	var address = fts1NormalizeAddress(value);
	var number = address.split("@")[0];
	var match;
	var key;

	if (this.nodes[address]) return address;
	if (address.indexOf("@") >= 0) {
		if (address === number + "@" + this.mailer.legacyDomain.toLowerCase() && this.nodes[number])
			return number;
		return null;
	}
	for (key in this.nodes) {
		if (key.split("@")[0] !== number) continue;
		if (match) return null;
		match = key;
	}
	return match || null;
};
