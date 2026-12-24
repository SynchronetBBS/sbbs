/* Outbound modem estimates. Keep money in millionths of a currency unit. */
function fts1Money(value, label)
{
	var parts = /^(\d{1,6})(?:\.(\d{1,6}))?$/.exec(value);
	if (!parts) throw new FTS1ConfigError("Invalid " + label);
	return Number(parts[1]) * 1000000 + Number(((parts[2] || "") + "000000").slice(0, 6));
}

// ITU-T E.164 one- and two-digit calling codes. Remaining code fields
// have three digits. This determines the boundary, not assignment status.
function fts1CountryCode(digits)
{
	if (/^[17]/.test(digits)) return digits.slice(0, 1);
	if (/^(20|27|3[0-469]|4[013-9]|5[1-8]|6[0-6]|8[1246]|9[0-58])/.test(digits))
		return digits.slice(0, 2);
	if (/^[1-9]\d\d/.test(digits)) return digits.slice(0, 3);
	return null;
}

function fts1CountryList(value, label, prefix)
{
	if (value === undefined || value === "") return [];
	var codes = fts1SplitList(value);
	if (!codes.length) throw new FTS1ConfigError("Invalid " + label);
	return codes.map(function(item) {
		var code = item.replace(/^\+/, "");
		var country = fts1CountryCode(code);
		if (!country || !/^[1-9]\d{0,14}$/.test(code) ||
		    (prefix ? country === code : country !== code))
			throw new FTS1ConfigError("Invalid " + label + " entry " + item);
		return code;
	});
}

function fts1CheckCountryCodes(options, number)
{
	var allow = fts1CountryList(options.allowcountrycodes, "AllowCountryCodes");
	var deny = fts1CountryList(options.denycountrycodes, "DenyCountryCodes");
	var prefixes = fts1CountryList(options.denynumberprefixes, "DenyNumberPrefixes", true);
	if (!allow.length && !deny.length && !prefixes.length) return;
	var code = fts1CountryCode(number);
	if (!code || deny.indexOf(code) >= 0 || (allow.length && allow.indexOf(code) < 0))
		throw new FTS1StreamError("Modem calling policy blocks country code +" + code);
	for (var i = 0; i < prefixes.length; i++) {
		if (number.indexOf(prefixes[i]) === 0)
			throw new FTS1StreamError("Modem calling policy blocks prefix +" + prefixes[i]);
	}
}

function FTS1Tolls(options, number)
{
	fts1CheckCountryCodes(options, number);
	this.seconds = fts1ConfigNumber(options.maxcallseconds, 0, 1, 86400, "MaxCallSeconds");
	this.path = system.data_dir + "fts1-tolls.json";
	if (options.maxdailycost !== undefined) {
		this.limit = fts1Money(options.maxdailycost, "MaxDailyCost");
		if (!this.seconds) throw new FTS1ConfigError("MaxDailyCost requires MaxCallSeconds");
	}
	if (!options.rateprovider && this.limit === undefined && options.maxrateperminute === undefined)
		return;
	if (/^fixed$/i.test(options.rateprovider)) {
		this.rate = fts1Money(options.fixedrateperminute, "FixedRatePerMinute");
		this.increment = fts1ConfigNumber(options.billingincrement, 60, 1, 3600, "BillingIncrement");
	} else if (/^voipms$/i.test(options.rateprovider)) {
		require("fts1/voipms.js", "fts1VoipmsRate");
		var quote = fts1VoipmsRate(options.voipms, number);
		this.rate = quote.rate;
		this.increment = quote.increment;
	} else throw new FTS1ConfigError("Missing or unknown RateProvider");
	if (options.maxrateperminute !== undefined &&
	    this.rate > fts1Money(options.maxrateperminute, "MaxRatePerMinute"))
		throw new FTS1StreamError("Modem rate exceeds MaxRatePerMinute");
}

FTS1Tolls.prototype.cost = function(seconds)
{
	var billed = Math.ceil(Math.max(1, seconds) / this.increment) * this.increment;
	return Math.floor(billed / 60) * this.rate + Math.ceil(this.rate * (billed % 60) / 60);
};

// The caller holds fts1-modem.bsy throughout reserve, dialing and settlement.
FTS1Tolls.prototype.save = function(total)
{
	var data = JSON.stringify({day:this.day, millionths:total});
	var stage = new File(this.path + ".new");
	if (!stage.open("wxb")) throw new FTS1StreamError("Cannot stage modem tolls");
	try {
		if (!stage.write(data) || !stage.flush() || stage.length !== data.length)
			throw new FTS1StreamError("Cannot write modem tolls");
		stage.close();
		if (!file_rename(stage.name, this.path, true))
			throw new FTS1StreamError("Cannot install modem tolls");
	}
	finally {
		if (stage.is_open) stage.close();
		if (stage.exists) stage.remove();
	}
};

FTS1Tolls.prototype.reserve = function(now)
{
	if (this.limit === undefined) return;
	this.day = strftime("%Y-%m-%d", now);
	var file = new File(this.path);
	this.previous = 0;
	if (file.exists) {
		if (!file.open("rb")) throw new FTS1StreamError("Cannot read modem tolls");
		try {
			var record = JSON.parse(file.read(256));
			if (file.length > 256 || !record || !/^\d{4}-\d\d-\d\d$/.test(record.day) ||
			    record.day > this.day || typeof record.millionths !== "number" ||
			    !isFinite(record.millionths) || record.millionths < 0 ||
			    Math.floor(record.millionths) !== record.millionths)
				throw new FTS1StreamError("Invalid modem toll record or clock rollback");
			if (record.day === this.day) this.previous = record.millionths;
		}
		finally { file.close(); }
	}
	var total = this.previous + this.cost(this.seconds);
	if (total > this.limit)
		throw new FTS1StreamError("Insufficient modem budget for this call (MaxDailyCost)");
	this.save(total);
};

FTS1Tolls.prototype.settle = function(elapsed)
{
	if (this.limit === undefined) return;
	var total = this.previous + this.cost(elapsed);
	this.save(total);
	log(LOG_INFO, "FTS1 estimated modem tolls for " + this.day + " = " +
	    (total / 1000000).toFixed(6) + " of " + (this.limit / 1000000).toFixed(6));
};
