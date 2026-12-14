require('text.js', 'Years');

// Ported from src/sbbs3/str.cpp, sbbs_t::age_of_posted_item()
// Seconds since 't', negative when 't' is in the future
function elapsed(t, adjust_for_zone)
{
	var	now = time();
	if(adjust_for_zone)
		now += new Date().getTimezoneOffset() * 60

	return now - Number(t);
}

function seconds(t, adjust_for_zone)
{
	return Math.abs(elapsed(t, adjust_for_zone));
}

function minutes(t, adjust_for_zone)
{
	return seconds(t, adjust_for_zone) / 60.0;
}

function hours(t, adjust_for_zone)
{
	return minutes(t, adjust_for_zone) / 60.0;
}

function days(t, adjust_for_zone)
{
	return hours(t, adjust_for_zone) / 24.0;
}

function months(t, adjust_for_zone)
{
	return days(t, adjust_for_zone) / 30.0;
}

function years(t, adjust_for_zone)
{
	return days(t, adjust_for_zone) / 365.25;
}

function string(t, adjust_for_zone)
{
	var diff = elapsed(t, adjust_for_zone);
	var	past = system.text(diff < 0 ? InTheFuture : InThePast);
	diff = Math.abs(diff);
	// [upper limit (seconds), divisor (seconds), format, units]
	var tier = [
		[60,                  1,                            "%.0f", Seconds],
		[60 * 60,             60.0,                         "%.0f", Minutes],
		[60 * 60 * 24,        60.0 * 60.0,                  "%.1f", Hours],
		[60 * 60 * 24 * 30,   60.0 * 60.0 * 24.0,           "%.1f", Days],
		[60 * 60 * 24 * 365,  60.0 * 60.0 * 24.0 * 30.0,    "%.1f", Months],
		[Infinity,            60.0 * 60.0 * 24.0 * 365.25,  "%.1f", Years]
	];
	var i;

	for(i = 0; diff >= tier[i][0]; i++)
		;
	var value = format(tier[i][2], diff / tier[i][1]);
	// e.g. "1.0 days", not "24.0 hours"
	if(parseFloat(value) * tier[i][1] >= tier[i][0]) {
		i++;
		value = format(tier[i][2], diff / tier[i][1]);
	}
	return(format(system.text(AgeOfPostedItem), value, system.text(tier[i][3]), past));
}

this;
