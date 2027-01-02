// matrix.js: which items the login matrix has, what choosing one does and what
// a typed name does (ctrl/modopts/matrix.ini)

require("sbbsdefs.js", "SYS_CLOSED");
require("userdefs.js", "USER_RIP");
require("key_defs.js", "KEY_UP");

var failures = [];

function check(desc, got, expect)
{
	var g = JSON.stringify(got);
	var e = JSON.stringify(expect);
	if (g !== e)
		failures.push(format("%s = %s, expected %s", desc, g, e));
}

// Run matrix.js with stub objects: each of 'keys' answers the menu, 'names' are
// typed at the login prompt
function run(opts)
{
	var r = { menus: [], logins: [], shown: [], ran: [], written: [], waited: 0, sounds: [], limits: [], modes: [], prompt_modes: [], hints: 0, moves: [], widths: [], logged: [], clears: 0, drawn: [], pauses: 0, unget: "", messages: [], prompts: [], defaults: [], passwords: [], rows: [], replaced: {}, hung_up: false, logged_on: false, newuser: 0, cursor: [], widths: [], text: "", marks: "", hotspots: [], erased: [], printed: [] };
	var keys = opts.keys.slice();
	var names = (opts.names || []).slice();
	var passwords = (opts.passwords || []).slice();
	var box_keys = (opts.box_keys || []).slice();
	var usable = opts.usable !== false;
	var input = (opts.sequence || "").split("");
	var scope = {
		bbs: {
			sys_status: opts.sys_status || 0, online: true, node_num: 1, last_node: 2,
			rlogin_name: opts.rlogin_name || "", pending_login: opts.pending_login || null,
			nodesync: function () {},
			compare_ars: function (ars) { return ars !== "NEVER"; },
			menu_exists: function (name) { return name === opts.menu_file; },
			menu: function (name) { r.shown.push(name); r.widths.push(scope.console.screen_columns); return !(scope.console.screen_columns < opts.menu_columns); },
			exec: function (cmd) { r.ran.push(cmd); },
			expand_atcodes: function (str) { return str; },
			login: function (name, prompt, password) {
				r.logins.push(name);
				r.cursor_at_login = r.cursor.slice();
				r.clears_before = r.clears;
				r.passwords.push(password);
				r.rows.push(scope.console.current_row + 1);
				r.prompts.push(prompt);
				if (name === "Bad")	// (its password was asked for)
					scope.console.current_row++;
				if (opts.system_password !== undefined && r.asked === undefined) {
					var row = scope.console.current_row;
					r.asked = r.replaced.SystemPassword.replace("@JS:matrix_system_password@", function () { return js.global.matrix_system_password; });
					r.asked_at = [scope.console.current_column + 1, scope.console.current_row + 1];
					scope.console.current_row = row;
					if (!opts.system_password)
						return false;
				}
				return /^[*!]?(Good|Nopass)$/.test(name);
			},
			text: function (id) { return "\r\n<" + id + ">\r\n"; },
			replace_text: function (id, text) { r.replaced[id] = text; },
			revert_text: function (id) { delete r.replaced[id]; },
			newuser: function () { r.newuser++; return !!opts.newuser_ok; },
			logon: function () { r.logged_on = true; r.screen_rows_at_logon = scope.console.screen_rows; r.limits.push([scope.console.max_getkey_inactivity, scope.console.max_socket_inactivity]); r.replaced_at_logon = Object.keys(r.replaced).length; throw "exit"; },
			hangup: function () { r.hung_up = true; scope.bbs.online = false; },
			whos_online: function () { r.ran.push("who"); },
			logline: function () {}
		},
		random: function () { return 0; },
		mswait: function (ms) { r.waited += ms; },
		directory: function (pattern) {
			var re = new RegExp("^" + pattern.replace(/[.]/g, "\\.").replace(/[*]/g, ".*") + "$");
			return Object.keys(opts.files || {}).filter(function (name) { return re.test(name); });
		},
		file_getcase: function (path) { return opts.files && opts.files[path] !== undefined ? path : undefined; },
		file_size: function (path) { return opts.files[path].length; },
		File: function (path) {
			this.open = function () { return true; };
			this.read = function () { return opts.files[path]; };
			this.close = function () {};
		},
		system: {
			text_dir: "/text/",
			node_list: [{}], login_settings: opts.no_pwprompt ? 0 : LOGIN_PWPROMPT, settings: opts.settings || 0,
			mods_dir: "/nonexistent/", exec_dir: "/exec/",
			matchuser: function (name) { return name == "Guest" && opts.guest_exists !== false ? 2 : 0; },
			find_login_id: function (name) { return name == "Nopass" ? 3 : name == "Good" ? 4 : 0; },
			check_name: function () { return false; },
			trashcan: function (list, name) { return name == "Blocked"; }
		},
		User: function (number) {
			this.settings = 0;
			this.is_sysop = false;
			this.security = { password: number == 3 ? "" : "PW" };
		},
		js: { on_exit: function () {}, exec: function (path) { r.ran.push(path); }, terminated: false, global: js.global, exec_dir: js.exec_dir, load_path_list: js.load_path_list },
		console: {
			term_supports: function (flag) { return !!((opts.rip && (flag & USER_RIP)) || (opts.ansi && (flag & USER_ANSI))); },
			max_getkey_inactivity: opts.key_limit || 300,
			cache_sound: function () { return true; },
			play_music: function (name, volume) { if (volume == "loud") throw new Error("Invalid volume: " + volume); if (opts.audio) r.sounds.push([name, volume]); return !!opts.audio; },
			stop_music: function (ms) { r.sounds.push("stop " + ms); },
			play_sound: function (name) { if (opts.audio) r.sounds.push(name); return !!opts.audio; },
			sixel: !!opts.sixel, cterm_version: opts.cterm_version, screen_rows: opts.rows || 24,
			palette: opts.palette,
			write: function (str) {
				if (str.indexOf("\x1b[5n") >= 0) {	// the font's size asked for
					r.font_query = (r.font_query || "") + str;
					input = ((opts.typed || "") + (opts.font_reply || "") + "\x1b[0n").split("");
					return;
				}
				r.written.push(str);
				if (/;\?\x1b/.test(str))	// colors asked for
					input = (opts.reports || "").split("");
				if (opts.own_color && /;\?\x1b/.test(str))	// each of them
					input = str.match(/\d+;\?/g).map(function (entry) {
						return "\x1b]4;" + entry.replace("?", "rgb:" + opts.own_color) + "\x1b\\";
					}).join("").split("");
			},
			inkey: function () { return input.length ? input.shift() : ""; },
			creturn: function () {}, right: function () {},
			max_socket_inactivity: opts.socket_limit || 0, screen_columns: opts.columns || 80, key_clicked: !!opts.clicked,
			can_move: !!opts.can_move, current_column: 0, current_row: 9, bars: opts.fields || [
				{ cmd: "login", x: 30, y: 5, width: 40, attr: 15 }, { cmd: "password", x: 30, y: 6, width: 40, attr: 15 } ],
			gotoxy: function (x, y) { r.moves.push([x, y]); this.current_column = x - 1; this.current_row = y - 1; },
			center: function (str) { if (/Leave blank/.test(str)) r.hints++; r.messages.push(str.replace(/\x01./g, "")); },
			clear: function () { r.clears++; r.text_at_clear = r.text.length; r.written_at_clear = r.written.length; }, clear_hotspots: function () { r.hotspots = []; }, add_hotspot: function () { r.hotspots.push(Array.prototype.slice.call(arguments)); r.hotspot = r.hotspots[0]; },
			getkey: function () { return box_keys.length ? box_keys.shift() : "\r"; }, clearkeybuffer: function () { input = []; },
			print: function (str) { r.printed.push([this.current_column + 1, this.current_row + 1, str]); if (/Leave blank/.test(str)) r.hints++; }, newline: function () {},
			putmsg: function (str, mode) { if (str === "@CHECKMARK@" || str === " ") r.marks += str; r.text += str; if (/@BOX:/.test(str)) r.modes.push(mode); if (/Login: |Your choice: /.test(str)) r.prompt_modes.push(mode); },
			strlen: function (str) { return str.length; },
			cleartoeol: function () { r.erased.push(this.current_row + 1); },
			ungetkeys: function (str) { r.unget += str; },
			status: 0, box_styles: opts.box_styles,
			getstr: function (str, maxlen, mode, width, last) {
				r.widths.push(last === mode ? width : "mode isn't the last number");
				this.status &= ~(CON_UPARROW | CON_LEFTARROW | CON_BACKSPACE | CON_DOWNARROW | CON_TAB | CON_REDRAW | CON_ESC);
				if (this.status & CON_PASSWORD) {
					var key = passwords.length ? passwords.shift() : "PW";
					if (typeof key == "string")
						return key;
					this.status |= key;
					return str;
				}
				r.defaults.push(typeof str == "string" ? str : "");
				var name = names.length ? names.shift() : "";
				if (typeof name == "string")
					return name;
				this.status |= name;
				return "";
			},
			pause: function () { r.pauses++; },
			yesno: function () { r.last_written = r.written[r.written.length - 1]; return !!opts.yes; }
		},
		print: function () {},
		log: function (level, str) { r.logged.push(str); log(level, str); },
		load: function (a, b) {
			if (a === "modopts.js")
				return b === "matrix" ? opts.options : b === "logon" ? opts.logon_options : opts.login_options;
			if (b === "rip_lib.js")
				return load({}, js.exec_dir + "../../load/rip_lib.js");
			if (b === "ansiterm_lib.js")
				return { send: function (group, op, mode) { r.cursor.push([group, op, mode].join(" ")); } };
			if (b === "menubar.js")
				return { MenuBar: MenuBar };
			if (b === "graphic.js")
				return function (width, height) {
					this.width = width;
					this.height = height;
					this.load = function (path) { this.path = path; return true; };
					this.draw = function (x, y, w, h) { r.drawn.push([this.path, x, y, w, h]); };
				};
			if (b === "sauce_lib.js")
				return { read: function () { return opts.sauce || false; } };
			if (a === "login_lib.js")
				a = js.exec_dir + "../../load/login_lib.js";
			return load.apply(js.global, [scope, a].concat(Array.prototype.slice.call(arguments, 1)));
		}
	};
	function MenuBar(cmd) { this.cmd = cmd; }
	MenuBar.prototype = {
		usable: function () { return usable && this.enabled !== false; },
		refresh: function () {},
		restrict: function (cmds) { r.menus.push(cmds); },
		handle: function (key) { return key === "\r" && this.usable() ? this.cmd : key; },
		getkey: function () {
			r.limits.push([scope.console.max_getkey_inactivity, scope.console.max_socket_inactivity]);
			if (opts.idle) {
				r.alert = js.global.matrix_idle_alert;
				r.notice = js.global.matrix_idle_notice;
				r.cursor_at_notice = r.cursor.slice();
			}
			if (!keys.length) {
				scope.bbs.online = false;
				return "";
			}
			return this.handle(keys.shift());
		}
	};
	try {
		load(scope, js.exec_dir + "../../matrix.js");
	} catch (e) {
		if (e !== "exit")
			throw e;
	}
	r.login_mouse = scope.console.login_mouse;
	return r;
}

