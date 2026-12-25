// File request capabilities and WaZOO action lines shared by the mailers.
var FTNRequest = {
	// FTS-5001 section 5.4. An absent flag advertises neither protocol.
	capabilities:function(flags)
	{
		function has(names) {
			return names.some(function(name) { return flags[name] === true; });
		}
		return {
			bark:has(["XA", "XB", "XC", "XP", "XR"]),
			barkUpdate:has(["XA", "XB", "XP"]),
			wazoo:has(["XA", "XB", "XC", "XR", "XW", "XX"]),
			wazooUpdate:has(["XA", "XC", "XX"])
		};
	},

	// FTS-0006. A minus sign includes files dated exactly at the cutoff.
	parse:function(line)
	{
		var match = /^(\S+)(?: +!(\S+))?(?: +([+-])(\d+))?$/.exec(line);
		if (!match || /\0/.test(line) || /[\\\/]/.test(match[1]) || /^[+!-]/.test(match[1]))
			return null;
		var request = {kind:"FileRequest", filename:match[1], password:match[2]};
		if (match[3]) {
			request.timestamp = Number(match[4]);
			if (!isFinite(request.timestamp)) return null;
			if (match[3] === "-") request.through = true;
		}
		return request;
	},

	format:function(request)
	{
		return request.filename + (request.password ? " !" + request.password : "") +
		    (request.timestamp === undefined ? "" :
		    (request.through ? " -" : " +") + request.timestamp);
	},

	// WaZOO specifies CR. Also accept local LF and CRLF request files.
	each:function(file, callback)
	{
		var line;
		while ((line = file.readln(65535)) !== null) {
			var actions = line.split("\r");
			for (var i = 0; i < actions.length; i++) {
				if (actions[i] && callback(this.parse(actions[i])) === false)
					return false;
			}
		}
		return file.eof;
	},

	// Check the whole batch before a classic session starts sending it.
	canBark:function(request)
	{
		return !request.through && /^[!-~]{1,12}$/.test(request.filename) &&
		    !/[\\\/]/.test(request.filename) &&
		    (!request.password || /^[!-~]{1,8}$/.test(request.password)) &&
		    /^\d{1,11}$/.test(String(request.timestamp || 0));
	},

	// Acknowledgment removes the entire BSO file. Keep a mixed batch
	// queued if any action needs an unsupported update operation.
	canSend:function(path, entry, bark)
	{
		var caps = entry && this.capabilities(entry.flags);
		if (caps && !(bark ? caps.bark : caps.wazoo)) return false;
		if (!bark && (!caps || caps.wazooUpdate)) return true;
		var file = new File(path);
		if (!file.open("r")) return false;
		try {
			var seen = false;
			var supported = this.each(file, function(request) {
				if (!request || (bark && !FTNRequest.canBark(request))) return false;
				seen = true;
				if (request.timestamp === undefined) return true;
				// Bark zero denotes an ordinary request.
				return bark && request.timestamp > 0 && (!caps || caps.barkUpdate);
			});
			return supported && seen;
		} finally { file.close(); }
	}
};
