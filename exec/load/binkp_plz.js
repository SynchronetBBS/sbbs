// FTS-1029 PLZ. Each data frame is a separate RFC 1950 stream. Keep
// decoding bounded to one frame, without temporary files or subprocesses.
var BinkPPLZ = (function() {
	var lengths = [3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258];
	var distances = [1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577];
	var order = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15];

	function check(valid) {
		if (!valid) throw new Error("Invalid PLZ data frame");
	}
	function adler(data) {
		var a = 1, b = 0;
		for (var i = 0; i < data.length; i++) {
			a = (a + data.charCodeAt(i)) % 65521;
			b = (b + a) % 65521;
		}
		return String.fromCharCode(b >> 8, b & 255, a >> 8, a & 255);
	}
	function extra(table, i) {
		if (table === lengths) return i === 28 ? 0 : Math.max(0, (i >> 2) - 1);
		return Math.max(0, (i >> 1) - 1);
	}

	// RFC 1951 canonical codes, indexed by bit count and code, with
	// a reverse map for the fixed-code encoder.
	function tree(widths) {
		var map = [], codes = [], code = 0;
		for (var n = 1; n <= 15; n++) {
			code *= 2;
			map[n] = {};
			for (var i = 0; i < widths.length; i++) {
				if (widths[i] !== n) continue;
				check(code < (1 << n));
				map[n][code] = i;
				codes[i] = code++;
			}
		}
		return {map:map, codes:codes, widths:widths};
	}
	var lit = [], dist = [];
	for (var i = 0; i < 288; i++) lit.push(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
	for (i = 0; i < 32; i++) dist.push(5);
	var fixed = [tree(lit), tree(dist)];

	function inflate(input) {
		var at = 2, end = input.length - 4, bits = 0, count = 0, output = [];
		var cmf = input.charCodeAt(0), flg = input.charCodeAt(1);
		check((cmf & 15) === 8 && cmf <= 120 && !(flg & 32) && (cmf * 256 + flg) % 31 === 0);
		function get(n) {
			while (count < n) {
				check(at < end);
				bits |= input.charCodeAt(at++) << count;
				count += 8;
			}
			var value = bits & ((1 << n) - 1);
			bits >>>= n;
			count -= n;
			return value;
		}
		function symbol(t) {
			var code = 0;
			for (var n = 1; n <= 15; n++) {
				code = code * 2 + get(1);
				if (t.map[n][code] !== undefined) return t.map[n][code];
			}
			throw new Error("Invalid PLZ Huffman code");
		}
		function dynamic() {
			var nl = get(5) + 257, nd = get(5) + 1, nc = get(4) + 4;
			var widths = [], sizes = [];
			check(nl <= 286);
			for (var i = 0; i < nc; i++) widths[order[i]] = get(3);
			var alphabet = tree(widths);
			while (sizes.length < nl + nd) {
				var code = symbol(alphabet);
				if (code <= 15) sizes.push(code);
				else {
					check(code !== 16 || sizes.length);
					var value = code === 16 ? sizes[sizes.length-1] : 0;
					var run = code === 16 ? get(2)+3 : code === 17 ? get(3)+3 : get(7)+11;
					while (run--) sizes.push(value);
				}
			}
			check(sizes.length === nl + nd && sizes[256]);
			return [tree(sizes.slice(0, nl)), tree(sizes.slice(nl))];
		}
		function value(table, index) {
			check(index < table.length);
			return table[index] + get(extra(table, index));
		}
		do {
			var last = get(1), type = get(2);
			check(type !== 3);
			if (!type) {
				bits = count = 0;
				var size = get(16);
				check((size ^ get(16)) === 65535 && output.length + size <= 16383);
				while (size--) output.push(String.fromCharCode(get(8)));
				continue;
			}
			var tables = type === 1 ? fixed : dynamic();
			while (true) {
				var code = symbol(tables[0]);
				if (code === 256) break;
				check(output.length < 16383);
				if (code < 256) output.push(String.fromCharCode(code));
				else {
					var length = value(lengths, code - 257);
					var back = value(distances, symbol(tables[1]));
					check(back <= output.length && output.length + length <= 16383);
					while (length--) output.push(output[output.length - back]);
				}
			}
		} while (!last);
		var data = output.join("");
		check(at === end && adler(data) === input.slice(end));
		return data;
	}

	// One fixed-code block, matching the most recent three-byte prefix.
	// The caller keeps the original if the compressed frame is larger.
	function deflate(data) {
		var output = ["\x78\x01"], bits = 0, count = 0, seen = {};
		function put(value, width) {
			bits |= value << count;
			count += width;
			while (count >= 8) {
				output.push(String.fromCharCode(bits & 255));
				bits >>>= 8;
				count -= 8;
			}
		}
		function symbol(t, code) {
			for (var i = t.widths[code]-1; i >= 0; i--) put((t.codes[code] >> i) & 1, 1);
		}
		function value(table, n) {
			var i = table.length - 1;
			while (table[i] > n) i--;
			if (table === lengths) symbol(fixed[0], i + 257);
			else symbol(fixed[1], i);
			put(n - table[i], extra(table, i));
		}
		put(3, 3);
		for (var pos = 0; pos < data.length;) {
			var key = data.substr(pos, 3), prev = seen[key], length = 0;
			seen[key] = pos;
			if (prev !== undefined)
				while (length < 258 && pos + length < data.length &&
				    data[prev + length] === data[pos + length]) length++;
			if (length < 3) symbol(fixed[0], data.charCodeAt(pos++));
			else {
				value(lengths, length);
				value(distances, pos - prev);
				pos += length;
			}
		}
		symbol(fixed[0], 256);
		if (count) put(0, 8-count);
		return output.join("") + adler(data);
	}
	return {inflate:inflate, deflate:deflate};
})();
