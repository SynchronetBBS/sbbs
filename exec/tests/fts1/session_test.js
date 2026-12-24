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
