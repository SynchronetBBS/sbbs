/*
 * Parse as much as needed from the SBBSecho configuration.
 * v3+ uses sbbsecho.ini by default, other filenames are supported.
 *
 * SBBSEchoCfg Properties:
 * inbound			non-secure default inbound directory path
 *					TODO: SBBSecho supports per-node inbound via fileboxes... a method to get the inbound for a node should exist
 * secure_inbound	secure inbound directory path
 *					TODO: SBBSecho supports per-node inbound via fileboxes... a method to get the inbound for a node should exist
 * outbound			default outbound path, may end with a path separator
 *					TODO: SBBSecho supports per-node outbound via fileboxes... a method to get the outbound for a node should exist
 * is_flow			boolean indicating it is a FLO style mailer... most things will require this to be true
 * pktpass{}		object with a separate property for each node address (wildcards included as "ALL").
 *					Should be accessed using get_pw() and match_pw() methods.
 *
 * SBBSEchoCfg Methods:
 * get_pw(node)		node is a address string to look up a password for.  matches against wildcards.
 * match_pw(node, pw)	checks that the specified password string (pw) matches the password for the given node address (node).
 */
var fidoaddr = load({}, 'fidoaddr.js');

function SBBSEchoCfg (fname)
{
	var line;
	var m;
	var ecfg;

	this.inb = [];
	this.pktpass = {};
	this.packet_type = {};
	this.ticpass = {};
	this.packer = {};
	this.inbox = {};
	this.outbox = {};
	this.status = {};
	this.direct = {};
	this.is_flo = false;
	this.outbound = undefined;
	var packer = undefined;

	ecfg = new File(file_cfgname(system.ctrl_dir, fname || 'sbbsecho.ini'));
	if (!ecfg.open("r"))
		throw new Error(ecfg.error + " opening '"+ecfg.name+"'");

	this.inbound = backslash(ecfg.iniGetValue(null, "Inbound", "../fido/nonsecure"));
	if (this.inbound !== null)
		this.inb.push(this.inbound);
	this.secure_inbound = backslash(ecfg.iniGetValue(null, "SecureInbound", "../fido/inbound"));
	if (this.secure_inbound !== null)
		this.inb.push(this.secure_inbound);
	this.outbound = ecfg.iniGetValue(null, "Outbound", "../fido/outbound");
	this.default_packet_type = ecfg.iniGetValue(null, "DefaultPacketType", "").toLowerCase();
	this.is_flo = ecfg.iniGetValue(null, "BinkleyStyleOutbound", true);
	var policy = SBBSEchoCfg.policy_sections(ecfg);
	function policyValue(key, fallback) {
		return ecfg.iniGetValue(policy[key.toLowerCase()] || null, key, fallback);
	}
	this.mail_periods = policyValue("MailOnlyUTC", "");
	this.verify_mail_only = policyValue("VerifyMailOnly", false);
	this.list_age_days = policyValue("NodeListMaxDays", 14);
	this.inhibit_stale = policyValue("InhibitStaleModem", false);
	this.zone_periods = {};
	Object.keys(policy).forEach(function(key) {
		var zone = /^zone([1-9]\d*)mailutc$/.exec(key);
		if (zone) this.zone_periods[zone[1]] = policyValue(key, "");
	}, this);
	ecfg.iniGetSections('node:').forEach(function(section) {
		var node = section.substr(5);
		this.pktpass[node] = ecfg.iniGetValue(section, 'PacketPwd', '');
		this.packet_type[node.toLowerCase()] = ecfg.iniGetValue(section, 'PacketType', '').toLowerCase();
	}, this);
	ecfg.iniGetSections('node:').forEach(function(section) {
		this.ticpass[section.replace(/^node:/,'')] = ecfg.iniGetValue(section, 'TicFilePwd', '');
	}, this);
	ecfg.iniGetSections('node:').forEach(function(section) {
		this.inbox[section.replace(/^node:/,'')] = ecfg.iniGetValue(section, 'inbox');
	}, this);
	ecfg.iniGetSections('node:').forEach(function(section) {
		this.outbox[section.replace(/^node:/,'')] = ecfg.iniGetValue(section, 'outbox');
	}, this);
	ecfg.iniGetSections('node:').forEach(function(section) {
		this.status[section.replace(/^node:/,'')] = ecfg.iniGetValue(section, 'status', '').toLowerCase();
	}, this);
	ecfg.iniGetSections('node:').forEach(function(section) {
		this.direct[section.replace(/^node:/,'')] = ecfg.iniGetValue(section, 'direct', false);
	}, this);
	ecfg.iniGetSections('archive:').forEach(function(packer) {
		this.packer[packer] = {};
		this.packer[packer].offset = ecfg.iniGetValue(packer, 'SigOffset', 0);
		this.packer[packer].sig = ecfg.iniGetValue(packer, 'Sig', '');
		this.packer[packer].pack = ecfg.iniGetValue(packer, 'Pack', '');
		this.packer[packer].unpack = ecfg.iniGetValue(packer, 'Unpack', '');
	}, this);

	ecfg.close();
}

