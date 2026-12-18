// system.random_password([length]): a password of the kind given to new
// users: letters and digits, none easily mistaken for others (0/O, 1/I/L),
// at least the system's minimum password length and at most the maximum

var failures = [];
var min = Math.max(8, system.min_password_length);
var valid = /^[2-9A-HJKMNP-Z]+$/;

function check(desc, got, expect)
{
	if (got !== expect)
		failures.push(format("%s = %s, expected %s", desc, got, expect));
}

var seen = {};
var distinct = 0;
for (var i = 0; i < 100; i++) {
	var pw = system.random_password();
	if (typeof pw !== "string" || !valid.test(pw))
		failures.push("random_password() = '" + pw + "', invalid characters");
	else if (pw.length !== min)
		failures.push(format("random_password().length = %d, expected %d", pw.length, min));
	if (!seen[pw]) {
		seen[pw] = true;
		distinct++;
	}
}
if (distinct < 2)
	failures.push("100 calls gave " + distinct + " distinct password(s)");

check("random_password(0).length", system.random_password(0).length, min);
check("random_password(20).length", system.random_password(20).length
	, Math.min(Math.max(20, system.min_password_length), system.max_password_length));
check("random_password(1000).length", system.random_password(1000).length
	, system.max_password_length);
check("random_password(1).length", system.random_password(1).length
	, Math.max(1, system.min_password_length));
if (!valid.test(system.random_password(1000)))
	failures.push("random_password(1000) has invalid characters");

// With a User object: only passwords check_pass() accepts for that user,
// e.g. none containing their alias or handle (an in-memory user, number 0)
var u = new User(0);
u.alias = "A";
u.handle = "A";
var with_a = 0;
for (var i = 0; i < 200; i++) {
	var pw = system.random_password(0, u);
	if (typeof pw !== "string" || !valid.test(pw) || pw.length !== min)
		failures.push("random_password(0, user) = '" + pw + "'");
	else if (pw.indexOf("A") >= 0)
		with_a++;
}
if (with_a)
	failures.push(with_a + " of 200 random_password(0, user) contain the alias 'A'");
// Without one, about a quarter contain an A
var plain_a = 0;
for (var i = 0; i < 200; i++)
	if (system.random_password().indexOf("A") >= 0)
		plain_a++;
if (plain_a === 0)
	failures.push("none of 200 random_password() contain an 'A'");

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
