/* Receive length checks must leave pending data untouched. Loopback only. */
var listener = new Socket();
var client, peer;
try {
	if (!listener.bind(0, "127.0.0.1") || !listener.listen(1))
		throw new Error("Cannot listen on loopback");
	client = new ConnectedSocket("127.0.0.1", listener.local_port);
	peer = listener.accept();
	if (!peer || !client.send("AB"))
		throw new Error("Cannot send test bytes");

	["recv", "peek"].forEach(function(method) {
		var rejected = false;
		try {
			peer[method](-1);
		} catch (e) {
			rejected = /non-negative/.test(String(e));
		}
		if (!rejected || peer[method](0) !== "")
			throw new Error(method + " mishandled a negative or zero length");
	});
	if (peer.peek(1) !== "A" || peer.recv(1) !== "A" || peer.recvBin(1) !== 66)
		throw new Error("Unexpected data after length checks");
} finally {
	if (peer)
		peer.close();
	if (client)
		client.close();
	listener.close();
}
