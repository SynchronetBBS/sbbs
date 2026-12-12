"use strict";

// QWK Message Packet menu
// The default system "QWK Section" loadable module for Synchronet v3.22
// i.e. in SCFG->System->Loadable Modules->QWK Section

require("sbbsdefs.js", "SCAN_CFG_NEW");
require("gettext.js", "gettext");

var MenuBar = load({}, "menubar.js").MenuBar;
var bar = new MenuBar();
var settings_bar = new MenuBar();

// The menu's command keys, from the (translatable) command-word text strings.
// Keys that collide are logged for the sysop; the first command in this order
// keeps the key. The Quit key is resolved against the others (#1242).
function command_keys()
{
	var cmds = [
		{ name: "Download",  key: console.download_key },
		{ name: "Upload",    key: console.upload_key },
		{ name: "Configure", key: console.configure_key },
		{ name: "Select",    key: console.select_key },
		{ name: "Pointers",  key: console.pointers_key }
	];
	var keys = {};
	var used = { '?': "Help" };
	var cmd_keys = "?";

	for(var i = 0; i < cmds.length; i++) {
		var key = cmds[i].key;
		var problem = null;
		if(!key || key <= ' ')
			problem = format("%s command key is empty", cmds[i].name);
		else if(used[key] !== undefined)
			problem = format("%s and %s command keys collide ('%s')", used[key], cmds[i].name, key);
		if(problem) {
			log(LOG_ERR, format("QWK menu: %s for language '%s'", problem, user.lang));
			continue;
		}
		used[key] = cmds[i].name;
		keys[cmds[i].name] = key;
		cmd_keys += key;
	}
	console.cmd_keys = cmd_keys;
	keys.Quit = console.quit_key;
	keys.cmd_keys = cmd_keys;
	return keys;
}

function remove_temp_files()
{
	var files = directory(system.temp_dir + "*");

	for(var i = 0; i < files.length; i++)
		file_remove(files[i]);
}

function is_qwk_node()
{
	return (user.security.restrictions & UREST_QWK_NODE) != 0;
}

function menu_every_prompt()
{
	return (console.term_supports(USER_RIP) || !(user.settings & USER_EXPERT))
		&& (user.stats.total_logons < 2 || !is_qwk_node());
}

function yes_no(value)
{
	return bbs.text(value ? bbs.text.Yes : bbs.text.No);
}

// Like the C++ bprintf() of a text string: a string with no % specifiers is
// printed as-is, with @-codes expanded
function print_text(text_id)
{
	var text = bbs.text(text_id);

	if(text.indexOf('%') < 0)
		console.print(text, P_ATCODES);
	else
		console.print(format.apply(js.global, [text].concat(Array.prototype.slice.call(arguments, 1))));
}

// Queues a setting's line as an item of the lightbar (see qwk_settings())
function print_setting(key, text_id, value)
{
	settings_bar.item(key, format(bbs.text(text_id), value));
}

// Asks a yes/no question about an on/off packet setting and returns the
// settings with the flag changed accordingly. The default answer is the
// current setting (Yes if it is on, No if it is off), so Enter keeps it.
// 'inverted' is for a flag that means "No" when set (e.g. QWK_NOINDEX).
function ask_setting(qwk, flag, question, inverted)
{
	var on = !!(qwk & flag) !== !!inverted;
	var answer = on ? console.yesno(question, P_WORDWRAP) : !console.noyes(question, P_WORDWRAP);
	if(console.aborted)
		return qwk;
	return (answer !== !!inverted) ? (qwk | flag) : (qwk & ~flag);
}

function select_archive_type()
{
	var formats = bbs.get_archive_formats();

	for(var i = 0; i < formats.length; i++)
		console.uselect(i, bbs.text(bbs.text.ArchiveTypeHeading), formats[i]);
	var choice = console.uselect();
	if(choice >= 0)
		user.temp_file_ext = formats[choice];
}