// These global settings originally lived in [FidoNet]. Prefer a root key
// even when its value is false or an explicitly empty mail schedule.
SBBSEchoCfg.policy_sections = function(file)
{
	var sections = Object.create(null);
	["FidoNet", null].forEach(function(section) {
		(file.iniGetKeys(section) || []).forEach(function(key) {
			if (/^(MailOnlyUTC|VerifyMailOnly|NodeListMaxDays|InhibitStaleModem|TraceTransitPing|Zone[1-9]\d*MailUTC)$/i.test(key))
				sections[key.toLowerCase()] = section;
		});
	});
	return sections;
};

// Local netmail-only windows, independent of the remote node's calling hours.
// Recheck at each decision so a session crossing a boundary won't start pickup.
SBBSEchoCfg.prototype.mail_only = function(now)
{
	return SBBSEchoCfg.in_period(this.mail_periods, now, "MailOnlyUTC");
};

SBBSEchoCfg.in_period = function(periods, now, key)
{
	if (!periods) return false;
	now = now || new Date();
	var minute = now.getUTCHours() * 60 + now.getUTCMinutes();
	var active = false;
	periods.split(',').forEach(function(period) {
		var match = /^\s*([01]\d|2[0-3]):([0-5]\d)-([01]\d|2[0-3]):([0-5]\d)\s*$/.exec(period);
		if (!match) throw new Error("Invalid sbbsecho.ini " + key + " period: " + period);
		var start = Number(match[1]) * 60 + Number(match[2]);
		var end = Number(match[3]) * 60 + Number(match[4]);
		if (start === end) throw new Error("Empty " + key + " period: " + period);
		if (start < end ? minute >= start && minute < end : minute >= start || minute < end)
			active = true;
	});
	return active;
};

SBBSEchoCfg.prototype.netmail_packet = function(path, greeting)
{
	require("fts1/netmail.js", "fts1NetmailPacket");
	return fts1NetmailPacket(path, greeting);
};

SBBSEchoCfg.prototype.has_netmail = function(prefix)
{
	return ["iut", "cut", "dut", "out"].some(function(ext) {
		return file_exists(prefix + ext) && this.netmail_packet(prefix + ext);
	}, this);
};

SBBSEchoCfg.prototype.get_ticpw = function(node)
{
	var addr = fidoaddr.parse(node);
	if (!addr) throw new Error('get_ticpw: Invalid address ' + node);
	if (this.ticpass[node] !== undefined)
		return this.ticpass[node];
	node = fidoaddr.to_str(addr);
	if (this.ticpass[node] !== undefined)
		return this.ticpass[node];
	return undefined;
};

SBBSEchoCfg.prototype.get_packet_type = function(node)
{
	node = node.toLowerCase();
	var type = this.packet_type[node];
	if (type === undefined)
		type = this.packet_type[node.split("@")[0]];
	return type || this.default_packet_type;
};

