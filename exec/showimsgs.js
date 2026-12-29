// Displays a user's waiting short messages (telegrams and notices) in a box
// with the date and time the newest of them was sent in its top or bottom border,
// unless the text already includes it
// Installed in SCFG->System->Loadable Modules->Show Telegrams
//
// Arguments: the user number, and 1 to clear the current line first
//
// Options (modopts.ini [showimsgs]): style, full, padding, indent, attr, date, date_align, date_ends,
// date_margin

"use strict";

var number = Number(argv[0]) || user.number;
var lib = load({}, "showimsgs_lib.js"); // before the messages are read (and removed)
var options = lib.get_options("showimsgs");
var date = file_date(system.data_dir + format("msgs/%04u.msg", number));
var text = system.get_telegram(number);

if (text) {
	if (Number(argv[1]))
		console.clearline();
	else
		console.cond_newline();
	var timestamp = lib.date_place(options) != "NONE" && date > 0 ? system.timestr(date) : "";
	if (text.indexOf(timestamp) >= 0)
		timestamp = "";
	lib.show_boxed(text, timestamp, options);
}
