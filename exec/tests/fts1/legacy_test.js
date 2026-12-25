js.load_path_list.unshift(js.exec_dir + "../../load/");
load("fts1/bytes.js");
load("fts1/emsi.js");
load("fts1/yoohoo.js");
load("fts1/convert.js");

var failures = 0;
function check(value, message) { if (!value) { print("FAIL: " + message); failures++; } }

var info = {addresses:["1:2/3@fidonet"], password:"Secret", linkCodes:["8N1"],
    acceptRequests:true, systemName:"Test } System", location:"Here", sysop:"Op",
    phone:"-Unpublished-", flags:"CM,XA", version:"1", protocols:["TCP", "SLK"]};
var emsiPacket = FTS1Emsi.packet(FTS1Emsi.buildData(info, false));
var emsi = FTS1Emsi.parseData(emsiPacket);
check(emsi.addresses[0] === "1:2/3@fidonet", "EMSI address round trip");
check(emsi.password === "Secret", "EMSI password round trip");
check(emsi.compatibility[0] === "TCP", "EMSI caller preference preserved");
check(emsi.addons.IDENT[0] === info.systemName, "EMSI system name round trip");

[true, false].forEach(function(allow) {
	var defaults = {addresses:info.addresses, acceptRequests:allow};
	var packet = FTS1Emsi.packet(FTS1Emsi.buildData(defaults, false));
	var ident = FTS1Emsi.parseData(packet).addons.IDENT;
	check(ident[5] === (allow ? "CM,XA" : "CM"), "EMSI default flags follow session request policy");
});

var hello = FTS1YooHoo.build(info);
var parsedHello = FTS1YooHoo.parse(hello);
check(parsedHello.address === "1:2/3@fidonet", "YooHoo address round trip");
check(parsedHello.acceptRequests, "YooHoo FREQ capability");

var message = {kind:"NetMail", origin:"1:2/3@fidonet",
	    destination:"1:2/4@fidonet", toUser:"Destination", fromUser:"Origin",
    subject:"Subject", timestamp:946684800, messageText:"Hello\n",
    messageId:"1:2/3@fidonet 12345678", additionalKludgeLines:[]};
var context = {origin:"1:2/3@fidonet", destination:"1:2/4@fidonet",
    packetPassword:"secret", offsetSeconds:0};
var packet = FTS1Legacy.buildPacket([message], context);
var parsedPacket = FTS1Legacy.parsePacket(packet, {domain:"fidonet",
    packetPassword:"SECRET", defaultCharset:"ASCII", offsetSeconds:0});
check(parsedPacket.messages.length === 1, "one packed message parsed");
check(parsedPacket.messages[0].messageText === "Hello\n", "message text normalized");
check(parsedPacket.messages[0].origin === message.origin, "message origin round trip");
check(parsedPacket.messages[0].destination === message.destination,
    "message destination round trip");
check(FTS1Legacy.parsePacket(FTS1Bytes.concat(packet, [0x1a, 0x1a]), {
    domain:"fidonet", packetPassword:"SECRET", defaultCharset:"ASCII",
    offsetSeconds:0}).messages.length === 1, "classic XMODEM packet padding accepted");
try {
	FTS1Legacy.parsePacket(FTS1Bytes.concat(packet, [0x1a, 0]), {
	    domain:"fidonet", packetPassword:"SECRET", defaultCharset:"ASCII",
	    offsetSeconds:0});
	check(false, "non-XMODEM packet trailer rejected");
}
catch (packetError) { check(true, "non-XMODEM packet trailer rejected"); }

// Type-2.2 shares the baud field with Type-2 and overlaps both
// capability words with the eight-byte originating domain.
var header = packet.slice(0, 58);
header[16] = 2;
header[45] |= 0x80;
check(FidoPkt.detect(FTS1Bytes.string(header)) === FidoPkt.type.TWO_PLUS,
    "nonzero day and capability bit 15 preserve Type-2+");
for (var i = 38; i < 58; i++) header[i] = 0;
check(FidoPkt.detect(FTS1Bytes.string(header)) === FidoPkt.type.TWO,
    "zero capability words and a real date identify Type-2");
for (i = 8; i < 16; i++) header[i] = 0;
header[15] = 1;
check(FidoPkt.detect(FTS1Bytes.string(header)) === FidoPkt.type.TWO,
    "all eight Type-2.2 reserved bytes must be zero");
header[15] = 0;
header[18] = 3;
check(FidoPkt.detect(FTS1Bytes.string(header)) === undefined,
    "wrong packet version rejected even with Type-2.2 subversion");