var r = run({ keys: [] });
check("stock items", r.menus, ["ENGD"]);
check("bars are as wide as the longest item", r.text.match(/@BAR:D@.*?@BAR@/)[0].replace(/\x01./g, "")
	, "@BAR:D@ Disconnect            @BAR@");
check("no guest account", run({ keys: [], guest_exists: false }).menus, ["END"]);
check("guest = false in [login]", run({ keys: [], login_options: { guest: false } }).menus, ["END"]);
check("mouse: left alone by default", r.login_mouse, undefined);
check("mouse = false", run({ keys: [], options: { mouse: false } }).login_mouse, false);
check("mouse = false in [login]", run({ keys: [], login_options: { mouse: false } }).login_mouse, false);
check("mouse = false in [login], true in [matrix]", run({ keys: [], options: { mouse: true }, login_options: { mouse: false } }).login_mouse, undefined);
check("closed to new users", run({ keys: [], settings: SYS_CLOSED }).menus, ["EGD"]);
check("items, keys and requirements", run({ keys: [], options: {
	items: "who, login,bogus , mine, sysinfo", login_key: "l", mine_exec: "?mine", sysinfo_requirements: "NEVER" } }).menus, ["WLM"]);

r = run({ keys: ["\r"], names: ["Good"] });
check("Enter: the default item", r.logins, ["Good"]);
check("logged on", r.logged_on, true);
check("supplied name", run({ keys: ["\r"], rlogin_name: "Good" }).logins, ["Good"]);
check("default_item", run({ keys: ["\r"], options: { default_item: "guest" } }).logins, ["Guest"]);
check("command key", run({ keys: ["g"] }).logins, ["Guest"]);
check("Enter without a lightbar", run({ keys: ["\r"], names: ["Good"], usable: false }).logins, ["Good"]);

r = run({ keys: ["b"], names: ["Bob"] });
check("another letter begins a name", [r.unget, r.logins], ["b", ["Bob"]]);
r = run({ keys: ["n"], names: ["Nancy"], options: { hotkeys: false } });
check("hotkeys = false: any letter does", [r.unget, r.logins, r.newuser], ["n", ["Nancy"], 0]);
r = run({ keys: ["n"], names: ["Nancy"], login_options: { legacy_prompts: true } });
check("as does legacy_prompts", r.logins, ["Nancy"]);
r = run({ keys: ["n"], clicked: true, options: { hotkeys: false } });
check("hotkeys = false: a click still chooses", [r.unget, r.newuser], ["", 1]);
r = run({ keys: ["n"], usable: false, options: { hotkeys: false } });
check("neither lightbar nor hotkeys: login.js", r.ran, ["/exec/login.js"]);

check("typed NEW", run({ keys: ["e"], names: ["New"] }).newuser, 1);
check("registered", run({ keys: ["n"], newuser_ok: true }).logged_on, true);
r = run({ keys: ["n"], yes: true, options: { newuser_guest_prompt: "Just looking" } });
check("newuser_guest_prompt", [r.newuser, r.logins], [0, ["Guest"]]);

r = run({ keys: ["e", "e", "e", "e"], names: ["Bad", "Bad", "Bad", "Bad"], options: { login_prompts: 4 } });
check("a failed login counts as 2 attempts", r.logins, ["Bad", "Bad"]);
check("then hung up", r.hung_up, true);
check("blocked name: hung up", run({ keys: ["e"], names: ["Blocked"] }).hung_up, true);
check("Disconnect", run({ keys: ["d"] }).hung_up, true);

r = run({ keys: ["r", "w"], options: { items: "login,rules,who", rules_key: "R", rules_menu: "rules", rules_exec: "?mine", rules_pause: false } });
check("own item", [r.shown, r.ran, r.pauses], [["rules"], ["?mine", "who"], 1]);
r = run({ keys: [], menu_file: "matrix" });
check("display file in place of the drawn menu", [r.shown, r.text.indexOf("@BOX")], [["matrix"], -1]);

// What a display file can test with @IFSET:JS:matrix_<name>@
function available(opts)
{
	opts.keys = [];
	run(opts);
	return ["login", "newuser", "guest", "who", "mine"].map(function (name) { return js.global["matrix_" + name]; });
}
check("available", available({}).slice(0, 4), ["E", "N", "G", ""]);
check("available: closed, no guest account", available({ settings: SYS_CLOSED, guest_exists: false }).slice(0, 4), ["E", "", "", ""]);
check("available: own item", available({ options: { items: "login, mine", mine_key: "x", mine_exec: "?mine" } }), ["E", "", "", "", "X"]);
check("available: requirements", available({ options: { items: "login, mine", mine_exec: "?mine", mine_requirements: "NEVER" } })[4], "");

// The cursor, while the menu waits
var cursor_off = "ext_mode clear cursor";
var cursor_on = "ext_mode set cursor";
r = run({ keys: ["e"], names: ["Good"], ansi: true });
check("cursor: shown again before an item runs", [r.cursor, r.cursor_at_login], [[cursor_off, cursor_on], [cursor_off, cursor_on]]);
check("cursor: hidden each time", run({ keys: ["w", "d"], ansi: true, options: { items: "who, hangup" } }).cursor, [cursor_off, cursor_on, cursor_off, cursor_on]);
check("cursor: shown for the inactivity notice", run({ keys: [], ansi: true, idle: true }).cursor_at_notice, [cursor_off, cursor_on]);
check("cursor: hide_cursor = false", run({ keys: ["d"], ansi: true, options: { hide_cursor: false } }).cursor, []);
check("cursor: not ANSI", run({ keys: ["d"] }).cursor, []);
check("cursor: no lightbar", run({ keys: ["d"], ansi: true, usable: false }).cursor, []);

// The login form
r = run({ keys: ["e"], names: ["Bad", "Nobody", "Good"], can_move: true });
check("form: tried again without the menu", [r.logins, r.menus.length], [["Bad", "Nobody", "Good"], 1]);
check("form: fields", r.text.match(/@BAR:(login|password)@ +@BAR@/g).length >= 2, true);
check("form: no password prompt", r.prompts, ["", "", ""]);
check("form: last name to edit", r.defaults, ["", "Bad", "Nobody"]);
check("form: hint and errors", r.messages, ["Leave blank to return to the menu"
	, "<InvalidLogon>", "<InvalidLogon>", "<InvalidLogon>", "<InvalidLogon>"]);
