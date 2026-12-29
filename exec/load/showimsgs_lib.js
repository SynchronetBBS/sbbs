// Displays a batch of instant messages (telegrams and notices) in a box
// Used by showimsgs.js and viewimsgs.js
//
// Options (modopts.ini [showimsgs]): style, padding, attr

"use strict";

require("sbbsdefs.js", 'P_NOATCODES');

function show_boxed(msg)
{
	var options = load({}, "modopts.js", "showimsgs") || {};
	var mode = P_NOATCODES | P_WORDWRAP;
	if (str_is_utf8(msg))
		mode |= P_UTF8;
	msg = truncsp(msg);
	var org_attr = console.attributes;
	console.attributes = 'N' + (options.attr || '');
	try {
		console.putmsg_boxed(msg, String(options.style || "SINGLE").toUpperCase()
			, options.padding === undefined ? 1 : Number(options.padding), mode, "LEFT");
	} catch (e) {
		log(LOG_ERR, "showimsgs_lib.js: " + e);
		console.putmsg(msg, mode);
	}
	console.cond_newline();
	console.attributes = org_attr;
}

this;
