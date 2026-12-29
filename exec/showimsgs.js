// Displays a user's waiting short messages (telegrams and notices) in a box
// Installed in SCFG->System->Loadable Modules->Show Telegrams
//
// Arguments: the user number, and 1 to clear the current line first
//
// Options (modopts.ini [showimsgs]): see load/showimsgs_lib.js

"use strict";

var lib = load({}, "showimsgs_lib.js"); // before the messages are read (and removed)
var msg = system.get_telegram(Number(argv[0]) || user.number);

if (msg) {
	if (Number(argv[1]))
		console.clearline();
	else
		console.cond_newline();
	lib.show_boxed(msg);
}
