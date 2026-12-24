// user_info_prompts.js change_password() (the user settings password change):
// a new password records the date of the change (for password expiry), and
// the current password isn't accepted as the new one

require("sbbsdefs.js", "CON_PASSWORD");

var failures = [];

function check(desc, got, expect)
{
	var g = JSON.stringify(got);
	var e = JSON.stringify(expect);
	if (g !== e)
		failures.push(format("%s = %s, expected %s", desc, g, e));
}

// Call change_password() answering its prompts with 'typed' in turn; return
// the result, the user's password and its date, and the messages shown
function run(typed)
{
	var r = { messages: [] };
	typed = typed.slice();
	var ids = ["CurrentPassword", "WrongPassword", "NewPasswordPromptFmt", "VerifyPassword"
		, "PasswordChanged", "PasswordNotChanged"];
	var text = function (id) { return ids[id] + "\r\n"; };
	for (var i in ids)
		text[ids[i]] = Number(i);
	var scope = {
		bbs: { online: true, sys_status: 0, text: text,
			user_sync: function () {},
			good_password: function (pw) { return pw.length >= 4; },
			logline: function () {} },
		system: { ctrl_dir: system.ctrl_dir, newuser_questions: 0, settings: 0, min_password_length: 4, max_password_length: 40 },
		console: {
			status: 0,
			putmsg: function (msg) { r.messages.push(msg.replace(/\r\n$/, "")); },
			print: function (msg) { r.messages.push(msg.replace(/\r\n$/, "")); },
			newline: function () {},
			getstr: function () { return typed.length ? typed.shift() : ""; }
		},
		log: function () {},
		load: function () {
			return load.apply(js.global, [scope].concat(Array.prototype.slice.call(arguments)));
		}
	};
	scope.argc = 0;
	scope.argv = [];
	load(scope, js.exec_dir + "../../load/user_info_prompts.js");
	var user = { security: { password: "OLDPASS1", password_date: 1000 } };
	r.result = scope.change_password(user);
	r.password = user.security.password;
	r.password_date = user.security.password_date;
	return r;
}

var before = time();
var r = run(["OLDPASS1", "NEWPASS2", "NEWPASS2"]);
check("change: result", r.result, true);
check("change: password", r.password, "NEWPASS2");
check("change: date recorded", r.password_date >= before && r.password_date <= time(), true);

r = run(["OLDPASS1", "OLDPASS1", "OLDPASS1"]);
check("same password: result", r.result, false);
check("same password: unchanged date", r.password_date, 1000);
check("same password: says so", r.messages.indexOf("PasswordNotChanged") >= 0, true);

r = run(["WRONGPW1"]);
check("wrong current password: result", r.result, false);
check("wrong current password: unchanged", r.password, "OLDPASS1");

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