check("form: text strings restored", r.replaced, {});
check("form: logged on", r.logged_on, true);
r = run({ keys: ["e", "e"], names: ["", "Good"], can_move: true });
check("form: blank returns to the menu", [r.menus.length, r.logins], [2, ["Good"]]);
r = run({ keys: ["b"], names: ["Bob"], can_move: true });
check("form: a letter typed at the menu begins the name", [r.unget, r.logins], ["b", ["Bob"]]);
r = run({ keys: ["e"], names: ["Bad", "Good"], can_move: true, passwords: [CON_UPARROW, "Secret"] });
check("form: up-arrow to the login ID", [r.logins, r.defaults, r.passwords], [["Good"], ["", "Bad"], ["Secret"]]);
r = run({ keys: ["\r"], names: ["Good"], rlogin_name: "Bad", can_move: true, passwords: [CON_LEFTARROW, CON_BACKSPACE, "Secret"] });
check("form: left-arrow to a supplied login ID", [r.logins, r.defaults, r.passwords], [["Good"], ["Bad"], ["Secret"]]);
r = run({ keys: ["e"], names: ["Nopass"], can_move: true });
check("form: no password needed", [r.logins, r.passwords], [["Nopass"], [undefined]]);
r = run({ keys: ["e"], names: ["Nobody", "Good"], can_move: true, no_pwprompt: true });
check("form: unknown user, no password asked", [r.passwords, r.messages[2]], [[undefined, "PW"], "<UnknownUser>"]);
check("form: not left in the password field", r.rows[0] != 6, true);
check("form: supplied name", run({ keys: ["\r"], rlogin_name: "Good", can_move: true }).logins, ["Good"]);
r = run({ keys: ["\r"], names: ["Good"], rlogin_name: "Bad", can_move: true });
check("form: supplied name can be corrected", [r.logins, r.defaults], [["Bad", "Good"], ["Bad"]]);
r = run({ keys: ["e"], names: ["Bad", "Bad", "Bad"], can_move: true, options: { login_prompts: 4 } });
check("form: attempts limited", [r.logins, r.hung_up], [["Bad", "Bad"], true]);
r = run({ keys: ["e"], names: ["Good"], can_move: true, menu_file: "matrixlogin" });
check("form: display file", [r.shown, r.text.indexOf("@BAR:login@")], [["matrixlogin", "matrixlogin"], -1]);
[{ options: { form: false } }, { login_options: { legacy_prompts: true } }, { fields: [] }].forEach(function (opts) {
	opts.keys = ["\r"];
	opts.names = ["Good"];
	opts.can_move = true;
	r = run(opts);
	check("prompts: " + JSON.stringify(opts), [r.logins, /\S/.test(r.prompts[0])], [["Good"], true]);
	check("prompts: color kept for the input", r.prompt_modes.slice(-1), [P_SAVEATR]);
});
r = run({ keys: ["\r"], names: ["Good"], options: { lightbar: false, form: false } });
check("command prompt: color kept for the key", r.prompt_modes, [P_SAVEATR, P_SAVEATR]);
r = run({ keys: ["g"], menu_file: "matrix", options: { menu: "" } });
check("menu: blank for no display file", r.shown, []);
r = run({ keys: ["e"], names: ["Good"], can_move: true, menu_file: "matrixlogin", fields: [] });
check("form: a warning that a display file without the fields isn't used", r.logged.filter(function (str) { return /BAR/.test(str); })
	, ["matrix: display file matrixlogin not used: it needs a @BAR:login@ and a @BAR:password@ field (see form_menu in matrix.ini)"]);
r = run({ keys: ["e"], names: ["Good"], can_move: true, menu_file: "matrixlogin", options: { form_menu: "" } });
check("form: blank for no display file", [r.shown, r.logins], [[], ["Good"]]);

r = run({ keys: ["e", "e"], names: [CON_BACKSPACE, "Good"], can_move: true, options: { login_prompts: 1 } });
check("form: backspace from an empty login ID", [r.menus.length, r.logins], [2, ["Good"]]);
r = run({ keys: ["e", "e"], names: ["Bad", CON_BACKSPACE, CON_BACKSPACE, "Good"], can_move: true });
check("form: backspace clears a login ID first", [r.menus.length, r.defaults], [2, ["", "Bad", "", ""]]);

r = run({ keys: ["e"], names: ["\x01Go\x07od"], can_move: true });
check("form: control characters removed", r.logins, ["Good"]);

// The form's checkbox
function fast(opts)
{
	opts.keys = opts.keys || ["e"];
	opts.names = opts.names || ["Good"];
	opts.can_move = true;
	if (!opts.logon_options)
		opts.logon_options = { fast_logon: true };
	if (!opts.fields)
		opts.fields = [ { cmd: "login", x: 30, y: 5, width: 40, attr: 15 }, { cmd: "password", x: 30, y: 6, width: 40, attr: 15 }
			, { cmd: "fast", x: 30, y: 7, width: 14, attr: 31 } ];
	return run(opts);
}
r = fast({});
check("checkbox: Enter in the password field skips it", [r.logins, r.passwords], [["Good"], ["PW"]]);
check("checkbox: displayed", r.text.indexOf("@BAR:fast@[ ] Fast logon@BAR@") > 0, true);
check("checkbox: click target", [r.hotspot, r.hotspots], [["\x12", false, 29, 42, 6], []]);
check("checkbox: not when fast_logon is disabled", fast({ logon_options: { fast_logon: false } }).text.indexOf("@BAR:fast@"), -1);
check("checkbox: not when its label is blank", fast({ options: { form_fast: "" } }).text.indexOf("@BAR:fast@"), -1);
[CON_TAB, CON_DOWNARROW].forEach(function (key) {
	check("checkbox: moved to and checked", fast({ passwords: [key], box_keys: [" ", "\r"] }).logins, ["!Good"]);
});
var fast_hint = "Check or use '!alias' to logon fast";
function count(r, str) { return r.messages.join("").split(str).length - 1; }
r = fast({ passwords: [CON_TAB], box_keys: [" ", "\r"] });
check("checkbox: its hint, then the form's again", [count(r, fast_hint), count(r, "Leave blank")], [1, 2]);
r = fast({ passwords: [CON_TAB], box_keys: [" ", "\r"], options: { form_fast_hint: "" } });
check("checkbox: no hint of its own", [count(r, fast_hint), count(r, "Leave blank")], [0, 1]);
r = fast({});
check("checkbox: its hint, not when skipped", [count(r, fast_hint), count(r, "Leave blank")], [0, 1]);
check("checkbox: an unsupported key is ignored", fast({ passwords: [CON_TAB], box_keys: ["\x1b", " ", "\r"], sequence: "[11~" }).logins, ["!Good"]);
[{ names: [CON_ESC, "Good"] }, { names: ["Bad", "Good"], passwords: [CON_ESC] }
	, { names: ["Bad", "Good"], passwords: [CON_TAB], box_keys: ["\x1b"] }].forEach(function (opts) {
	opts.keys = ["e", "e"];
	r = fast(opts);
	check("form: Esc returns to the menu", [r.menus.length, r.logins], [2, ["Good"]]);
});
check("checkbox: unchecked again", fast({ passwords: [CON_TAB], box_keys: [" ", "X", "\r"] }).logins, ["Good"]);
r = fast({ passwords: [CON_TAB, "Secret"], box_keys: [" ", "\x1e"] });
check("checkbox: up-arrow to the password", [r.logins, r.passwords], [["!Good"], ["Secret"]]);
r = fast({ names: ["Bad", "Good"], passwords: [CON_TAB], box_keys: ["\t"] });
check("checkbox: Tab to the login ID", [r.logins, r.defaults], [["Good"], ["", "Bad"]]);
check("checkbox: clicked from the password", fast({ clicked: true, passwords: [CON_REDRAW] }).logins, ["!Good"]);
check("checkbox: clicked from the login ID", fast({ clicked: true, names: [CON_REDRAW, "Good"] }).logins, ["!Good"]);
check("checkbox: Ctrl-R isn't a click", fast({ passwords: [CON_REDRAW] }).logins, ["Good"]);
r = fast({ names: ["!Good"] });
check("checkbox: checked by ! before the login ID", [r.logins, r.marks.indexOf("@CHECKMARK@") >= 0], [["!Good"], true]);
r = fast({ pending_login: { alias: "Good" }, sys_status: SS_FASTLOGON });
check("checkbox: fast SSH or RLogin", [r.logins, r.passwords, r.marks.indexOf("@CHECKMARK@") >= 0], [["!Good"], [undefined], true]);
check("checkbox: not for a QWK logon", fast({ names: ["*Good"], passwords: [CON_TAB], box_keys: [" ", "\r"] }).logins, ["*Good"]);
r = fast({ names: ["!Bad", "Good"] });
check("checkbox: still checked when tried again", [r.logins, r.defaults], [["!Bad", "!Good"], ["", "Bad"]]);
r = fast({ keys: ["e", "e"], names: [CON_REDRAW, "", "Good"], clicked: true });
check("checkbox: unchecked after the menu", r.logins, ["Good"]);
check("no checkbox: ! is passed on", fast({ names: ["!Good"], logon_options: {} }).logins, ["!Good"]);
check("no checkbox: Tab in the password field is Enter", fast({ passwords: [CON_TAB], logon_options: {} }).logins, ["Good"]);

// The form's message field, in a display file
function message(opts)
{
	opts.keys = ["e"];
	opts.can_move = true;
	opts.menu_file = "matrixlogin";
	opts.fields = [ { cmd: "login", x: 30, y: 5, width: 40, attr: 15 }, { cmd: "password", x: 30, y: 6, width: 40, attr: 15 } ];
	if (opts.width !== 0)
		opts.fields.push({ cmd: "message", x: 20, y: 9, width: opts.width || 30, attr: 12 });
	return run(opts);
}
function at_message(r) { return r.printed.filter(function (p) { return p[0] === 20 && p[1] === 9 && /\S/.test(p[2]); }).map(function (p) { return p[2]; }); }
r = message({ names: ["Bad", "Good"] });
check("message field: shown at once, in the form again and after the login ID", at_message(r), ["<InvalidLogon>", "<InvalidLogon>", "<InvalidLogon>"]);
check("message field: nothing below the form is erased", r.printed.filter(function (p) { return p[2] === "\x01J"; }).length, 0);
check("message field: hint stays", count(r, "Leave blank"), 2);
check("message field: unknown user", at_message(message({ names: ["Wrong", "Good"], no_pwprompt: true }))[0], "<UnknownUser>");
check("message field: cut to fit", at_message(message({ names: ["Bad", "Good"], width: 8 }))[0], "<Invalid");
r = message({ names: ["Good"], system_password: true });
check("message field: system password", [r.asked, r.asked_at], ["<SystemPassword>", [20, 9]]);
r = message({ pending_login: { alias: "Good" }, system_password: true });
check("message field: system password, already authenticated", [r.passwords, r.asked_at], [[undefined], [20, 9]]);
r = message({ names: ["Wrong", "Good"], system_password: false, no_pwprompt: true });
check("message field: system password failed, same row", at_message(r)[0], "<InvalidLogon>");
r = message({ names: ["Good"], system_password: true, width: 0 });
check("no message field: system password below the form", /^\x01n(\r\n)*\x01J\r\n<SystemPassword>\r\n$/.test(r.asked), true);
r = message({ names: ["Bad", "Good"], width: 0 });
check("no message field: below the form, erased first", [r.printed.filter(function (p) { return p[2] === "\x01J"; }).length, count(r, "<InvalidLogon>")], [1, 2]);

