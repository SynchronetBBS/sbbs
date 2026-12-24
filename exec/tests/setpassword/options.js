// setpassword.js (the stock Set Password loadable module): the password step
// of new user sign-up ("new") and of an expired password change ("expired"),
// with modopts.ini [setpassword] options

require("sbbsdefs.js", "SYS_PWEDIT");

var failures = [];

function check(desc, got, expect)
{
	var g = JSON.stringify(got);
	var e = JSON.stringify(expect);
	if (g !== e)
		failures.push(format("%s = %s, expected %s", desc, g, e));
}

// Run setpassword.js with stub objects: answers are the user's replies, in
// order (true/false for yes/no questions, strings for typed input); running
// out of answers is a disconnect. Returns what happened.
function run(mode, answers, options, settings, no_generated)
{
	var r = { out: "", prompts: [], code: undefined, password: undefined
		, lengths: [], users: [], uniques: [], hungup: false, logged: [] };
	var text = function (id) { return text.strings[id]; };
	text.strings = [];
	var ids = ["YourPasswordIs", "NewPasswordQ", "NewPasswordPromptFmt"
		, "NewUserPasswordVerify", "VerifyPassword", "IncorrectPassword"];
	for (var i in ids)
		text[ids[i]] = Number(i);
	text.strings = ["Your password is %s\r\n", "Enter a different password"
		, "New password (%u-%u chars): ", "Enter it for verification: "
		, "Verify: ", "Incorrect, try again.\r\n"];
	var queue = answers.slice();
	var bbs = {
		online: true,
		text: text,
		good_password: function (pw, unique) {
			r.uniques.push(unique);
			return pw.length >= 4 && pw !== "BADPW" && !(unique && pw === "OLDPW");
		},
		logline: function (level, code, str) { r.logged.push(str); },
		hangup: function () { r.hungup = true; bbs.online = false; }
	};
	function next(kind) {
		if (!queue.length) {
			bbs.online = false;
			return kind === "yesno" ? false : "";
		}
		return queue.shift();
	}
	var scope = {
		SETPASSWORD_NO_MAIN: true,
		bbs: bbs,
		console: {
			status: 0,
			print: function (s) { r.out += s; },
			putmsg: function (s) { r.out += s; },
			putmsg_boxed: function (s) { r.out += s + "\r\n"; },
			newline: function () { r.out += "\r\n"; },
			yesno: function (q) { r.prompts.push(q); r.out += q; return next("yesno"); },
			getstr: function () { var s = next("getstr"); r.out += "<" + s + ">"; return s; }
		},
		user: { alias: "Test", security: { password: "OLDPW" } },
		system: {
			settings: settings === undefined ? SYS_PWEDIT : settings,
			min_password_length: 4,
			max_password_length: 40,
			random_password: function (len, u) {
				r.lengths.push(len);
				r.users.push(u === scope.user);
				if (no_generated) // none acceptable could be generated
					return null;
				// a different one each time after the first
				return (r.lengths.length > 1 ? "NEWGENERATEDPW" + r.lengths.length
					: "GENERATEDPASSWORD").substr(0, len || 8);
			}
		},
		load: function (a, b) {
			if (a === "modopts.js" && b === "setpassword")
				return options;
			return load.apply(this, arguments);
		}
	};
	load(scope, js.exec_dir + "../../setpassword.js");
	r.code = scope.main(mode);
	r.password = scope.user.security.password;
	return r;
}

var GEN = "GENERATE";
var r;

r = run("new", [false, GEN]);
check("defaults: keep the generated one, exit", r.code, 0);
check("defaults: password", r.password, GEN);
check("defaults: shown", r.out.indexOf("Your password is " + GEN) >= 0, true);
check("defaults: offered a change", r.prompts, ["Enter a different password"]);
check("defaults: generated for this user", r.users, [true]);
check("defaults: verification prompt", r.out.indexOf("Enter it for verification") >= 0, true);

r = run("new", [GEN], { offer_change: false });
check("offer_change=false: not offered", r.prompts, []);
check("offer_change=false: password", r.password, GEN);

r = run("new", [GEN], undefined, 0);
check("no SYS_PWEDIT: not offered", r.prompts, []);

r = run("new", [true, "", GEN]);
check("empty new password keeps the generated one", r.password, GEN);
check("empty new password: exit", r.code, 0);

r = run("new", [true, "GOODPW", "", false, "GOODPW"]);
check("empty verification asks again", r.prompts.length, 2);
check("empty verification: password", r.password, "GOODPW");

