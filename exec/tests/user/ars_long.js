// An ARS too long to compile denies access, rather than overrunning a buffer

function check(ars, expect)
{
	var got = user.compare_ars(ars);
	if (got !== expect)
		throw new Error(format("user.compare_ars(%u chars) = %s, expected %s", ars.length, got, expect));
}

function repeat(str, count)
{
	return new Array(count + 1).join(str);
}

check(repeat("LEVEL 0 AND ", 100) + "LEVEL 0", true);
check(repeat("LEVEL 0 AND ", 2000) + "LEVEL 0", false);
check(repeat("LEVEL 0 OR ", 2000) + "LEVEL 0", false);
check(repeat("(", 5000) + "LEVEL 0" + repeat(")", 5000), false);
check("LEVEL 0" + repeat(")", 5000), false);
