// postxtrn.js

// External Program Post-execution Module
// These actions execute after an external program is launched via bbs.exec_xtrn()

"use strict";

function exec_xtrn_post(prog)
{
	var options;

	if ((options = load("modopts.js","xtrn:" + prog.code)) == null) {
		if ((options = load("modopts.js","xtrn_sec")) == null)
			options = {};	// default values
	}

	require("nodedefs.js", "NODE_LOGN");
	if ((options.disable_post_on_logon_event) && (bbs.node_action == NODE_LOGN)) {
		exit(0);
	}

	require("cga_defs.js", "LIGHTGRAY");
	console.attributes = 0;
	console.attributes = LIGHTGRAY;

	load('fonts.js', 'default');

	// End the program's music, or return to the section's music
	var prog_options = load("modopts.js", "xtrn:" + prog.code);
	if (prog_options && prog_options.music) {
		var sec = load("modopts.js", "xtrn_sec") || {};
		if (sec.enter_music)
			console.play_music(sec.enter_music);
		else
			console.stop_music(sec.music_fade || 0);
	}

	if (options.eval_after_exec) {
		eval(options.eval_after_exec);
	}
}

/* main: */
{
	exec_xtrn_post(xtrn_area.prog[argv[0].toLowerCase()]);
}
