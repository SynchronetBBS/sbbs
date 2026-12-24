/* Opt-in SEXPOTS Answer script. The modem remains owned by SEXPOTS.
 * argv[0] is the byte stream. argv[1] carries a single routing decision.
 */
load("fts1/mailer.js");

function detectMailer(stream, seconds)
{
	var deadline = Date.now() + seconds * 1000;
	var nextGreeting = 0;
	var prefix = "";
	var inq = FTS1Emsi.sequences.INQ;
	var dat = "**EMSI_DAT";
	var byte;

	function greet() {
		stream.write(FTS1Bytes.array("\r\n" + FTS1Emsi.sequences.REQ));
		nextGreeting = Date.now() + 1000;
	}

	greet();
	while (!js.terminated && Date.now() < deadline) {
		var bytes = stream.read(1, Math.max(1, Math.ceil((deadline - Date.now()) / 1000)));
		if (!bytes.length) return false;
		byte = bytes[0];
		if (!prefix.length) {
			if (byte === FTS1YooHoo.YOOHOO || byte === FTS1YooHoo.TSYNC) {
				stream.unread(bytes);
				return true;
			}
			// Allow the CR/space wake-up exchange before TSYNC.
			if (byte === 0 || byte === 10 || byte === 13 || byte === 32) {
				if (byte === 13 && Date.now() >= nextGreeting) greet();
				continue;
			}
		}
		prefix += String.fromCharCode(byte);
		if (prefix === inq || prefix === dat) {
			stream.unread(FTS1Bytes.array(prefix));
			return true;
		}
		if (inq.indexOf(prefix) !== 0 && dat.indexOf(prefix) !== 0)
			return false;
	}
	return false;
}

function answer(data, control)
{
	var config = new FTS1Config();
	var stream = new FTS1SocketStream(data, {timeout:config.mailer.timeout});
	if (!detectMailer(stream, config.mailer.answerTimeout)) {
		// SEXPOTS has retained the bytes read so far. Leave the socket
		// open until it sees our decision and stops forwarding input.
		var decision = config.echo.mail_only() ? "H" : "B";
		if (control.send(decision) !== 1) throw new Error("Cannot send SEXPOTS decision");
		control.recv(1, 5);
		return;
	}
	if (control.send("A") !== 1) throw new Error("Cannot accept SEXPOTS call");
	var backend = new FTS1BsoBackend(config);
	var session = new FTS1Session(stream, config, backend, false);
	session.serial = true;
	session.greeted = true;
	log(LOG_INFO, "SEXPOTS FTS1 session complete: " + JSON.stringify(session.run()));
}

if (argv.length !== 2 || !/^\d+$/.test(argv[0]) || !/^\d+$/.test(argv[1]))
	throw new Error("Run fts1answer.js from SEXPOTS with data and control socket descriptors");
answer(new Socket(true, Number(argv[0])), new Socket(true, Number(argv[1])));
