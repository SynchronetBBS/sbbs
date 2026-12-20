// The CTERM ARS keyword in a live session compares console.cterm_version
// (major * 1000 + minor), with a 16-bit operand (#1520)

var failures = [];

function check(ars, expect)
{
	var got = bbs.compare_ars(ars);
	if (got !== expect)
		failures.push(format("bbs.compare_ars('%s') = %s, expected %s", ars, got, expect));
}

var saved = console.cterm_version;
console.cterm_version = 1332;
check("CTERM 1332", true);
check("CTERM 1331", true);
check("CTERM 1333", false);
check("CTERM = 1332", true);
check("CTERM = 1331", false);
check("!CTERM 1333", true);
check("(!LEVEL 0 AND CTERM 1332) OR LEVEL 0", true);
check("ANSI AND CTERM 1332", bbs.compare_ars("ANSI"));
console.cterm_version = 40000;
check("CTERM 39999", true);
check("CTERM 40001", false);
console.cterm_version = 0;
check("CTERM 1", false);
check("CTERM = 0", true);
console.cterm_version = saved;

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
