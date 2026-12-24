/* Services can recycle only when all counted clients have disconnected. */
"use strict";
load(js.exec_dir + "lib.sjs");
load(js.exec_dir + "state-fixture.sjs");

function service_state() {
	var s = new_state();
	load(s, "ircd/unregistered.js");
	s.RBL = [];
	s.VERSION = "test";
	s.IRCClient_server_notice = function() {};
	s.js.setInterval = function() { return 1; };
	s.server.clients = 0;
	s.server.removals = 0;
	s.server.client_add = function(sock) {
		check(!sock.counted);
		sock.counted = true;
		this.clients++;
	};
	s.server.client_remove = function(sock) {
		this.removals++;
		check(sock.counted && !sock.closed, "Removed an uncounted or closed socket");
		sock.counted = false;
		this.clients--;
	};
	return s;
}

function client_socket() {
	return {remote_ip_address:"127.0.0.1", remote_port:40000, descriptor:42,
		is_connected:true, on:function() { return 1; }, clearOn:function() {},
		send:function(line) { return line.length; },
		close:function() { this.closed = true; this.is_connected = false; }};
}

/* Registration hands the same socket and queues to a new IRC object. */
function handoff(s, sock, client) {
	delete s.Unregistered[sock.irc.id];
	client.recvq = sock.irc.recvq;
	client.sendq = sock.irc.sendq;
	client.socket = sock;
	sock.irc = client;
}

run_tests({
	"disconnect and rejection before registration each release one client": function() {
		var s = service_state(), a = client_socket(), b = client_socket();
		s.register_accepted_socket(a);
		s.register_accepted_socket(b);
		check(s.server.clients == 2);
		a.is_connected = false;
		s.Socket_Recv.call(a);
		check(a.closed && s.server.clients == 1, "Disconnected client still counted");
		b.irc.quit("Rejected");
		check(b.closed && s.server.clients == 0);
	},
	"an outgoing connection ending before registration leaves other clients alone": function() {
		var s = service_state(), incoming = client_socket(), outgoing = client_socket();
		s.register_accepted_socket(incoming);
		outgoing.outbound = true;
		var client = new s.Unregistered_Client(s.Generate_ID(), outgoing);
		client.quit("Connection lost");
		check(outgoing.closed && s.server.clients == 1);
		s.Close_All_Sockets();
		check(incoming.closed && s.server.clients == 0);
	},
	"registered user quit releases the accepted socket": function() {
		var s = service_state(), sock = client_socket();
		s.register_accepted_socket(sock);
		var user = new_user(s, "Local");
		handoff(s, sock, user);
		user.quit("Leaving");
		check(sock.closed && s.server.clients == 0);
	},
	"server link teardown only releases incoming connections": function() {
		var s = service_state(), incoming = client_socket(), outgoing = client_socket();
		s.register_accepted_socket(incoming);
		outgoing.outbound = true;
		new s.Unregistered_Client(s.Generate_ID(), outgoing);
		[outgoing, incoming].forEach(function(sock) {
			var peer = new_peer(s, "peer.test", true);
			handoff(s, sock, peer);
			check(s.server.clients == 1);
			s.Server_Quit.call(peer, "Disconnected", true);
			check(sock.closed);
		});
		check(s.server.clients == 0);
	},
	"restart and exit hook together release a pending client only once": function() {
		var s = service_state(), sock = client_socket();
		s.exit = function() {};
		s.register_accepted_socket(sock);
		s.terminate_everything("Restarting");
		check(sock.closed && s.server.clients == 0);
		s.Close_All_Sockets();
		check(s.server.clients == 0 && s.server.removals == 1);
	}
});
