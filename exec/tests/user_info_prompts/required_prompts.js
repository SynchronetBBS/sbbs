// user_info_prompts.js: an empty name, location, zip code or gender says an
// answer is required before offering the new user the cancel question; an
// incomplete birthday says what's expected and asks again

require("sbbsdefs.js", "UQ_NOCOMMAS");

var failures = [];

function check(desc, got, expect)
{
	var g = JSON.stringify(got);
	var e = JSON.stringify(expect);
	if (g !== e)
		failures.push(format("%s = %s, expected %s", desc, g, e));
}

// Call prompts[func] during new user registration, answering it with each
// of 'typed' in turn, with the [user_info_prompts] options in 'modopts';
// return the value stored, the messages shown and how many times "Continue
// new user registration?" was asked
function run(func, field, typed, newuser_questions, modopts)
{
	var r = { messages: [], continue_asked: 0, getkeys_calls: 0 };
	typed = typed.slice();
	var text = function (id) { return id == text.CommaInLocationRequired ? "Comma required\r\n" : "Prompt: "; };
	text.EnterYourCityState = 1;
	text.EnterYourBirthday = 2;
	text.CommaInLocationRequired = 3;
	text.EnterYourZipCode = 4;
	text.EnterYourGender = 5;
	text.EnterYourAlias = 6;
	text.EnterYourRealName = 7;
	text.EnterYourHandle = 8;
	function next() { return typed.length ? typed.shift() : null; }
	var scope = {
		bbs: { online: true, sys_status: 0, text: text,
			check_name: function () { return true; }, check_realname: function () { return true; },
			matchuserdata: function () { return 0; }, trashcan: function () { return false; },
			logline: function () {},
			atcode: function (code) { return code == "GENDERS" ? "MFX" : ""; } },
		system: {
			newuser_questions: newuser_questions || 0, settings: 0,
			birthdate_template: "nn/nn/nnnn", birthdate_format: "MM/DD/YYYY",
			check_birthdate: function () { return true; }
		},
		console: {
			aborted: false,
			putmsg: function () {},
			getstr: function () { var s = next(); if (s === null) scope.bbs.online = false; return s || ""; },
			gettemplate: function () { var s = next(); if (s === null) scope.bbs.online = false; return s || ""; },
			getkeys: function () { r.getkeys_calls++; var s = next(); if (s === null) scope.bbs.online = false; return s || ""; },
			print: function (msg) { r.messages.push(msg.replace(/\r\n$/, "")); },
			cond_newline: function () {},
			yesno: function () { r.continue_asked++; return true; }
		},
		load: function (a, b, key, dflt) {
			if (a === "modopts.js" && b === "user_info_prompts")
				return modopts && modopts[key] !== undefined ? modopts[key] : dflt;
			return load.apply(js.global, [scope].concat(Array.prototype.slice.call(arguments)));
		}
	};
	scope.argc = 1;
	scope.argv = ["new user registration"];
	load(scope, js.exec_dir + "../../load/user_info_prompts.js", "new user registration");
	var user = { location: "", birthdate: "", zipcode: "", gender: "", alias: "", name: "",
		handle: "", settings: 0 };
	scope[func](user);
	r.value = user[field];
	return r;
}

var r = run("get_location", "location", ["", "", "Springfield"], UQ_NOCOMMAS);
check("empty location: messages", r.messages, ["An answer is required.", "An answer is required."]);
check("empty location: cancel question each time", r.continue_asked, 2);
check("empty location: then stored", r.value, "Springfield");

r = run("get_location", "location", ["", "Springfield, IL"], 0);
check("empty location, comma required: message", r.messages, ["Comma required"]);
check("empty location, comma required: cancel question", r.continue_asked, 1);

r = run("get_birthdate", "birthdate", ["", "01/02", "01/02/1990"]);
check("empty, then incomplete birthday: messages", r.messages, [
	"An answer is required.",
	"Please enter your complete birthday (MM/DD/YYYY)"]);
check("empty, then incomplete birthday: cancel question only when empty", r.continue_asked, 1);
check("empty, then incomplete birthday: then stored", r.value, "01/02/1990");

r = run("get_zipcode", "zipcode", ["", "12345"]);
check("empty zip code: message", r.messages, ["An answer is required."]);
check("empty zip code: cancel question", r.continue_asked, 1);
check("empty zip code: then stored", r.value, "12345");

r = run("get_gender", "gender", ["", "F"]);
check("no gender: message", r.messages, ["An answer is required."]);
check("no gender: cancel question", r.continue_asked, 1);
check("no gender: then stored", r.value, "F");
check("gender: answered with Enter, not a single key", r.getkeys_calls, 0);

r = run("get_gender", "gender", ["Q", "f"]);
check("gender not offered: message", r.messages, ["Please enter one of: M F X"]);
check("gender not offered: no cancel question", r.continue_asked, 0);
check("gender in lowercase: stored in uppercase", r.value, "F");

r = run("get_gender", "gender", ["F"], 0, { gender_hotkey: true });
check("gender_hotkey = true: answered with a single key", r.getkeys_calls, 1);
check("gender_hotkey = true: stored", r.value, "F");

r = run("get_gender", "gender", ["F"], 0, { gender_hotkey: false });
check("gender_hotkey = false: answered with Enter", r.getkeys_calls, 0);

var names = [["get_alias", "alias"], ["get_name", "name"], ["get_handle", "handle"]];
for (var i in names) {
	r = run(names[i][0], names[i][1], ["", "Sam"], UQ_ALIASES | UQ_REALNAME);
	check("empty " + names[i][1] + ": message", r.messages, ["An answer is required."]);
	check("empty " + names[i][1] + ": cancel question", r.continue_asked, 1);
	check("empty " + names[i][1] + ": then stored", r.value, "Sam");
}

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
