/* VoIP.ms getTerminationRates. The route must match the actual dial plan. */
function fts1VoipmsRate(account, number)
{
	if (!account || !account.username || !account.password ||
	    !/^\d{1,9}$/.test(account.route) || !/^[1-9]\d{6,14}$/.test(number))
		throw new FTS1ConfigError("VoIP.ms requires Username, Password, Route and an international number");
	require("http.js", "HTTPRequest");
	var request = new HTTPRequest(undefined, undefined, undefined, 10);
	if (!("tls_trust" in request)) throw new FTS1StreamError("Update http.js for verified HTTPS");
	request.tls_trust = "system";
	var reply;
	try {
		var body = request.Get("https://voip.ms/api/v1/rest.php?method=getTerminationRates" +
		    "&api_username=" + encodeURIComponent(account.username) +
		    "&api_password=" + encodeURIComponent(account.password) +
		    "&query=" + number + "&route=" + account.route);
		if (request.response_code !== 200) throw new Error();
		reply = JSON.parse(body);
	}
	catch (error) {
		// HTTP errors can contain the request URL, including the API password.
		throw new FTS1StreamError("VoIP.ms rate request failed");
	}
	finally { if (request.sock) request.sock.close(); }

	if (!reply || reply.status !== "success" || !(reply.rates instanceof Array) ||
	    !(reply.route instanceof Array) || reply.route.length !== 1 || !reply.route[0] ||
	    String(reply.route[0].value) !== String(account.route))
		throw new FTS1StreamError("No VoIP.ms rates for the configured route");

	var longest = "", quote;
	for (var i = 0; i < reply.rates.length; i++) {
		var row = reply.rates[i];
		if (!row || !/^[1-9]\d{0,14}$/.test(row.prefix))
			throw new FTS1StreamError("Invalid VoIP.ms prefix");
		var prefix = String(row.prefix);
		if (number.indexOf(prefix) === 0 && prefix.length > longest.length) longest = prefix;
	}
	for (i = 0; i < reply.rates.length; i++) {
		row = reply.rates[i];
		if (String(row.prefix) !== longest) continue;
		var rate = fts1Money(row.rate, "VoIP.ms rate");
		if (!/^\d{1,4}$/.test(row.increment) || Number(row.increment) < 1 || Number(row.increment) > 3600)
			throw new FTS1StreamError("Invalid VoIP.ms increment");
		var increment = Number(row.increment);
		if (quote && (quote.rate !== rate || quote.increment !== increment))
			throw new FTS1StreamError("Conflicting VoIP.ms rates");
		quote = {rate:rate, increment:increment};
	}
	if (!quote) throw new FTS1StreamError("No matching VoIP.ms rate");
	return quote;
}
