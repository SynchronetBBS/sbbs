// console.play_notes() sends ANSI music only to CTerm, and only valid notes; the
// @PLAY: @-code is displayed as text when its notes are invalid

require("userdefs.js", "USER_NO_SOUND");

var failures = [];

function check(what, got, expect)
{
	if (got !== expect)
		failures.push(format("%s = %s, expected %s", what, got, expect));
}

function repeat(str, count)
{
	return new Array(count + 1).join(str);
}

var saved = console.cterm_version;
var audible = Boolean(console.term_supports(USER_ANSI)) && !(user.settings & USER_NO_SOUND);

console.cterm_version = 1332;
check("valid notes", console.play_notes("MBT255L64P"), audible);
check("notes with spaces", console.play_notes("MB T255 L64 P"), audible);
check("1022 characters", console.play_notes("MB" + repeat("<", 1020)), audible);
check("1023 characters", console.play_notes("MB" + repeat("<", 1021)), false);
check("no notes", console.play_notes(""), false);
check("no argument", console.play_notes(), false);
check("invalid character", console.play_notes("MBCDEX"), false);
check("control character", console.play_notes("MBC\x0eD"), false);
check("@PLAY: valid", bbs.atcode("PLAY:MBT255L64P"), "");
check("@PLAY: invalid", bbs.atcode("PLAY:MBCDEX"), null);
check("@PLAY: empty", bbs.atcode("PLAY:"), null);

console.cterm_version = 0;
check("not CTerm", console.play_notes("MBT255L64P"), false);
console.cterm_version = saved;

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