function qwk_settings()
{
	while(bbs.online) {
		var qwk = user.qwk_settings;
		console.clear();
		print_text(bbs.text.QWKSettingsHdr, user.alias, user.number);
		print_setting('A', bbs.text.QWKSettingsCtrlA
			, (qwk & QWK_EXPCTLA) ? gettext("Expand to ANSI") : (qwk & QWK_RETCTLA) ? gettext("Leave in") : gettext("Strip"));
		print_setting('T', bbs.text.QWKSettingsArchive, user.temp_file_ext);
		print_setting('E', bbs.text.QWKSettingsEmail
			, (qwk & QWK_EMAIL) ? gettext("Un-read Only") : yes_no(qwk & QWK_ALLMAIL));
		if(qwk & (QWK_ALLMAIL | QWK_EMAIL)) {
			print_setting('I', bbs.text.QWKSettingsAttach, yes_no(qwk & QWK_ATTACH));
			print_setting('D', bbs.text.QWKSettingsDeleteEmail, yes_no(qwk & QWK_DELMAIL));
		}
		print_setting('F', bbs.text.QWKSettingsNewFilesList, yes_no(qwk & QWK_FILES));
		print_setting('N', bbs.text.QWKSettingsIndex, yes_no(!(qwk & QWK_NOINDEX)));
		print_setting('C', bbs.text.QWKSettingsControl, yes_no(!(qwk & QWK_NOCTRL)));
		print_setting('V', bbs.text.QWKSettingsVoting, yes_no(qwk & QWK_VOTING));
		print_setting('H', bbs.text.QWKSettingsHeaders, yes_no(qwk & QWK_HEADERS));
		print_setting('Y', bbs.text.QWKSettingsBySelf, yes_no(qwk & QWK_BYSELF));
		print_setting('Z', bbs.text.QWKSettingsTimeZone, yes_no(qwk & QWK_TZ));
		print_setting('P', bbs.text.QWKSettingsVIA, yes_no(qwk & QWK_VIA));
		print_setting('M', bbs.text.QWKSettingsMsgID, yes_no(qwk & QWK_MSGID));
		print_setting('U', bbs.text.QWKSettingsUtf8, yes_no(qwk & QWK_UTF8));
		print_setting('G', bbs.text.QWKSettingsMIME, yes_no(qwk & QWK_MIME));
		print_setting('W', bbs.text.QWKSettingsWrapText, yes_no(qwk & QWK_WORDWRAP));
		print_setting('X', bbs.text.QWKSettingsExtended, yes_no(qwk & QWK_EXT));
		settings_bar.show();
		var prompt = bbs.text(bbs.text.QWKSettingsWhich);
		var setting_keys = "AEDFGHIOPTUYMNCXZVW";
		var quit = 'Q';
		var mnemonic_prompt = (prompt.indexOf('~') >= 0);
		if(mnemonic_prompt) {	// Tab moves the focus from the settings to Quit
			console.cmd_keys = setting_keys;
			quit = console.quit_key;
			console.mnemonics(prompt);
		} else {
			console.print(prompt, P_ATCODES);
			console.add_hotspot(quit);
		}
		// The arrow keys and Tab move the highlight, Enter changes the setting
		// ('\r' is returned for Enter when no item is highlighted: it quits)
		var ch = mnemonic_prompt ? settings_bar.getkeys("\r" + setting_keys + quit)
			: settings_bar.getkey("\r" + setting_keys + quit);
		console.cmd_keys = "";
		// The screen is redisplayed next: end the prompt's line first, so the
		// clear need not, then forget the lines (nothing is unread)
		if(console.current_column)
			console.newline();
		console.line_counter = 0;
		if(console.aborted || typeof ch != "string" || ch === quit || ch === '\r' || !bbs.online)
			break;
		switch(ch) {
			case 'A':
				if(!(qwk & (QWK_EXPCTLA | QWK_RETCTLA)))
					qwk |= QWK_EXPCTLA;
				else if(qwk & QWK_EXPCTLA) {
					qwk &= ~QWK_EXPCTLA;
					qwk |= QWK_RETCTLA;
				}
				else
					qwk &= ~(QWK_EXPCTLA | QWK_RETCTLA);
				break;
			case 'T':
				select_archive_type();
				break;
			case 'E':
				if(!(qwk & (QWK_EMAIL | QWK_ALLMAIL)))
					qwk |= QWK_EMAIL;
				else if(qwk & QWK_EMAIL) {
					qwk &= ~QWK_EMAIL;
					qwk |= QWK_ALLMAIL;
				}
				else
					qwk &= ~(QWK_EMAIL | QWK_ALLMAIL);
				break;
			case 'H': qwk = ask_setting(qwk, QWK_HEADERS, gettext("Include the HEADERS.DAT file")); break;
			case 'I': qwk = ask_setting(qwk, QWK_ATTACH, gettext("Include file attachments in the packet")); break;
			case 'D': qwk = ask_setting(qwk, QWK_DELMAIL, gettext("Delete your e-mail after it is packed")); break;
			case 'F': qwk = ask_setting(qwk, QWK_FILES, gettext("Include a list of new files")); break;
			case 'N': qwk = ask_setting(qwk, QWK_NOINDEX, gettext("Include index files"), /* inverted: */true); break;
			case 'C': qwk = ask_setting(qwk, QWK_NOCTRL, gettext("Include control files"), /* inverted: */true); break;
			case 'Z': qwk = ask_setting(qwk, QWK_TZ, gettext("Include the time zone (@TZ) of messages")); break;
			case 'P': qwk = ask_setting(qwk, QWK_VIA, gettext("Include the message path (@VIA)")); break;
			case 'M': qwk = ask_setting(qwk, QWK_MSGID, gettext("Include message and reply IDs")); break;
			case 'Y': qwk = ask_setting(qwk, QWK_BYSELF, gettext("Include messages from you")); break;
			case 'V': qwk = ask_setting(qwk, QWK_VOTING, gettext("Include the VOTING.DAT file")); break;
			case 'U': qwk = ask_setting(qwk, QWK_UTF8, gettext("Allow UTF-8 characters in the packet")); break;
			case 'W': qwk = ask_setting(qwk, QWK_WORDWRAP, gettext("Word-wrap message text")); break;
			case 'G': qwk = ask_setting(qwk, QWK_MIME, gettext("Use MIME-encoded message text")); break;
			case 'X': qwk = ask_setting(qwk, QWK_EXT, gettext("Use the extended (QWKE) packet format")); break;
		}
		user.qwk_settings = qwk;
	}
}

