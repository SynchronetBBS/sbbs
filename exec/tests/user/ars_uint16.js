// 2-byte ARS operands above 32767 are unsigned, not sign-extended

function check(ars, expect)
{
	var got = user.compare_ars(ars);
	if (got !== expect)
		throw new Error(format("user.compare_ars('%s') = %s, expected %s", ars, got, expect));
}

check("USER 40000", user.number >= 40000);
check("USER = 40000", user.number == 40000);
check("ULS 40000", user.stats.files_uploaded >= 40000);
check("!ULS 40000", user.stats.files_uploaded < 40000);
check("LOGONS 65535", user.stats.total_logons >= 65535);
