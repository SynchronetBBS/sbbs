// Run with tls-policy.py and its isolated sockopts.ini.
"use strict";
function check(ok, message) {
	if (!ok) throw new Error(message);
}
function rejects(fn) {
	try { fn(); } catch (e) { return; }
	throw new Error("Expected TLS policy rejection");
}
var sock = new Socket();
var port = Number(argv[0]);
var mode = argv[1];
if (mode === "invalid") {
	rejects(function() { return sock.tls_policy; });
} else if (mode === "settings") {
	check(sock.tls_policy.require_ems === false, "client EMS default");
	check(sock.tls_server_policy.require_ems === true, "server EMS default");
	check(sock.tls_policy.max_certificate_chain_size === 81000, "client default");
	check(sock.tls_server_policy.max_certificate_chain_size === 82000, "server default");
	check(sock.tls_server_policy.server_cipher_preference === false, "server preference");
	sock.tls_server_policy = {server_cipher_preference:true, min_version:103};
	check(sock.tls_server_policy.min_version === 103, "server update");
	check(sock.tls_policy.min_version === 102, "server update leaked into client");
	sock.tls_server_policy = null;
	check(sock.tls_server_policy.server_cipher_preference === false, "server reset");
	var copy = sock.tls_policy;
	copy.min_version = 103;
	check(sock.tls_policy.min_version === 102, "getter exposed live settings");
	sock.tls_policy = {min_version:103};
	[{max_version:102}, {max_certificate_chain_size:0}, {require_ems:1},
	 {server_cipher_preference:true}, {min_version:102, typo:true}, []].forEach(function(value) {
		rejects(function() { sock.tls_policy = value; });
		check(sock.tls_policy.min_version === 103, "non-atomic update");
	});
	sock.tls_policy = null;
	check(sock.tls_policy.min_version === 102, "reset");
	sock.tls_policy = {max_certificate_chain_size:83000};
	check(sock.connect("localhost", port), "connect");
	check(sock.tls_policy.max_certificate_chain_size === 83000, "pre-connect override lost");
	check(!sock.tls_policy.middlebox_compatibility, "wildcard field lost");
	check(sock.tls_policy.max_version === 102, "exact host should win");
	sock.tls_policy = null;
	check(sock.tls_policy.max_certificate_chain_size === 84000, "host default");
	check(sock.tls_server_policy.max_certificate_chain_size === 82000, "host leaked to server");
} else if (mode === "mqtt") {
	var mqtt = new MQTT();
	mqtt.tls_mode = 1; // MQTT_TLS_CERT
	mqtt.tls_ca_cert = argv[2];
	check(mqtt.connect("localhost", port), "native MQTT connection");
	mqtt.disconnect();
} else if (mode === "async") {
	check(sock.connect("127.0.0.1", port), "connect");
	sock.tls_policy = {min_version:102, max_version:102};
	check(sock.connectTLS(function() {
		check(this.ssl_session && this.tls_policy.max_version === 102, "async policy");
		rejects(function() { sock.tls_policy = null; });
		this.close();
		print("PASS async");
	}, 5), "connectTLS");
	rejects(function() { sock.tls_policy = null; });
	js.do_callbacks = true;
} else {
	load("http.js");
	var req = new HTTPRequest();
	req.follow_redirects = 1;
	if (mode === "override")
		req.tls_policy = {min_version:103, max_version:103};
	if (mode === "chain")
		req.tls_policy = {max_certificate_chain_size:128};
	var url = "https://localhost:" + port + "/";
	if (mode === "strict")
		req.tls_policy = {require_ems:true};
	if (mode === "ems" || mode === "strict") {
		var message;
		try { req.Get(url); } catch (e) { message = String(e); }
		check(/Extended Master Secret/.test(message), "EMS rejection: " + message);
	} else if (mode === "host" || mode === "default") {
		req.Get(url);
		check(req.response_code === 200, mode + " policy did not apply");
	} else if (mode === "chain")
		rejects(function() { req.Get(url); });
	else
		check(req.Get(url) === "OK", "HTTP response");
}
if (mode !== "async") {
	sock.close();
	print("PASS " + mode);
}