r = run("new", [true, "BADPW", "GOODPW", "GOODPW"]);
check("rejected password asks again", r.password, "GOODPW");

r = run("new", ["", "GOODPW", "GOODPW"], { require_choice: true });
check("require_choice: no generated password shown before the prompt"
	, r.out.indexOf("Your password is " + GEN), -1);
check("require_choice: nothing generated", r.lengths, []);
check("require_choice: not offered", r.prompts, []);
check("require_choice: password", r.password, "GOODPW");

r = run("new", [false], { confirm: false });
check("confirm=false: no verification", r.out.indexOf("verification"), -1);
check("confirm=false: password", r.password, GEN);

r = run("new", [false, "GENERATEDPAS"], { length: 12 });
check("length=12", r.lengths, [12]);
check("length=12: password", r.password, "GENERATEDPAS");
check("length=abc", run("new", [false, GEN], { length: "abc" }).lengths, [8]);
check("length=0", run("new", [false, GEN], { length: 0 }).lengths, [8]);
check("confirm='false'", run("new", [false], { confirm: "false" }).password, GEN);
check("offer_change='false'", run("new", [GEN], { offer_change: "false" }).prompts, []);

r = run("new", [false, "X1", "X2", "X3", "X4"]);
check("4 wrong verifications: exit", r.code !== 0, true);
check("4 wrong verifications: hung up", r.hungup, true);
check("4 wrong verifications: password unchanged", r.password, "OLDPW");
check("4 wrong verifications: logged", r.logged.length >= 4, true);

r = run("new", []);
check("disconnect: exit", r.code !== 0, true);
check("disconnect: password unchanged", r.password, "OLDPW");

r = run("expired", [false, GEN]);
check("expired: verification prompt", r.out.indexOf("Verify: ") >= 0, true);
check("expired: password", r.password, GEN);
r = run("expired", [true, "OLDPW", "GOODPW", "GOODPW"]);
check("expired: unique check", r.uniques, [true, true]);
check("expired: same password refused", r.password, "GOODPW");
r = run("expired", [false, GEN], undefined, 0);
check("expired, no SYS_PWEDIT: verification prompt"
	, r.out.indexOf("Enter it for verification") >= 0, true);

r = run("new", ["", "GOODPW", "GOODPW"], undefined, undefined, /* no_generated: */ true);
check("none generated: no password shown before the prompt", r.out.indexOf("Your password is null"), -1);
check("none generated: not offered a change", r.prompts, []);
check("none generated: the user's password", r.password, "GOODPW");
check("none generated: exit", r.code, 0);
check("none generated: logged", r.logged.length, 1);

// regenerate: an empty confirmation shows a new generated password
r = run("new", [false, "", false, "NEWGENER"], { regenerate: true });
check("regenerate: generated twice", r.lengths.length, 2);
check("regenerate: the new one shown", r.out.indexOf("Your password is NEWGENER") >= 0, true);
check("regenerate: password", r.password, "NEWGENER");
check("regenerate: exit", r.code, 0);

r = run("new", [false, "", false, GEN]);
check("no regenerate: generated once", r.lengths.length, 1);
check("no regenerate: password", r.password, GEN);

r = run("new", [true, "MYOWNPW", "", false, "MYOWNPW"], { regenerate: true });
check("regenerate, own password: not replaced", r.lengths.length, 1);
check("regenerate, own password: password", r.password, "MYOWNPW");

r = run("new", [false, "", false, "WRONGPW", "NEWGENER"], { regenerate: true });
check("regenerate, wrong confirmation: same one shown again", r.password, "NEWGENER");
check("regenerate, wrong confirmation: generated twice", r.lengths.length, 2);

// Only Enter, again and again (e.g. a client that sends nothing else): each
// empty answer counts toward the failure limit, then a hang-up
var enters = [];
for (var i = 0; i < 50; i++)
	enters.push(true, "", "");
r = run("new", enters);
check("only Enter: hung up", r.hungup, true);
check("only Enter: exit", r.code, 1);
check("only Enter: stops at the limit", r.prompts.length <= 4, true);
check("only Enter: password unchanged", r.password, "OLDPW");

var blanks = [];
for (var i = 0; i < 50; i++)
	blanks.push("");
r = run("new", blanks, { require_choice: true });
check("only Enter, password required: hung up", r.hungup, true);
check("only Enter, password required: exit", r.code, 1);
check("only Enter, password required: stops at the limit", (r.out.match(/<>/g) || []).length <= 4, true);

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
