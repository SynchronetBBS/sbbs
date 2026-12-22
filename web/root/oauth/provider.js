// Shared by the SSJS endpoints and the offline administration command.
"use strict";

function token()
{
	var mac = new CryptContext(CryptContext.ALGO["HMAC-SHA2"]);
	mac.generate_key();
	mac.encrypt("Synchronet OIDC");
	mac.encrypt("");
	if (mac.hashvalue.length !== 32)
		throw new Error("Random key generation failed");
	return url64(base64_encode(mac.hashvalue));
}

function url64(s)
{
	return s.replace(/=/g, "").replace(/\+/g, "-").replace(/\//g, "_");
}

function digest(s)
{
	return sha256_calc(s, true);
}

function equal(a, b)
{
	if (typeof a !== "string" || typeof b !== "string") return false;
	var diff = a.length ^ b.length;
	for (var i = 0; i < b.length; i++)
		diff |= a.charCodeAt(i) ^ b.charCodeAt(i);
	return diff === 0;
}

function openDatabase(create)
{
	var path = system.ctrl_dir + "oidc.sqlite";
	if (!create && !file_exists(path)) throw new Error("Initialize the OIDC provider first");
	var db = new SQLite(path);
	db.exec("PRAGMA foreign_keys=ON");
	return db;
}

// SQLite index and foreign-key table names are local to their database.
function createRegistry(db, owned)
{
	var schema = owned ? "apps." : "main.";
	db.exec("CREATE TABLE " + schema + "clients (id TEXT PRIMARY KEY, secret TEXT NOT NULL, ars TEXT NOT NULL, enabled INTEGER NOT NULL DEFAULT 1" +
	    (owned ? ", name TEXT NOT NULL UNIQUE" : "") + ");" +
	    "CREATE TABLE " + schema + "callbacks (client TEXT REFERENCES clients(id) ON DELETE CASCADE, uri TEXT NOT NULL, PRIMARY KEY(client,uri));" +
	    "CREATE TABLE " + schema + "grants (hash TEXT PRIMARY KEY, kind TEXT NOT NULL, client TEXT REFERENCES clients(id) ON DELETE CASCADE, uri TEXT NOT NULL, challenge TEXT NOT NULL, scope TEXT NOT NULL, nonce TEXT, num INTEGER NOT NULL, sub TEXT NOT NULL, auth_time INTEGER NOT NULL, expires INTEGER NOT NULL);" +
	    "CREATE INDEX " + schema + "grant_expiry ON grants(expires)");
}

function schema(db)
{
	db.transaction(function () {
		db.exec("CREATE TABLE sessions (hash TEXT PRIMARY KEY, num INTEGER NOT NULL, sub TEXT NOT NULL, stamp TEXT NOT NULL, webkey TEXT, created INTEGER NOT NULL, seen INTEGER NOT NULL)");
		createRegistry(db, false);
	});
}

// A tilde keeps these IDs outside the sysop and member registration namespaces.
function dynamicClientId(id)
{
	return /^dyn~[A-Za-z0-9_-]{43}$/.test(id);
}

function validCallback(uri)
{
	return typeof uri === "string" && uri.length <= 4096 &&
	    /^https:\/\/[A-Za-z0-9.-]+(:[0-9]+)?(\/[^\s#\\]*)?$/.test(uri) && !/[\x00-\x20\x7f]/.test(uri);
}

// The flat ####.oidc file is removed by newuserdat() when a slot is reused.
// Allocate subjects inside the issuing transaction to serialize first use.
function subject(num, create)
{
	var path = system.data_dir + format("user/%04u.oidc", num);
	if (create && !file_exists(path)) {
		var id = token();
		if (!file_mutex(path, id, 0)) throw new Error("Could not create subject");
	}
	var f = new File(path);
	if (!f.open("rb", true)) {
		if (file_exists(path)) throw new Error("Cannot read subject");
		return null;
	}
	try {
		var sub = f.read();
		if (!/^[A-Za-z0-9_-]{43}$/.test(sub)) throw new Error("Invalid subject file");
		return sub;
	} finally {
		f.close();
	}
}

var algorithms = ["ES256", "ES384", "ES512", "RS256"];

function keyPassword()
{
	var f = new File(system.ctrl_dir + "main.ini");
	if (!f.open("r", true)) throw new Error("Cannot read main.ini");
	try {
		var pass = f.iniGetValue(null, "Password", "");
		if (!pass) throw new Error("Missing keyset password");
		return pass;
	} finally { f.close(); }
}

var keyPath = system.ctrl_dir + "oid.keys";
var previousKeyPath = system.ctrl_dir + "oid.key";

// Host-labelled keys from the original provider retain their published key ID.
function readKeys(pass)
{
	var keys = [];
	[system.host_name].concat(algorithms.map(function (alg) { return "OIDC " + alg; })).forEach(function (label, i) {
		var key = CryptKeyset.open_signing_key(keyPath, label, pass);
		if (!key) return;
		if (algorithms.indexOf(key.alg) < 0 || (key.alg === "RS256" && key.bits < 2048) ||
		    (i && key.alg !== algorithms[i-1])) throw new Error("Unsupported signing key for " + label);
		keys.push({key:key, alg:key.alg, kid:i ? keyThumbprint(key) : "1"});
	});
	return keys;
}

function missingKeys(keys, wanted)
{
	return wanted.filter(function (alg) {
		return !keys.some(function (key) { return key.alg === alg; });
	});
}

function signingKeys(extra)
{
	var wanted = ["ES256", "RS256"];
	if (extra !== undefined) {
		if (algorithms.indexOf(extra) < 0) throw new Error("Unknown signing algorithm");
		if (wanted.indexOf(extra) < 0) wanted.push(extra);
	}
	// Serialize initialization with hosts still publishing the Cryptlib keyset.
	var pass = keyPassword(), lock = previousKeyPath + ".lock";
	var until = Date.now() + 30000;
	while (true) {
		if (!file_exists(lock) && file_exists(keyPath)) {
			var keys = readKeys(pass);
			if (!missingKeys(keys, wanted).length) return keys;
		}
		if (file_mutex(lock, "OIDC key generation", 300)) break;
		if (Date.now() >= until) throw new Error("Signing keyset is busy");
		mswait(50);
	}
	try {
		if (!file_exists(keyPath) && file_exists(previousKeyPath))
			CryptKeyset.open_signing_key(keyPath, system.host_name, pass, null, previousKeyPath);
		var current = file_exists(keyPath) ? readKeys(pass) : [];
		var missing = missingKeys(current, wanted);
		if (!missing.length) return current;
		missing.forEach(function (alg) {
			CryptKeyset.open_signing_key(keyPath, "OIDC " + alg, pass, alg, previousKeyPath);
		});
		return readKeys(pass);
	} finally {
		file_remove(lock);
	}
}

function signingKey(alg)
{
	var keys = signingKeys();
	if (alg === undefined) return keys[0];
	for (var i = 0; i < keys.length; i++) {
		if (keys[i].alg === alg) return keys[i];
	}
	throw new Error("Signing key unavailable: " + alg);
}

function addKey(alg)
{
	if (algorithms.indexOf(alg) < 0) throw new Error("Unknown signing algorithm");
	return signingKeys(alg).filter(function (key) { return key.alg === alg; })[0];
}

function jwk(signer)
{
	var result = {use:"sig", alg:signer.alg, kid:signer.kid};
	var pub = signer.key.jwk;
	Object.keys(pub).forEach(function (field) { result[field] = pub[field]; });
	return result;
}

// RFC 7638 hashes the public fields in lexicographic order.
function keyThumbprint(key)
{
	var k = key.jwk;
	var fields = k.kty === "RSA" ? {e:k.e, kty:k.kty, n:k.n} : {crv:k.crv, kty:k.kty, x:k.x, y:k.y};
	return url64(sha256_calc(JSON.stringify(fields)));
}

function sign(claims, signer)
{
	var header = {alg:signer.alg, kid:signer.kid, typ:"JWT"};
	var input = url64(base64_encode(JSON.stringify(header))) + "." +
	    url64(base64_encode(JSON.stringify(claims)));
	return input + "." + url64(base64_encode(signer.key.sign(input)));
}

// Older client registries have no signing_alg column and use the OIDC default.
// Called within the transaction creating the client, including for attached DBs.
function setSigningAlg(db, registry, id, alg)
{
	if (alg === "RS256") return;
	if (!db.query("PRAGMA " + registry + "table_info(clients)").some(function (c) { return c.name === "signing_alg"; }))
		db.exec("ALTER TABLE " + registry + "clients ADD COLUMN signing_alg TEXT");
	db.run("UPDATE " + registry + "clients SET signing_alg=? WHERE id=?", [alg,id]);
}

({token:token, url64:url64, digest:digest, equal:equal, openDatabase:openDatabase,
    schema:schema, dynamicClientId:dynamicClientId, createRegistry:createRegistry, validCallback:validCallback, subject:subject, signingKey:signingKey, signingKeys:signingKeys,
    addKey:addKey, setSigningAlg:setSigningAlg, jwk:jwk, sign:sign});
