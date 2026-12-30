// File methods: an optional argument passed as undefined or null is treated
// as omitted (#1614). In SpiderMonkey 1.8.5, argc counts an explicit
// undefined or null, so f(undefined) once differed from f(). Scratch files
// below system.temp_dir.

var failures = [];

function check(desc, got, expect)
{
	if (got !== expect)
		failures.push(desc + " = " + JSON.stringify(got) + ", expected " + JSON.stringify(expect));
}

var base = system.temp_dir + format("file_null_args_%u_%u", time(), random(1000000));
mkpath(system.temp_dir);
try {
	// lock(offset, length), unlock(offset, length): undefined became NaN,
	// cast to off_t (undefined behavior); a non-number offset or length
	// fails
	var f = new File(base + ".dat");
	if (!f.open("w+b"))
		throw new Error("Error " + f.error + " creating " + f.name);
	f.write("0123456789");
	f.flush();
	[null, undefined].forEach(function(v) {
		check("lock(" + v + ", " + v + ")", f.lock(v, v), true);
		check("unlock(" + v + ", " + v + ")", f.unlock(v, v), true);
		check("lock(" + v + ")", f.lock(v), true);
		check("unlock(" + v + ")", f.unlock(v), true);
	});
	check("lock(0, 'abc')", f.lock(0, "abc"), false);
	check("lock('abc')", f.lock("abc"), false);
	check("unlock(0, 'abc')", f.unlock(0, "abc"), false);
	f.close();

	// iniSetAllObjects(array, name_property): undefined/null became the
	// property name "undefined"/"null"
	var ini = new File(base + ".ini");
	if (!ini.open("w+"))
		throw new Error("Error " + ini.error + " creating " + ini.name);
	check("iniSetAllObjects(array, null)", ini.iniSetAllObjects([{ name: "one", value: 1 }], null), true);
	check("iniSetAllObjects(array, undefined)", ini.iniSetAllObjects([{ name: "two", value: 2 }], undefined), true);
	ini.iniSetValue("other", "value", 3);

	// iniGetSections(prefix): undefined/null returned only the sections
	// prefixed "undefined"/"null", i.e. none
	var all = ini.iniGetSections();
	check("iniGetSections()", JSON.stringify(all), JSON.stringify(["one", "two", "other"]));
	check("iniGetSections(null)", JSON.stringify(ini.iniGetSections(null)), JSON.stringify(all));
	check("iniGetSections(undefined)", JSON.stringify(ini.iniGetSections(undefined)), JSON.stringify(all));
	check("iniGetSections('o')", JSON.stringify(ini.iniGetSections("o")), JSON.stringify(["one", "other"]));
	check("one.value", String(ini.iniGetValue("one", "value")), "1");
	ini.close();
}
finally {
	file_remove(base + ".dat");
	file_remove(base + ".ini");
}

if (failures.length > 0)
	throw new Error("File undefined/null argument failures:\n  " + failures.join("\n  "));
