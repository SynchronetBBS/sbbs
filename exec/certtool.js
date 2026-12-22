var ctrl = backslash(system.ctrl_dir);
var active = ctrl + "tls.keys";
var pending = ctrl + "csr.keys";
var domains = [system.inet_addr];
var main = new File(ctrl + "main.ini");
if (!main.open("r", true))
	throw new Error("Unable to open " + main.name);
var password = main.iniGetValue(null, "password", "");
main.close();

function filename(option)
{
	var i = argv.indexOf(option) + 1;
	if (i >= argc)
		throw new Error("No filename specified for " + option);
	return argv[i];
}

function active_key()
{
	return CryptKeyset.read_identity(active, "tls", password, ctrl + "ssl.cert", "ssl_cert");
}

function pending_key()
{
	var reason = "";
	try {
		var key = CryptKeyset.read_identity(pending, "tls", password, ctrl + "csr.cert", "ssl_cert");
		if (key)
			return key;
	} catch (e) {
		reason = " (" + e + ")";
	}
	throw new Error("Cannot load the private key for this certificate reply" + reason
	    + ". Restore the matching csr.keys (csr.cert on first upgrade), or run certtool.js --csr and have the new request signed.");
}

function install(key, chain)
{
	if (!key || !chain)
		throw new Error("A private key and its certificate chain are required");
	var settings = new File(ctrl + "letsyncrypt.ini");
	var shared = false;
	if (settings.exists) {
		if (!settings.open("r", true))
			throw new Error("Unable to open " + settings.name);
		try {
			shared = settings.iniGetValue(null, "GroupReadableKeyFile", false);
		} finally {
			settings.close();
		}
	}
	if (argv.indexOf("--recover") !== -1)
		CryptKeyset.recover_identity(active, "tls", password, key, chain, shared);
	else {
		active_key(); // Finish any legacy import before replacing its identity.
		CryptKeyset.write_identity(active, "tls", password, key, chain, shared);
	}
	if (!file_touch(ctrl + "recycle"))
		throw new Error("Certificate installed but unable to signal recycle");
}

for (var i = 0; i < argc; i++) {
	if (argv[i] === "--domain" && i + 1 < argc) {
		var domain = argv[++i];
		if (domains.indexOf(domain) < 0)
			domains.push(domain);
	}
}
if (argv.indexOf("--csr") !== -1) {
	var key = CryptKeyset.generate_signing_key("RS256");
	var csr = key.create_csr(domains, system.name, true);
	CryptKeyset.write_identity(pending, "tls", password, key);
	print(csr);
}
if (argv.indexOf("--import") !== -1) {
	var f = new File(filename("--import"));
	if (!f.open("rb"))
		throw new Error("Unable to open " + f.name);
	var chain = f.read();
	f.close();
	var key;
	if (/-----BEGIN [A-Z ]*PRIVATE KEY-----/.test(chain)) {
		var block = /-----BEGIN ((?:ENCRYPTED |RSA |EC )?PRIVATE KEY)-----[\s\S]*?-----END \1-----/.exec(chain);
		if (!block)
			throw new Error("Invalid private key in combined PEM");
		chain = chain.slice(0, block.index) + chain.slice(block.index + block[0].length);
		if (/-----BEGIN [A-Z ]*PRIVATE KEY-----/.test(chain))
			throw new Error("Combined PEM contains more than one private key");
		key = block[1] === "ENCRYPTED PRIVATE KEY"
		    ? CryptKeyset.import_signing_key(block[0], password)
		    : CryptKeyset.import_signing_key(block[0]);
	} else
		key = pending_key();
	install(key, chain);
	print("Certificate imported.");
}
if (argv.indexOf("--import-pkcs12") !== -1) {
	var identity = CryptKeyset.read_identity(filename("--import-pkcs12"), null, password);
	install(identity, identity && identity.certificate_chain);
	print("Certificate imported.");
}
if (argv.indexOf("--export-pkcs12") !== -1) {
	var target = filename("--export-pkcs12");
	if (!/\.p12$/i.test(target))
		throw new Error("Filename must end in .p12");
	var identity = active_key();
	if (!identity || !identity.certificate_chain)
		throw new Error("No installed TLS identity");
	CryptKeyset.write_identity(target, "tls", password, identity, identity.certificate_chain, false, true);
	print("Certificate exported.");
}
