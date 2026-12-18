// Chat Section for any/all Synchronet command shells

// Each of these commands is on unless turned off in modopts.ini [chat_sec]
// (or [chat]), e.g. "guru = false", with no comment after the value:
// split_screen     S  Toggle split-screen private chat
// activity_alerts  A  Toggle node activity alerts
// availability     D  Toggle chat/messaging availability
// multinode        J  Join multinode chat
// private          P  Private chat with another node
// page_sysop       C  Page the sysop
// guru             T  Talk with the Guru
// The imsg (I), irc (R) and finger (F) commands have their own options below

"use strict";

require("sbbsdefs.js", 'USER_EXPERT');
require("nodedefs.js", 'NODE_CHAT');
require("menu_cmds.js", "menu_cmd_keys");
var shell = load({}, "shell_lib.js");
var bar = new (load({}, "menubar.js").MenuBar)();

// Over-ride these default values by creating/modifying the [chat] section in your ctrl/modopts.ini file
var options = load("modopts.js", "chat");
if (!options)
	options = load("modopts.js", "chat_sec");
if (!options)
	options = {};
if (options.irc === undefined)
	options.irc = true;
var irc_servers = ["irc.synchro.net 6667"];
if (options.irc_server !== undefined)
	irc_servers = options.irc_server.split(',');
var irc_channels = ["#Synchronet"];
if (options.irc_channel !== undefined)
	irc_channels = options.irc_channel.split(',');
if (options.irc_seclevel === undefined)
	options.irc_seclevel = 90;
if (options.finger === undefined)
	options.finger = true;
if (options.imsg === undefined)
	options.imsg = true;

for(var i in irc_servers)
	irc_servers[i] = irc_servers[i].trim();
for(var i in irc_channels)
	irc_channels[i] = irc_channels[i].trim();

if(user.security.restrictions & UREST_CHAT) {
    write(bbs.text(bbs.text.R_Chat));
	exit(0);
}

function on_or_off(on)
{
	return bbs.text(on ? bbs.text.On : bbs.text.Off);
}

// Displays the menu; true if it has lightbar (@BAR) items
function show_menu()
{
	bbs.menu("chat");
	return bar.refresh() > 0;
}

var menu_shown = false;	// the menu is still on the screen (an expert user's '?')

// Set continue point for main menu commands
menu:
while(bbs.online && !console.aborted) {
	var str="";

	// Display TEXT\MENU\CHAT.* if not in expert mode
	var lightbar = menu_shown;
	menu_shown = false;
	if(!(user.settings & USER_EXPERT)) {
		lightbar = show_menu();
	}

	// Update node status
	bbs.node_action = NODE_CHAT;
	bbs.nodesync();
	write(bbs.text(bbs.text.ChatPrompt));

	var keys = menu_cmd_keys("Q?\r", {
		S: "split_screen",
		A: "activity_alerts",
		D: "availability",
		J: "multinode",
		P: "private",
		C: "page_sysop",
		T: "guru"
	}, options);
	if(options.imsg && (options.imsg_requirements === undefined || user.compare_ars(options.imsg_requirements)))
		keys += "I";
	if(options.irc && (options.irc_requirements === undefined || user.compare_ars(options.irc_requirements)))
		keys += "R";
	if(options.finger && (options.finger_requirements === undefined || user.compare_ars(options.finger_requirements)))
		keys += "F";
	var key;
	if(lightbar) {	// arrow keys, Tab and Enter select an item
		bar.restrict(keys);	// (not those the user may not use)
		key = bar.getkey(keys);
		if(key !== '\r')
			console.print(key);
		console.newline();
		console.line_counter = 0;	// (nothing displayed so far is unread)
	} else
		key = console.getkeys(keys, 0, K_UPPER);
	switch(key) {
		case "S":
			var val = user.chat_settings ^= CHAT_SPLITP;
			write("\x01n\r\nPrivate split-screen chat is now: \x01h");
			writeln(on_or_off(val & CHAT_SPLITP));
			break;
		case "A":
			var val = user.chat_settings ^= CHAT_NOACT;
			write("\x01n\r\nNode activity alerts are now: \x01h");
			writeln(on_or_off(!(val & CHAT_NOACT)));
			system.node_list[bbs.node_num-1].misc ^= NODE_AOFF;
			break;
		case 'D':
			var val = user.chat_settings ^= CHAT_NOPAGE;
			write("\x01n\r\nUser chat/messaging availability is now: \x01h");
			writeln(on_or_off(!(val & CHAT_NOPAGE)));
			system.node_list[bbs.node_num-1].misc ^= NODE_POFF;
			break;
		case 'F':
			writeln("");
			load("finger.js");
			break;
		case 'I':
			writeln("");
			load({}, "sbbsimsg.js");
			// The user quit it, leaving the cursor after the answer: end the
			// line, so the menu's clear need not, and pause for the new line
			if(console.current_column)
				console.newline();
			console.line_counter = 0;	// (nothing is unread)
			break;
		case 'R':
		{
			var server = irc_servers[0];
			if(irc_servers.length > 1) {
				for(var i = 0; i < irc_servers.length; i++)
					console.uselect(i, "IRC Server", irc_servers[i]);
				var i = console.uselect();
				if(i < 0)
					break;
				server = irc_servers[i];
			}
			if(user.security.level >= options.irc_seclevel || user.security.exemptions&UEXEMPT_CHAT_PAGE) {
				write("\r\n\x01n\x01y\x01hIRC Server: ");
				server = console.getstr(server, 40, K_EDIT|K_LINE|K_AUTODEL);
				if(console.aborted || server.length < 4)
					break;
			}
			// Optional list of channels per server (e.g. irc.synchro.net = #synchronet, #bbs)
			var channel_list = irc_channels;
			if(options[server] !== undefined)
				channel_list = options[server].split(',');
			var channel;
			if(channel_list.length > 1) {
				for(var i = 0; i < channel_list.length; i++) {
					channel_list[i] = channel_list[i].trim();
					console.uselect(i, "IRC Channel", channel_list[i]);
				}
				var i = console.uselect();
				if(i < 0)
					break;
				channel = channel_list[i];
			} else {
				write("\r\n\x01n\x01y\x01hIRC Channel: ");
				channel = console.getstr(channel_list[0], 40, K_EDIT|K_LINE|K_AUTODEL);
			}
			if(server.indexOf(' ') < 0)
				server += " 6667";
			if(!console.aborted && channel.length) {
				log("IRC to " + server + " " + channel);
				bbs.exec("?irc -a " + server + " " + channel); // can't be load()ed because it calls exit()
			}
			break;
		}
		case 'J':
			bbs.multinode_chat();
			break;
		case 'P':
			bbs.private_chat();
			break;
		case 'C':
			shell.page_sysop();
			break;
		case 'T':
			bbs.page_guru();
			break;
		case '?':
			if(user.settings & USER_EXPERT)
				menu_shown = show_menu();
			break;
		default:
			break menu;
	}
}