// Notices before disconnecting
var notice = /Too many login attempts/;
r = run({ keys: ["e"], names: ["Bad", "Bad"], can_move: true, options: { login_prompts: 4, goodbye: "So long" } });
check("too many attempts: notice", [notice.test(r.text), /So long/.test(r.text), r.hung_up], [true, false, true]);
check("too many attempts: on a cleared screen", r.text.substr(r.text_at_clear).search(/[^\x00-\x20\/nhr]/), r.text.substr(r.text_at_clear).search(notice));
r = run({ keys: ["d"], options: { goodbye: "So long" } });
check("disconnect: goodbye", [notice.test(r.text), /So long/.test(r.text), r.hung_up], [false, true, true]);
r = run({ keys: ["e"], names: ["Blocked"], can_move: true });
check("blocked name: no notice", [notice.test(r.text), r.hung_up], [false, true]);

// Colors
var ask = "\x1b]4;4;?\x1b\\";
var navy = "\x1b]4;4;rgb:17/2e/4a\x1b\\";
var blue = "\x1b]4;4;rgb:12/34/56\x1b\\";	// the caller's own
function pal(opts)
{
	opts.options = opts.options || { palette: "4:172e4a" };
	opts.palette = opts.palette !== false;
	opts.reports = opts.reports === undefined ? blue : opts.reports;
	opts.can_move = true;
	return run(opts);
}
r = pal({ keys: ["e"], names: ["Bad", "Good"] });
check("palette: set once, restored at logon", [r.written, r.logged_on], [[ask, navy, blue], true]);
check("palette: screen cleared first at logon", r.written_at_clear, 2);
r = run({ keys: ["e"], names: ["Good"], can_move: true, options: { clear: false } });
check("clear = false: not cleared at logon", [r.clears, r.logged_on], [0, true]);
check("palette: restored for a new user, then set again", pal({ keys: ["n"] }).written, [ask, navy, blue, navy]);
check("palette: restored for a new user from the form", pal({ keys: ["e"], names: ["New"], newuser_ok: true }).written, [ask, navy, blue]);
check("palette: restored before disconnecting", pal({ keys: ["d"] }).written, [ask, navy, blue]);
check("palette: restored after too many attempts", pal({ keys: ["e"], names: ["Bad", "Bad"]
	, options: { palette: "4:172e4a", login_prompts: 4 } }).written, [ask, navy, blue]);
check("palette: restored for a blocked name", pal({ keys: ["e"], names: ["Blocked"] }).written, [ask, navy, blue]);
r = pal({ keys: ["d"], reports: "ab" + blue.replace("\x1b\\", "\x07") + "c" });
check("palette: typed ahead", [r.written, r.unget], [[ask, navy, blue], "ab"]);
check("palette: not reported, not changed", pal({ keys: ["d"], reports: "" }).written, [ask]);
check("palette: can't be changed", pal({ keys: ["d"], palette: false }).written, []);
check("palette: invalid", pal({ keys: ["d"], options: { palette: "4:blue, 16:000000" } }).written, []);
check("palette: two colors", pal({ keys: ["d"], options: { palette: "4:172E4A, 1:#000001" }, reports: blue + "\x1b]4;1;rgb:aa/00/00\x1b\\" }).written[0]
	, "\x1b]4;4;?;1;?\x1b\\");

// Backgrounds
var image = "\x1bP0;1q#0!80~\x1b\\";
function files(names)
{
	var list = {};
	names.forEach(function (name) {
		if (/rip$/.test(name))
			list[name] = "!|1K|w0010271610|c08|L00001111\r\n\x1aSAUCE00|w";
		else
			list[name] = /sixel$/.test(name) ? "junk" + image + "junk" : new Array(80 * 2 * 23 + 1).join(" ");
	});
	return list;
}
function bg(opts, names)
{
	opts.keys = opts.keys || [];
	opts.can_move = opts.can_move !== false;
	opts.files = files(names);
	opts.options = opts.options || { background: "bg" };
	return run(opts);
}
// RIPscrip: with a text window of the whole screen, in place of the file's own
var all_pictures = ["/text/menu/bg.rip", "/text/menu/bg.sixel", "/text/menu/bg.bin"];
function rip_picture(window)
{
	return "!|w0000" + window + "|v0000HR9P|E\r\n!|1K|c08|L00001111\r\n\r\n\x1b[H";
}
r = bg({ rip: true, sixel: true, rows: 43 }, all_pictures);
check("background: RIP", [r.written, r.drawn], [[rip_picture("271610")], []]);
check("background: RIP, 25 rows", bg({ rip: true, rows: 25 }, all_pictures).written, [rip_picture("270O12")]);
check("background: RIP, not the terminal", bg({ sixel: true }, all_pictures).written, [image + "\x1b[H"]);
check("background: RIP terminal, no such file", bg({ rip: true, sixel: true }, ["/text/menu/bg.sixel"]).written, [image + "\x1b[H"]);
r = bg({ rip: true, rows: 43, options: { background: "b*", items: "hangup" } }, ["/text/menu/bg.rip", "/text/menu/bx.sixel"]);
check("background: RIP, by wildcard", r.written, [rip_picture("271610")]);
r = bg({ rip: true, sixel: true, options: { background: "b*", items: "hangup" } }, ["/text/menu/bg.sixel"]);
check("background: image, by wildcard, on a RIP terminal", r.written, [image + "\x1b[H"]);
r = bg({ rip: true, rows: 43, keys: ["e"], names: ["Good"], options: { background: "bg", items: "login, hangup" } }, all_pictures);
check("background: RIP, not sent again for a form that covers the menu", r.written.length, 1);
r = bg({ rip: true, rows: 43, keys: ["e"], names: ["Good", "Good"], passwords: [CON_BACKSPACE, CON_UPARROW], options: { background: "bg", items: "login, hangup" } }, all_pictures);
check("background: RIP, sent again after editing", r.written.length, 2);

// The RIPscrip terminal's text window (and font), other than with the picture
function windows(opts)
{
	opts.rip = opts.rip !== false;
	opts.rows = opts.rows || 43;
	opts.options = opts.options || {};
	if (opts.options.text_rows === undefined)
		opts.options.text_rows = 25;
	opts.options.background = "bg";
	r = bg(opts, all_pictures);
	return r.written.map(function (str) {
		var match = str.match(/^!\|w0000(.{6})(.*)/);
		return match ? match[1] + (match[2] ? " picture" : "") : "";
	}).filter(String);
}
check("text_rows: restored at log on", windows({ keys: ["e"], names: ["Good"] }), ["270O12", "270O12 picture", "270O12 picture", "271610"]);
check("text_rows: logged on with the original rows", [r.logged_on, r.screen_rows_at_logon], [true, 43]);
check("text_rows: restored before disconnecting", windows({ keys: ["d"] }), ["270O12", "270O12 picture", "271610"]);
check("text_rows: each time the menu is displayed", windows({ keys: ["n", "d"] }), ["270O12", "270O12 picture", "271610", "270O12", "270O12 picture", "271610"]);
check("text_rows: already that many", windows({ keys: ["d"], rows: 25 }), ["270O12 picture"]);
check("text_rows: not by default", windows({ keys: ["d"], options: { text_rows: 0 } }), ["271610 picture"]);
check("text_rows: with a status line", windows({ keys: ["d"], rows: 42 }), ["270N12", "270N12 picture", "271510"]);
check("text_rows: already that many, with a status line", windows({ keys: ["d"], rows: 24 }), ["270N12 picture"]);
check("text_rows: invalid", windows({ keys: ["d"], options: { text_rows: 30 } }), ["271610 picture"]);
check("text_rows: not a RIP terminal", windows({ keys: ["d"], rip: false }), []);

