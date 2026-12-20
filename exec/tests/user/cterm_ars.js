// The CTERM ARS keyword, evaluated from the user record (no live terminal):
// no detected CTerm version, so the value is 0 (#1520)

function check(ars, expect)
{
	var got = user.compare_ars(ars);
	if (got !== expect)
		throw new Error(format("user.compare_ars('%s') = %s, expected %s", ars, got, expect));
}

check("CTERM 0", true);
check("CTERM = 0", true);
check("CTERM 1332", false);
check("!CTERM 1332", true);
check("CTERM = 1332", false);
check("CTERM 40000", false);
check("CTERM 65535 OR LEVEL 0", true);
check("CTERM 65535 AND LEVEL 0", false);
check("(!LEVEL 0 AND CTERM 1332) OR LEVEL 0", true);
