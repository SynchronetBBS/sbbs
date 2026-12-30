/* An undefined or null optional argument to a Socket method means the
 * argument was left out, so the documented default applies (#1614).
 * Loopback only. */
var listener = new Socket();
var client, client2, peer, peer2, start, elapsed, line;
try {
	if (!listener.bind(0, "127.0.0.1"))
		throw new Error("Cannot bind on loopback: " + listener.error);
	if (!listener.listen(null))
		throw new Error("listen(null) failed: " + listener.error);

	// connect() timeout: undefined/null mean the default 10 s, not 0 s
	client = new Socket();
	if (!client.connect("127.0.0.1", listener.local_port, undefined))
		throw new Error("connect(host, port, undefined) failed: " + client.error);
	peer = listener.accept();
	client2 = new Socket();
	if (!client2.connect("127.0.0.1", listener.local_port, null))
		throw new Error("connect(host, port, null) failed: " + client2.error);
	peer2 = listener.accept();
	if (!peer || !peer2)
		throw new Error("accept() failed");

	// sendBin()/recvBin() size: null means 4 bytes, not 0
	if (!client.sendBin(0x01020304, null))
		throw new Error("sendBin(value, null) failed");
	if (peer.recvBin(null) !== 0x01020304)
		throw new Error("recvBin(null) didn't read 4 bytes");
	if (!client.sendBin(0x05060708, undefined) || peer.recvBin(undefined) !== 0x05060708)
		throw new Error("sendBin/recvBin with undefined size mishandled");

	// peek()/recv()/recvline() length: null means 512, not 0
	if (!client.send("hello\r\n"))
		throw new Error("Cannot send test line");
	if (peer.peek(null) !== "hello\r\n")
		throw new Error("peek(null) didn't return the pending data");
	if ((line = peer.recvline(null, null)) !== "hello")
		throw new Error("recvline(null, null) returned " + line);
	if (!client.send("world"))
		throw new Error("Cannot send test data");
	if (peer.recv(null, null) !== "world")
		throw new Error("recv(null, null) didn't return the pending data");

	// recv(undefined, timeout) honors the timeout (used to wait 120 s)
	start = Date.now();
	peer.recv(undefined, 1);
	elapsed = Date.now() - start;
	if (elapsed > 10000)
		throw new Error("recv(undefined, 1) ignored its timeout: " + elapsed + " ms");

	// recvline(undefined, timeout) honors the timeout (default is 30 s)
	start = Date.now();
	peer.recvline(undefined, 1);
	elapsed = Date.now() - start;
	if (elapsed > 10000)
		throw new Error("recvline(undefined, 1) ignored its timeout: " + elapsed + " ms");

	// socket_select() skips null/undefined elements instead of polling fd 0;
	// with no sockets left it returns null, as it does for []
	if (socket_select([null, undefined], 0) !== null)
		throw new Error("socket_select() treated a null element as a descriptor");
	if (!client2.send("x"))
		throw new Error("Cannot send select test byte");
	var ready = socket_select([null, peer2, undefined], 5);
	if (ready.length !== 1 || ready[0] !== 1)
		throw new Error("socket_select([null, sock, undefined]) returned " + ready.toSource());
} finally {
	[peer, peer2, client, client2, listener].forEach(function(s) {
		if (s)
			s.close();
	});
}