// RIPscrip buttons
function buttons(opts)
{
	opts.rip = opts.rip !== false;
	opts.can_move = true;
	opts.rows = opts.rows || 25;
	opts.keys = opts.keys || [];
	opts.options = opts.options || {};
	if (opts.options.buttons === undefined)
		opts.options.buttons = true;
	opts.options.row = opts.options.row || 18;
	opts.options.hint_row = opts.options.hint_row || 25;
	opts.options.header = "";
	r = run(opts);
	r.sent = r.written.join("");
	// what each button sends
	r.buttons = (r.sent.match(/\|1U.*/g) || []).map(function (str) { return str.split("<>").slice(1); });
	r.boxes = r.text.split("@BOX:" + "DOUBLE").length - 1;
	return r;
}
var menu_buttons = [["Existing User Account", "E"], ["New User Account", "N"], ["Guest User Account", "G"], ["Disconnect", "D"]];
var form_buttons = [["Log on", "^M"], ["Cancel", "^["]];
buttons({});
check("buttons: menu", [r.buttons, r.boxes, r.menus], [menu_buttons, 0, ["ENGD"]]);
check("buttons: 2 columns, above the hint", r.sent.match(/\|1U.{8}/g), ["|1U3C6U8N7H", "|1U946UEF7H", "|1U3C7U8N8H", "|1U947UEF8H"]);
function hint(r)	// the last one displayed
{
	return r.printed.filter(function (args) { return args[1] === 25; }).pop()[2].replace(/\x01./g, "").trim();
}
check("buttons: default item's hint", hint(r), "Log on with your user name and password");
[["\t"], [KEY_RIGHT], [KEY_DOWN, KEY_RIGHT, KEY_UP], [KEY_END, KEY_RIGHT, "\t", "\t"]].forEach(function (keys) {
	buttons({ keys: keys });
	check("buttons: moved to another by " + JSON.stringify(keys), hint(r), "Create an account on this BBS");
});
check("buttons: Enter chooses it", buttons({ keys: ["\t", "\r"] }).newuser, 1);
check("buttons: Enter chooses the default item", buttons({ keys: ["\r"], names: ["Good"] }).logins, ["Good"]);
check("buttons: no keys to move, no lightbar", [buttons({ keys: ["\t", "\r"], names: ["Good"], options: { lightbar: false } }).logins, r.sent.indexOf("|R") < 0], [["Good"], true]);
buttons({});
// A style's flags (but those of them all: 3330) and bevel, and if the marked button's
// outline is clear of the groove
function style(options)
{
	buttons({ options: options || {} });
	var def = r.sent.match(/\|1B.{6}(.{4})(..)(..)/);
	var outline = r.sent.match(/\|R(..)/)[1];
	return [parseInt(def[1], 36) - 3330, parseInt(def[2], 36), parseInt(def[3], 36), parseInt(outline, 36) - parseInt("3C", 36)];
}
check("button_style: default", style(), [32768, 0, 0, 4]);
check("button_style: sunken", style({ button_style: "Sunken", button_attr: "HY1" }), [32768, 0, 14, 4]);
check("button_style: raised", style({ button_style: "raised" }), [512 | 16, 2, 0, 4]);
check("button_style: thick", style({ button_style: "thick", button_attr: "HW1" }), [512 | 32, 4, 15, 4]);
check("button_style: chisel", style({ button_style: "chisel", button_attr: "HY1" }), [512 | 16 | 8 | 32, 1, 14, 5]);
check("button_style: stock", style({ button_style: "stock", button_attr: "HY1" }), [32768 | 512 | 16 | 32, 1, 14, 4]);
check("button_style: flat", style({ button_style: "flat", button_attr: "HW4" }), [0, 0, 15, 4]);
check("button_style: invalid", style({ button_style: "toString" }), [32768, 0, 0, 4]);
buttons({});
check("buttons: each command in the first column", r.sent.replace(/!\|[^\r]*\r\n/g, ""), "");
buttons({ keys: ["e"], names: ["Good"] });
check("buttons: form", [r.buttons, r.logins, r.passwords, r.boxes], [menu_buttons.concat(form_buttons), ["Good"], ["PW"], 0]);
check("buttons: narrower form clears the screen", r.clears_before, 2);
check("buttons: Tab is sent to the BBS, then as it was", r.sent.match(/\$TAB\w+/g), ["$TABOFF", "$TABON", "$TABOFF", "$TABON"]);
buttons({ keys: ["e"], names: ["Good"], options: { form_width: 56 } });
check("buttons: form that covers the menu doesn't clear the screen", [r.clears_before, r.logins], [1, ["Good"]]);
check("buttons: Tab is still sent to the BBS over the menu", r.sent.match(/\$TAB\w+/g), ["$TABOFF", "$TABOFF", "$TABON"]);
check("buttons: none left at log on", r.sent.lastIndexOf("|1K") > r.sent.lastIndexOf("|1U"), true);
buttons({ keys: ["d"] });
check("buttons: none left when disconnected", [r.hung_up, r.sent.lastIndexOf("|1K") > r.sent.lastIndexOf("|1U")], [true, true]);
buttons({ keys: ["e", "d"], names: [CON_ESC] });
check("buttons: Cancel", [r.buttons, r.logins], [menu_buttons.concat(form_buttons, menu_buttons), []]);
buttons({ keys: ["e"], names: ["Good"], passwords: [CON_REDRAW, "PW"], logon_options: { fast_logon: true } });
check("buttons: checkbox clicked", [r.logins, /\|1M00.{15}\^R/.test(r.sent)], [["!Good"], true]);
buttons({ keys: ["e"], names: ["Good"], passwords: [CON_REDRAW, "PW"], options: { form_width: 10 }, logon_options: { fast_logon: true } });
check("buttons: form_width leaves room for the checkbox", [r.logins, /\|1M00.{15}\^R/.test(r.sent)], [["!Good"], true]);
buttons({ keys: ["e"], names: ["Bad", "Good"] });
function panel_error()
{
	return r.printed.filter(function (args) { return String(args[2]).trim() === "<InvalidLogon>"; })[0];
}
check("buttons: error message in the panel", panel_error().slice(1, 3), [18, " <InvalidLogon> "]);
buttons({ keys: ["e"], names: ["Bad", "Good"], options: { form_error_row: 15 } });
check("buttons: error message on its own row", panel_error(), [32, 15, " <InvalidLogon> "]);
buttons({ keys: ["e"], names: ["Bad", "Good"], options: { buttons: false, row: 5, form_error_row: 15 } });
check("text form: error message on its own row", [panel_error(), r.logins], [[32, 15, " <InvalidLogon> "], ["Bad", "Good"]]);
buttons({ keys: ["e"], names: ["Bad", "Good"], options: { form_error_row: 25 } });
check("form_error_row: not on the last row", panel_error()[1], 18);
buttons({ options: { items: "login,a,hangup", a_key: "^", a_text: "A|B!", a_menu: "a" } });
check("buttons: special characters", r.buttons[1], ["A\\|B\\!", ""]);
buttons({ options: { mouse: false } });
check("buttons: mouse = false", parseInt(r.sent.match(/\|1B.{6}(.{4})/)[1], 36) & 1024, 0);
check("buttons: below other text, in 1 column", buttons({ options: { row: 5 } }).sent.match(/\|1U.{4}/g).map(function (str) { return str.substr(3, 2); }), ["68", "68", "68", "68"]);
check("buttons: no room: a text menu", [buttons({ options: { row: 23 } }).buttons, r.boxes], [[], 1]);
check("buttons: no room: a text form", [buttons({ keys: ["e"], names: ["Good"], options: { row: 20 } }).logins, r.text.indexOf("@BAR:login@") > 0], [["Good"], true]);
// (the hint is on row 24 then: the panel must end above its 322nd pixel)
function panel(rows)
{
	buttons({ keys: ["e"], names: ["Good"], rows: rows });
	return [parseInt(r.sent.match(/\|B.{6}(..)/)[1], 36), r.moves.some(function (at) { return at[1] === 21; }), r.buttons.length];
}
check("buttons: panel", panel(25), [329, true, 6]);
check("buttons: smaller panel, with a status line", panel(24), [315, false, 6]);
check("buttons: from the bottom", [buttons({ keys: ["e"], names: ["Good"], rows: 43, options: { row: -1, hint_row: 43 } }).buttons.length, r.logins], [6, ["Good"]]);
[{ rip: false }, { options: { buttons: false } }, { columns: 132 }, { options: { hotkeys: false } }, { options: { clear: false } }].forEach(function (opts) {
	check("buttons: not for " + JSON.stringify(opts), [buttons(opts).buttons, r.boxes], [[], 1]);
});
check("buttons: not for a display file", [buttons({ menu_file: "matrix" }).buttons, r.shown], [[], ["matrix"]]);

r = bg({ sixel: true }, ["/text/menu/bg.sixel", "/text/menu/bg.bin"]);
check("background: image only, then home", [r.written, r.drawn], [[image + "\x1b[H"], []]);
check("background: image cut off by SyncTERM, not scrolled"
	, bg({ sixel: true, cterm_version: 1330 }, ["/text/menu/bg.sixel"]).written[0]
	, "\x1b[?80s\x1b[?80h" + image + "\x1b[?80u\x1b[H");
// SyncTERM's copies of the screen
function synced(opts)
{
	opts.sixel = true;
	opts.cterm_version = opts.cterm_version || 1316;
	// (a menu that the form covers)
	opts.options = opts.options || { background: "bg", items: "login, newuser" };
	r = bg(opts, ["/text/menu/bg.sixel", "/text/menu/bg2.sixel"]);
	return r.written.map(function (str) {
		var match = str.match(/SyncTERM:P;(\w+;B=\d)/);
		return match ? match[1] : str.indexOf(image) >= 0 ? "image" : str;
	});
}
check("background: saved, then pasted without clearing", [synced({ keys: ["e", "e"], names: ["", "Good"] }), r.clears_before]
	, [["image", "Copy;B=0", "Paste;B=0"], 1]);
check("background: back from the form, not cleared", [synced({ keys: ["e"], names: [""] }), r.clears], [["image", "Copy;B=0", "Paste;B=0"], 1]);
check("background: pasted after another item, its text cleared first", [synced({ keys: ["n"] }), r.clears, r.written_at_clear]
	, [["image", "Copy;B=0", "Paste;B=0"], 3, 2]);
