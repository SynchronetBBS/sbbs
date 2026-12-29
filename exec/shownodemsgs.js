// Displays the messages received from other nodes in a box
// Installed in SCFG->System->Loadable Modules->Show Node Msgs
//
// Arguments: the node number, and 1 to clear the current line first
//
// Options (modopts.ini [shownodemsgs]): style, full, padding, indent, attr

"use strict";

var number = Number(argv[0]) || bbs.node_num;
var lib = load({}, "showimsgs_lib.js"); // before the messages are read (and removed)
var options = lib.get_options("shownodemsgs");
var text = system.get_node_message(number);

if (text) {
	if (Number(argv[1]))
		console.clearline();
	else
		console.cond_newline();
	lib.show_boxed(text, "", options);
}
