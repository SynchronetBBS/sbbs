// user_info_prompts.js get_netmail(): the kind of network mail address
// accepted is set by [user_info_prompts] netmail_type in modopts.ini

require("smbdefs.js", "NET_INTERNET");
require("sbbsdefs.js", "UQ_NONETMAIL");

var failures = [];

function check(desc, got, expect)
{
	var g = JSON.stringify(got);
	var e = JSON.stringify(expect);
	if (g !== e)
		failures.push(format("%s = %s, expected %s", desc, g, e));
}

// Answer the network mail address prompt with each of 'typed' in turn, with
// the given netmail_type option value (undefined: not set), the question
// optional or not; return the address stored and the messages shown
function run(netmail_type, typed, optional)
{
	var r = { messages: [] };
	typed = typed.slice();
	var text = function (id) { return id == text.InvalidNetMailAddr ? "Invalid NetMail address: %s\r\n"
		: id == text.YouCantUseThatNetmail ? "Duplicate or invalid\r\n" : "Address: "; };
	text.EnterNetMailAddress = 1;
	text.YouCantUseThatNetmail = 2;
	text.InvalidNetMailAddr = 3;
	var scope = {
		bbs: {
			online: true, sys_status: 0, text: text,
			trashcan: function () { return false; },
			matchuserdata: function () { return 0; }
		},
		system: {
			newuser_questions: 0, settings: 0,
			newuser_questions_optional: optional ? UQ_NONETMAIL : 0,
			check_netmail_addr: function (addr) { return /@|^\d+:\d+\/\d+/.test(addr); }
		},
		console: {
			aborted: false,
			putmsg: function () {},
			getstr: function () { return typed.length ? typed.shift() : ""; },
			print: function (msg) { r.messages.push(msg.replace(/\r\n$/, "")); },
			cond_newline: function () {},
			yesno: function () { return true; }	// Continue new user registration
		},
		load: function (a, b, key, dflt) {
			if (a === "modopts.js" && b === "user_info_prompts")
				return netmail_type === undefined ? dflt : netmail_type;
			return load.apply(js.global, [scope].concat(Array.prototype.slice.call(arguments)));
		}
	};
	scope.argc = 1;
	scope.argv = ["new user registration"];
	load(scope, js.exec_dir + "../../load/user_info_prompts.js", "new user registration");
	var user = { netmail: "", settings: 0 };
	scope.get_netmail(user);
	r.netmail = user.netmail;
	return r;
}

// Any kind of address, but not text that is no address at all
var r = run(undefined, ["me@example.com"]);
check("not set: Internet address stored", r.netmail, "me@example.com");
check("not set: no message", r.messages, []);
check("not set: FidoNet address stored", run(undefined, ["1:103/705"]).netmail, "1:103/705");

r = run(undefined, ["09/07/81", "none", "me@example.com"]);
check("not set: not an address, stored", r.netmail, "me@example.com");
check("not set: not an address, messages", r.messages, [
	"Invalid NetMail address: 09/07/81",
	"Invalid NetMail address: none"]);
check("any: not an address", run("any", ["none", "me@example.com"]).messages,
	["Invalid NetMail address: none"]);

r = run(undefined, [""], true);
check("optional, blank: stored", r.netmail, "");
check("optional, blank: no message", r.messages, []);

r = run("internet", ["none", "1:103/705", "me@example.com"]);
check("internet: stored", r.netmail, "me@example.com");
check("internet: messages", r.messages, [
	"An Internet e-mail address (user@domain) is required.",
	"An Internet e-mail address (user@domain) is required."]);

r = run("supported", ["none", "1:103/705"]);
check("supported: stored", r.netmail, "1:103/705");
check("supported: message", r.messages, ["Invalid NetMail address: none"]);

check("case-insensitive value", run("Internet", ["none", "me@example.com"]).messages.length, 1);

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