check("background: pasted after NEW in the form, its text cleared first", [synced({ keys: ["e"], names: ["NEW"] }), r.clears, r.written_at_clear]
	, [["image", "Copy;B=0", "Paste;B=0"], 3, 2]);
check("background: pasted after editing", synced({ keys: ["e"], names: ["Good", "Good"], passwords: [CON_BACKSPACE, CON_UPARROW] })
	, ["image", "Copy;B=0", "Paste;B=0"]);
check("background: pasted for a form that doesn't cover the menu", synced({ keys: ["e"], names: ["Good"], options: { background: "bg" } }), ["image", "Copy;B=0", "Paste;B=0"]);
check("background: two saved", [synced({ keys: ["e", "e"], names: ["", "Good"], options: { background: "bg", form_background: "bg2" } }), r.clears_before]
	, [["image", "Copy;B=0", "image", "Copy;B=1", "Paste;B=0", "Paste;B=1"], 2]);
check("background: pasted, clear = false", [synced({ keys: ["n"], options: { background: "bg", clear: false } }), r.clears]
	, [["image", "Copy;B=0", "Paste;B=0"], 2]);
check("background: older SyncTERM", [synced({ keys: ["e", "d"], names: [""], cterm_version: 1315, options: { background: "bg", items: "login, hangup" } }), r.clears], [["image", "image"], 3]);

// An image on screens with other fonts
function font(height, rows, opts, names)
{
	opts.sixel = true;
	opts.cterm_version = opts.cterm_version === undefined ? 1330 : opts.cterm_version;
	opts.rows = rows;
	if (height)
		opts.font_reply = opts.cterm_version ? "\x1b[=3;" + height + ";8n" : "\x1b[6;" + height + ";8t";
	if (opts.font_reply_as)
		opts.font_reply = opts.font_reply_as;
	opts.keys = opts.keys || [];
	opts.can_move = true;
	opts.files = {};
	(names || ["/text/menu/bg.sixel", "/text/menu/bg.bin"]).forEach(function (name) {
		opts.files[name] = /sixel$/.test(name) ? "\x1bP0;1;0q\"1;1;640;384#0!80~\x1b\\" : new Array(80 * 24 * 2 + 1).join("x");
	});
	opts.options = opts.options || { background: "bg", row: 2, hint_row: 23 };
	r = run(opts);
	return [r.drawn.length ? "bin" : "image", r.moves.filter(function (xy) { return xy[1] != 1; }).slice(0, 3).map(function (xy) { return xy[1]; })];
}
check("font: 16 pixels", font(16, 24, {}), ["image", [2, 23, 2]]);
check("font: asked for once", r.font_query, "\x1b[=3n\x1b[5n");
check("font: 8 pixels", font(8, 59, {}), ["image", [3, 46, 3]]);
check("font: not SyncTERM", [font(8, 59, { cterm_version: 0 }), r.font_query], [["image", [3, 46, 3]], "\x1b[16t\x1b[5n"]);
check("font: taller", font(32, 24, {}), ["image", [2, 11, 2]]);
check("font: unknown", font(0, 59, {}), ["image", [2, 23, 2]]);
check("font: typed ahead", [font(8, 59, { typed: "ab" }), r.unget], [["image", [3, 46, 3]], "ab"]);
check("font: rows not adjusted", font(8, 59, { options: { background: "bg", row: 2, hint_row: 23, background_font_height: 0 } }), ["image", [2, 23, 2]]);
check("font: from the bottom of the screen", font(8, 59, { options: { background: "bg", row: 2, hint_row: -1 } }), ["image", [3, 59, 3]]);
check("font: image cut off by less than a row", font(14, 27, {}), ["image", [2, 26, 2]]);
check("font: image larger than the screen", font(8, 42, {}), ["bin", [2, 23, 2]]);
check("font: larger, and the only file", font(8, 42, {}, ["/text/menu/bg.sixel"])[0], "image");
check("font: wider than the screen", font(16, 24, { columns: 40 })[0], "bin");
check("font: not asked for without an image", font(8, 59, {}, ["/text/menu/bg.bin"]).concat(r.font_query), ["bin", [2, 23, 2], undefined]);
check("font: form on the image", [font(8, 59, { keys: ["e"], names: ["Good"] }), r.logins], [["image", [3, 46, 3]], ["Good"]]);

r = bg({}, ["/text/menu/bg.sixel", "/text/menu/bg.bin"]);
check("background: no Sixel support", [r.written, r.drawn], [[], [["/text/menu/bg.bin", 1, 1, 80, 23]]]);
check("background: mods first", bg({}, ["/text/menu/bg.80col.bin", "/nonexistent/text/menu/bg.bin"]).drawn[0][0], "/nonexistent/text/menu/bg.bin");
check("background: this width", bg({}, ["/text/menu/bg.bin", "/text/menu/bg.80col.bin", "/text/menu/bg.c60.bin"]).drawn[0][0], "/text/menu/bg.80col.bin");
check("background: widest minimum", bg({}, ["/text/menu/bg.bin", "/text/menu/bg.c40.bin", "/text/menu/bg.c60.bin", "/text/menu/bg.c132.bin"]).drawn[0][0], "/text/menu/bg.c60.bin");
check("background: size from SAUCE", bg({ sauce: { cols: 40, filesize: 40 * 2 * 30 } }, ["/text/menu/bg.bin"]).drawn[0], ["/text/menu/bg.bin", 21, 1, 40, 24]);
check("background: wildcard", bg({ options: { background: "b*" } }, ["/text/menu/bg.40col.bin", "/text/menu/bg.bin", "/text/menu/b.txt"]).drawn[0][0], "/text/menu/bg.bin");
check("background: display file", bg({ menu_file: "bg" }, []).shown, ["bg"]);
check("background: not found", bg({}, []).menus, ["ENGD"]);
check("background: terminal can't move the cursor", bg({ can_move: false }, ["/text/menu/bg.bin"]).drawn, []);
r = bg({ keys: ["e"], names: ["Good"], sixel: true, options: { background: "bg", items: "login, hangup" } }, ["/text/menu/bg.sixel"]);
check("background: image not sent again for a form that covers the menu", [r.written.length, r.logins, r.clears_before, r.clears], [1, ["Good"], 1, 2]);
r = bg({ keys: ["e"], names: ["Good", "Good"], passwords: [CON_BACKSPACE, CON_UPARROW], sixel: true, options: { background: "bg", items: "login, hangup" } }, ["/text/menu/bg.sixel"]);
check("background: image sent again after editing", r.written.length, 2);
check("background: and the hint that it erased", r.hints, 2);
r = bg({ keys: ["e"], names: ["Good"], options: { background: "bg", footer: "x" } }, ["/text/menu/bg.bin"]);
check("background: fields' rows redrawn", r.drawn.slice(2), [["/text/menu/bg.bin", 1, 5, 80, 1], ["/text/menu/bg.bin", 1, 6, 80, 1]]);
r = bg({ keys: ["e"], names: ["Good"], options: { background: "bg", form_background: "" } }, ["/text/menu/bg.bin"]);
check("form_background: none", [r.drawn.length, r.logins], [1, ["Good"]]);
r = run({ keys: [], can_move: true, options: { align: "right", margin: "0,2" } }).text;
check("align right", /@MARGIN:0,2@@BLOCK:RIGHT@@BOX:/.test(r), true);
// (from modopts.ini, a negative number is a string) 4 items, the box and a hint
function top_row(options)
{
	return run({ keys: [], can_move: true, options: options }).moves[0];
}
check("row from the bottom", top_row({ row: "-1" }), [1, 18]);
check("row from the bottom: without hints", top_row({ row: "-1", hints: false }), [1, 19]);
check("row from the bottom: a row for the footer", top_row({ row: "-1", footer: "x" }), [1, 17]);
check("row from the bottom: a row for the prompts, not cleared", top_row({ row: "-1", clear: false }), [1, 17]);
check("box: NONE has a row for the title only", top_row({ row: "-1", hints: false, box: "none" }), [1, 20]);
check("box: NONE without a title", top_row({ row: "-1", hints: false, box: "NONE", title: "" }), [1, 21]);
r = run({ keys: ["e"], names: ["Good"], can_move: true, options: { box: "NONE" } });
check("box: NONE for the menu and form", [/@BOX:/.test(r.text), /@BAR:password@/.test(r.text), r.logins], [false, true, ["Good"]]);
check("box: NONE without a lightbar", /@BOX:NONE@/.test(run({ keys: [], can_move: true, options: { box: "NONE", lightbar: false } }).text), true);
check("row", run({ keys: [], can_move: true, options: { row: 5 } }).moves[0], [1, 5]);
r = run({ keys: [], can_move: true, options: { hint_row: "-1" } });
check("hint_row: on the last row, then back for the box", [r.moves.slice(-2), r.text.indexOf("@HINTHERE") < r.text.indexOf("@BOX:"), /@POS:/.test(r.text)], [[[21, 24], [1, 10]], true, false]);
check("hint_row: one field", r.text.split("@HINTHERE").length, 2);
r = run({ keys: [], can_move: true }).text;
check("hints below the box", r.indexOf("@HINTHERE") > r.indexOf("@BOX:OFF@"), true);
r = run({ keys: ["e"], names: ["Good"], can_move: true, options: { box: "RANDOM" }, box_styles: ["SHADOW", "ROUND"] }).text.match(/@BOX:SHADOW[:@]/g);
check("box: RANDOM is the same style for the menu and form", r && r.length >= 2, true);
check("box: RANDOM with no list of styles", /@BOX:RANDOM@/.test(run({ keys: [], options: { box: "RANDOM" } }).text), true);
function clears(options)
{
	return run({ keys: ["e"], names: ["Good"], can_move: true, options: options }).clears_before;
}
check("form over the menu: not cleared", clears({}), 1);
check("form over the menu: from the bottom", clears({ row: "-1" }), 1);
check("menu taller than the form: not cleared", clears({ items: "login, newuser, guest, who, hangup" }), 1);
function erased(opts)
{
	opts.keys = ["e"];
	opts.names = ["Good"];
	opts.can_move = true;
	return run(opts).erased;
}
check("menu taller than the form: the rest erased", erased({}), [14, 15]);
check("menu taller than the form: from the bottom", erased({ options: { row: "-1" } }), [18, 19]);
// The row of the form's box, when that isn't at the menu's place
function form_row(options, logon_options)
{
	options.form_align = "right";
	options.row = "-1";
	var moves = run({ keys: ["e"], names: [""], can_move: true, options: options, logon_options: logon_options }).moves;
	// (the lowest move to column 1, as the menu's is higher)
	return Math.max.apply(null, moves.map(function (xy) { return xy[0] == 1 ? xy[1] : 0; }));
}
check("form from the bottom: above its hint", form_row({}), 20);
check("form from the bottom: with a checkbox", form_row({}, { fast_logon: true }), 19);
check("form from the bottom: a row for errors, without a hint", form_row({ form_hint: "" }), 20);
check("form from the bottom: a row for the hint", form_row({ form_error_row: 2 }), 20);
check("form from the bottom: on the last row", form_row({ form_hint: "", form_error_row: 2 }), 21);
check("form from the bottom: box = NONE", form_row({ box: "NONE", form_hint: "" }), 21);
check("form from the bottom: box = NONE without a title", form_row({ box: "NONE", form_hint: "", title: "" }), 22);
check("form from the bottom: on the last row, the hint elsewhere", form_row({ hint_row: 2, form_error_row: 3 }), 21);
check("menu taller than the form with a checkbox", erased({ logon_options: { fast_logon: true } }), [15]);
check("menu no taller than the form", erased({ options: { items: "login, hangup" } }), []);
r = bg({ keys: ["e"], names: ["Good"], fields: [ { cmd: "login", x: 30, y: 2, width: 40, attr: 15 }, { cmd: "password", x: 30, y: 3, width: 40, attr: 15 } ] }
	, ["/text/menu/bg.bin"]);
