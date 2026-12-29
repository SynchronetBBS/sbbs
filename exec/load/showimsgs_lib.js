// Displays a batch of instant messages (telegrams and notices) or node messages in a box
// Used by showimsgs.js, shownodemsgs.js and viewimsgs.js
//
// Options (modopts.ini [showimsgs] or [shownodemsgs]):
// style, full, padding, indent, attr and, when there's a date to display, date, date_align,
// date_ends, date_margin

"use strict";

require("sbbsdefs.js", 'P_NOATCODES');

function get_options(section)
{
	return load({}, "modopts.js", section) || {};
}

// Where the date goes: "HEAD" (the top border), "FOOT" (the bottom border) or "NONE"
function date_place(options)
{
	return String(options.date || "HEAD").toUpperCase();
}

// The lines of 'msg' too long for the box wrapped, and their continued lines indented.
// Text with too many lines for a box is displayed without one: wrapped to the screen's width.
function wrap(msg, options, mode)
{
	var padding = options.padding === undefined ? 1 : Number(options.padding);
	var indent = options.indent === undefined ? 2 : Number(options.indent);
	var screen_width = console.screen_columns - 1;
	var box_width = Math.max(20, screen_width - 2 * (1 + padding));
	// Each line is a message (or part of one) of its own: long lines are split, but none are joined
	var org_width = 0x7fffffff;
	function wrap_to(width)
	{
		return truncsp(word_wrap(msg, width, org_width, /* handle_quotes: */true, mode & P_UTF8, indent)
			.replace(/ +(\r?\n)/g, "$1"));
	}
	var wrapped = wrap_to(box_width);
	if (wrapped.split("\n").length + 2 > console.screen_rows - 1)
		wrapped = wrap_to(screen_width);
	return wrapped;
}

// 'date' (if not blank) is displayed in the top or bottom border
function show_boxed(msg, date, options)
{
	var box = {
		style: String(options.style || "SINGLE").toUpperCase(),
		full: options.full,
		padding: options.padding,
		mode: P_NOATCODES,
		align: "LEFT"
	};
	if (date) {
		var place = date_place(options) == "FOOT" ? "foot" : "head";
		box[place] = date;
		if (options.date_align)
			box[place + "_align"] = String(options.date_align).toUpperCase();
		box[place + "_margin"] = options.date_margin;
		box[place + "_ends"] = options.date_ends === '""' ? "" : options.date_ends; // (date_ends = "")
	}
	if (str_is_utf8(msg))
		box.mode |= P_UTF8;
	msg = wrap(truncsp(msg), options, box.mode);
	var org_attr = console.attributes;
	console.attributes = 'N' + (options.attr || '');
	try {
		console.putmsg_boxed(msg, box);
	} catch (e) {
		log(LOG_ERR, "showimsgs_lib.js: " + e);
		console.putmsg(msg, box.mode);
	}
	console.cond_newline();
	console.attributes = org_attr;
}

this;
