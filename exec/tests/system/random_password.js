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

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
