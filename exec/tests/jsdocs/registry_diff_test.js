// registry_diff_test.js -- tests for exec/jsdocs_diff.js, which compares two
// jsdocdump JSON files.
// Run: jsexec -n exec/tests/jsdocs/registry_diff_test.js
//
// SpiderMonkey 1.8.5: no let/const, no arrow functions, no Object.keys().

var checks = 0;
var failures = 0;

function check(cond, what)
{
	checks++;
	if (!cond) {
		failures++;
		print("FAIL: " + what);
	}
}

var REGISTRY_DIFF_NO_MAIN = true;
load(js.exec_dir + "../../jsdocs_diff.js");

function reg()
{
	return {
		format: 1, markup: "html-legacy",
		objects: [
			{ name: "A", desc: "object A", ver: 31100, ctor: "new A()",
			  properties: [
				{ name: "p1", readonly: false, enumerable: true, ver: 31100, desc: "first" },
				{ name: "p2", readonly: true, enumerable: true, ver: 31200, desc: "second" }],
			  methods: [{ name: "m1", nargs: 1, returns: "bool", args: "x", desc: "method", ver: 31100 }],
			  constants: [{ name: "C1", value: 1 }] },
			{ name: "B", desc: "object B", ver: 0, ctor: null, properties: [], methods: [], constants: [] }
		]
	};
}

function joined(list)
{
	return list.join("\n");
}

check(diff_registries(reg(), reg(), [], []).length === 0, "identical registries have no differences");

var after = reg();
after.objects[0].properties[0].desc = "changed";
var d = diff_registries(reg(), after, [], []);
check(d.length === 1 && d[0].indexOf("A") >= 0 && d[0].indexOf("p1") >= 0 && d[0].indexOf("desc") >= 0, "a changed property desc is reported with object and property");
check(diff_registries(reg(), after, [], ["A:p1"]).length === 0, "a changed property listed in allowed_changed passes");
check(diff_registries(reg(), after, [], ["A:p2"]).length === 1, "an unrelated allowed_changed entry does not hide the change");

after = reg();
after.objects[0].methods = [];
d = diff_registries(reg(), after, [], []);
check(d.length === 1 && d[0].indexOf("m1") >= 0 && d[0].indexOf("removed") >= 0, "a removed method is reported");

after = reg();
after.objects[0].properties.push({ name: "p3", readonly: false, enumerable: true, ver: 31300, desc: "third" });
d = diff_registries(reg(), after, [], []);
check(d.length === 1 && d[0].indexOf("p3") >= 0 && d[0].indexOf("added") >= 0, "an unlisted added property is reported");
check(diff_registries(reg(), after, ["A:p3"], []).length === 0, "an added property listed in allowed_added passes");

after = reg();
after.objects[0].properties[1].ver = 31300;
d = diff_registries(reg(), after, [], []);
check(d.length === 1 && d[0].indexOf("ver") >= 0, "a changed ver is reported");

after = reg();
after.objects[0].properties[1].readonly = false;
check(diff_registries(reg(), after, [], []).length === 1, "a changed readonly flag is reported");

after = reg();
after.objects[0].methods[0].args = "x, y";
after.objects[0].methods[0].returns = "string";
check(diff_registries(reg(), after, [], []).length === 2, "changed method args and returns are two differences");

after = reg();
after.objects[0].constants[0].value = 2;
check(diff_registries(reg(), after, [], []).length === 1, "a changed constant value is reported");

after = reg();
after.objects.push({ name: "N", desc: "new", ver: 0, ctor: null, properties: [{ name: "q", readonly: false, enumerable: true, ver: 0, desc: "q" }], methods: [], constants: [] });
d = diff_registries(reg(), after, [], []);
check(d.length >= 1 && joined(d).indexOf("N") >= 0 && joined(d).indexOf("added") >= 0, "an object only in after is an addition");
check(diff_registries(reg(), after, ["N"], []).length === 0, "an added object listed by name passes with all its members");

after = reg();
after.objects.splice(1, 1);
check(joined(diff_registries(reg(), after, [], [])).indexOf("B") >= 0, "a removed object is reported");

// new keys in after (type, doc_only) are not differences
after = reg();
after.objects[0].properties[0].type = "string";
after.objects[0].properties[0].doc_only = false;
check(diff_registries(reg(), after, [], []).length === 0, "keys added to an existing property are not differences");

print("checks run: " + checks + ", failures: " + failures);
if (failures > 0)
	throw new Error(failures + " check(s) failed");
