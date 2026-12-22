var f = new File(js.exec_dir + 'test.crt');
f.open('r');
f.readln(65535);
var b64 = f.readln(65535);
f.close();
var raw = base64_decode(b64, 819);
var c = new CryptCert(raw);
for (var i in c) {
	var val = c[i];
	if (val === undefined)
		continue;
}
var x = JSON.stringify(c);


if (c.commonname !== 'nix.synchro.net' || c.certtype !== CryptCert.TYPE.CERTIFICATE
    || c.validfrom.getTime() !== Date.UTC(2021, 1, 25, 8, 36, 5)
    || c.validto.getTime() !== Date.UTC(2021, 4, 26, 8, 36, 5))
	throw new Error("Incorrect X.509 subject, type or validity dates");
if (c.check() || c.trusted_implicit || c.ca)
	throw new Error("Imported leaf acquired trust");
var pem = c.export_cert(CryptCert.FORMAT.TEXT_CERTIFICATE);
if (new CryptCert(pem).export_cert(CryptCert.FORMAT.CERTIFICATE) !== raw)
	throw new Error("Certificate encoding round trip changed the DER");
c.destroy();
