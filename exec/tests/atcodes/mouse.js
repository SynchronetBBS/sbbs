// @MOUSE:OFF@ after login: the mouse isn't used until the screen is cleared, or
// until @MOUSE:ON@, neither of which turns it on for a user who has it off.
// Clears the screen. Changes the current user's mouse setting; restored after.

require("sbbsdefs.js", "MOUSE_MODE_OFF");
require("userdefs.js", "USER_MOUSE");

var failures = [];

function check(what, got, expect)
{
	if (got !== expect)
		failures.push(format("%s = %s, expected %s", what, got, expect));
}

// Whether the mouse is used, and a click target displayed now turns reporting on
function used()
{
	console.putmsg("@~Item~x@");
	return console.term_supports(USER_MOUSE) && console.mouse_mode != MOUSE_MODE_OFF;
}

var saved = user.settings;
var login_mouse = console.login_mouse;
try {
	user.settings |= USER_MOUSE;
	console.clear(LIGHTGRAY, false);
	if (console.term_supports(USER_MOUSE)) {	// (not if the terminal said it can't)
		check("on", used(), true);
		console.putmsg("@MOUSE:OFF@");
		check("mouse_mode after @MOUSE:OFF@", console.mouse_mode, MOUSE_MODE_OFF);
		check("on after @MOUSE:OFF@", used(), false);
		check("login_mouse after @MOUSE:OFF@", console.login_mouse, login_mouse);
		console.putmsg("@MOUSE:ON@");
		check("on after @MOUSE:ON@", used(), true);
		console.putmsg("@MOUSE:OFF@@MOUSE:ON@");
		check("mouse_mode off with an item still displayed", console.mouse_mode == MOUSE_MODE_OFF, false);
		console.putmsg("@MOUSE:OFF@");
		console.clear(LIGHTGRAY, false);
		check("on after clearing the screen", used(), true);
		console.putmsg("@MOUSE:OFF@@CLEAR_NOPAUSE@");
		check("on after @CLEAR_NOPAUSE@", used(), true);
		console.putmsg("@IF:!LEVEL0@@MOUSE:OFF@@ENDIF@");
		check("on after a hidden @MOUSE:OFF@", used(), true);
	}
	user.settings &= ~USER_MOUSE;
	console.clear(LIGHTGRAY, false);
	check("user's setting is off", used(), false);
	console.putmsg("@MOUSE:ON@");
	check("still off after @MOUSE:ON@", used(), false);
} finally {
	user.settings = saved;
	console.clear(LIGHTGRAY, false);
}

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
