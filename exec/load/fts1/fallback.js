/* BinkIT outbound only. Never run the standalone service/CLI driver here. */
load("fts1/mailer.js");
load("fts1/telnet.js");
load("fts1/modem.js");

function fts1Callout(bp, entry)
{
	var data = bp.cb_data;
	var addr = data.binkit_to_addr.str;
	var link = data.binkitcfg.node[addr] || {};
	var policy = data.binkitcfg.node[addr] || data.binkitcfg;
	var routes = policy.fts1 ? fts1InternetRoutes(entry) : [];
	var email = policy.imi && fts1ImiAddress(entry);
	if (email) routes.push({type:"IMI", host:email});
	var number = policy.fts1 && link.modem && fts1Phone(entry.phone);
	if (!routes.length && !number) return null;
	var config = new FTS1Config(undefined, {
		echo:data.binkit_scfg, addresses:bp.addr_list.map(String)
	});
	var target = config.nodeAddress(addr);
	if (!target && policy.fts1) {
		var password = link.pass && link.pass !== "-" ? link.pass : "";
		if (password && (!(link.nomd5 || bp.plain_auth_only) ||
		    !/^[\x21-\x7e]{1,8}$/.test(password))) {
			// Email never sends a session password. Skip the other methods
			// if the link has no usable password for an FTS session.
			if (!email) throw new FTS1ConfigError("Configure a separate FTS1 password for " + addr);
			routes = [{type:"IMI", host:email}];
			number = null;
		}
		target = addr;
		config.nodes[target] = {password:password, protocol:"auto", allowFreq:false,
		    publicCall:!password};
	}

	var backend = new FTS1BsoBackend(config, data.binkit_locks, link.hold ? null : link.outbox);
	backend.nodelistEntry = entry;
	function allowed() {
		return !config.echo.mail_only() || config.echo.has_netmail(backend.prefix(addr));
	}
	function freshEnough() {
		return !config.echo.inhibit_stale || !fts1StaleList(data.binkit_to_addr.domain, config.echo);
	}
	function canDial() {
		return !js.terminated && allowed() && freshEnough() &&
		    fts1Available(entry, false, undefined, config.echo);
	}
	if (number && fts1ConfigBool(config.modem.enabled, false) && freshEnough())
		routes.push({type:"modem"});
	var timeout = config.mailer.timeout;
	var result = null;
	for (var i = 0; i < routes.length && !js.terminated; i++) {
		if (!allowed()) break;
		var route = routes[i], serial = route.type === "modem";
		if (!fts1Available(entry, !serial, undefined, config.echo)) {
			log(LOG_INFO, "FTS1 " + addr + " outside " + route.type + " calling hours");
			continue;
		}
		if (route.type === "IMI") {
			require("fts1/imi.js", "fts1QueueImi");
			// A local submission failure can leave a partial batch. Never
			// redial and risk duplicating it or incurring unexpected tolls.
			return fts1QueueImi(backend, addr, data.binkitcfg.imiAddress,
			    email, link.imiSubject, entry);
		}
		log(LOG_INFO, "FTS1 " + addr + " via " + route.type +
		    (serial ? "" : " " + route.host + ":" + route.port));
		result = {connect_host:route.host, connect_port:route.port, success:false,
		    remote_info:{transport:route.type}, sent_files:[], received_files:[],
		    failed_sent_files:[], failed_received_files:[]};
		var socket = null;
		try {
			if (serial) socket = new FTS1Modem(config.modem, number, canDial);
			else {
				socket = new ConnectedSocket(route.host, route.port,
				    {protocol:"fts1", timeout:timeout, domain:entry.flags.INO4 ? Socket.PF_INET6 : undefined});
				if (route.type === "ITN") socket = new FTS1Telnet(socket, timeout);
			}
		}
		catch (error) {
			if (error instanceof FTS1ModemDeferred) {
				log(LOG_INFO, "Deferring " + addr + ": " + error.message);
				return {deferred:true};
			}
			result.connect_error = String(error);
			if (socket) socket.close();
			log(LOG_WARNING, "FTS1 " + route.type + " connection failed: " + error);
			continue;
		}
		// Once a session starts it can authenticate or commit files. Never
		// redial on a protocol failure, even if another route is available.
		var stream = new FTS1SocketStream(socket, {timeout:timeout});
		var session = new FTS1Session(stream, config, backend, true);
		session.serial = serial;
		try {
			var summary = session.run(target);
			result.success = true;
			result.remote_info.protocol = summary.mode + "/" + summary.protocol;
			log(LOG_INFO, "FTS1 " + addr + " complete: " + JSON.stringify(summary));
		}
		catch (error) {
			result.connect_error = String(error);
			log(LOG_WARNING, "FTS1 " + addr + " session failed: " + error);
		}
		result.sent_files = session.sentFiles.map(function(file) { return file.path || file.name; });
		result.received_files = session.receivedFiles.map(function(file) { return file.path; });
		return result;
	}
	return result;
}
