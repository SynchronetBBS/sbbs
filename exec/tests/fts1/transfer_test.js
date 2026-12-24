js.load_path_list.unshift(js.exec_dir + "../../load/");
load("fts1/bytes.js");
load("fts1/stream.js");
load("fts1/sealink.js");
load("fts1/modem7.js");
load("fts1/rawifcico.js");
load("fts1/freq.js");

var failures = 0;
function check(value, message) { if (!value) { print("FAIL: " + message); failures++; } }

var link = new FTS1SeaLink({timeout:2, window:6, recovery:true});
var data = [];
var i;
for (i = 0; i < 200; i++) data[i] = i & 0xff;

var replies = [FTS1SeaLink.CRC, FTS1SeaLink.ACK, 0, 255,
    FTS1SeaLink.ACK, 1, 254, FTS1SeaLink.ACK, 2, 253, FTS1SeaLink.ACK];
var sender = new FTS1MemoryStream(replies);
var sent = link.send(sender, data, {name:"TEST.BIN", timestamp:100});
check(sent.bytes === 200 && sent.blocks === 2, "SEAlink sender completes window");
check(sender.output[0] === FTS1SeaLink.SOH, "SEAlink sends header block");

var headerPacket = link.packet(0, link.header({name:"TEST.BIN", size:200,
    timestamp:100}), true, true);
var block1 = link.packet(1, data.slice(0, 128), true, false);
var block2 = link.packet(2, data.slice(128), true, false);
var receiver = new FTS1MemoryStream(FTS1Bytes.concat(headerPacket, block1,
    block2, [FTS1SeaLink.EOT]));
var received = link.receive(receiver, {});
check(FTS1Bytes.equal(received.data, data), "SEAlink receiver restores exact length");
check(received.metadata.name === "TEST.BIN", "SEAlink header filename parsed");

var overdrive = new FTS1SeaLink({timeout:2, recovery:true, overdrive:true});
var overdriveSender = new FTS1MemoryStream([FTS1SeaLink.CRC,
    FTS1SeaLink.ACK, 0, 255, FTS1SeaLink.ACK]);
check(overdrive.send(overdriveSender, data, {name:"FAST.BIN"}).overdrive === true,
    "SEAlink overdrive sender streams without data ACKs");
var overdriveHeader = overdrive.packet(0, overdrive.header({name:"FAST.BIN",
    size:data.length}), true, true);
var overdriveReceiver = new FTS1MemoryStream(FTS1Bytes.concat(overdriveHeader,
    overdrive.packet(1, data.slice(0, 128), true, false),
    overdrive.packet(2, data.slice(128), true, false), [FTS1SeaLink.EOT]));
check(FTS1Bytes.equal(overdrive.receive(overdriveReceiver, {}).data, data),
    "SEAlink overdrive receiver restores data");
check(overdriveReceiver.output.length === 5,
    "SEAlink overdrive receiver suppresses data ACKs");

var wrapData = [];
var wrapReplies = [FTS1SeaLink.CRC, FTS1SeaLink.ACK, 0, 255];
for (i = 0; i < 260 * 128; i++) wrapData[i] = i & 0xff;
for (i = 1; i <= 260; i++)
	wrapReplies = FTS1Bytes.concat(wrapReplies,
	    [FTS1SeaLink.ACK, i & 0xff, (~i) & 0xff]);
wrapReplies.push(FTS1SeaLink.ACK);
check(link.send(new FTS1MemoryStream(wrapReplies), wrapData,
    {name:"WRAP.BIN"}).blocks === 260, "SEAlink ACK numbers wrap after block 255");

// FTS-0007 page 16 uses a SYN followed by ASCII "27", ETX and little-endian CRC.
var sample = [0x16, 0x32, 0x37, 3, 0x43, 0x25];
var resync = new FTS1MemoryStream([6]);
link.sendSync(resync, 27);
check(FTS1Bytes.equal(resync.output, sample), "published RESYNC sample without extra ENQ");
var resumed = new FTS1MemoryStream(FTS1Bytes.concat([67], sample, [6, 27, 228, 6]));
link.send(resumed, wrapData.slice(0, 27 * 128), {name:"REST.BIN"});
check(resumed.output[133] === 6 && resumed.output[135] === 27 &&
    resumed.output.length === 268, "resume skips the saved prefix");
var prefixStream = new FTS1MemoryStream(FTS1Bytes.concat(headerPacket, [6], block2, [4]));
check(FTS1Bytes.equal(link.receive(prefixStream, {
	resume:function() { return 2; },
	prefix:function() { return data.slice(0,128); }
}).data, data), "receive only the suffix after restart");
var recover = new FTS1MemoryStream([67, 6,0,255, 21,2,253, 6,2,253, 6]);
overdrive.send(recover, data, {name:"RETRY.BIN"});
check(recover.output[399] === 4 && recover.output[401] === 2 && recover.output[533] === 4,
    "overdrive NAK retransmits requested block with ACKs");
var telink = new FTS1MemoryStream(FTS1Bytes.concat(link.telinkHeader({
    name:"TEST.BIN", size:200, timestamp:1700000000}, true), block1, block2, [4]));
var classic = link.receive(telink, {});
check(classic.metadata.name === "TEST.BIN" && classic.metadata.timestamp === 1700000000 &&
    FTS1Bytes.equal(telink.output, [67, 6, 6, 6, 6]) && FTS1Bytes.equal(classic.data, data),
    "TeLink DOS timestamp and bare ACKs");

var raw = new FTS1RawIfcico({blockSize:1024});
var rawFrame = raw.frame(FTS1RawIfcico.DATA, [1, 2, 3]);
var rawStream = new FTS1MemoryStream(rawFrame);
var parsedFrame = raw.readFrame(rawStream);
check(parsedFrame.type === "data" && FTS1Bytes.equal(parsedFrame.data, [1, 2, 3]),
    "raw ifcico frame round trip");

check(FTS1Modem7.unformat(FTS1Modem7.format("lower.txt")) === "LOWER.TXT",
    "MODEM7 8.3 conversion");

var barkPacket = FTS1Bark.encode({filename:"FILE.ZIP", timestamp:123,
    password:"SECRET"});
var barkRequest = FTS1Bark.read(new FTS1MemoryStream(barkPacket), 2);
check(barkRequest.filename === "FILE.ZIP" && barkRequest.timestamp === 123 &&
    barkRequest.password === "SECRET", "Bark request round trip");

var shortSocket = {
	output:"",
	send:function(data) {
		this.output += data.substr(0, 2);
		return Math.min(data.length, 2);
	}
};
new FTS1SocketStream(shortSocket).write([1, 0, 255, 3, 4]);
check(shortSocket.output === "\x01\x00\xff\x03\x04", "short socket writes preserve bytes");

var failedReceiver = new FTS1MemoryStream(FTS1Bytes.concat(headerPacket, block1,
    block2, [FTS1SeaLink.EOT]));
try {
	link.receive(failedReceiver, {finish:function() { throw new Error("disk full"); }});
	check(false, "failed save must interrupt transfer");
}
catch (error) {
	check(error.message === "disk full" && failedReceiver.output.length === 10,
	    "failed save withholds final ACK");
}

if (failures) throw new Error(failures + " transfer tests failed");
