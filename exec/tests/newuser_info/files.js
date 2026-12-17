// newuser_info.js: the display files shown to a new user come from
// modopts.ini [newuser_info] files, defaulting to the stock three

require("sbbsdefs.js", "P_NOABORT");

var failures = [];

function check(desc, got, expect)
{
	var g = JSON.stringify(got);
	var e = JSON.stringify(expect);
	if (g !== e)
		failures.push(format("%s = %s, expected %s", desc, g, e));
}

// Run newuser_info.js with stub bbs/console objects and the given module
// options; return what it did
function run(options)
{
	var result = { shown: [], modes: [], shells: 0 };
	var text = function (id) { return id == text.CommandShellHeading ? "Select Command Shell:" : ""; };
	text.UseExternalEditorQ = 1;
	text.CommandShellHeading = 2;
	var scope = {
		bbs: {
			text: text,
			menu: function (name, mode) { result.shown.push(name); result.modes.push(mode); return true; },
			select_shell: function () { result.shells++; return true; },
			select_editor: function () { return true; }
		},
		console: { cond_blankline: function () {}, yesno: function () { return false; },
			print: function () {}, newline: function () {} },
		system: { newuser_questions: UQ_CMDSHELL },
		xtrn_area: { editor: {} },
		user: { editor: "" },
		load: function (a, b) {
			if (a === "modopts.js" && b === "newuser_info")
				return options;
			return load.apply(this, arguments);
		}
	};
	load(scope, js.exec_dir + "../../newuser_info.js");
	return result;
}

var DEFAULT = ["../sbbs", "../system", "../newuser"];

check("no [newuser_info] section", run(null).shown, DEFAULT);
check("undefined options", run(undefined).shown, DEFAULT);
check("no files key", run({}).shown, DEFAULT);
check("empty value", run({ files: "" }).shown, []);
check("one file", run({ files: "../newuser" }).shown, ["../newuser"]);
check("reordered, spaces, empty entries",
	run({ files: " ../system ,, ../sbbs, " }).shown, ["../system", "../sbbs"]);
check("number value", run({ files: 123 }).shown, ["123"]);

var r = run({ files: "../sbbs, ../newuser" });
check("menu mode", r.modes, [P_NOABORT | P_NOERROR, P_NOABORT | P_NOERROR]);
check("shell question still asked", r.shells, 1);
check("shell question with no files", run({ files: "" }).shells, 1);

if (failures.length)
	throw new Error(failures.length + " failure(s):\n" + failures.join("\n"));
