// matrix.js: which items the login matrix has, what choosing one does and what
// a typed name does ([matrix] in modopts.ini)

require("sbbsdefs.js", "SYS_CLOSED");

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
	var r = { menus: [], logins: [], shown: [], ran: [], pauses: 0, unget: "", messages: [], prompts: [], defaults: [], passwords: [], rows: [], replaced: {}, hung_up: false, logged_on: false, newuser: 0, text: "" };
	var keys = opts.keys.slice();
	var names = (opts.names || []).slice();
	var passwords = (opts.passwords || []).slice();
	var usable = opts.usable !== false;
	var scope = {
		bbs: {
			sys_status: 0, online: true, node_num: 1, last_node: 2, rlogin_name: opts.rlogin_name || "", pending_login: null,
			nodesync: function () {},
			compare_ars: function (ars) { return ars !== "NEVER"; },
			menu_exists: function (name) { return name === opts.menu_file; },
			menu: function (name) { r.shown.push(name); return true; },
			exec: function (cmd) { r.ran.push(cmd); },
			expand_atcodes: function (str) { return str; },
			login: function (name, prompt, password) {
				r.logins.push(name);
				r.passwords.push(password);
				r.rows.push(scope.console.current_row + 1);
				r.prompts.push(prompt);
				if (name === "Bad")	// (its password was asked for)
					scope.console.current_row++;
				return name === "Good" || name === "Nopass";
			},
			text: function (id) { return "\r\n<" + id + ">\r\n"; },
			replace_text: function (id, text) { r.replaced[id] = text; },
			revert_text: function (id) { delete r.replaced[id]; },
			newuser: function () { r.newuser++; return !!opts.newuser_ok; },
			logon: function () { r.logged_on = true; throw "exit"; },
			hangup: function () { r.hung_up = true; scope.bbs.online = false; },
			whos_online: function () { r.ran.push("who"); },
			logline: function () {}
		},
		system: {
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
		js: { exec: function (path) { r.ran.push(path); }, terminated: false, global: js.global, exec_dir: js.exec_dir, load_path_list: js.load_path_list },
		console: {
			max_socket_inactivity: 0, screen_columns: 80, key_clicked: !!opts.clicked,
			can_move: !!opts.can_move, current_column: 0, current_row: 9, bars: opts.fields || [
				{ cmd: "login", x: 30, y: 5, width: 40, attr: 15 }, { cmd: "password", x: 30, y: 6, width: 40, attr: 15 } ],
			gotoxy: function (x, y) { this.current_column = x - 1; this.current_row = y - 1; },
			center: function (str) { r.messages.push(str.replace(/\x01./g, "")); },
			clear: function () {}, clear_hotspots: function () {}, clearkeybuffer: function () {},
			print: function () {}, newline: function () {},
			putmsg: function (str) { r.text += str; },
			strlen: function (str) { return str.length; },
			ungetkeys: function (str) { r.unget += str; },
			status: 0,
			getstr: function (str, maxlen, mode) {
				this.status &= ~(CON_UPARROW | CON_LEFTARROW | CON_BACKSPACE);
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
			yesno: function () { return !!opts.yes; }
		},
		print: function () {},
		load: function (a, b) {
			if (a === "modopts.js")
				return b === "matrix" ? opts.options : opts.login_options;
			if (b === "menubar.js")
				return { MenuBar: MenuBar };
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
});

r = run({ keys: ["e", "e"], names: [CON_BACKSPACE, "Good"], can_move: true, options: { login_prompts: 1 } });
check("form: backspace from an empty login ID", [r.menus.length, r.logins], [2, ["Good"]]);
r = run({ keys: ["e", "e"], names: ["Bad", CON_BACKSPACE, CON_BACKSPACE, "Good"], can_move: true });
check("form: backspace clears a login ID first", [r.menus.length, r.defaults], [2, ["", "Bad", "", ""]]);

r = run({ keys: ["e"], names: ["\x01Go\x07od"], can_move: true });
check("form: control characters removed", r.logins, ["Good"]);

// Notices before disconnecting
var notice = /Too many login attempts/;
r = run({ keys: ["e"], names: ["Bad", "Bad"], can_move: true, options: { login_prompts: 4, goodbye: "So long" } });
check("too many attempts: notice", [notice.test(r.text), /So long/.test(r.text), r.hung_up], [true, false, true]);
r = run({ keys: ["d"], options: { goodbye: "So long" } });
check("disconnect: goodbye", [notice.test(r.text), /So long/.test(r.text), r.hung_up], [false, true, true]);
r = run({ keys: ["e"], names: ["Blocked"], can_move: true });
check("blocked name: no notice", [notice.test(r.text), r.hung_up], [false, true]);

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
