// login.js: an unknown user name typed at the Login: prompt may be offered
// for new user registration ([login] offer_newuser in modopts.ini)

require("sbbsdefs.js", "LOGIN_PWPROMPT");

var failures = [];

function check(desc, got, expect)
{
	var g = JSON.stringify(got);
	var e = JSON.stringify(expect);
	if (g !== e)
		failures.push(format("%s = %s, expected %s", desc, g, e));
}

// Run login.js with stub objects: 'names' are typed at the Login: prompt,
// 'answer_yes' answers the offer, 'newuser_ok' is what bbs.newuser() returns
function run(opts)
{
	var r = { offers: [], newuser_names: [], logged_on: false, hung_up: false, telegrams: [] };
	var names = opts.names.slice();
	var options = { login_prompts: names.length };
	for (var k in opts.options)
		options[k] = opts.options[k];
	var scope = {
		bbs: {
			sys_status: 0, online: true, node_num: 1, last_node: 2, rlogin_name: "",
			nodesync: function () {},
			login: function () { return false; },
			newuser: function () { r.newuser_names.push(scope.bbs.rlogin_name); return !!opts.newuser_ok; },
			logon: function () { r.logged_on = true; throw "logged on"; },
			hangup: function () { r.hung_up = true; },
			logline: function () {}
		},
		system: {
			node_list: [{}],
			login_settings: opts.login_settings || 0,
			settings: opts.settings || 0,
			matchuser: function (name) { return name == "Known" ? 2 : 0; },
			check_name: function (name) { return opts.bad_name !== name; }, // silent, unlike bbs.check_name()
			// as with logins by real name allowed: "Real Name" is user #3's
			find_login_id: function (name) { return name == "Known" ? 2 : name == "Real Name" ? 3 : 0; },
			trashcan: function () { return false; },
			put_telegram: function (usernum) { r.telegrams.push(usernum); },
			timestr: function () { return ""; },
			zonestr: function () { return ""; }
		},
		client: { host_name: "", ip_address: "", protocol: "Telnet", port: 23 },
		console: {
			max_socket_inactivity: 0, screen_columns: 80,
			print: function () {},
			getstr: function () { return names.length ? names.shift() : ""; },
			clearkeybuffer: function () {},
			noyes: function (prompt) { r.offers.push(prompt.replace(/\x01./g, "")); return !opts.answer_yes; }
		},
		load: function (a, b) {
			if (a === "modopts.js" && b === "login")
				return options;
			if (a === "login_lib.js")	// (the one beside the login.js under test)
				a = js.exec_dir + "../../load/login_lib.js";
			return load.apply(js.global, [scope, a].concat(Array.prototype.slice.call(arguments, 1)));
		}
	};
	try {
		load(scope, js.exec_dir + "../../login.js");
	} catch (e) {
		if (e !== "logged on")
			throw e;
	}
	r.rlogin_name = scope.bbs.rlogin_name;
	return r;
}

var r = run({ names: ["Yumyum96"], answer_yes: true, newuser_ok: true });
check("offer prompt", r.offers, ["Create a new account with the login ID 'Yumyum96'"]);
check("registers with the typed name", r.newuser_names, ["Yumyum96"]);
check("logs on after registering", r.logged_on, true);

r = run({ names: ["Yumyum96"], answer_yes: false });
check("declined: no registration", r.newuser_names, []);
check("declined: hung up after the prompts", r.hung_up, true);

r = run({ names: ["Yumyum96", "Yumyum96"], answer_yes: true, newuser_ok: false });
check("canceled registration: name cleared", r.rlogin_name, "");
check("canceled registration: offered again", r.offers.length, 2);

check("known user: no offer", run({ names: ["Known"], answer_yes: true }).offers, []);
r = run({ names: ["Real Name"], answer_yes: true });
check("known user's real name: no offer", r.offers, []);
check("known user's real name: told of the failed login", r.telegrams, [3]);
check("opted out", run({ names: ["Yumyum96"], answer_yes: true,
	options: { offer_newuser: false } }).offers, []);
check("Always Prompt for Password", run({ names: ["Yumyum96"], answer_yes: true,
	login_settings: LOGIN_PWPROMPT }).offers, []);
check("closed to new users", run({ names: ["Yumyum96"], answer_yes: true,
	settings: SYS_CLOSED }).offers, []);
check("user number", run({ names: ["1234"], answer_yes: true }).offers, []);
check("invalid name", run({ names: ["Bad"], answer_yes: true, bad_name: "Bad" }).offers, []);
check("custom prompt", run({ names: ["Yumyum96"], answer_yes: false,
	options: { offer_newuser_prompt: "Sign up as %s" } }).offers, ["Sign up as Yumyum96"]);

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
