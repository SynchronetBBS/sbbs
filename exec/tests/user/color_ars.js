// With no terminal session, COLOR follows the user's saved color setting.
require("userdefs.js", "USER_COLOR");

var color = Boolean(user.settings & USER_COLOR);
if (user.compare_ars("COLOR") !== color || user.compare_ars("!COLOR") !== !color)
	throw new Error("COLOR requirement disagrees with user.settings");
