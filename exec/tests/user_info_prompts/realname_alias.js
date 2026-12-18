// user_info_prompts.js get_name(): when the real name is optional, typing
// one's own alias is accepted like a blank answer (which newuser.cpp turns
// into the alias), even when the alias would fail the real-name checks

require("sbbsdefs.js", "UQ_REALNAME");

var failures = [];

function check(desc, got, expect)
{
	var g = JSON.stringify(got);
	var e = JSON.stringify(expect);
	if (g !== e)
		failures.push(format("%s = %s, expected %s", desc, g, e));
}

// Answer the real name prompt of a new user with the alias 'alias' with each
// of 'typed' in turn; return the name stored and the messages shown
function run(alias, typed, optional_questions)
{
	var r = { messages: [] };
	typed = typed.slice();
	var text = function () { return "Prompt: "; };
	text.EnterYourRealName = 1;
	var scope = {
		bbs: { online: true, sys_status: 0, text: text,
			check_name: function () { return true; },
			check_realname: function (name) {	// the real-name rules: 2+ chars, a space
				if (name.length >= 2 && name.indexOf(" ") > 0)
					return true;
				r.messages.push("Not a real name");
				return false;
			},
			matchuserdata: function () { return 0; },
			logline: function () {} },
		system: {
			newuser_questions: UQ_ALIASES | UQ_REALNAME,
			newuser_questions_optional: optional_questions,
			settings: 0
		},
		console: {
			aborted: false,
			putmsg: function () {},
			getstr: function () { var s = typed.length ? typed.shift() : null;
				if (s === null) scope.bbs.online = false; return s || ""; },
			print: function (msg) { r.messages.push(msg.replace(/\r\n$/, "")); },
			cond_newline: function () {},
			yesno: function () { return true; }	// Continue new user registration
		},
		load: function () {
			return load.apply(js.global, [scope].concat(Array.prototype.slice.call(arguments)));
		}
	};
	scope.argc = 1;
	scope.argv = ["new user registration"];
	load(scope, js.exec_dir + "../../load/user_info_prompts.js", "new user registration");
	var user = { number: 0, alias: alias, name: "", settings: 0 };
	scope.get_name(user);
	r.name = user.name;
	return r;
}

var r = run("A", [""], UQ_REALNAME);
check("optional, blank: stored (newuser.cpp then uses the alias)", r.name, "");
check("optional, blank: messages", r.messages, []);

r = run("A", ["a"], UQ_REALNAME);
check("optional, own alias typed: stored", r.name, "a");
check("optional, own alias typed: messages", r.messages, []);

r = run("A", ["X", "Sam Smith"], UQ_REALNAME);
check("optional, other short name: messages", r.messages, ["Not a real name"]);
check("optional, other short name: then stored", r.name, "Sam Smith");

r = run("A", ["A", "Sam Smith"], 0);
check("required, own alias typed: messages", r.messages, ["Not a real name"]);
check("required, own alias typed: then stored", r.name, "Sam Smith");

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
