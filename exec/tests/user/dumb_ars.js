// The DUMB ARS keyword, evaluated from the user record (no live terminal):
// true when the user has neither ANSI nor the PETSCII character set, the
// settings for which a session gets a terminal that can't move the cursor

function check(ars, expect)
{
	var got = user.compare_ars(ars);
	if (got !== expect)
		throw new Error(format("user.compare_ars('%s') = %s, expected %s", ars, got, expect));
}

var dumb = !user.compare_ars("ANSI|PETSCII");
check("DUMB", dumb);
check("!DUMB", !dumb);
check("DUMB|!DUMB", true);
