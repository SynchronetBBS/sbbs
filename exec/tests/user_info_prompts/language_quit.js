// user_info_prompts.js: Quit at the new user's language list offers to cancel
// the registration, then asks again: it doesn't choose the default language

require("sbbsdefs.js", "P_WORDWRAP");

var failures = [];

function check(desc, got, expect)
{
	var g = JSON.stringify(got);
	var e = JSON.stringify(expect);
	if (g !== e)
		failures.push(format("%s = %s, expected %s", desc, g, e));
}

// Choose a language with each of 'choices' in turn (-1: Quit, "abort": Ctrl-C,
// "hangup"), with each of 'answers' to "Continue new user registration?"
function run(choices, answers)
{
	var r = { lists: 0, continue_asked: 0, canceled: false, confirmed: 0 };
	var text = function () { return "Language"; };
	text.Language = 1;
	text.LANG = 2;
	var user = { number: 0, lang: "" };
	var scope = {
		argc: 1,
		argv: ["new user registration"],
		user: user,
		bbs: { online: true, text: text, mods: {}, load_user_text: function () {} },
		system: { newuser_questions: 0, ctrl_dir: "/ctrl/" },
		directory: function () { return ["/ctrl/text.de.ini", "/ctrl/text.fr.ini"]; },
		File: function () {
			this.open = function () { return true; };
			this.iniGetValue = function () { return "Name"; };
			this.close = function () {};
		},
		console: {
			aborted: false,
			clear: function () {},
			print: function () { r.confirmed++; },
			uselect: function (num, title) {
				if (title !== undefined)
					return 0;
				r.lists++;
				var choice = choices.shift();
				if (choice === "hangup")
					scope.bbs.online = false;
				else if (choice === "abort")
					this.aborted = true;
				else
					return choice;
				return -1;
			},
			yesno: function () { r.continue_asked++; return answers.shift(); }
		},
		exit: function () { r.canceled = true; throw "exit"; },
		load: function (a, b, key, dflt) {
			if (a === "modopts.js")
				return dflt;
			if (b === "lang.js")
				return load(scope, js.exec_dir + "../../load/lang.js");
			return load.apply(js.global, [scope].concat(Array.prototype.slice.call(arguments)));
		}
	};
	load(scope, js.exec_dir + "../../load/user_info_prompts.js", "new user registration");
	try {
		scope.get_lang(user);
	} catch (e) {
		if (e !== "exit")
			throw e;
	}
	r.lang = user.lang;
	return r;
}

check("chosen", run([2], []), { lists: 1, continue_asked: 0, canceled: false, confirmed: 1, lang: "fr" });
check("default chosen", run([0], []), { lists: 1, continue_asked: 0, canceled: false, confirmed: 1, lang: "" });
check("Quit, then No", run([-1], [false]), { lists: 1, continue_asked: 1, canceled: true, confirmed: 0, lang: "" });
check("Quit, then Yes: asked again", run([-1, -1, 1], [true, true]), { lists: 3, continue_asked: 2, canceled: false, confirmed: 1, lang: "de" });
check("Ctrl-C, then Yes: asked again", run(["abort", 1], [true]), { lists: 2, continue_asked: 1, canceled: false, confirmed: 1, lang: "de" });
check("disconnected", run(["hangup"], []), { lists: 1, continue_asked: 0, canceled: false, confirmed: 0, lang: "" });

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
