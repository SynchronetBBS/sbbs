// Skipping the rest of a parenthesized ARS after an early exit: the
// operands skipped over (1280 = 0x500, 5) contain AR_NULL and AR_ENDNEST
// byte values, and the nest may itself contain a nest

function check(ars, expect)
{
	var got = user.compare_ars(ars);
	if (got !== expect)
		throw new Error(format("user.compare_ars('%s') = %s, expected %s", ars, got, expect));
}

check("LEVEL 0", true);
check("(!LEVEL 0 AND LEVEL 5) OR LEVEL 0", true);
check("(!LEVEL 0 AND ULS 1280) OR LEVEL 0", true);
check("(!LEVEL 0 AND TERM ANSI) OR LEVEL 0", true);
check("(!LEVEL 0 AND (LEVEL 5 OR LEVEL 0)) OR LEVEL 0", true);
check("((!LEVEL 0 AND LEVEL 5) OR LEVEL 0) AND LEVEL 0", true);
check("((!LEVEL 0 AND LEVEL 5) OR LEVEL 0) AND !LEVEL 0", false);
check("(LEVEL 0 OR LEVEL 5) AND !LEVEL 0", false);
