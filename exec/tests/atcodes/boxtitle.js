// @BOX:HEAD:CENTER@ and @BOX:FOOT:CENTER@: in the middle of the box, whatever
// the widths of the style's corners. Clears the screen.

require("sbbsdefs.js", "P_NONE");

var failures = [];
var styles = console.box_styles;
var codes = ["HEAD", "FOOT"];

// How far the middle of the title is from the middle of the box, in half columns
function off_center(style, code)
{
	console.clear(LIGHTGRAY, false);
	console.putmsg("@BOX:" + style + ":0@\r\n@BOX:" + code + ":CENTER@@BAR:t@Title@BAR@\r\n"
		+ "@BAR:x@1234567890123456789012345@BAR@\r\n@BOX:OFF@\r\n");
	var title, inside;
	for (var i = 0; i < console.bars.length; i++) {
		if (console.bars[i].cmd == "t")
			title = console.bars[i];
		else
			inside = console.bars[i];
	}
	if (!title || !inside)
		return undefined;
	return (title.x * 2 + title.width) - (inside.x * 2 + inside.width);
}

if (styles.length < 2 || styles.indexOf("DOUBLE") < 0 || styles.indexOf("NONE") >= 0 || styles.indexOf("RANDOM") >= 0)
	failures.push("console.box_styles = " + styles);
for (var c = 0; c < codes.length; c++) {
	for (var i = 0; i < styles.length; i++) {
		var off = off_center(styles[i], codes[c]);
		if (off === undefined || Math.abs(off) > 1)
			failures.push(format("%s %s is %s half columns off center", styles[i], codes[c], off));
	}
}
console.clear(LIGHTGRAY, false);

if (failures.length)
	throw new Error(failures.length + " failed:\r\n" + failures.join("\r\n"));