check("menu taller than the form: the rest of a picture", [r.erased, r.drawn.slice(1, 3), r.clears_before]
	, [[], [["/text/menu/bg.bin", 1, 5, 80, 1], ["/text/menu/bg.bin", 1, 6, 80, 1]], 1]);
check("menu wider than the form: cleared", clears({ newuser_text: new Array(70).join("x") }), 2);
check("menu with a footer: cleared", clears({ footer: "x" }), 2);
check("item with a display file: cleared", clears({ login_menu: "x" }), 2);
check("another background: cleared", clears({ form_background: "x" }), 2);
check("form placed apart from the menu: cleared", clears({ align: "right", form_align: "center" }), 2);
check("form on another row: cleared", clears({ row: 2, form_row: 12 }), 2);
check("form_align the same as align: not cleared", clears({ align: "right", form_align: "right" }), 1);
// The form's width: the sides and padding, the label, a space and the field
function form_width(options)
{
	var text = run({ keys: ["e"], names: [""], can_move: true, options: options }).text;
	return 7 + "Password:".length + text.match(/@BAR:password@( *)@BAR@/)[1].length;
}
check("form_width: default", form_width({}), 41);
check("form_width: narrower", form_width({ form_width: 46 }), 46);
check("form_width: wider", form_width({ form_width: "70" }), 70);
check("form_width: room for a login ID", form_width({ form_width: 10 }), 41);
check("form_width: no wider than the screen", form_width({ form_width: 200 }), 79);
check("form_width: within the margins", form_width({ form_width: 60, form_margin: "20,10" }), 49);
check("form_width: input scrolls within the fields"
	, run({ keys: ["e"], names: ["Good"], can_move: true, fields: [{ cmd: "login", x: 30, y: 5, width: 20, attr: 15 }, { cmd: "password", x: 30, y: 6, width: 25, attr: 15 }] }).widths, [20, 25]);
// The blank columns to the left of the menu's first item and the login box's label
function left_columns(options)
{
	return run({ keys: ["e"], names: [""], can_move: true, options: options }).text.match(/(?:\r\n|@BARATTR:\w+@)(?:@RIGHT:\d+@)?(?:\x01.)*( *)(?:\x01.)*(?:@BAR:E@|Login:)/g)
		.map(function (line) { return line.replace(/\x01./g, "").match(/ *(?=@BAR:|Login)/)[0].length; }).slice(0, 2);
}
function boxes(options)
{
	return run({ keys: ["e"], names: [""], can_move: true, options: options }).text.match(/@BOX:DOUBLE[^@]*@/g).slice(0, 2);
}
check("padding: default", boxes({}), ["@BOX:DOUBLE@", "@BOX:DOUBLE:2@"]);
check("padding: none", boxes({ padding: 0, form_padding: "0" }), ["@BOX:DOUBLE:0@", "@BOX:DOUBLE:0@"]);
check("padding: more, and not a number", boxes({ padding: 4, form_padding: "x" }), ["@BOX:DOUBLE:4@", "@BOX:DOUBLE:2@"]);
check("padding: default without a border", left_columns({ box: "NONE", title: "" }), [2, 3]);
check("padding: none without a border", left_columns({ box: "NONE", title: "", padding: 0, form_padding: 0 }), [0, 0]);
check("padding: 5 without a border", left_columns({ box: "NONE", title: "", padding: 5, form_padding: 5 }), [5, 5]);
check("form_padding: the fields are as wide", form_width({ form_padding: 0 }), 41);
check("form_padding: form_width includes it", form_width({ form_padding: 0, form_width: 56 }), 60);
function margin_warnings(options)
{
	return run({ keys: ["e"], names: [""], can_move: true, options: options }).logged.filter(function (str) { return /margin/.test(str); });
}
check("margin: a warning when it's not used", margin_warnings({ form_margin: "7,40" }), ["matrix: form_margin not used: 7,40 (leaves 33 columns, needs 40)"]);
check("margin: no warning when it's used", margin_warnings({ margin: "7,0", form_margin: "0,40" }), []);
check("form_width: not a number", form_width({ form_width: "wide" }), 41);
r = run({ keys: ["e"], names: [""], can_move: true, options: { align: "right", margin: "0,2", row: 2, hint_row: 23, form_align: "center", form_margin: 0, form_row: 8 } });
check("form_align, form_margin: only the form's", r.text.match(/(@MARGIN:[0-9,]+@)?(@BLOCK:[A-Z]+@)?@BOX:DOUBLE/g)
	, ["@MARGIN:0,2@@BLOCK:RIGHT@@BOX:DOUBLE", "@BOX:DOUBLE", "@MARGIN:0,2@@BLOCK:RIGHT@@BOX:DOUBLE"]);
check("form_row: only the form's", r.moves.filter(function (move) { return move[0] == 1 && (move[1] == 2 || move[1] == 8); }).slice(0, 4)
	, [[1, 2], [1, 2], [1, 8], [1, 2]]);
check("form's hint centered", r.moves.some(function (move) { return move[0] == 24 && move[1] == 23; }), true);
function wide(options, columns)
{
	options.background = "bg";
	options.hint_row = 23;
	r = bg({ keys: ["e"], names: ["Good"], columns: columns || 132, options: options }, ["/text/menu/bg.bin"]);
	return [r.drawn[0][1], r.moves.filter(function (move) { return move[1] == 23; })[0][0]
		, r.modes.every(function (mode) { return mode === P_80COLS; })];
}
var narrow = wide({ align: "right", margin: "0,2" }, 80);
check("wide screen: picture centered, hint at the right", wide({ align: "right", margin: "0,2" }), [27, narrow[1] + 52, false]);
check("cols80: all as on 80 columns", wide({ align: "right", margin: "0,2", cols80: true }), [1, narrow[1], true]);
check("cols80: centered", wide({ cols80: true })[1], wide({}, 80)[1]);
check("cols80: a narrower screen", wide({ cols80: true }, 60)[1], wide({}, 60)[1]);
// An image that covers fewer than 80 columns, as in Windows Terminal (640 pixels, at 10 each)
function beside(reply, options, name)
{
	options.background = "bg";
	options.cols80 = true;
	font(20, 76, { columns: 274, cterm_version: 0, font_reply_as: reply, options: options }, [name || "/text/menu/bg.sixel"]);
	return (r.text.match(/@MARGIN:[0-9,]+@/) || [""])[0];
}
check("cols80: image of 64 columns", beside("\x1b[6;20;10t", { align: "right", margin: "0,2", hint_row: 23 }), "@MARGIN:0,18@");
check("cols80: image of 64 columns, hint", r.moves.filter(function (move) { return move[1] == 18; })[0], [24, 18]);
check("cols80: image of 64 columns, centered", beside("\x1b[6;20;10t", {}), "@MARGIN:0,16@");
check("cols80: image of 64 columns, margin too wide for it", beside("\x1b[6;20;10t", { margin: "30,0" }), "@MARGIN:0,16@");
check("cols80: image of 80 columns", beside("\x1b[6;16;8t", { align: "right", margin: "0,2" }), "@MARGIN:0,2@");
check("cols80: image of more columns", beside("\x1b[6;12;6t", { align: "right", margin: "0,2" }), "@MARGIN:0,2@");
check("cols80: image, unknown font", beside("\x1b[6;0;0t", { align: "right", margin: "0,2" }), "@MARGIN:0,2@");
// A display file is centered on it too
function file_widths(reply, menu_columns, opts)
{
	opts = opts || { menu_file: "matrix" };
	opts.columns = 274;
	opts.cterm_version = 0;
	opts.font_reply_as = reply;
	opts.menu_columns = menu_columns;
	opts.options = { background: "bg", cols80: true };
	font(20, 76, opts, ["/text/menu/bg.sixel"]);
	return r.widths;
}
check("cols80: display file, image of 64 columns", file_widths("\x1b[6;20;10t"), [64]);
check("cols80: display file for a wider screen", file_widths("\x1b[6;20;10t", 80), [64, 274]);
check("cols80: display file, image of 80 columns", file_widths("\x1b[6;16;8t"), [274]);
check("cols80: form's display file, image of 64 columns", file_widths("\x1b[6;20;10t", 0, { menu_file: "matrixlogin", keys: ["e"], names: ["Good"] })[0], 64);
check("cols80: not an image", beside("\x1b[6;20;10t", { align: "right", margin: "0,2" }, "/text/menu/bg.bin"), "@MARGIN:0,2@");
check("align left", /@BLOCK:LEFT@/.test(run({ keys: [], options: { align: "left" } }).text), true);
check("align default", /@BLOCK/.test(run({ keys: [] }).text), false);

