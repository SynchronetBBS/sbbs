/* During dedicated mail events, offer only plain Type-2 netmail packets.
 * Examine every packed message under the BSO lock. A .?ut extension alone
 * says nothing about the contents. Leave mixed or malformed files queued.
 */
function fts1NetmailPacket(path, greeting)
{
	var file = new File(path);
	if (!file.open("rb")) return false;
	// Skip a NUL-terminated field without loading a whole packet into memory.
	function field(limit) {
		while (limit > 0) {
			var buf = file.read(Math.min(4096, limit));
			if (!buf) return false;
			var end = buf.indexOf("\0");
			if (end >= 0) {
				file.position -= buf.length - end - 1;
				return true;
			}
			limit -= buf.length;
		}
		return false;
	}
	try {
		var header = file.read(58);
		if (!header || header.length !== 58 || header.substr(18, 2) !== "\x02\0") return false;
		var messages = 0;
		while (file.position < file.length) {
			var type = file.read(2);
			if (type === "\0\0") return (messages > 0 || greeting === true) && file.position === file.length;
			if (type !== "\x02\0") return false;
			var rest = file.read(32);
			if (!rest || rest.length !== 32) return false;
			// File attach, file request and update request attributes.
			if ((rest.charCodeAt(8) & 0x10) || (rest.charCodeAt(9) & 0x88)) return false;
			if (!field(36) || !field(36) || !field(72)) return false;
			var body = file.position;
			if (file.read(5) === "AREA:") return false;
			file.position = body;
			if (!field(file.length - body)) return false;
			messages++;
		}
		return false;
	}
	finally { file.close(); }
}
