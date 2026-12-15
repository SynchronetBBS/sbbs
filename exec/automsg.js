// Auto-message (ala WWIV)
// @format.tab-size 4, @format.use-tabs true

// modopts.ini [automsg] options:
//   prompt
//   sysop_prompt
//   intro
//   line_fmt
//   max_line_len
//   backup_level
//   meme (default: true)
//   ... plus all the options supported by meme_chooser.js

"use strict";

require("userdefs.js", 'UFLAG_W');
require("sbbsdefs.js", 'P_NOABORT');
require("automsg_lib.js", "automsg_lib");

var options = load('modopts.js', "automsg");
if(!options)
	options = {};
if(!options.max_line_len)
	options.max_line_len = 76;
if(options.backup_level === undefined)
	options.backup_level = 10;
if(options.meme === undefined)
	options.meme = true;
if(options.meme) {
	options.max_line_len = 39;
	options.line_fmt = "%s ";
}

function automsg()
{
	const fmt = options.line_fmt || " > %.79s\r\n";
	while(bbs.online && !js.termiated && !console.aborted) {
		bbs.nodesync();
		console.cmd_keys = "RWD";
		if(user.is_sysop)
			console.mnemonics(options.sysop_prompt
				|| "\r\nAuto Message - ~Read, ~Write, ~Delete or [~@Quit@]: ");
		else
			console.mnemonics(options.prompt || bbs.text(bbs.text.AutoMsg));
		var quit = console.quit_key;
		var ch = console.getkeys("RWD\r" + quit, 0);
		console.cmd_keys = "";
		switch(ch) {
			case 'R':
				automsg_lib.show(P_NOABORT|P_NOATCODES|P_WORDWRAP|P_NOERROR);
				break;
			case 'W':
				if(user.security.restrictions&UREST_AUTO_MESSAGE) {
					console.print(bbs.text(bbs.text.R_AutoMsg));
					break;
				}
				bbs.node_action=NODE_AMSG;
				bbs.nodesync();
				console.print(options.intro || "\r\nMaximum of 3 lines:\r\n");
				var str = console.getstr(str, options.max_line_len, K_WRAP|K_MSG);
				if(!str)
					break;
				var buf = format(fmt, str);
				str = console.getstr(str, options.max_line_len, K_WRAP|K_MSG);
				if(str) {
					buf += format(fmt, str);
					str = console.getstr(str, options.max_line_len, K_MSG);
					if(str) {
						buf += format(fmt, str);
					}
				}
				if(options.meme !== false)
					buf = load("meme_chooser.js", buf, options);
				if(!buf)
					break;
				if(console.yesno(bbs.text(bbs.text.OK))) {
					var anon = false;
					if(user.security.exemptions&UEXEMPT_ANONYMOUS) {
						if(!console.noyes(bbs.text(bbs.text.AnonymousQ)))
							anon = true;
					}
					if(!automsg_lib.write(buf, anon, typeof options.backup_level == "number" ? Number(options.backup_level) : undefined))
						return;
				}
				break;
			case 'D':
				if(user.is_sysop && !console.noyes(format(bbs.text(bbs.text.DeleteTextFileQ), automsg_lib.msg_file)))
					automsg_lib.remove();
				break;
			case '\r':
				console.crlf();
				console.line_counter = 0;	// (nothing displayed is unread: no pause before a menu's clear)
				return;
			case quit:
				return;
		}
	}
}

automsg();
