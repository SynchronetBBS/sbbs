// The DUMB ARS keyword in a live session: true when the terminal can't move
// the cursor (no lightbars). The test session's terminal can, so DUMB is
// false; @IF:DUMB@ in a display file then shows its @ELSE@ branch.

var failures = [];

function check(what, got, expect)
{
	if (got !== expect)
		failures.push(format("%s = '%s', expected '%s'", what, got, expect));
}

check("bbs.compare_ars('DUMB')", bbs.compare_ars("DUMB"), false);
check("bbs.compare_ars('!DUMB')", bbs.compare_ars("!DUMB"), true);

console.crlf();
var col = console.current_column;
console.putmsg("@IF:DUMB@dumb@ELSE@y@ENDIF@");
check("columns displayed", console.current_column - col, 1);
console.print("\r");
console.cleartoeol();

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
