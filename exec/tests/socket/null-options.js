/* An undefined or null options object, passed to the ConnectedSocket or
 * ListeningSocket constructor, means no options, as when it is left out.
 * Either one used to crash (#1614). Loopback only. */
function free_port() {
	var probe = new Socket();
	if (!probe.bind(0, "127.0.0.1"))
		throw new Error("Cannot find a free port: " + probe.error);
	var port = probe.local_port;
	probe.close();
	return port;
}

[undefined, null].forEach(function(options) {
	var port = free_port();
	var listener = new ListeningSocket("127.0.0.1", port, "Test", options);
	var client = new ConnectedSocket("127.0.0.1", port, options);
	if (!client.is_connected)
		throw new Error("ConnectedSocket(..., " + options + ") isn't connected");
	client.close();
	listener.close();
});
