// COLOR should agree with the terminal capability used by lightbar.js.
require("userdefs.js", "USER_COLOR");

var color = console.term_supports(USER_COLOR);
if (bbs.compare_ars("COLOR") !== color || bbs.compare_ars("!COLOR") !== !color)
	throw new Error("COLOR requirement disagrees with console.term_supports()");

var lightbar = console.screen_columns >= 80 && console.term_supports(USER_ANSI) && color;
if (bbs.compare_ars("COLS 80 AND ANSI AND COLOR") !== lightbar)
	throw new Error("Incorrect Lightbar shell availability");