// Displays the menu; true if it has lightbar (@BAR) items
function show_menu()
{
	bbs.menu("qwk");
	return bar.refresh() > 0;
}

function qwk_menu()
{
	var menu_shown = false;	// the menu is still on the screen (an expert user's '?')

	var keys = command_keys();
	var cmd_keys = keys.cmd_keys;

	while(bbs.online) {
		var lightbar = menu_shown;
		menu_shown = false;
		if(menu_every_prompt())
			lightbar = show_menu();
		bbs.node_action = NODE_TQWK;
		bbs.nodesync();
		console.print(bbs.text(bbs.text.QWKPrompt), P_ATCODES);
		var quit = keys.Quit;
		var ch;
		if(lightbar) {	// arrow keys, Tab and Enter select an item
			ch = bar.getkey(cmd_keys + "\r" + (quit || ""));
			if(ch !== '\r')
				console.print(ch);
			console.newline();
			console.line_counter = 0;	// (nothing displayed so far is unread)
		} else
			ch = console.getkeys(cmd_keys + "\r" + (quit || ""), 0);
		if(typeof ch == "string" && ch > ' ')
			bbs.log_key(ch);
		if(console.aborted || typeof ch != "string" || (quit && ch == quit) || ch == '\r' || !bbs.online)
			break;
		if(ch == '?') {
			if((console.term_supports(USER_RIP) || !(user.settings & USER_EXPERT))
				&& !is_qwk_node())
				continue;
			menu_shown = show_menu();
		}
		else if(ch == keys.Select) {
			bbs.cfg_msg_scan(SCAN_CFG_NEW);
			remove_temp_files();
		}
		else if(ch == keys.Pointers) {
			bbs.cfg_msg_ptrs();
			remove_temp_files();
		}
		else if(ch == keys.Configure) {
			qwk_settings();
			remove_temp_files();
			console.clear_hotspots();
		}
		else if(ch == keys.Download)
			bbs.qwk_download();
		else if(ch == keys.Upload)
			bbs.qwk_upload();
	}
}

qwk_menu();
