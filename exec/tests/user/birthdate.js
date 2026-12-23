// This test requires Synchronet v3.22 or later to pass

var test = {
	"50 ":		"19500000",
	"60.1":		"19600100",
	"69e1":		"19690100",
	"12 31 1969":	"19691231",
	"12.31.1969":	"19691231",
	"12.31.1969.1":	"19691231",
	"12-31-1969":	"19691231",
	"12*31*1969":	"19691231",
	"12@31#1969":	"19691231",
	"12%31^1969":	"19691231",
	"12&31$1969":	"19691231",
	"12/31/1969":	"19691231",
	"12/32/1969":	"19691231",
	"31/12/1969":	"19691231",
	"1969/12/31":	"19691231",
	"70":		"19700000",
	"1970":		"19700000",
	"19700101":	"19700101",
	"19870000":	"19870000",
	"19870400":	"19870400",
	"1/1/70":	"19700101",
	"01/01/70":	"19700101",
	"001/001/070":	"19700101",
	"01/01/1970":	"19700101",
	"1970/01":	"19700100",
	"01/1970":	"19700100",
	"1970/1":	"19700100",
	"1/1970":	"19700100",
	"00/00/00":	"20000101",
	"1":		"20010000",
	"10":		"20100000",
	"11/11/11":	"20111111", // Nigel Tufnel Day
	"12/13":	"20131200",
	"13/12":	"20131200",
	"19":		"20190000",
	// Ambiguous year "20" and higher is a moving target, so don't test
	"2038/12/31":	"20381231",
	"2106/12/31":	"21061231",
	"3000/01/01":	"30000101",
	"3000/12/31":	"30001231",
}

for (var i in test) {
	var u = new User;
	u.birthdate = i;
	if (u.birthdate != test[i])
		throw new Error(format("birthdate='%s' produced '%s' instead of expected: '%s'"
			,i, u.birthdate, test[i]));
}

function expect(desc, got, want)
{
	if (JSON.stringify(got) !== JSON.stringify(want))
		throw new Error(format("%s: got %s, expected %s", desc, JSON.stringify(got), JSON.stringify(want)));
}

var now = new Date();
var y = now.getFullYear();
var m = now.getMonth() + 1;
function age(b) { var u = new User; u.birthdate = b; return u.age; }
function parts(b) { var u = new User; u.birthdate = b; return [u.birthyear, u.birthmonth, u.birthday]; }
function expect_parts(desc, b, want)
{
	var got = parts(b);
	for (var i = 0; i < 3; i++) {
		if (got[i] !== want[i])
			throw new Error(format("%s: part %d is %s, expected %s", desc, i, String(got[i]), String(want[i])));
	}
}

// Ages round down when the date is incomplete
expect("age, year only", age("19870000"), y - 1987 - 1);
expect("age, in birth month", age(format("%04u%02u00", y - 30, m)), 29);
expect("age, birth month passed", age(format("%04u%02u00", m == 1 ? y - 31 : y - 30, m == 1 ? 12 : m - 1)), 30);
expect("age, born this year", age(String(y) + "0000"), 0);

// Unknown parts are undefined, never a made-up 1 (or a 0, which JS Date
// would take for January)
expect_parts("year only", "19870000", [1987, undefined, undefined]);
expect_parts("year and month", "19870400", [1987, 4, undefined]);
expect_parts("full date", "19870412", [1987, 4, 12]);
expect_parts("no birth date", "", [undefined, undefined, undefined]);

// Valid at any precision; future dates and a day without a month are not
expect("valid, year only", system.check_birthdate("19870000"), true);
expect("valid, this year", system.check_birthdate(String(y) + "0000"), true);
expect("valid, next year", system.check_birthdate(String(y + 1) + "0000"), false);
expect("valid, day without month", system.check_birthdate("19870015"), false);

// Precision
expect("full date meets year", system.check_birthdate("19870412", "year"), true);
expect("year only meets full", system.check_birthdate("19870000", "full"), false);
expect("year and month meets month", system.check_birthdate("19870400", "month"), true);
expect("year and month meets full", system.check_birthdate("19870400", "full"), false);
var threw = false;
try { system.check_birthdate("19870412", "decade"); } catch (e) { threw = true; }
expect("unknown precision throws", threw, true);

// Formatting shows only the known parts, in the system's date order
var sep = system.date_separator;
var ymd = system.date_format == 2; // YYMMDD
expect("format, year only", system.format_birthdate("19870000"), "1987");
expect("format, year and month", system.format_birthdate("19870400"), ymd ? "1987" + sep + "04" : "04" + sep + "1987");
expect("format full as year", system.format_birthdate("19870412", "year"), "1987");
expect("format year only as full", system.format_birthdate("19870000", "full"), "");
expect("format year and month as year", system.format_birthdate("19870400", "year"), "1987");
