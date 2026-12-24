/*
 * Synchronet raw-socket FTS-0001/EMSI mailer service and callout driver.
 * Service: configure this script as a per-client JavaScript service.
 * Callout: jsexec fts1mailer.js -a 1:2/3
 */

require("sockdefs.js", "SOCK_STREAM");
load("fts1/mailer.js");

// Finish spool updates and release locks even when the peer disconnects.
js.terminate_on_disconnect = false;

var configName;
var calloutAddress;
var probe = false;
var i;
var config;
var backend;
var socket;
var stream;
var session;
var result;

for (i = 0; i < argv.length; i++) {
	if (argv[i] === "-c" && i + 1 < argv.length)
		configName = argv[++i];
	else if (argv[i] === "-a" && i + 1 < argv.length)
		calloutAddress = argv[++i];
	else if (argv[i] === "-P")
		probe = true;
	else if (argv[i] === "-h" || argv[i] === "--help") {
		writeln("usage: fts1mailer.js [-c config] [-P] [-a address]");
		exit(0);
	}
	else throw new Error("Unknown fts1mailer option: " + argv[i]);
}

try {
	config = new FTS1Config(configName);
	backend = new FTS1BsoBackend(config);
	if (probe) {
		writeln(JSON.stringify({config:config.filename, addresses:config.mailer.addresses,
		    backend:"sbbsecho", mailOnly:config.echo.mail_only(), capabilities:backend.capabilities()}, null, 2));
		exit(0);
	}
	if (calloutAddress) {
		var address = config.nodeAddress(calloutAddress);
		if (!address)
			throw new FTS1ConfigError("No [node:" + calloutAddress + "] configuration");
		calloutAddress = address;
		if (config.echo.mail_only() && !config.echo.has_netmail(backend.prefix(address)))
			throw new Error("No eligible netmail during local MailOnlyUTC period");
		var node = config.nodes[address];
		if (!node.host) throw new FTS1ConfigError("Missing Host for " + address);
		socket = new Socket(SOCK_STREAM, "FTS1-Mailer");
		if (!socket.connect(node.host, node.port, config.mailer.timeout))
			throw new Error("Unable to connect to " + calloutAddress + ": " +
			    socket.error_str);
		stream = new FTS1SocketStream(socket, {timeout:config.mailer.timeout});
		session = new FTS1Session(stream, config, backend, true);
		result = session.run(calloutAddress);
	}
	else {
		if (typeof client === "undefined" || !client.socket)
			throw new Error("Inbound mode requires a Synchronet service client socket");
		stream = new FTS1SocketStream(client.socket,
		    {timeout:config.mailer.timeout});
		session = new FTS1Session(stream, config, backend, false);
		result = session.run();
	}
	if (calloutAddress)
		writeln(JSON.stringify(result));
	else
		log(LOG_INFO, "FTS1 session complete: " + JSON.stringify(result));
}
catch (error) {
	log(LOG_ERROR, "FTS1 mailer: " + error.name + ": " + error.message);
	if (stream) stream.close();
	exit(1);
}
