// New User Information/Help module
// for Synchronet Terminal Server v3.21+

require("sbbsdefs.js", "P_NOABORT");
require("gettext.js", "gettext");

"use strict";

// Display files to show, in order (modopts.ini [newuser_info] files)
var options = load("modopts.js", "newuser_info") || {};
var files = options.files;
if (files === undefined)
	files = "../sbbs, ../system, ../newuser";
String(files).split(",").forEach(function (name) {
	name = name.trim();
	if (name)
		bbs.menu(name, P_NOABORT | P_NOERROR);
});

if (Object.getOwnPropertyNames(xtrn_area.editor).length && (system.newuser_questions & UQ_XEDIT) && bbs.text(bbs.text.UseExternalEditorQ)) {
	console.cond_blankline();
	if (console.yesno(bbs.text(bbs.text.UseExternalEditorQ))) {
		if (!bbs.select_editor()) {
			console.print(gettext("Sorry, no external editors are available to you"))
			console.newline();
		}
	} else
		user.editor = "";
}

if ((system.newuser_questions & UQ_CMDSHELL) && bbs.text(bbs.text.CommandShellHeading)) {
	bbs.select_shell();
}
