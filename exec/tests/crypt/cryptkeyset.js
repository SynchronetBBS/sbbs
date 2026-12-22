(function() {
	function rejected(fn) {
		try { fn(); } catch (e) { return; }
		throw new Error("Expected the keyset operation to fail");
	}
	var path = system.temp_dir + format("keyset-%u-%u", time(), random(0x7fffffff));
	var password = "Keyset test";
	var ks;
	mkpath(system.temp_dir);
	try {
		ks = CryptKeyset(path, CryptKeyset.KEYOPT.CREATE, password);
		var key = CryptKeyset.generate_signing_key("ES256");
		ks.add_private_key("account", key);
		rejected(function() { ks.add_private_key("account", key); });
		ks.close();

		ks = new CryptKeyset(path, CryptKeyset.KEYOPT.READONLY, password);
		if (JSON.stringify(key.jwk) !== JSON.stringify(ks.get_private_key("account").jwk))
			throw new Error("Reopened keyset returned a different public key");
		rejected(function() { ks.delete_key("account"); });
		ks.close();
		rejected(function() { ks.get_private_key("account"); });

		ks = CryptKeyset(path, CryptKeyset.KEYOPT.NONE, password);
		ks.delete_key("account");
		ks.close();
		ks = null;
		if (CryptKeyset.open_signing_key(path, "account", password) !== undefined)
			throw new Error("Deleted key survived reopening the keyset");
	} finally {
		if (ks) { try { ks.close(); } catch (e) {} }
		file_remove(path);
		file_remove(path + ".lock");
	}
})();
