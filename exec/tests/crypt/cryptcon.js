var x = JSON.stringify(CryptContext.ALGO);
var cc = new CryptContext(CryptContext.ALGO.SHA2);
var y = JSON.stringify(cc);

function hex(bytes) {
	return bytes.split("").map(function (ch) {
		return ("0" + ch.charCodeAt(0).toString(16)).slice(-2);
	}).join("");
}

var vectors = [
	[256, "3e3c7b3ee11557139e4ae2e4a7543a197c20fcf84fb7d67c1c3fef8eafd91244", "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"],
	[384, "6b0bb87dc68e9163d102df1f60c2973a9037a2488e973edf5a210f5ea750ba06a456f6697d4254ce835168cc9c74ba4e", "afd03944d84895626b0825f4ab46907f15f9dadbe4101ec682aa034c7cebc59cfaea9ea9076ede7f4af152e8b2fa9cb6"],
	[512, "0714d8be039da8321f337b101e7c1dd4551f667f3f577afeacdb726c44dda1c20e90fdf744b940c283521e9b37c3a79a6b6f0ef6086fefe4a04c66ccdfc4601a", "87aa7cdea5ef619d4ff0b4241a1d6cb02379f4e2ce4ec2787ad0b30545e17cdedaa833b7d6b8a702038b274eaea3f4e4be9d914eeb61f1702e696c203a126854"]
];

vectors.forEach(function (vector) {
	var hash = new CryptContext(CryptContext.ALGO.SHA2);
	var mac = new CryptContext(CryptContext.ALGO["HMAC-SHA2"]);
	hash.blocksize = mac.blocksize = vector[0] / 8;
	mac.set_key(Array(21).join("\x0b"));
	hash.encrypt("\x00ab");
	hash.encrypt("c\xff");
	mac.encrypt("Hi ");
	mac.encrypt("There");
	mac.encrypt("");
	if (hex(hash.hashvalue) !== vector[1] || hex(mac.hashvalue) !== vector[2])
		throw Error("SHA-" + vector[0] + " digest or HMAC mismatch");
	if (hex(hash.hashvalue) !== vector[1] || hex(mac.hashvalue) !== vector[2])
		throw Error("Finalized digest changed");
	var rejected = false;
	try {
		hash.encrypt("late");
	} catch (e) {
		rejected = true;
	}
	if (!rejected)
		throw Error("Finalized digest accepted more data");
});

var randomMac = new CryptContext(CryptContext.ALGO["HMAC-SHA2"]);
randomMac.generate_key();
if (randomMac.hashvalue.length !== 32)
	throw Error("HMAC with a generated key returned the wrong size");

// A generated AES key can encrypt complete ECB blocks across successive calls.
var blockCipher = new CryptContext(CryptContext.ALGO.AES);
blockCipher.mode = CryptContext.MODE.ECB;
blockCipher.generate_key();
var block = "\x00\xff0123456789abcd";
var encryptedBlock = blockCipher.encrypt(block);
if (encryptedBlock.length !== 16 || encryptedBlock === block
	|| blockCipher.encrypt(block + block) !== encryptedBlock + encryptedBlock)
	throw Error("AES-ECB did not return the encrypted blocks");

function bytes(hexString) {
	return hexString.replace(/../g, function(pair) { return String.fromCharCode(parseInt(pair, 16)); });
}

// NIST SP 800-38A, first two blocks of each AES-128 example.
var aesKey = bytes("2b7e151628aed2a6abf7158809cf4f3c");
var aesIV = bytes("000102030405060708090a0b0c0d0e0f");
var plain = bytes("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51");
[
	["ECB", "3ad77bb40d7a3660a89ecaf32466ef97f5d3d58503b9699de785895a96fdbaaf"],
	["CBC", "7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b2"],
	["CFB", "3b3fd92eb72dad20333449f8e83cfb4ac8a64537a0b3a93fcde3cdad9f1ce58b"]
].forEach(function(vector) {
	var mode = vector[0];
	var aes = new CryptContext(CryptContext.ALGO.AES);
	if (aes.mode !== CryptContext.MODE.CBC || aes.keysize !== 16)
		throw Error("Incorrect AES defaults");
	aes.mode = CryptContext.MODE[mode];
	aes.set_key(aesKey);
	if (mode !== "ECB") aes.iv = aesIV;
	var split = mode === "CFB" ? 3 : 16;
	var cipher = aes.encrypt(plain.slice(0, split)) + aes.encrypt(plain.slice(split));
	if (hex(cipher) !== vector[1]) throw Error("AES-" + mode + " encrypt mismatch");
	if (mode !== "ECB") aes.iv = aesIV;
	if (aes.decrypt(cipher.slice(0, split)) + aes.decrypt(cipher.slice(split)) !== plain)
		throw Error("AES-" + mode + " decrypt mismatch");
});

var sender = new CryptContext(CryptContext.ALGO.AES);
var receiver = new CryptContext(CryptContext.ALGO.AES);
sender.set_key(aesKey);
receiver.set_key(aesKey);
var ciphertext = sender.encrypt(plain);
receiver.iv = sender.iv;
if (sender.iv.length !== 16 || receiver.decrypt(ciphertext) !== plain)
	throw Error("Cannot decrypt with the generated CBC IV");

[
	["000102030405060708090a0b0c0d0e0f1011121314151617", "dda97ca4864cdfe06eaf70a0ec0d7191"],
	["000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f", "8ea2b7ca516745bfeafc49904b496089"]
].forEach(function(vector) {
	var aes = new CryptContext(CryptContext.ALGO.AES);
	aes.mode = CryptContext.MODE.ECB;
	aes.set_key(bytes(vector[0]));
	if (hex(aes.encrypt(bytes("00112233445566778899aabbccddeeff"))) !== vector[1])
		throw Error("AES-" + (aes.keysize * 8) + " key mismatch");
});

function expectFailure(fn) {
	try { fn(); } catch (error) { return; }
	throw Error("Expected AES operation to fail");
}

var checked = new CryptContext(CryptContext.ALGO.AES);
expectFailure(function() { checked.set_key("short"); });
checked.set_key(aesKey);
expectFailure(function() { checked.decrypt(plain); });
expectFailure(function() { checked.iv = "short"; });
checked.iv = aesIV;
expectFailure(function() { checked.encrypt("partial"); });
if (checked.encrypt(plain) !== bytes("7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b2"))
	throw Error("Rejected AES input changed cipher state");