// The items' text within the box
function item_rows(align, usable)
{
	var opts = { items: "login, hangup", login_text: "Existing", hangup_text: "Bye" };
	if (align !== undefined)
		opts.item_align = align;
	return run({ keys: [], usable: usable, options: opts }).text.match(/@BAR:.@.*?@BAR@/g).map(function (row) {
		return row.replace(/@BAR(:.)?@/g, "").replace(/\x01./g, "");
	});
}
check("item_align default", item_rows(), [" Existing ", " Bye      "]);
check("item_align left", item_rows("left"), [" Existing ", " Bye      "]);
check("item_align center", item_rows("center"), [" Existing ", "   Bye    "]);
check("item_align right", item_rows("RIGHT"), [" Existing ", "      Bye "]);
check("item_align without a lightbar: not used", item_rows("center", false), item_rows("left", false));
check("margin", /@MARGIN:30,0@/.test(run({ keys: [], options: { margin: "30,0" } }).text), true);
check("margin: too wide for the screen", /@MARGIN/.test(run({ keys: [], options: { margin: 30 } }).text), false);

// Fades: the colors of entry 4 (blue) and of the image's color 0, each time they're written
function fades(opts)
{
	opts.palette = opts.palette !== false;
	opts.own_color = opts.own_color === undefined ? "40/80/c0" : opts.own_color;
	opts.can_move = true;
	opts.sixel = true;
	opts.cterm_version = opts.cterm_version === undefined ? 1330 : opts.cterm_version;
	opts.files = {
		"/text/menu/bg.sixel": "\x1bP0;1q#0;2;100;50;0#0!80~\x1b\\",
		"/text/menu/bg2.sixel": "\x1bP0;1q#0;2;0;0;100#0!80~\x1b\\"
	};
	r = run(opts);
	r.blue = [];
	r.image = [];
	r.written.forEach(function (str) {
		var match = str.match(/\]4;.*?\b4;rgb:([0-9a-f\/]+)/);
		if (match)
			r.blue.push(match[1]);
		if ((match = str.match(/\b(2[789]\d);rgb:([0-9a-f\/]+)/))) {
			r.image.push(match[2]);
			r.image_entry = match[1];
		}
		if ((match = str.match(/#0;2;([0-9;]+)/)))
			r.image.push("sent " + match[1]);
		if ((match = str.match(/P;(Copy|Paste);B=\d/)))
			r.image.push(match[1]);
	});
	return r;
}
r = fades({ keys: [], options: { background: "bg", fade_in: 100 } });
check("fade in: the terminal's colors", r.blue, ["00/00/00", "20/40/60", "40/80/c0"]);
check("fade in: the image", r.image, ["sent 0;0;0", "Copy", "80/40/00", "ff/7f/00"]);
check("fade in: time between steps", r.waited, 50);
check("fade in: the option's color", fades({ keys: [], options: { palette: "4:204060", fade_in: 50 } }).blue
	, ["00/00/00", "20/40/60"]);
r = fades({ keys: ["d"], options: { background: "bg", fade_out: 100 } });
check("fade out: disconnecting", [r.blue, r.image, r.hung_up]
	, [["20/40/60", "00/00/00", "40/80/c0"], ["sent 100;50;0", "Copy", "80/40/00", "00/00/00"], true]);
r = fades({ keys: ["e"], names: ["Good"], options: { background: "bg", fade_out: 50 } });
check("fade out: logging on", [r.blue, r.logged_on], [["00/00/00", "40/80/c0"], true]);
check("fade out: not for a failed login", fades({ keys: ["e"], names: ["Bad", ""]
	, options: { background: "bg", fade_in: 50, fade_out: 50 } }).blue.length, 2);
check("fade: old numbers of the image's colors", fades({ keys: [], cterm_version: 1316
	, options: { background: "bg", fade_in: 50 } }).image, ["sent 0;0;0", "Copy", "ff/7f/00"]);
[[1318, "274"], [1319, "282"], [1333, "282"], [2000, "290"], [2002, "290"]].forEach(function (version) {
	check("fade: palette entry of the image's first color, CTerm " + version[0]
		, fades({ keys: [], cterm_version: version[0], options: { background: "bg", fade_in: 50 } }).image_entry, version[1]);
});
check("fade: dark copy of the image, no fade in", fades({ keys: ["w", "d"]
	, options: { items: "who, hangup", background: "bg", fade_out: 50 } }).image
	, ["sent 100;50;0", "Copy", "00/00/00", "ff/7f/00", "Paste", "00/00/00"]);
check("fade: not another terminal's image", fades({ keys: ["d"], cterm_version: 0
	, options: { background: "bg", fade_in: 50, fade_out: 50 } }).blue, []);
check("fade: colors not reported", fades({ keys: ["d"], own_color: null
	, options: { background: "bg", fade_in: 50, fade_out: 50 } }).image, ["sent 100;50;0", "Copy"]);
check("fade: colors can't be changed", fades({ keys: ["d"], palette: false
	, options: { background: "bg", fade_in: 50, fade_out: 50 } }).blue, []);
check("fade: screen not cleared", fades({ keys: ["d"]
	, options: { background: "bg", clear: false, fade_in: 50, fade_out: 50 } }).blue, []);
check("another image's colors, when the first one's pasted", fades({ keys: ["e"], names: [""]
	, options: { background: "bg", form_background: "bg2" } }).image
	, ["sent 100;50;0", "Copy", "sent 0;0;100", "Copy", "ff/7f/00", "Paste"]);

// Inactivity limits, and sounds
function limits(key, socket)
{
	return run({ keys: ["e"], names: ["Good"], can_move: true, key_limit: key, socket_limit: socket }).limits;
}
check("inactivity: key limit is shorter", limits(300, 600), [[300, 600], [300, 600]]);
check("inactivity: socket limit is shorter", limits(900, 600), [[600, 1200], [900, 600]]);
check("inactivity: no socket limit", limits(900, 0), [[900, 0], [900, 0]]);
check("inactivity: strings restored at logon", run({ keys: ["e"], names: ["Good"], can_move: true }).replaced_at_logon, 0);
r = pal({ keys: [], idle: true });
check("inactivity: colors restored, notice", [r.written, r.alert, r.notice, /inactive too long/.test(r.text)]
	, [[ask, navy, blue], "\x07\x07\x07", "", true]);
var sounds = { music: "night.ogg", music_volume: "-12dB", music_fade: 700, idle_sound: "hello.ogg" };
r = run({ keys: [], idle: true, audio: true, can_move: true, options: sounds });
check("sounds: music, idle sound", [r.sounds, r.alert], [[["night.ogg", "-12dB"], "hello.ogg", "stop 700"], ""]);
r = run({ keys: [], idle: true, can_move: true, options: sounds });
check("sounds: not supported", [r.sounds, r.alert], [[], "\x07\x07\x07"]);
check("sounds: music stopped at logon", run({ keys: ["e"], names: ["Bad", "Good"], audio: true, can_move: true, options: sounds }).sounds
	, [["night.ogg", "-12dB"], "stop 700"]);
check("sounds: music stopped for a new user, then started again", run({ keys: ["n"], audio: true, can_move: true, options: sounds }).sounds
	, [["night.ogg", "-12dB"], "stop 700", ["night.ogg", "-12dB"]]);

check("sounds: a bad volume doesn't end the script", run({ keys: ["e"], names: ["Good"], audio: true, can_move: true
	, options: { music: "night.ogg", music_volume: "loud" } }).logged_on, true);
r = fades({ keys: ["e"], names: ["NEW"], options: { fade_out: 50, newuser_guest_prompt: "Just looking" } });
check("fade: colors restored before a new user is asked anything", /\b4;rgb:40\/80\/c0/.test(r.last_written), true);

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
