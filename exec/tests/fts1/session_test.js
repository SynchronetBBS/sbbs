js.load_path_list.unshift(js.exec_dir + "../../load/");
load("fts1/bytes.js");
load("fts1/config.js");
load("fts1/convert.js");
load("fts1/sealink.js");
load("fts1/rawifcico.js");
load("fts1/session.js");

function check(value, message)
{
	if (!value) throw new Error(message);
}

var peer = "1:2/4@fidonet";
var config = {
	mailer:{addresses:["1:2/3@fidonet"], timeout:5, legacyDomain:"fidonet", allowUnknown:true},
	nodes:{},
	nodeAddress:FTS1Config.prototype.nodeAddress,
	echo:{mail_only:function() { return false; }, get_pw:function() { return "PACKET"; }}
};
config.nodes[peer] = {password:"Session", protocol:"auto"};
var spool = {
	primary:{zone:1},
	claimOutbound:function(address) { return address; }
};
var session = new FTS1Session(null, config, spool, false);
check(session.authenticate({address:"1:2/4", password:"SESSION"}), "session password");
check(session.claimOutbound() === peer, "authenticated pickup");
check(!session.authenticate({address:"1:2/5"}), "unknown caller is nonsecure");
check(session.claimOutbound() === null, "unknown caller cannot pick up mail");

var packet = FTS1Legacy.buildPacket([], {origin:peer, destination:config.mailer.addresses[0],
    packetPassword:"packet"});
session.authenticatePacket(packet);
check(session.protected && session.remoteAddress === peer, "classic packet authentication");
packet[26] = 0;
var refused = false;
try { session.authenticatePacket(packet); }
catch (error) { refused = error.name === "FTS1SessionError"; }
check(refused && !session.protected, "wrong packet password denies pickup");

var caller = new FTS1Session(null, config, spool, true);
caller.remoteAddress = peer;
refused = false;
try { caller.authenticate({address:"1:2/5", password:"Session"}); }
catch (error) { refused = error.name === "FTS1SessionError"; }
check(refused, "callout must authenticate the configured destination");

// Reuse the common fields of an empty packet, with two peers at the
// same point in different domains. "fidofood" also looks like a valid
// Type-2+ capability word and its byte-swapped validation copy.
var type22 = FTS1Legacy.buildPacket([], {origin:peer, destination:config.mailer.addresses[0],
    packetPassword:"packet"});
var offset;
for (offset = 4; offset < 16; offset++) type22[offset] = 0;
type22[4] = 7;
type22[6] = 9;
type22[16] = 2;
type22 = FTS1Bytes.concat(type22.slice(0, 38), FTS1Bytes.array("fidofoodFidoNet\0"),
    type22.slice(54));
var point = "1:2/4.7@fidofood";
config.nodes[point] = {password:"Session"};
config.nodes["1:2/4.7@fidonet"] = {password:"Other"};
var parsed = session.authenticatePacket(type22);
check(session.protected && session.remoteAddress === point && session.claimOutbound() === point,
    "Type-2.2 domain selects the correct peer for pickup");
check(parsed.destinationPoint === 9 && parsed.destinationDomain === "fidonet",
    "Type-2.2 destination point and padded domain");
var unqualified = type22.slice(0);
for (offset = 38; offset < 46; offset++) unqualified[offset] = 0;
session.authenticatePacket(unqualified);
check(!session.protected && session.claimOutbound() === null,
    "empty Type-2.2 domain cannot select an ambiguous point");
delete config.nodes["1:2/4.7@fidonet"];
session.authenticatePacket(unqualified);
check(session.protected && session.remoteAddress === point,
    "empty Type-2.2 domain can select a unique point");
var other = FTS1Bytes.concat(type22.slice(0, 38), FTS1Bytes.array("othernet"), type22.slice(46));
session.authenticatePacket(other);
check(!session.protected && session.claimOutbound() === null,
    "explicit unknown domain cannot select the sole numeric match");