SBBSEchoCfg.prototype.get_pw = function(node)
{
	var addr = fidoaddr.parse(node);
	if (!addr) throw new Error('get_pw: Invalid address ' + node);
	if (this.pktpass[node] !== undefined)
		return this.pktpass[node];
	node = fidoaddr.to_str(addr);
	if (this.pktpass[node] !== undefined)
		return this.pktpass[node];
	return undefined;
};

SBBSEchoCfg.prototype.match_ticpw = function(node, pw)
{
	var ticpw = this.get_ticpw(node);

	if (ticpw === undefined || ticpw == '') {
		if (pw === '' || pw === undefined)
			return true;
		log(LOG_WARNING, "Configured TicFilePwd is empty, but TIC file has a password, node: " + node);
		return false;
	}
	if (pw === undefined || pw === '') {
		log(LOG_WARNING, "TicFilePwd ("+ticpw+") configured, but TIC file has no password, node: " + node);
		return false;
	}
	if (pw.toUpperCase() === ticpw.toUpperCase())
		return true;

	log(LOG_WARNING, "Incorrect TIC password "+pw+" (expected "+ticpw+"), node: " + node);
	return false;
};
SBBSEchoCfg.prototype.match_pw = function(node, pw)
{
	var pktpw = this.get_pw(node);

	if (pktpw === undefined || pktpw == '') {
		if (pw === '' || pw === undefined)
			return true;
		log(LOG_WARNING, "Configured packet password is empty, but packet has a password, node: " + node);
		return false;
	}
	if (pw === undefined || pw === '') {
		log(LOG_WARNING, "Configured packet password ("+pktpw+") configured, but packet has no password, node: " + node);
		return false;
	}
	if (pw.toUpperCase() === pktpw.toUpperCase())
		return true;

	log(LOG_WARNING, "Incorrect packet password "+pw+" (expected "+pktpw+"), node: " + node);
	return false;
};

function FTNDomains(fname)
{
	var f = new File(file_cfgname(system.ctrl_dir, fname || 'sbbsecho.ini'));
	var used_zones = {};
	var ecfg = new SBBSEchoCfg(fname);
	var domains;

	if (f.open("r")) {
		this.domainMap = {};
		this.domainDNSMap = {};
		this.outboundMap = {};
		this.nodeListFN = {};
		this.nodeList = {};
		domains = f.iniGetSections("domain:").forEach(function(domain) {
			var d = domain.toLowerCase().substr(7);
			var zones = f.iniGetValue(domain, 'Zones', '');
			if (zones != undefined) {
				zones.split(/\s*,\s*/).forEach(function(zone) {
					var z = parseInt(zone, 10);

					if (isNaN(z))
						return;
					// Not a 1:1 mapping... delete from domainMap
					if (used_zones[z] !== undefined)
						delete this.domainMap[z];
					else {
						used_zones[z]=1;
						this.domainMap[parseInt(zone, 10)] = d;
					}
				}, this);
			}
			this.domainDNSMap[d] = f.iniGetValue(domain, 'DNSSuffix', 'example.com');
			this.nodeListFN[d] = f.iniGetValue(domain, 'NodeList', undefined);
			this.outboundMap[d] = f.iniGetValue(domain, 'OutboundRoot', ecfg.outbound.replace(/[\\\/]$/, '')).replace(/[\\\/]$/, '');
		}, this);
		f.close();
	}
	if(!this.domainMap || !Object.keys(this.domainMap).length) {
		this.outboundMap = {
			'fidonet':ecfg.outbound.replace(/[\\\/]$/, '')
		};
		this.domainMap={
			1:'fidonet',
			2:'fidonet',
			3:'fidonet',
			4:'fidonet',
			5:'fidonet',
			6:'fidonet'
		};
		this.domainDNSMap={
			'fidonet':'binkp.net'
		};
		this.nodeListFN = {};
		this.nodeList = {};
	}
}
