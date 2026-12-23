// user_info_prompts.js: the birthday prompt asks for, prefills and accepts a
// birth date at the configured precision (system.birthdate_precision), and
// birthdate_needs_prompt() decides when logon asks for it again

require("sbbsdefs.js", "UQ_BIRTH");

var failures = [];

function check(desc, got, expect)
{
	var g = JSON.stringify(got);
	var e = JSON.stringify(expect);
	if (g !== e)
		failures.push(format("%s = %s, expected %s", desc, g, e));
}

var real_system = system;
var formats = {
	full: { template: "nn/nn/nnnn", format: "MM/DD/YYYY" },
	month: { template: "nn/nnnn", format: "MM/YYYY" },
	year: { template: "nnnn", format: "YYYY" }
};

// Load user_info_prompts.js with a mock bbs/console and a system object for
// the given precision; 'typed' answers the prompts in turn
function prompts_for(precision, typed, optional)
{
	var r = { messages: [], continue_asked: 0, prefill: [] };
	typed = typed ? typed.slice() : [];
	var text = function () { return "Prompt (%s): "; };
	text.EnterYourBirthday = 2;
	function next() { return typed.length ? typed.shift() : null; }
	var scope = {
		bbs: { online: true, sys_status: 0, text: text, logline: function () {},
			atcode: function () { return ""; } },
		system: {
			newuser_questions: UQ_BIRTH, newuser_questions_optional: optional ? UQ_BIRTH : 0,
			settings: 0,
			birthdate_precision: precision,
			birthdate_template: formats[precision].template,
			birthdate_format: formats[precision].format,
			check_birthdate: function (s, p) { return real_system.check_birthdate(s, p); },
			format_birthdate: function (s, p) { return real_system.format_birthdate(s, p); }
		},
		console: {
			aborted: false,
			putmsg: function () {},
			gettemplate: function (tmplt, prefill) {
				r.prefill.push(prefill);
				var s = next();
				if (s === null)
					scope.bbs.online = false;
				return s || "";
			},
			print: function (msg) { r.messages.push(msg.replace(/\r\n$/, "")); },
			cond_newline: function () {},
			yesno: function () { r.continue_asked++; return true; }
		},
		load: function () {
			return load.apply(js.global, [scope].concat(Array.prototype.slice.call(arguments)));
		}
	};
	scope.argc = 1;
	scope.argv = ["new user registration"];
	load(scope, js.exec_dir + "../../load/user_info_prompts.js", "new user registration");
	r.scope = scope;
	return r;
}

function ask(precision, stored, typed, optional)
{
	var r = prompts_for(precision, typed, optional);
	var user = { birthdate: stored };
	r.scope.get_birthdate(user);
	r.value = user.birthdate;
	return r;
}

var r = ask("year", "", ["1987"]);
check("year only, typed 1987: stored", r.value, "1987");
check("year only, typed 1987: no complaint", r.messages, []);

r = ask("year", "19870412", ["1987"]);
check("year only, full date stored: prefill", r.prefill, ["1987"]);

r = ask("full", "19870000", ["04/12/1987"]);
check("full, year only stored: prefill", r.prefill, [""]);
check("full, year only stored: then stored", r.value, "04/12/1987");

r = ask("year", "", [""], true);
check("year only, optional, blank: stored", r.value, "");
check("year only, optional, blank: no cancel question", r.continue_asked, 0);

r = ask("month", "", ["1987", "04/1987"]);
check("year and month, typed a year: message", r.messages, ["Please enter your complete birthday (MM/YYYY)"]);
check("year and month, then stored", r.value, "04/1987");

function needs(precision, stored, optional)
{
	return prompts_for(precision).scope.birthdate_needs_prompt({ birthdate: stored }, optional);
}

check("required, year only stored, full setting", needs("full", "19870000", false), true);
check("optional, year only stored, full setting", needs("full", "19870000", true), false);
check("required, full date stored, year setting", needs("year", "19870412", false), false);
check("optional, nothing stored", needs("full", "", true), false);
check("required, nothing stored", needs("year", "", false), true);
check("optional, invalid date stored", needs("full", "19870015", true), true);

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
