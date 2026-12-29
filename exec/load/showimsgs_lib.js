// Displays a batch of instant messages (telegrams and notices) or node messages in a box
// Used by showimsgs.js, shownodemsgs.js and viewimsgs.js
//
// Options (modopts.ini [showimsgs] or [shownodemsgs]):
// style, padding, attr and, when there's a title, title_align, title_ends

"use strict";

require("sbbsdefs.js", 'P_NOATCODES');

function get_options(section)
{
	return load({}, "modopts.js", section) || {};
}

// 'title' (if not blank) is displayed in the top border
function show_boxed(msg, title, options)
{
	var mode = P_NOATCODES | P_WORDWRAP;
	if (str_is_utf8(msg))
		mode |= P_UTF8;
	msg = truncsp(msg);
	var org_attr = console.attributes;
	console.attributes = 'N' + (options.attr || '');
	try {
		console.putmsg_boxed(msg, {
			style: String(options.style || "SINGLE").toUpperCase(),
			padding: options.padding,
			mode: mode,
			align: "LEFT",
			title: title,
			title_align: String(options.title_align || "LEFT").toUpperCase(),
			title_ends: options.title_ends
		});
	} catch (e) {
		log(LOG_ERR, "showimsgs_lib.js: " + e);
		console.putmsg(msg, mode);
	}
	console.cond_newline();
	console.attributes = org_attr;
}

this;