header[18] = 2;
var raw = FTS1Bytes.string(header.slice(0, 38)) + "fidofoodfidonet\0" +
    FTS1Bytes.string(packet.slice(54));
var decoded = FTS1Legacy.parsePacket(raw, {domain:"fidonet", packetPassword:"SECRET",
    defaultCharset:"ASCII", offsetSeconds:0});
check(decoded.packet.originDomain === "fidofood" && decoded.messages.length === 1,
    "Type-2.2 domain takes precedence over apparent Type-2+ capability words");
if (typeof jsdoor_revision === "undefined") {
	load("fido.js");
	var fidoPacket = new FIDO.Packet(raw);
	check(fidoPacket.type === FIDO.Packet.type.TWO_TWO && fidoPacket.origDomain === "fidofood" &&
	    fidoPacket.destDomain === "fidonet", "FIDO.Packet reads full and padded domains");
}

// Type-2e carries a point's net directly while Type-2+ uses AuxNet.
["2e", "2+", "2.2"].forEach(function(type) {
	var greeting = FTS1Legacy.buildPacket([], {packetType:type, origin:"1:2/3.7@fidofood",
	    destination:"1:2/4.9@fidonet", packetPassword:"12345678"});
	var parsed = FTS1Legacy.packetHeader(greeting, 1);
	check(greeting.length === 60 && parsed.originPoint === 7 && parsed.destinationPoint === 9 &&
	    parsed.originNet === 2 && parsed.password === "12345678", type + " greeting round trip");
	check(FTS1Bytes.readU16le(greeting, 20) === (type === "2+" ? 0xffff : 2),
	    type + " origin net encoding");
	if (type === "2.2")
		check(parsed.originDomain === "fidofood" && parsed.destinationDomain === "fidonet",
		    "Type-2.2 encodes both domains");
	else
		check(FTS1Bytes.readU16le(greeting, 38) === (type === "2+" ? 2 : 0),
		    type + " auxiliary net encoding");
});

var matrix = {XA:"1111", XB:"1110", XC:"1011", XP:"1100", XR:"1010", XW:"0010", XX:"0011", CM:"0000"};
Object.keys(matrix).forEach(function(flag) {
	var flags = {};
	flags[flag] = true;
	var caps = FTNRequest.capabilities(flags);
	check([caps.bark, caps.barkUpdate, caps.wazoo, caps.wazooUpdate].map(Number).join("") === matrix[flag],
	    "FTS-5001 request capabilities for " + flag);
});
check(!FTNRequest.capabilities({XA:"bad"}).bark, "reject invalid request flag");
var req = FTS1Legacy.encodeReq([{filename:"NODELIST.*", timestamp:1234},
    {filename:"FILE.ZIP", password:"PASS", timestamp:123, through:true}]);
var parsedReq = FTS1Legacy.parseReq(req);
check(FTS1Bytes.string(req) === "NODELIST.* +1234\rFILE.ZIP !PASS -123\r", "REQ action format");
check(parsedReq.requests[1].through && parsedReq.requests[1].password === "PASS", "REQ cutoff and password");
check(parsedReq.requests.length === 2, "REQ actions round trip");
check(parsedReq.requests[0].timestamp === 1234, "REQ timestamp round trip");
check(FTS1Legacy.decodeText([0x9e], "CP850") === "\u00d7", "CP850 decode");
check(FTS1Legacy.decodeText([0x80], "CP866") === "\u0410", "CP866 decode");
check(FTS1Legacy.decodeText([0x8d], "CP895") === "\u013a",
    "CP895 preserves byte 8D as a character");
check(FTS1Legacy.decodeText([65, 0x8d, 66], "ASCII") === "AB",
    "ASCII soft return is ignored");

var distribution = {kind:"File", origin:"1:2/3@fidonet", area:"TEST",
    filename:"Long release name.zip", contents:[1, 2, 3], timestamp:123,
    shortDescription:"Test file", longDescriptionLines:[]};
var generatedTic = FTS1Legacy.encodeTic(distribution,
    {origin:"1:2/3@fidonet", destination:"1:2/4@fidonet", password:"SECRET"});
var parsedTic = FTS1Legacy.parseTic(generatedTic.data, distribution.contents,
    {domain:"fidonet", password:"secret"});
check(parsedTic.item.filename === distribution.filename,
    "TIC and companion round trip long filename");

check(parsedTic.item.origin === distribution.origin, "TIC origin uses FTN addressing");

if (failures) throw new Error(failures + " legacy tests failed");
