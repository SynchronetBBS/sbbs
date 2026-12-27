// JS version of yesnobar.src (and noyesbar.src)
//
// The Confirm Prompt and Deny Prompt loadable module: displays the question
// (console.question) with a Yes/No lightbar, highlighting the default answer
// first. As a module, it is passed the default answer (CONFIRM_YES or
// CONFIRM_NO) and the display mode (P_* flags) and exits with the answer.
// Run without arguments (by @EXEC:yesnobar@ in a text string), Yes is the
// default (or yesnobar_default, set by noyesbar.js) and the answer key is
// stuffed into the input buffer.
// Its prompt, colors and glint are modopts.ini [yesnobar] options.

require("sbbsdefs.js", "P_NOABORT");
require("attr_option.js", "attr_options");
require("cga_defs.js", "LIGHTGRAY");
require("key_defs.js", "KEY_HOVER");
require("lightbar_sound.js", "lightbar_sound");

"use strict";

var options = attr_options(load("modopts.js", "yesnobar") || {});
var prompt = (typeof options.prompt == "string") ? options.prompt
	: "\x01n\x01b\x01h[\x01c@CHECKMARK@\x01b] \x01y@QUESTION|I>@? ";
var selected_attr = options.selected_attr || "\x01h\x014\x01w\x01e";
var unselected_attr = options.unselected_attr || "\x01n\x01b\x01h";
// A highlight sweeps across the highlighted choice: false for none, or a
// color (attribute letters, e.g. "YH"); by default the attr.ini glint color
var glint_color = (typeof options.glint == "string" && options.glint) ? options.glint : undefined;
var glint = options.glint !== false && (glint_color || console.glint_attr)
	&& typeof console.glint_start == "function";
// The lightbar accept sound (LightbarChooseSound or LightbarHotKeySound) when
// an answer is chosen: false for none
var accept_sound = options.accept_sound !== false;

var default_answer = (typeof yesnobar_default != "undefined") ? yesnobar_default : CONFIRM_YES;
var mode = P_NONE;
if(argc > 0) {
	var arg = parseInt(argv[0], 10);
	if(arg == CONFIRM_YES || arg == CONFIRM_NO)
		default_answer = arg;
	if(argc > 1)
		mode = parseInt(argv[1], 10) || P_NONE;
}

var yes_str = bbs.text(bbs.text.Yes);
var yes_key = yes_str[0];
var no_str = bbs.text(bbs.text.No);
var no_key = no_str[0];

while(console.question.substring(0, 2) == "\r\n") {
	console.crlf();
	console.question = console.question.substring(2);
}

if(console.question.substring(0, 2) == "\x01\?") {
	console.print(console.question.substring(0, 2));
	console.question = console.question.substring(2);
}

// The question's column: a bar that won't fit after the prompt goes under it
// (printed in two parts that keep the attributes set by the first, and
// then restored as a single putmsg() would)
var pmode = (mode & ~P_WORDWRAP) | P_NOABORT | P_SAVEATR;
var indent = 0;
var org_attr = console.attributes;
var qpos = prompt.indexOf("@QUESTION");
console.attributes = LIGHTGRAY;
if(qpos > 0) {
	console.putmsg(prompt.substring(0, qpos), pmode);
	indent = console.current_column;
}
console.putmsg(prompt.substring(Math.max(qpos, 0)) + "@CLEAR_HOT@", pmode);
console.attributes = org_attr;
var affirm = (default_answer != CONFIRM_NO);
// Moving the mouse pointer onto Yes or No selects it, where the terminal
// reports mouse movement (any-event tracking, on while the bar waits: from
// when the bar's hot-spots are first displayed, as the mouse is off until then)
var hover_tracking;
while(bbs.online && !js.terminated) {
	// The default answer is listed first; the bar is printed in three parts:
	// before, the highlighted choice, and after
	var first = default_answer == CONFIRM_NO ? no_str : yes_str;
	var second = default_answer == CONFIRM_NO ? yes_str : no_str;
	var part;
	if(affirm == (default_answer != CONFIRM_NO))
		part = [ "", format("%s[\x01~%s]", selected_attr, first), format("%s \x01~%s ", unselected_attr, second) ];
	else
		part = [ format("%s \x01~%s ", unselected_attr, first), format("%s[\x01~%s]", selected_attr, second), "" ];
	var str = part.join("");
	// The bar is redrawn in place, so it must not be split across lines
	if(console.current_column + console.strlen(str) > console.screen_columns - 1) {
		console.crlf();
		if(indent + console.strlen(str) <= console.screen_columns - 1)
			console.right(indent);
	}
	console.print(part[0]);
	var glinting = glint && console.glint_start();
	console.print(part[1]);
	if(glinting)
		console.glint_end(undefined, undefined, glint_color);
	console.print(part[2]);
	if(hover_tracking === undefined) {
		hover_tracking = (typeof console.get_hover == "function")
			&& console.mouse_mode && !(console.mouse_mode & MOUSE_MODE_ANY);
		if(hover_tracking)
			console.mouse_mode |= MOUSE_MODE_ANY;
	}
	var key = console.getkey(0).toUpperCase();
	console.backspace(console.strlen(str));
	console.print("\x01n\x01h\x01>");
	if(console.aborted)
		break;
	if(key == '\r') {
		if(accept_sound)
			lightbar_sound("choose");
		break;
	}
	if(key == yes_key) {
		affirm = true;
		if(accept_sound)
			lightbar_sound("hotkey");
		break;
	}
	if(key == no_key) {
		affirm = false;
		if(accept_sound)
			lightbar_sound("hotkey");
		break;
	}
	if(key == KEY_HOVER) {
		var hover = (typeof console.get_hover == "function") ? console.get_hover().toUpperCase() : "";
		var was = affirm;
		if(hover == yes_key.toUpperCase())
			affirm = true;
		else if(hover == no_key.toUpperCase())
			affirm = false;
		if(affirm != was)
			lightbar_sound("hover");
		if(hover)	// (else typed: toggles, as any other key)
			continue;
	}
	affirm = !affirm;
	lightbar_sound("move");
}
if(hover_tracking && (console.mouse_mode & MOUSE_MODE_ANY))
	console.mouse_mode &= ~MOUSE_MODE_ANY;

// An abort needs no answer
if(!console.aborted) {
	if(argc > 0)
		exit(affirm ? CONFIRM_YES : CONFIRM_NO);
	console.ungetstr(affirm ? yes_key : no_key);
}
