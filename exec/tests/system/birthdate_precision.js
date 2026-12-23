// system.birthdate_format and system.birthdate_template follow the
// configured birth date precision ([newuser] birthdate_precision)

var p = system.birthdate_precision;
if (["full", "month", "year"].indexOf(p) < 0)
	throw new Error("system.birthdate_precision = " + JSON.stringify(p));

var sep = system.date_separator;
var expect;
switch (p) {
	case "year":
		expect = "YYYY";
		break;
	case "month":
		expect = system.date_format == 2 ? "YYYY" + sep + "MM" : "MM" + sep + "YYYY"; // 2 = YYMMDD
		break;
	default:
		expect = ["MM" + sep + "DD" + sep + "YYYY", "DD" + sep + "MM" + sep + "YYYY"
			, "YYYY" + sep + "MM" + sep + "DD"][system.date_format];
		break;
}
if (system.birthdate_format != expect)
	throw new Error(format("precision %s: birthdate_format '%s', expected '%s'", p, system.birthdate_format, expect));
var template = expect.replace(/[YMD]/g, "n");
if (system.birthdate_template != template)
	throw new Error(format("precision %s: birthdate_template '%s', expected '%s'", p, system.birthdate_template, template));
