// ACME serializes JWK members in lexical order and uses fixed-width JOSE signatures.
(function() {
	function check(ok, message) { if (!ok) throw new Error(message); }
	var path = system.temp_dir + format("signing-key-%u-%u", time(), random(0x7fffffff));
	var password = "TestAccount";
	mkpath(system.temp_dir);
	try {
		[["RS256", 256], ["ES256", 64], ["ES384", 96], ["ES512", 132]].forEach(function(test) {
			var alg = test[0];
			var key = CryptKeyset.open_signing_key(path, alg, password, alg);
			var reopened = CryptKeyset.open_signing_key(path, alg, password);
			var fields = Object.keys(key.jwk);
			check(key.alg == alg, "Unexpected algorithm for " + alg);
			check(fields.join() == fields.sort().join(), "Noncanonical JWK for " + alg);
			check(JSON.stringify(key.jwk) == JSON.stringify(reopened.jwk), "Public key changed for " + alg);
			var signature = key.sign("prefix\x00suffix");
			check(signature.length == test[1], "Wrong signature width for " + alg);
			if (alg == "RS256") {
				check(signature == reopened.sign("prefix\x00suffix"), "Reopened RSA key signed differently");
				check(signature != key.sign("prefix"), "RSA signing truncated the message");
			}
		});
		var fresh = CryptKeyset.generate_signing_key("ES256");
		CryptKeyset.write_identity(path, "pending", password, fresh);
		var reopened = CryptKeyset.read_identity(path, "pending", password);
		check(reopened.certificate_chain === undefined, "Pending key unexpectedly has a certificate");
		check(JSON.stringify(fresh.jwk) == JSON.stringify(reopened.jwk), "Stored CSR key changed");
		var names = ["primary.example", "alternate.example"];
		check(reopened.create_csr(names, "Test BBS", true).indexOf("-----BEGIN CERTIFICATE REQUEST-----") === 0,
		    "Expected a PEM certificate request");
		check(reopened.create_csr(names).charCodeAt(0) === 0x30, "Expected a DER certificate request");
		var invalid = 0;
		[[], ["example", "example"], ["bad\x00name"], ["\u0161.example"]].forEach(function(bad) {
			try { reopened.create_csr(bad); } catch (error) { ++invalid; }
		});
		check(invalid === 4, "Accepted an invalid certificate request name");
		check(CryptKeyset.open_signing_key(path, "missing", password) === undefined, "Created an unrequested key");
		var rejected = false;
		try { CryptKeyset.open_signing_key(path, "RS256", "wrong-password", "RS256"); }
		catch (error) { rejected = true; }
		check(rejected, "Accepted a wrong keyset password");
	} finally {
		file_remove(path);
		file_remove(path + ".lock");
	}
})();
