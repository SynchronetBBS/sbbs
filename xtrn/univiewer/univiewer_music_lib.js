/* univiewer_music_lib.js
 *
 * Music Player: a music player for SyncTERM, written entirely in Synchronet JavaScript.  It is part of
 * Universal Viewer: univiewerlibrary.js starts it when a music file is chosen, and univiewer_music.js runs it alone.
 *
 * How it works.  SyncTERM can play sound files that the BBS sends it (its "audio APCs", see cterm_lib.js):
 * the BBS uploads a file, SyncTERM decodes it (MP3, Ogg Vorbis, Opus, FLAC, WAV, AIFF, AU ...) and plays it, and the BBS
 * can change the volume or stop it at any time.  What SyncTERM cannot do is seek, pause, or report where
 * it is in a song.  So this file reads the file's tags, length and structure (MP3 frames, Ogg pages, WAV
 * chunks) itself and keeps its own clock for the playing position; a song that is stopped starts again from
 * the beginning.
 * MIDI files and tracker modules (MOD, S3M, XM) are turned into sound here, in JavaScript; see below.
 * Only Synchronet is needed to play.  An outside program (ffmpeg) is used only if the sysop asks for smaller
 * copies of big songs (music_kbps in settings.ini); see music_recode.
 *
 * Needs: a terminal with the audio APCs and libsndfile (SyncTERM).  MP3 needs libsndfile 1.1 or later.
 * Mouse reporting is used when the user has it (see mouse_start in univiewer_lib.js).
 *
 * Tab size is 4.
 */

var MUSIC_TYPES = ["mp3", "ogg", "oga", "opus", "wav", "flac", "aif", "aiff", "aifc", "au", "voc", "8svx", "svx",
	"mid", "midi", "kar", "rmi", "mod", "s3m", "xm"];
/* Biggest file that will be loaded.  The BBS keeps it in memory, and sending it takes a few times that much, so it
 * is limited to 64 MB or an eighth of the JavaScript heap, whichever is less. */
var MUSIC_MAX_BYTES = Math.min(64 * 1024 * 1024, (typeof js !== "undefined" && js.max_bytes > 0) ? Math.floor(js.max_bytes / 8) : 64 * 1024 * 1024);

/* ---------- small binary helpers (data is a binary string: one byte per character) ---------- */

function mu_le16(d, p) { return d.charCodeAt(p) | (d.charCodeAt(p + 1) << 8); }
function mu_le32(d, p) { return (d.charCodeAt(p) | (d.charCodeAt(p + 1) << 8) | (d.charCodeAt(p + 2) << 16)) + d.charCodeAt(p + 3) * 16777216; }
function mu_be32(d, p) { return d.charCodeAt(p) * 16777216 + ((d.charCodeAt(p + 1) << 16) | (d.charCodeAt(p + 2) << 8) | d.charCodeAt(p + 3)); }

/* Text from a tag (a string of UTF-8 bytes) made safe to print on the user's terminal */
/* The year in a tag's date ("1999", "1999-05-02", "19990502"), or "" */
function mu_year(s)
{
	var m = /(?:^|\D)((?:19|20)\d\d)(?:\D|$)|^((?:19|20)\d\d)/.exec(String(s));
	return m ? m[1] || m[2] : "";
}

function mu_display(s)
{
	var r = null;
	try {
		if (typeof utf8_decode == "function")
			r = utf8_decode(s);
	}
	catch (e) { r = null; }
	if (r === null || r === undefined)
		r = String(s).replace(/[\x80-\xff]/g, "?");
	return String(r).replace(/[\x00-\x1f\x7f]/g, " ").replace(/^\s+|\s+$/g, "");
}

function mu_utf8(cp)
{
	if (cp < 0x80)
		return String.fromCharCode(cp);
	if (cp < 0x800)
		return String.fromCharCode(0xc0 | (cp >> 6), 0x80 | (cp & 63));
	if (cp < 0x10000)
		return String.fromCharCode(0xe0 | (cp >> 12), 0x80 | ((cp >> 6) & 63), 0x80 | (cp & 63));
	return String.fromCharCode(0xf0 | (cp >> 18), 0x80 | ((cp >> 12) & 63), 0x80 | ((cp >> 6) & 63), 0x80 | (cp & 63));
}

/* A string in one of the ID3 text encodings -> UTF-8 bytes */
function mu_id3_text(s)
{
	if (!s.length)
		return "";
	var enc = s.charCodeAt(0), t = s.substr(1), out = "", i;
	if (enc == 1 || enc == 2) {
		var be = enc == 2;
		if (t.length >= 2 && t.charCodeAt(0) == 0xff && t.charCodeAt(1) == 0xfe) {
			be = false;
			t = t.substr(2);
		}
		else if (t.length >= 2 && t.charCodeAt(0) == 0xfe && t.charCodeAt(1) == 0xff) {
			be = true;
			t = t.substr(2);
		}
		for (i = 0; i + 1 < t.length; i += 2) {
			var cu = be ? (t.charCodeAt(i) << 8) | t.charCodeAt(i + 1) : (t.charCodeAt(i + 1) << 8) | t.charCodeAt(i);
			if (cu == 0)
				break;
			if (cu >= 0xd800 && cu < 0xdc00 && i + 3 < t.length) {
				var lo = be ? (t.charCodeAt(i + 2) << 8) | t.charCodeAt(i + 3) : (t.charCodeAt(i + 3) << 8) | t.charCodeAt(i + 2);
				cu = 0x10000 + ((cu - 0xd800) << 10) + (lo - 0xdc00);
				i += 2;
			}
			out += mu_utf8(cu);
		}
		return out;
	}
	var z = t.indexOf("\x00");
	if (z >= 0)
		t = t.substr(0, z);
	if (enc == 3)
		return t;
	for (i = 0; i < t.length; i++)		/* ISO-8859-1 */
		out += mu_utf8(t.charCodeAt(i));
	return out;
}

/* ---------- MP3 ---------- */

var MP3_BITRATES = {
	"1:1": [0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448],
	"1:2": [0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384],
	"1:3": [0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320],
	"2:1": [0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256],
	"2:2": [0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160],
	"2:3": [0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160]
};
var MP3_RATES = { 3: [44100, 48000, 32000], 2: [22050, 24000, 16000], 0: [11025, 12000, 8000] };

/* The frame header at p, or null.  ref (optional) is the first frame's header: later ones must match it. */
function mp3_header(d, p, ref)
{
	if (p + 4 > d.length)
		return null;
	var b0 = d.charCodeAt(p), b1 = d.charCodeAt(p + 1), b2 = d.charCodeAt(p + 2), b3 = d.charCodeAt(p + 3);
	if (b0 != 0xff || (b1 & 0xe0) != 0xe0)
		return null;
	var vv = (b1 >> 3) & 3, layer = 4 - ((b1 >> 1) & 3);		/* 1..3 */
	if (vv == 1 || layer == 4)
		return null;
	var bi = (b2 >> 4) & 15, si = (b2 >> 2) & 3, pad = (b2 >> 1) & 1;
	if (bi == 0 || bi == 15 || si == 3)
		return null;
	var table = MP3_BITRATES[(vv == 3 ? "1:" : "2:") + layer];
	var br = table[bi] * 1000, sr = MP3_RATES[vv][si];
	var len, spf;
	if (layer == 1) {
		len = (Math.floor(12 * br / sr) + pad) * 4;
		spf = 384;
	}
	else {
		spf = (layer == 3 && vv != 3) ? 576 : 1152;
		len = Math.floor((spf / 8) * br / sr) + pad;
	}
	if (ref && (ref.vv != vv || ref.layer != layer || ref.sr != sr))
		return null;
	return { vv: vv, layer: layer, br: br, sr: sr, len: len, spf: spf, mono: ((b3 >> 6) & 3) == 3 };
}

/* The picture inside a tag (an ID3 APIC/PIC frame body, or a FLAC picture block): JPEG or PNG bytes, or "" */
function mu_find_picture(body, from)
{
	var lim = Math.min(body.length, from + 400), i, jp = -1, pn = -1;
	for (i = from; i + 4 < lim; i++) {
		if (jp < 0 && body.charCodeAt(i) == 0xff && body.charCodeAt(i + 1) == 0xd8 && body.charCodeAt(i + 2) == 0xff)
			jp = i;
		if (pn < 0 && body.charCodeAt(i) == 0x89 && body.substr(i + 1, 3) == "PNG")
			pn = i;
	}
	var at = jp >= 0 && (pn < 0 || jp < pn) ? jp : pn;
	return at >= 0 && body.length - at <= 1572864 ? body.substr(at) : "";
}

function mp3_id3v2(d, tags)
{
	if (d.substr(0, 3) != "ID3" || d.length < 10)
		return 0;
	var ver = d.charCodeAt(3), flags = d.charCodeAt(5);
	var size = (d.charCodeAt(6) & 127) * 2097152 + (d.charCodeAt(7) & 127) * 16384 + (d.charCodeAt(8) & 127) * 128 + (d.charCodeAt(9) & 127);
	var end = 10 + size + ((flags & 0x10) ? 10 : 0);
	var p = 10;
	if (ver >= 3 && (flags & 0x40) && p + 4 <= d.length) {		/* extended header */
		var es = ver == 4 ? ((d.charCodeAt(p) & 127) * 2097152 + (d.charCodeAt(p + 1) & 127) * 16384 + (d.charCodeAt(p + 2) & 127) * 128 + (d.charCodeAt(p + 3) & 127)) : mu_be32(d, p) + 4;
		p += es;
	}
	var stop = Math.min(end, d.length), hl = ver == 2 ? 6 : 10, names = ver == 2 ?
		{ TT2: "title", TP1: "artist", TP2: "artist2", TAL: "album", TYE: "year" } :
		{ TIT2: "title", TPE1: "artist", TPE2: "artist2", TALB: "album", TYER: "year", TDRC: "year", TDRL: "year", TORY: "year", TDOR: "year" };
	while (p + hl <= stop) {
		var id = d.substr(p, ver == 2 ? 3 : 4), fs;
		if (!/^[A-Z0-9]{3,4}$/.test(id))
			break;
		if (ver == 2)
			fs = (d.charCodeAt(p + 3) << 16) | (d.charCodeAt(p + 4) << 8) | d.charCodeAt(p + 5);
		else if (ver == 4)
			fs = (d.charCodeAt(p + 4) & 127) * 2097152 + (d.charCodeAt(p + 5) & 127) * 16384 + (d.charCodeAt(p + 6) & 127) * 128 + (d.charCodeAt(p + 7) & 127);
		else
			fs = mu_be32(d, p + 4);
		if (fs < 0 || p + hl + fs > stop)
			break;
		if ((id == "APIC" || id == "PIC") && !tags.picture) {		/* the cover, if the file has one */
			var body = d.substr(p + hl, fs);
			tags.picture = mu_find_picture(body, 1);
		}
		else if (id == "TXXX" || id == "TXX") {		/* MusicBrainz's own ids, as Picard writes them */
			var flat = d.substr(p + hl, fs).replace(/\x00/g, "");
			var um = /[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}/.exec(flat);
			if (um && /MusicBrainz Album Id/i.test(flat) && !tags.mbid)
				tags.mbid = um[0].toLowerCase();
			else if (um && /MusicBrainz Release Group Id/i.test(flat) && !tags.mbgid)
				tags.mbgid = um[0].toLowerCase();
		}
		else if (names[id] && !tags[names[id]])
			tags[names[id]] = mu_display(mu_id3_text(d.substr(p + hl, fs)));
		p += hl + fs;
	}
	if (!tags.artist && tags.artist2)		/* the album's artist will do */
		tags.artist = tags.artist2;
	delete tags.artist2;
	if (tags.year)
		tags.year = mu_year(tags.year);
	return end;
}

/* Everything the player needs to know about an MP3 file: tags, length, and where every frame starts */
function mp3_probe(d)
{
	var info = { kind: "mp3", tags: {} };
	var start = mp3_id3v2(d, info.tags);
	var limit = d.length;
	if (d.length >= 128 && d.substr(d.length - 128, 3) == "TAG") {
		var v1 = function (a, l) { return mu_display(mu_id3_text("\x00" + d.substr(d.length - 128 + a, l))); };
		if (!info.tags.title)
			info.tags.title = v1(3, 30);
		if (!info.tags.artist)
			info.tags.artist = v1(33, 30);
		if (!info.tags.album)
			info.tags.album = v1(63, 30);
		if (!info.tags.year)
			info.tags.year = mu_year(v1(93, 4));
		limit -= 128;
	}
	var offs = [], p = start, ref = null, h, n = 0;
	/* find the first frame: it must be followed by another one */
	while (p + 4 <= limit && p - start < 262144) {
		h = mp3_header(d, p);
		if (h && p + h.len + 4 <= limit && mp3_header(d, p + h.len, h)) {
			ref = h;
			break;
		}
		p++;
	}
	if (!ref)
		throw "No MP3 audio found in this file";
	while (p + 4 <= limit) {
		h = mp3_header(d, p, ref);
		if (!h || p + h.len > limit) {
			/* damaged or non-audio data: look for the next good frame, or stop */
			var q = p + 1, found = false;
			for (; q + 4 <= limit && q - p < 65536; q++) {
				var h2 = mp3_header(d, q, ref);
				if (h2 && q + h2.len + 4 <= limit && mp3_header(d, q + h2.len, ref)) {
					found = true;
					break;
				}
			}
			if (!found)
				break;
			p = q;
			continue;
		}
		if (n == 0) {
			/* a Xing/Info frame is a header, not sound */
			var chunk = d.substr(p + 4, 40);
			if (/Xing|Info/.test(chunk)) {
				p += h.len;
				n++;
				continue;
			}
		}
		offs.push(p);
		p += h.len;
		n++;
	}
	if (!offs.length)
		throw "No MP3 audio found in this file";
	info.sr = ref.sr;
	info.spf = ref.spf;
	info.channels = ref.mono ? 1 : 2;
	info.duration = offs.length * ref.spf / ref.sr;
	info.audio_bytes = limit - offs[0];
	info.bitrate = Math.round(info.audio_bytes * 8 / info.duration);
	info.label = "MP3";
	return info;
}

/* ---------- WAV ---------- */

function wav_probe(d)
{
	if (d.substr(0, 4) != "RIFF" || d.substr(8, 4) != "WAVE")
		throw "Not a WAV file";
	var p = 12, fmt = null, data = null, tags = {};
	while (p + 8 <= d.length) {
		var id = d.substr(p, 4), sz = mu_le32(d, p + 4);
		if (id == "fmt ")
			fmt = { off: p, size: sz, tag: mu_le16(d, p + 8), channels: mu_le16(d, p + 10), rate: mu_le32(d, p + 12),
				byterate: mu_le32(d, p + 16), align: mu_le16(d, p + 20), bits: mu_le16(d, p + 22) };
		else if (id == "data" && !data)
			data = { off: p + 8, size: Math.min(sz, d.length - (p + 8)) };
		else if (id == "LIST" && d.substr(p + 8, 4) == "INFO") {		/* the tags */
			for (var q = p + 12; q + 8 <= Math.min(p + 8 + sz, d.length); ) {
				var tl = mu_le32(d, q + 4), key = d.substr(q, 4);
				var val = mu_display(d.substr(q + 8, tl).replace(/\0[\s\S]*$/, ""));
				var tk = { INAM: "title", IART: "artist", IPRD: "album" }[key];
				if (tk && val && !tags[tk])
					tags[tk] = val;
				else if (key == "ICRD" && val && !tags.year)
					tags.year = mu_year(val);
				q += 8 + tl + (tl & 1);
			}
		}
		if (p + 8 + sz > d.length + 8 || sz > d.length)
			break;
		p += 8 + sz + (sz & 1);
	}
	if (!fmt || !data || !fmt.byterate || !fmt.align)
		throw "Unusable WAV file";
	return { kind: "wav", tags: tags, fmt: fmt, data: data, sr: fmt.rate, channels: fmt.channels,
		duration: data.size / fmt.byterate, bitrate: fmt.byterate * 8, label: "WAV" };
}

/* ---------- Ogg (Vorbis and Opus) ---------- */

function ogg_comments(body, off, info)
{
	var p = off;
	if (p + 4 > body.length)
		return;
	var vl = mu_le32(body, p);
	p += 4 + vl;
	if (p + 4 > body.length)
		return;
	var count = mu_le32(body, p);
	p += 4;
	for (var i = 0; i < count && p + 4 <= body.length; i++) {
		var l = mu_le32(body, p);
		p += 4;
		if (p + l > body.length)
			break;
		var m = /^([^=]+)=([\s\S]*)$/.exec(body.substr(p, l));
		p += l;
		if (m) {
			var k = m[1].toLowerCase();
			if ((k == "title" || k == "artist" || k == "album") && !info.tags[k])
				info.tags[k] = mu_display(m[2]);
			else if (k == "metadata_block_picture" && !info.tags.picture && typeof base64_decode == "function") {		/* Ogg, Opus */
				var pb = base64_decode(m[2]);
				if (pb && pb.length > 40 && pb.length < 1600000)
					info.tags.picture = mu_find_picture(pb, 8 + mu_be32(pb, 4));
			}
			else if (k == "musicbrainz_albumid" && !info.tags.mbid)
				info.tags.mbid = mu_display(m[2]).toLowerCase();
			else if (k == "musicbrainz_releasegroupid" && !info.tags.mbgid)
				info.tags.mbgid = mu_display(m[2]).toLowerCase();
			else if (k == "albumartist" && !info.tags.artist2)
				info.tags.artist2 = mu_display(m[2]);
			else if ((k == "date" || k == "year") && !info.tags.year)
				info.tags.year = mu_year(mu_display(m[2]));
		}
	}
}

function ogg_probe(d)
{
	var pages = [], p = 0, serial = null;
	while (p + 27 <= d.length && d.substr(p, 4) == "OggS") {
		var nseg = d.charCodeAt(p + 26);
		if (p + 27 + nseg > d.length)
			break;
		var body = 0;
		for (var i = 0; i < nseg; i++)
			body += d.charCodeAt(p + 27 + i);
		var len = 27 + nseg + body;
		if (p + len > d.length)
			break;
		var lo = mu_le32(d, p + 6), hi = mu_le32(d, p + 10);
		var gran = (hi == 4294967295 && lo == 4294967295) ? -1 : hi * 4294967296 + lo;
		var ser = mu_le32(d, p + 14);
		if (serial === null)
			serial = ser;
		else if (ser != serial)
			break;			/* a second stream: only the first is used */
		pages.push({ off: p, len: len, gran: gran, seq: mu_le32(d, p + 18), flags: d.charCodeAt(p + 5), body: p + 27 + nseg });
		p += len;
	}
	if (pages.length < 3)
		throw "Not a usable Ogg file";
	var first = d.substr(pages[0].body, 19);
	var info = { kind: "ogg", tags: {}, serial: serial };
	if (first.substr(0, 7) == "\x01vorbis") {
		info.codec = "vorbis";
		info.channels = first.charCodeAt(11);
		info.sr = mu_le32(first, 12);
		info.bitrate = mu_le32(first, 20);
		info.label = "Ogg Vorbis";
		info.preskip = 0;
		info.grate = info.sr;
	}
	else if (first.substr(0, 8) == "OpusHead") {
		info.codec = "opus";
		info.channels = first.charCodeAt(9);
		info.preskip = mu_le16(first, 10);
		info.sr = 48000;
		info.grate = 48000;
		info.label = "Opus";
	}
	else
		throw "This Ogg file is not Vorbis or Opus";
	var nh = 0;
	while (nh < pages.length && pages[nh].gran <= 0)
		nh++;
	if (nh < 2 || nh >= pages.length)
		throw "Not a usable Ogg file";
	info.nh = nh;
	var cbody = d.substr(pages[1].body, pages[1].off + pages[1].len - pages[1].body);
	if (info.codec == "vorbis" && cbody.substr(0, 7) == "\x03vorbis")
		ogg_comments(cbody, 7, info);
	else if (info.codec == "opus" && cbody.substr(0, 8) == "OpusTags")
		ogg_comments(cbody, 8, info);
	var lastg = 0;
	for (var k = pages.length - 1; k >= nh; k--) {
		if (pages[k].gran > 0) {
			lastg = pages[k].gran;
			break;
		}
	}
	info.duration = Math.max(0, (lastg - info.preskip) / info.grate);
	if (!info.duration)
		throw "Not a usable Ogg file";
	if (!info.bitrate)
		info.bitrate = Math.round((d.length - pages[nh].off) * 8 / info.duration);
	return info;
}

/* ---------- FLAC ---------- */

function flac_probe(d)
{
	var p = 0;
	if (d.substr(0, 3) == "ID3" && d.length > 10)		/* a tag in front of the stream */
		p = 10 + (((d.charCodeAt(6) & 0x7f) << 21) | ((d.charCodeAt(7) & 0x7f) << 14) | ((d.charCodeAt(8) & 0x7f) << 7) | (d.charCodeAt(9) & 0x7f));
	if (d.substr(p, 4) != "fLaC")
		throw "Not a FLAC file";
	var info = { kind: "flac", tags: {}, label: "FLAC" }, si = false;
	p += 4;
	while (p + 4 <= d.length) {
		var h = d.charCodeAt(p), type = h & 0x7f, len = (d.charCodeAt(p + 1) << 16) | (d.charCodeAt(p + 2) << 8) | d.charCodeAt(p + 3);
		var b = p + 4;
		if (b + len > d.length)
			break;
		if (type == 0 && len >= 34) {		/* STREAMINFO */
			info.sr = (d.charCodeAt(b + 10) << 12) | (d.charCodeAt(b + 11) << 4) | (d.charCodeAt(b + 12) >> 4);
			info.channels = ((d.charCodeAt(b + 12) >> 1) & 7) + 1;
			var bits = (((d.charCodeAt(b + 12) & 1) << 4) | (d.charCodeAt(b + 13) >> 4)) + 1;
			var total = (d.charCodeAt(b + 13) & 15) * 4294967296 + mu_be32(d, b + 14);
			info.duration = info.sr ? total / info.sr : 0;
			info.fmt = [23, bits <= 8 ? 1 : bits <= 16 ? 2 : bits <= 24 ? 3 : null];
			si = true;
		}
		else if (type == 4)			/* VORBIS_COMMENT: the same layout as in Ogg */
			ogg_comments(d.substr(b, len), 0, info);
		else if (type == 6 && !info.tags.picture && len < 1600000) {		/* PICTURE: the cover, if the file has one */
			var ml = mu_be32(d, b + 4);
			if (ml < 200)
				info.tags.picture = mu_find_picture(d.substr(b, len), 8 + ml);
		}
		p = b + len;
		if (h & 0x80)
			break;
	}
	if (!si || !(info.duration > 0))
		throw "Unusable FLAC file (no length in its header)";
	info.bitrate = Math.round((d.length - p) * 8 / info.duration);
	return info;
}

/* ---------- AIFF / AIFF-C ---------- */

function aiff_probe(d)
{
	var form = d.substr(8, 4);
	if (d.substr(0, 4) != "FORM" || (form != "AIFF" && form != "AIFC"))
		throw "Not an AIFF file";
	var info = { kind: "aiff", tags: {}, label: form == "AIFC" ? "AIFF-C" : "AIFF" }, p = 12, comm = false;
	while (p + 8 <= d.length) {
		var id = d.substr(p, 4), sz = mu_be32(d, p + 4), b = p + 8;
		if (id == "COMM" && sz >= 18) {
			info.channels = (d.charCodeAt(b) << 8) | d.charCodeAt(b + 1);
			var frames = mu_be32(d, b + 2), bits = (d.charCodeAt(b + 6) << 8) | d.charCodeAt(b + 7);
			var ex = ((d.charCodeAt(b + 8) & 0x7f) << 8) | d.charCodeAt(b + 9);
			info.sr = Math.round((mu_be32(d, b + 10) * 4294967296 + mu_be32(d, b + 14)) * Math.pow(2, ex - 16383 - 63));
			var sub = bits <= 8 ? 1 : bits <= 16 ? 2 : bits <= 24 ? 3 : bits <= 32 ? 4 : null;
			if (form == "AIFC") {
				var comp = sz >= 22 ? d.substr(b + 18, 4) : "NONE";
				sub = comp == "NONE" ? sub : comp == "fl32" || comp == "FL32" ? 6 : comp == "fl64" || comp == "FL64" ? 7
					: comp == "ulaw" ? 0x10 : comp == "alaw" ? 0x11 : null;		/* others: don't second-guess the terminal */
			}
			info.fmt = [2, sub];
			info.duration = info.sr ? frames / info.sr : 0;
			info.bitrate = info.sr * info.channels * bits;
			comm = true;
		}
		else if ((id == "NAME" || id == "AUTH") && sz < 4096) {
			var t = mu_display(d.substr(b, sz).replace(/\0+$/, ""));
			if (t)
				info.tags[id == "NAME" ? "title" : "artist"] = t;
		}
		p = b + sz + (sz & 1);
	}
	if (!comm || !(info.duration > 0))
		throw "Unusable AIFF file";
	return info;
}

/* ---------- AU (Sun/NeXT) ---------- */

function au_probe(d)
{
	if (d.substr(0, 4) != ".snd" || d.length < 24)
		throw "Not an AU file";
	var off = mu_be32(d, 4), size = mu_be32(d, 8), enc = mu_be32(d, 12), sr = mu_be32(d, 16), ch = mu_be32(d, 20);
	var bytes = { 1: 1, 2: 1, 3: 2, 4: 3, 5: 4, 6: 4, 7: 8, 27: 1 }[enc];
	var subs = { 1: 0x10, 2: 1, 3: 2, 4: 3, 5: 4, 6: 6, 7: 7, 27: 0x11 };
	if (!bytes)
		throw "This AU file's encoding is not supported";
	if (!sr || !ch || off < 24)
		throw "Unusable AU file";
	if (size == 0xffffffff || off + size > d.length)
		size = d.length - off;
	var info = { kind: "au", tags: {}, label: "AU", sr: sr, channels: ch, fmt: [3, subs[enc]],
		duration: size / (sr * ch * bytes), bitrate: sr * ch * bytes * 8 };
	if (!(info.duration > 0))
		throw "Unusable AU file";
	return info;
}

/* ---------- MIDI and tracker modules (MOD, S3M, XM): the BBS makes the sound ---------- */

/*
 * SyncTERM plays sound files, not MIDI or modules, so the BBS makes the sound itself, in JavaScript: 16-bit mono,
 * sent as an IMA ADPCM WAV file (a quarter of the size of a plain one).  MIDI has no instruments of its own, so each
 * General MIDI family is a simple waveform with its own attack and decay, and the drums are noise and tones: it sounds
 * like a small synthesizer.  A module brings its samples with it and sounds as it should.  Impulse Tracker (.it) files
 * and the old 15-instrument MODs are not played.  What the file is, is told from its contents, not its name: a text
 * file called something.mod is left alone.
 */

var MU_RATE = 22050;
var MU_MAX_SECONDS = 600;		/* a longer song is cut off here */
/* A terminal that can play MIDI files and modules itself (SyncTERM 2.0 and later) is sent the file as it is, and the
 * sound is not made here.  music_native=no in settings.ini turns that off. */
var MUSIC_NATIVE = true;
var MU_SYNTH_VERSION = "2";		/* change it to make every cached song be made again */
var MU_SYNTH_TYPES = ["mid", "midi", "kar", "rmi", "mod", "s3m", "xm"];

/* "midi", "mod", "s3m", "xm" or null, from the start of the file (1084 bytes are enough) */
function mu_synth_kind(d)
{
	if (d.substr(0, 4) == "MThd" || (d.substr(0, 4) == "RIFF" && d.substr(8, 4) == "RMID"))
		return "midi";
	if (d.substr(0, 17) == "Extended Module: ")
		return "xm";
	if (d.substr(44, 4) == "SCRM")
		return "s3m";
	if (mu_mod_channels(d.substr(1080, 4)))
		return "mod";
	return null;
}

/* A timing log, for finding out where a slow start goes: it is written to .cache/music/trace.log when a file named
 * trace.on is in that directory, and not otherwise. */
var MU_TRACE = null, MU_T0 = 0;
function mu_trace(msg)
{
	if (MU_TRACE === null) {
		var dir = (typeof BASE_DIR !== "undefined" ? BASE_DIR : backslash(js.exec_dir)) + ".cache/music/";
		MU_TRACE = file_exists(dir + "trace.on") ? dir + "trace.log" : "";
	}
	if (!MU_TRACE)
		return;
	if (!MU_T0)
		MU_T0 = system.timer;
	var f = new File(MU_TRACE);
	if (f.open("a")) {
		f.writeln((system.timer - MU_T0).toFixed(2) + "  " + msg);
		f.close();
	}
}

/* Does the terminal say it has a feature (SyncTERM:Q;midi is feature 102, module 103)?  Asked twice at most. */
function mu_feature(cterm, name, id)
{
	var re = new RegExp("\\x1b\\[=7;" + id + ";([01])n");
	for (var tries = 0; tries < 2; tries++) {
		var m = String(cterm.query_fb("\x1b_SyncTERM:Q;" + name + "\x1b\\", "n")).match(re);
		if (m)
			return m[1] == "1";
	}
	return false;
}

/* What the player shows for a song that the terminal plays itself: the title and, for MIDI, how long it is (the
 * length of a module isn't known without playing it).  Null when the file can't be read at all. */
function mu_native_info(d, kind)
{
	var title = "", seconds = 0, words = null, artist = "";
	if (kind == "midi") {
		try {
			var song = mu_midi_parse(d);
			title = song.title || "";
			if (song.events.length)
				seconds = song.events[song.events.length - 1].time;
			words = mu_lyrics(song);
			if (words && words.title) {
				title = words.title;
				artist = words.artist;
			}
		}
		catch (e) {
			return null;
		}
	}
	else
		title = kind == "mod" ? d.substr(0, 20) : kind == "s3m" ? d.substr(0, 28) : d.substr(17, 20);
	title = mu_name(String(title)).replace(/[\x00-\x1f]/g, " ").replace(/^\s+|\s+$/g, "").replace(/[\x80-\uffff]/g, "?");
	var tags = title ? { title: title } : {};
	if (artist)
		tags.artist = mu_name(artist);
	return { kind: "native", nkind: kind == "midi" ? "midi" : "module", tags: tags, native: true, lyrics: words ? words.lines : null,
		sr: 0, channels: 0, bitrate: 0, duration: Math.max(0, seconds),
		label: (kind == "midi" ? "MIDI" : kind.toUpperCase() + " module") + " (played by your terminal)" };
}

/* Is this a file the music player can play?  For the extensions that other kinds of file use too, look inside. */
function music_playable(path, name)
{
	var ext = mu_ext(name || path);
	if (MUSIC_TYPES.indexOf(ext) < 0)
		return false;
	if (MU_SYNTH_TYPES.indexOf(ext) < 0)
		return true;
	var f = new File(path);
	if (!f.open("rb"))
		return false;
	var head = f.read(1084);
	f.close();
	return !!head && mu_synth_kind(head) !== null;
}

/* Collects the samples as they are made, turning the volume down at once when they would clip and letting it come
 * back slowly, and hands back the finished WAV file */
function mu_sink(level)
{
	var gain = level, chunks = [], pcm = [];
	return {
		count: 0,
		add: function (mix, n) {
			var peak = 0, k;
			for (k = 0; k < n; k++) {
				if (mix[k] > peak)
					peak = mix[k];
				else if (-mix[k] > peak)
					peak = -mix[k];
			}
			if (peak * gain > 30000)
				gain = 30000 / peak;
			else
				gain += (level - gain) * 0.005;
			for (k = 0; k < n; k++) {
				pcm.push((mix[k] * gain) | 0);
				if (pcm.length == 8192) {
					chunks.push(pcm);
					pcm = [];
				}
			}
			this.count += n;
		},
		wav: function () {
			chunks.push(pcm);
			/* a quiet song is brought up to full volume (by at most eight times) */
			var top = 0, i, k;
			for (i = 0; i < chunks.length; i++) {
				for (k = 0; k < chunks[i].length; k++)
					top = Math.max(top, chunks[i][k], -chunks[i][k]);
			}
			var up = top > 0 ? Math.min(8, 30000 / top) : 1;
			if (up > 1.05) {
				for (i = 0; i < chunks.length; i++) {
					for (k = 0; k < chunks[i].length; k++)
						chunks[i][k] = (chunks[i][k] * up) | 0;
				}
			}
			return mu_adpcm_wav(chunks, this.count);
		}
	};
}

var MU_ADPCM_STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
	107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
	1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
	7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767];
var MU_ADPCM_INDEX = [-1, -1, -1, -1, 2, 4, 6, 8];

function mu_le(n, size)
{
	var out = "";
	for (var b = 0; b < size; b++) {
		out += String.fromCharCode(n & 255);
		n = Math.floor(n / 256);
	}
	return out;
}

/* chunks: arrays of 16-bit samples (8192 each but the last), count samples in all */
function mu_adpcm_wav(chunks, count)
{
	var align = 512, per = (align - 4) * 2 + 1;
	var out = [], bytes = [], index = 0, pos = 0;
	var sample = function (i) {
		return i < count ? chunks[i >> 13][i & 8191] : 0;
	};
	var blocks = Math.max(1, Math.ceil(count / per));
	for (var b = 0; b < blocks; b++) {
		var pred = sample(pos++);
		bytes.push(pred & 255, (pred >> 8) & 255, index, 0);
		var low = -1;
		for (var i = 1; i < per; i++) {
			var diff = sample(pos++) - pred, step = MU_ADPCM_STEPS[index], code = 0, delta = step >> 3;
			if (diff < 0) {
				code = 8;
				diff = -diff;
			}
			if (diff >= step) {
				code |= 4;
				diff -= step;
				delta += step;
			}
			if (diff >= step >> 1) {
				code |= 2;
				diff -= step >> 1;
				delta += step >> 1;
			}
			if (diff >= step >> 2) {
				code |= 1;
				delta += step >> 2;
			}
			pred += code & 8 ? -delta : delta;
			if (pred > 32767)
				pred = 32767;
			else if (pred < -32768)
				pred = -32768;
			index += MU_ADPCM_INDEX[code & 7];
			if (index < 0)
				index = 0;
			else if (index > 88)
				index = 88;
			if (low < 0)
				low = code;
			else {
				bytes.push(low | (code << 4));
				low = -1;
			}
		}
		if (bytes.length >= 8192) {
			out.push(String.fromCharCode.apply(String, bytes));
			bytes = [];
		}
	}
	out.push(String.fromCharCode.apply(String, bytes));
	var data = out.join("");
	return "RIFF" + mu_le(52 + data.length, 4) + "WAVEfmt " + mu_le(20, 4) + mu_le(0x11, 2) + mu_le(1, 2) + mu_le(MU_RATE, 4)
		+ mu_le(Math.round(MU_RATE * align / per), 4) + mu_le(align, 2) + mu_le(4, 2) + mu_le(2, 2) + mu_le(per, 2)
		+ "fact" + mu_le(4, 4) + mu_le(blocks * per, 4) + "data" + mu_le(data.length, 4) + data;
}

/* ----- MIDI ----- */

var MU_MIDI_BLOCK = 256;		/* samples between changes of notes and volumes (12 ms) */
var MU_MIDI_VOICES = 32;
var MU_TABLE = 2048;
var mu_tables = {}, mu_noise = null, mu_hiss = null;

/* Returns { events: [{ time (seconds), status, a, b }] in time order, title } */
function mu_midi_parse(d)
{
	var base = 0;
	if (d.substr(0, 4) == "RIFF")
		base = d.indexOf("MThd");
	if (base < 0 || d.substr(base, 4) != "MThd" || d.length < base + 14)
		throw "Not a MIDI file";
	var be16 = function (p) { return (d.charCodeAt(p) << 8) | d.charCodeAt(p + 1); };
	var division = be16(base + 12), tracks = be16(base + 10);
	var p = base + 8 + mu_be32(d, base + 4);
	var events = [], title = "", order = 0, texts = [], names = {};
	var varlen = function () {
		var v = 0, c, n = 0;
		do {
			c = d.charCodeAt(p++) || 0;
			v = v * 128 + (c & 127);
		} while (c & 128 && ++n < 4);
		return v;
	};
	for (var t = 0; t < tracks && p + 8 <= d.length; t++) {
		var type = d.substr(p, 4), end = Math.min(d.length, p + 8 + mu_be32(d, p + 4));
		p += 8;
		if (type != "MTrk") {
			p = end;
			t--;
			continue;
		}
		var tick = 0, running = 0;
		while (p < end) {
			tick += varlen();
			var status = d.charCodeAt(p);
			if (status & 128)
				p++;
			else
				status = running;
			if (status == 0xff) {
				var meta = d.charCodeAt(p++), len = varlen();
				if (meta == 0x51 && len == 3)
					events.push({ tick: tick, order: order++, status: 0xff, a: d.charCodeAt(p) * 65536 + be16(p + 1), b: 0 });
				else if (meta == 0x03) {
					names[t] = d.substr(p, Math.min(len, 100));
					if (t == 0 && !title)
						title = d.substr(p, Math.min(len, 200));
				}
				else if ((meta == 0x01 || meta == 0x05) && texts.length < 20000)		/* text and lyrics: karaoke */
					texts.push({ tick: tick, i: texts.length, meta: meta, track: t, text: d.substr(p, Math.min(len, 100)), time: 0 });
				p += len;
				if (meta == 0x2f)
					break;
			}
			else if (status == 0xf0 || status == 0xf7) {
				var sysex = varlen();		/* not p += varlen(): that adds to the old p, before varlen() moved it */
				p += sysex;
			}
			else if (status >= 0x80 && status < 0xf0) {
				running = status;
				var kind = status & 0xf0;
				var a = d.charCodeAt(p++) & 127;
				var b = kind == 0xc0 || kind == 0xd0 ? 0 : d.charCodeAt(p++) & 127;
				if (kind == 0x80 || kind == 0x90 || kind == 0xb0 || kind == 0xc0 || kind == 0xe0) {
					events.push({ tick: tick, order: order++, status: status, a: a, b: b });
					if (events.length > 300000)
						throw "This MIDI file has too many events";
				}
			}
			else
				break;		/* not something a file can hold: give up on this track */
		}
		p = end;
	}
	events.sort(function (x, y) { return x.tick - y.tick || x.order - y.order; });
	/* ticks -> seconds, following the tempo changes */
	var smpte = division & 0x8000;
	var per_tick = smpte ? 1 / ((256 - (division >> 8)) * (division & 255) || 1) : 0.5 / (division || 96);
	var last = 0, now = 0, ti = 0;
	texts.sort(function (x, y) { return x.tick - y.tick || x.i - y.i; });
	for (var i = 0; i < events.length; i++) {
		var e = events[i];
		for (; ti < texts.length && texts[ti].tick <= e.tick; ti++)
			texts[ti].time = now + (texts[ti].tick - last) * per_tick;
		now += (e.tick - last) * per_tick;
		last = e.tick;
		e.time = now;
		if (e.status == 0xff && !smpte)
			per_tick = e.a / 1000000 / (division || 96);
	}
	for (; ti < texts.length; ti++)
		texts[ti].time = now + (texts[ti].tick - last) * per_tick;
	return { events: events, title: title, texts: texts, names: names };
}

/* The karaoke words of a MIDI file, or null.  They are Lyric events or, in .kar files, Text events in the track named
 * Words; "/" and "\" at the start of a syllable begin a new line (or paragraph).  Gives { lines, title, artist }
 * where lines is a list of { t, parts: [{ t, text }] }, the time being when it is sung. */
function mu_lyrics(song)
{
	var texts = song.texts, i, m, use = [], tags = [];
	for (i = 0; i < texts.length; i++) {
		m = texts[i];
		if (m.meta == 1 && m.text.substr(0, 2) == "@T")
			tags.push(m.text.substr(2).replace(/[\x00-\x1f]/g, " ").replace(/^\s+|\s+$/g, "").replace(/[\x80-\uffff]/g, "?"));
	}
	var lyric = texts.filter(function (x) { return x.meta == 5; });
	if (lyric.length >= 4)
		use = lyric;
	else {
		var count = {}, best = -1, plain = texts.filter(function (x) { return x.meta == 1 && x.text.charAt(0) != "@"; });
		for (i = 0; i < plain.length; i++) {
			var tk = plain[i].track;
			count[tk] = (count[tk] || 0) + (/^words$/i.test(song.names[tk] || "") ? 1000 : 1);
			if (best < 0 || count[tk] > count[best])
				best = tk;
		}
		if (best >= 0 && count[best] >= 4)
			use = plain.filter(function (x) { return x.track == best; });
	}
	var out = { lines: null, title: tags[0] || "", artist: tags[1] || "" };
	if (use.length < 4)
		return out.title || out.artist ? out : null;
	var lines = [], cur = null, pending = true, len = 0;
	for (i = 0; i < use.length && i < 8000; i++) {
		var raw = use[i].text, tx = raw, brk = pending, after = false;
		if (raw.charAt(0) == "\\" || raw.charAt(0) == "/") {		/* a new line (or paragraph) before this syllable */
			brk = true;
			tx = raw.substr(1);
		}
		if (/[\r\n]/.test(tx)) {
			brk = brk || /^[\r\n]/.test(tx);
			after = /[\r\n]\s*$/.test(tx);
			tx = tx.replace(/[\r\n]+/g, "");
		}
		tx = tx.replace(/[\x00-\x1f]/g, " ").replace(/[\x80-\uffff]/g, "?");
		pending = after;
		if (!tx.length) {
			if (brk)
				pending = true;
			continue;
		}
		if (!cur || brk || (len >= 38 && tx.charAt(0) == " ") || len >= 70) {
			cur = { t: use[i].time, parts: [] };
			lines.push(cur);
			len = 0;
			tx = tx.replace(/^\s+/, "");
		}
		cur.parts.push({ t: use[i].time, text: tx });
		len += tx.length;
	}
	out.lines = lines.length >= 2 ? lines : null;
	return out.lines || out.title || out.artist ? out : null;
}

/* A waveform made of the harmonics given, without the ones too high for the pitch */
function mu_wave(harm, max)
{
	var n = Math.max(1, Math.min(harm.length, max));
	var key = harm.join(",") + ":" + n;
	if (mu_tables[key])
		return mu_tables[key];
	var tab = [], peak = 0, i, h;
	for (i = 0; i < MU_TABLE; i++) {
		var v = 0;
		for (h = 0; h < n; h++) {
			if (harm[h])
				v += harm[h] * Math.sin((h + 1) * i * 2 * Math.PI / MU_TABLE);
		}
		tab.push(v);
		peak = Math.max(peak, Math.abs(v));
	}
	for (i = 0; i < MU_TABLE; i++)
		tab[i] /= peak || 1;
	return (mu_tables[key] = tab);
}

function mu_make_noise()
{
	if (mu_noise)
		return;
	mu_noise = [];
	mu_hiss = [];
	var seed = 12345, prev = 0;
	for (var i = 0; i < 16384; i++) {
		seed = (seed * 75 + 74) % 65537;
		var v = seed / 32768 - 1;
		mu_noise.push(v);
		mu_hiss.push((v - prev) / 2);		/* the high part of it, for cymbals */
		prev = v;
	}
}

/* h: harmonics; a: attack (s); d: time constant of the decay (s); s: level it decays to; r: release (s); v: loudness.
 * One for each General MIDI family of eight instruments. */
var MU_SOUNDS = [
	{ h: [1, 0.5, 0.25, 0.12, 0.08, 0.05], a: 0.005, d: 0.9, s: 0, r: 0.15, v: 1.0 },		/* piano */
	{ h: [1, 0, 0.3, 0, 0.1], a: 0.002, d: 0.5, s: 0, r: 0.3, v: 0.9 },						/* chromatic percussion */
	{ h: [1, 0.8, 0.6, 0, 0.4, 0, 0.2], a: 0.01, d: 1, s: 1, r: 0.05, v: 0.55 },			/* organ */
	{ h: [1, 0.6, 0.4, 0.25, 0.15, 0.1], a: 0.003, d: 0.7, s: 0, r: 0.12, v: 0.85 },		/* guitar */
	{ h: [1, 0.7, 0.35, 0.2], a: 0.005, d: 0.8, s: 0.35, r: 0.08, v: 1.0 },					/* bass */
	{ h: [1, 0.5, 0.33, 0.25, 0.2, 0.16, 0.14], a: 0.1, d: 0.5, s: 0.85, r: 0.2, v: 0.6 },	/* strings */
	{ h: [1, 0.5, 0.33, 0.25, 0.2, 0.16], a: 0.14, d: 0.5, s: 0.85, r: 0.3, v: 0.55 },		/* ensemble */
	{ h: [1, 0.8, 0.65, 0.5, 0.35, 0.25, 0.15], a: 0.04, d: 0.3, s: 0.75, r: 0.1, v: 0.6 },	/* brass */
	{ h: [1, 0.1, 0.7, 0.1, 0.45, 0.1, 0.25], a: 0.03, d: 0.3, s: 0.85, r: 0.08, v: 0.6 },	/* reed */
	{ h: [1, 0.15, 0.06], a: 0.05, d: 0.3, s: 0.9, r: 0.1, v: 0.8 },						/* pipe */
	{ h: [1, 0, 0.33, 0, 0.2, 0, 0.14, 0, 0.11], a: 0.005, d: 0.3, s: 0.7, r: 0.08, v: 0.5 },	/* synth lead */
	{ h: [1, 0.4, 0.2, 0.1], a: 0.3, d: 0.8, s: 0.8, r: 0.5, v: 0.55 },						/* synth pad */
	{ h: [1, 0.3, 0.2], a: 0.2, d: 0.8, s: 0.6, r: 0.4, v: 0.4 },							/* synth effects */
	{ h: [1, 0.6, 0.4, 0.3, 0.2], a: 0.003, d: 0.5, s: 0, r: 0.2, v: 0.8 },					/* ethnic */
	{ h: [1, 0.2, 0.4, 0.1], a: 0.002, d: 0.2, s: 0, r: 0.15, v: 0.8 },						/* percussive */
	{ h: [1], a: 0.05, d: 0.3, s: 0, r: 0.2, v: 0.25 }										/* sound effects */
];

/* A note starting: a voice to mix */
function mu_midi_voice(ch, note, vel, program)
{
	var block = MU_MIDI_BLOCK / MU_RATE;
	var v = { ch: ch, note: note, amp: vel * vel / 16129, env: 0, age: 0, ph: 0, held: true, sustained: false, drum: false };
	if (ch == 9) {
		var tone = 0, drop = 1, d = 0.08, tab = mu_noise, level = 0.5, mix = 0;
		if (note == 35 || note == 36) { tone = 110; drop = 0.90; d = 0.18; level = 1.3; tab = null; }
		else if (note == 38 || note == 40) { tone = 190; drop = 0.98; d = 0.11; level = 0.7; mix = 0.5; }
		else if (note == 39) { d = 0.1; level = 0.55; }
		else if (note == 37) { tone = 800; d = 0.03; level = 0.5; tab = null; }
		else if (note == 42 || note == 44) { tab = mu_hiss; d = 0.035; level = 0.6; }
		else if (note == 46) { tab = mu_hiss; d = 0.22; level = 0.55; }
		else if (note == 51 || note == 53 || note == 59) { tab = mu_hiss; d = 0.35; level = 0.4; }
		else if (note == 49 || note == 52 || note == 55 || note == 57) { tab = mu_hiss; d = 0.7; level = 0.6; }
		else if (note >= 41 && note <= 50) { tone = 80 + (note - 41) * 18; drop = 0.985; d = 0.22; level = 0.9; tab = null; }
		else if (note >= 60 && note <= 68) { tone = 180 + (note - 60) * 25; d = 0.1; level = 0.6; tab = null; }
		else if (note >= 75) { tone = 1200 + (note - 75) * 150; d = 0.08; level = 0.3; tab = null; }
		v.drum = true;
		v.tone = tone;
		v.drop = drop;
		v.noise = tab;
		v.mix = mix;
		v.amp *= level;
		v.decay = Math.exp(-block / d);
		v.env = 1;
		v.sine = mu_wave([1], 1);
		v.np = (note * 977) % 16384;
		return v;
	}
	var s = MU_SOUNDS[program >> 3];
	v.sound = s;
	v.freq = 440 * Math.pow(2, (note - 69) / 12);
	v.tab = mu_wave(program == 81 ? [1, 0.5, 0.33, 0.25, 0.2, 0.17, 0.14, 0.12] : s.h, Math.floor(9000 / v.freq));
	v.amp *= s.v;
	v.attack = Math.min(1, block / s.a);
	v.decay = Math.exp(-block / s.d);
	v.release = Math.exp(-block / (s.r / 3));
	v.attacking = true;
	return v;
}

/* data: the file.  progress(fraction) is called now and then.  Returns { wav, seconds, title, label } */
function mu_midi_render(data, max_seconds, progress)
{
	var song = mu_midi_parse(data), events = song.events, BLOCK = MU_MIDI_BLOCK, i, k, v;
	var notes = 0;
	for (i = 0; i < events.length; i++) {
		if ((events[i].status & 0xf0) == 0x90 && events[i].b)
			notes++;
	}
	if (!notes)
		throw "This MIDI file has no notes";
	mu_make_noise();
	var chans = [];
	for (i = 0; i < 16; i++)
		chans.push({ program: 0, volume: 100, expr: 127, bend: 0, range: 2, sustain: false, rpn: -1 });
	var voices = [], next = 0, sink = mu_sink(7000), mix = [];
	var max = max_seconds * MU_RATE, total = Math.min(max_seconds, events[events.length - 1].time + 1) * MU_RATE, blocks = 0;
	for (k = 0; k < BLOCK; k++)
		mix.push(0);

	var release = function (vc) {
		vc.held = false;
		vc.sustained = false;
		vc.attacking = false;
	};
	var event = function (e) {
		var kind = e.status & 0xf0, ch = e.status & 15, c = chans[ch], n;
		if (e.status == 0xff)
			return;
		if (kind == 0x90 && e.b) {
			if (voices.length >= MU_MIDI_VOICES)
				voices.shift();
			voices.push(mu_midi_voice(ch, e.a, e.b, c.program));
		}
		else if (kind == 0x80 || kind == 0x90) {
			for (n = 0; n < voices.length; n++) {
				var w = voices[n];
				if (w.ch == ch && w.note == e.a && w.held && !w.sustained && !w.drum) {
					if (c.sustain)
						w.sustained = true;
					else
						release(w);
					break;
				}
			}
		}
		else if (kind == 0xc0)
			c.program = e.a;
		else if (kind == 0xe0)
			c.bend = (e.b * 128 + e.a - 8192) / 8192;
		else if (kind == 0xb0) {
			if (e.a == 7)
				c.volume = e.b;
			else if (e.a == 11)
				c.expr = e.b;
			else if (e.a == 101)
				c.rpn = (c.rpn < 0 ? 0 : c.rpn & 127) | (e.b << 7);
			else if (e.a == 100)
				c.rpn = (c.rpn < 0 ? 0 : c.rpn & ~127) | e.b;
			else if (e.a == 6 && c.rpn === 0)
				c.range = e.b;
			else if (e.a == 121) {
				c.expr = 127;
				c.bend = 0;
				c.sustain = false;
			}
			else if (e.a == 64)
				c.sustain = e.b >= 64;
			if ((e.a == 64 && e.b < 64) || e.a == 120 || e.a == 121 || e.a == 123) {
				for (n = 0; n < voices.length; n++) {
					if (voices[n].ch == ch && !voices[n].drum && (voices[n].sustained || e.a == 120 || e.a == 123))
						release(voices[n]);
				}
			}
		}
	};

	while (sink.count < max && (next < events.length || voices.length)) {
		var now = sink.count / MU_RATE;
		while (next < events.length && events[next].time <= now)
			event(events[next++]);
		for (k = 0; k < BLOCK; k++)
			mix[k] = 0;
		var keep = [];
		for (i = 0; i < voices.length; i++) {
			v = voices[i];
			var c = chans[v.ch];
			var loud = v.amp * (c.volume / 127) * (c.volume / 127) * (c.expr / 127);
			var from = v.env, to;
			if (v.drum) {
				to = from * v.decay;
				var g = from * loud, dg = (to - from) * loud / BLOCK;
				if (v.noise) {
					var tab = v.noise, np = v.np, nl = g * (1 - v.mix), ndl = dg * (1 - v.mix);
					for (k = 0; k < BLOCK; k++) {
						mix[k] += tab[np] * nl;
						np = (np + 1) & 16383;
						nl += ndl;
					}
					v.np = np;
				}
				if (v.tone) {
					var sine = v.sine, ph = v.ph, inc = v.tone * MU_TABLE / MU_RATE;
					var share = v.noise ? v.mix : 1, tl = g * share, tdl = dg * share;
					for (k = 0; k < BLOCK; k++) {
						mix[k] += sine[ph & 2047] * tl;
						ph += inc;
						tl += tdl;
					}
					v.ph = ph % MU_TABLE;
					v.tone = Math.max(40, v.tone * v.drop);
				}
			}
			else {
				if (v.attacking) {
					to = Math.min(1, from + v.attack);
					if (to >= 1)
						v.attacking = false;
				}
				else if (v.held)
					to = v.sound.s + (from - v.sound.s) * v.decay;
				else
					to = from * v.release;
				var a = from * loud, da = (to - from) * loud / BLOCK;
				var wt = v.tab, p = v.ph;
				var step = v.freq * (c.bend ? Math.pow(2, c.bend * c.range / 12) : 1) * MU_TABLE / MU_RATE;
				for (k = 0; k < BLOCK; k++) {
					mix[k] += wt[p & 2047] * a;
					p += step;
					a += da;
				}
				v.ph = p % MU_TABLE;
			}
			v.env = to;
			v.age += BLOCK;
			/* gone when it has faded out; a note held for half a minute is taken to be stuck */
			if ((v.attacking || to >= 0.002) && v.age < MU_RATE * 30)
				keep.push(v);
		}
		voices = keep;
		sink.add(mix, BLOCK);
		if (progress && ++blocks % 200 == 0)
			progress(Math.min(1, sink.count / total));
	}
	return { wav: sink.wav(), seconds: sink.count / MU_RATE, title: song.title, label: "MIDI" };
}

/* ----- tracker modules: the three formats are read into one form, and one player plays it ----- */

function mu_mod_channels(sig)
{
	if (sig == "M.K." || sig == "M!K!" || sig == "M&K!" || sig == "N.T." || sig == "FLT4")
		return 4;
	if (sig == "FLT8" || sig == "OCTA" || sig == "CD81")
		return 8;
	var m = /^([1-9])CHN$/.exec(sig) || /^([1-9][0-9])C[HN]$/.exec(sig);
	return m && Number(m[1]) <= 32 ? Number(m[1]) : 0;
}

/* Sample data as numbers -1..1.  delta: each value is the change from the one before (XM) */
function mu_pcm(d, off, bytes, bits16, unsigned, delta)
{
	var out = [], i, old = 0, v;
	var end = Math.min(d.length, off + bytes);
	if (bits16) {
		for (i = off; i + 1 < end; i += 2) {
			v = d.charCodeAt(i) | (d.charCodeAt(i + 1) << 8);
			if (delta)
				v = old = (old + v) & 0xffff;
			if (unsigned)
				v ^= 0x8000;
			out.push((v > 32767 ? v - 65536 : v) / 32768);
		}
	}
	else {
		for (i = off; i < end; i++) {
			v = d.charCodeAt(i);
			if (delta)
				v = old = (old + v) & 0xff;
			if (unsigned)
				v ^= 0x80;
			out.push((v > 127 ? v - 256 : v) / 128);
		}
	}
	return out;
}

/* Cut a sample at the end of its loop (or unroll a back-and-forth loop), and add the one value more that
 * interpolating between samples looks at */
function mu_loop(s, start, length, pingpong)
{
	var data = s.data;
	if (length > 1 && start < data.length) {
		length = Math.min(length, data.length - start);
		data.length = start + length;
		if (pingpong) {
			for (var i = length - 1; i >= 0; i--)
				data.push(data[start + i]);
			length *= 2;
		}
		s.loop = start;
		s.end = data.length;
		data.push(data[start]);
	}
	else {
		s.loop = -1;
		s.end = data.length;
		data.push(0);
	}
}

function mu_name(s)
{
	return s.replace(/\x00[\s\S]*$/, "").replace(/\s+$/, "");
}

function mu_cell(note, ins, vol, fx, param)
{
	return { note: note, ins: ins, vol: vol, fx: fx, param: param };
}
var MU_EMPTY = mu_cell(-1, 0, -1, 0, 0);		/* note -1: none, -2: key off.  vol -1: none */

function mu_load_mod(d)
{
	var chans = mu_mod_channels(d.substr(1080, 4)), i, r, c;
	var be16 = function (p) { return (d.charCodeAt(p) << 8) | d.charCodeAt(p + 1); };
	var m = { kind: "MOD", title: mu_name(d.substr(0, 20)), channels: chans, orders: [], restart: 0, patterns: [],
		instruments: [], speed: 6, tempo: 125, linear: false, pans: [], gvol: 64 };
	var len = d.charCodeAt(950), highest = 0;
	for (i = 0; i < 128; i++) {
		var o = d.charCodeAt(952 + i);
		highest = Math.max(highest, o);
		if (i < len)
			m.orders.push(o);
	}
	var p = 1084;
	for (i = 0; i <= highest && p < d.length; i++) {
		var rows = [];
		for (r = 0; r < 64; r++) {
			var row = [];
			for (c = 0; c < chans; c++, p += 4) {
				var b0 = d.charCodeAt(p) | 0, b1 = d.charCodeAt(p + 1) | 0, b2 = d.charCodeAt(p + 2) | 0, b3 = d.charCodeAt(p + 3) | 0;
				var period = ((b0 & 15) << 8) | b1;
				var note = period ? Math.round(48 + 12 * Math.log(428 / period) / Math.LN2) : -1;
				row.push(mu_cell(note, (b0 & 0xf0) | (b2 >> 4), -1, b2 & 15, b3));
			}
			rows.push(row);
		}
		m.patterns.push(rows);
	}
	for (i = 0; i < 31; i++) {
		var h = 20 + i * 30;
		var bytes = be16(h + 22) * 2, ft = d.charCodeAt(h + 24) & 15;
		var s = { data: mu_pcm(d, p, bytes, false, false, false), volume: Math.min(64, d.charCodeAt(h + 25)), pan: -1,
			c4: 8363 * Math.pow(2, (ft > 7 ? ft - 16 : ft) / 96), rel: 0, ft: 0 };
		var ls = be16(h + 26) * 2, ll = be16(h + 28) * 2;
		mu_loop(s, ls, ll > 2 ? ll : 0, false);
		p += bytes;
		m.instruments.push({ samples: [s], map: null });
	}
	for (c = 0; c < chans; c++)
		m.pans.push((c & 3) == 0 || (c & 3) == 3 ? 64 : 192);
	return m;
}

function mu_load_s3m(d)
{
	var i, r, c;
	var u8 = function (p) { return d.charCodeAt(p) | 0; };
	var ordnum = mu_le16(d, 32), insnum = mu_le16(d, 34), patnum = mu_le16(d, 36);
	var unsigned = mu_le16(d, 42) != 1;
	var m = { kind: "S3M", title: mu_name(d.substr(0, 28)), channels: 0, orders: [], restart: 0, patterns: [],
		instruments: [], speed: u8(49) || 6, tempo: u8(50) || 125, linear: false, pans: [], gvol: u8(48) || 64 };
	/* channels in use: the settings below 16 are sample channels (AdLib ones are left out) */
	var map = [];
	for (i = 0; i < 32; i++) {
		var cs = u8(64 + i);
		if (cs < 16) {
			map[i] = m.channels++;
			m.pans.push(cs < 8 ? 64 : 192);
		}
	}
	if (!m.channels || insnum > 255 || patnum > 255)
		throw "Unusable S3M file";
	for (i = 0; i < ordnum; i++) {
		var o = u8(96 + i);
		if (o == 255)
			break;
		if (o < 254)
			m.orders.push(o);
	}
	var ip = 96 + ordnum, pp = ip + insnum * 2;
	for (i = 0; i < insnum; i++) {
		var h = mu_le16(d, ip + i * 2) * 16;
		var s = { data: [], volume: Math.min(64, u8(h + 28)), pan: -1, c4: mu_le32(d, h + 32) || 8363, rel: 0, ft: 0 };
		var flags = u8(h + 31), length = mu_le16(d, h + 16), ls = mu_le16(d, h + 20), le = mu_le16(d, h + 24);
		if (u8(h) == 1) {
			var off = ((u8(h + 13) << 16) | mu_le16(d, h + 14)) * 16;
			s.data = mu_pcm(d, off, flags & 4 ? length * 2 : length, flags & 4, unsigned, false);
		}
		mu_loop(s, ls, flags & 1 && le > ls ? le - ls : 0, false);
		m.instruments.push({ samples: [s], map: null });
	}
	/* S3M's effects are letters A.. ; the ones shared with MOD become those numbers, the rest keep their own */
	for (i = 0; i < patnum; i++) {
		var p = mu_le16(d, pp + i * 2) * 16;
		var rows = [];
		for (r = 0; r < 64; r++) {
			var row = [];
			for (c = 0; c < m.channels; c++)
				row.push(MU_EMPTY);
			rows.push(row);
		}
		if (p) {
			var end = Math.min(d.length, p + mu_le16(d, p));
			p += 2;
			for (r = 0; r < 64 && p < end;) {
				var what = u8(p++);
				if (!what) {
					r++;
					continue;
				}
				var cell = mu_cell(-1, 0, -1, 0, 0);
				if (what & 32) {
					var n = u8(p++);
					cell.note = n == 254 ? -2 : n == 255 ? -1 : (n >> 4) * 12 + (n & 15);
					cell.ins = u8(p++);
				}
				if (what & 64) {
					cell.vol = u8(p++);
					cell.vol = cell.vol <= 64 ? 0x10 + cell.vol : -1;
				}
				if (what & 128) {
					var cmd = u8(p++), arg = u8(p++);
					/* letter -> effect number: A..Z */
					var fx = [0, "A", "B", "D", "VS", "PD", "PU", 3, 4, "TR", 0, "KV", "KP", 0, 0, 9, 0, "R", 7, "S", "T", "U", "V"][cmd];
					if (fx === "A") { cell.fx = 15; cell.param = arg < 32 ? arg : 31; }
					else if (fx === "T") { cell.fx = 15; cell.param = arg < 32 ? 0 : arg; }
					else if (fx === "B") { cell.fx = 11; cell.param = arg; }
					else if (fx === "D") { cell.fx = 13; cell.param = arg; }
					else if (fx === "V") { cell.fx = 16; cell.param = arg; }
					else if (fx !== undefined) { cell.fx = fx; cell.param = arg; }
				}
				if (map[what & 31] !== undefined)
					rows[r][map[what & 31]] = cell;
			}
		}
		m.patterns.push(rows);
	}
	return m;
}

function mu_load_xm(d)
{
	var i, j, r, c;
	var u8 = function (p) { return d.charCodeAt(p) | 0; };
	if (mu_le16(d, 58) < 0x104)
		throw "This XM file's version is not supported";
	var hsize = mu_le32(d, 60), songlen = mu_le16(d, 64), patnum = mu_le16(d, 70), insnum = mu_le16(d, 72);
	var m = { kind: "XM", title: mu_name(d.substr(17, 20)), channels: mu_le16(d, 68), orders: [], restart: mu_le16(d, 66),
		patterns: [], instruments: [], speed: mu_le16(d, 76) || 6, tempo: mu_le16(d, 78) || 125,
		linear: (mu_le16(d, 74) & 1) != 0, pans: [], gvol: 64 };
	if (!m.channels || m.channels > 32 || patnum > 256 || insnum > 128)
		throw "Unusable XM file";
	for (i = 0; i < songlen && i < 256; i++)
		m.orders.push(u8(80 + i));
	for (c = 0; c < m.channels; c++)
		m.pans.push(128);
	var p = 60 + hsize;
	for (i = 0; i < patnum && p < d.length; i++) {
		var phsize = mu_le32(d, p), nrows = mu_le16(d, p + 5), packed = mu_le16(d, p + 7);
		p += phsize;
		var q = p, rows = [];
		for (r = 0; r < nrows && r < 256; r++) {
			var row = [];
			for (c = 0; c < m.channels; c++) {
				if (!packed) {
					row.push(MU_EMPTY);
					continue;
				}
				var f = u8(q), note = 0, ins = 0, vol = 0, fx = 0, param = 0;
				if (f & 128)
					q++;
				else
					f = 31;
				if (f & 1) note = u8(q++);
				if (f & 2) ins = u8(q++);
				if (f & 4) vol = u8(q++);
				if (f & 8) fx = u8(q++);
				if (f & 16) param = u8(q++);
				row.push(mu_cell(note == 97 ? -2 : note > 0 && note < 97 ? note - 1 : -1, ins, vol || -1, fx, param));
			}
			rows.push(row);
		}
		m.patterns.push(rows);
		p += packed;
	}
	var total = 0;
	for (i = 0; i < insnum && p + 29 <= d.length; i++) {
		var isize = mu_le32(d, p), count = mu_le16(d, p + 27);
		var inst = { samples: [], map: null, venv: null, penv: null, fade: 0 };
		if (!count) {
			p += isize || 29;
			m.instruments.push(inst);
			continue;
		}
		var shsize = mu_le32(d, p + 29);
		inst.map = [];
		for (j = 0; j < 96; j++)
			inst.map.push(u8(p + 33 + j));
		var env = function (at, num, sus, ls, le, type) {
			if (!(u8(p + type) & 1) || !u8(p + num))
				return null;
			var e = { points: [], sus: -1, ls: -1, le: -1 };
			for (var k = 0; k < Math.min(12, u8(p + num)); k++)
				e.points.push([mu_le16(d, p + at + k * 4), mu_le16(d, p + at + k * 4 + 2)]);
			if (u8(p + type) & 2)
				e.sus = e.points[Math.min(u8(p + sus), e.points.length - 1)][0];
			if (u8(p + type) & 4) {
				e.ls = e.points[Math.min(u8(p + ls), e.points.length - 1)][0];
				e.le = e.points[Math.min(u8(p + le), e.points.length - 1)][0];
			}
			return e;
		};
		inst.venv = env(129, 225, 227, 228, 229, 233);
		inst.penv = env(177, 226, 230, 231, 232, 234);
		inst.fade = mu_le16(d, p + 239);
		p += isize;
		var heads = [];
		for (j = 0; j < count; j++, p += shsize) {
			heads.push({ len: mu_le32(d, p), ls: mu_le32(d, p + 4), ll: mu_le32(d, p + 8), volume: Math.min(64, u8(p + 12)),
				ft: u8(p + 13) > 127 ? u8(p + 13) - 256 : u8(p + 13), type: u8(p + 14), pan: u8(p + 15),
				rel: u8(p + 16) > 127 ? u8(p + 16) - 256 : u8(p + 16) });
		}
		for (j = 0; j < count; j++) {
			var sh = heads[j], wide = (sh.type & 16) != 0;
			total += sh.len;
			if (total > 16 * 1048576)
				throw "This XM file's samples are too big";
			var s = { data: mu_pcm(d, p, sh.len, wide, false, true), volume: sh.volume, pan: sh.pan, c4: 8363, rel: sh.rel, ft: sh.ft };
			var div = wide ? 2 : 1;
			mu_loop(s, Math.floor(sh.ls / div), sh.type & 3 ? Math.floor(sh.ll / div) : 0, (sh.type & 3) == 2);
			p += sh.len;
			inst.samples.push(s);
		}
		m.instruments.push(inst);
	}
	return m;
}

/* An XM envelope at tick t (0..64) */
function mu_envelope(e, t)
{
	var pt = e.points;
	for (var i = 1; i < pt.length; i++) {
		if (t < pt[i][0]) {
			var a = pt[i - 1], b = pt[i];
			return b[0] == a[0] ? b[1] : a[1] + (b[1] - a[1]) * (t - a[0]) / (b[0] - a[0]);
		}
	}
	return pt[pt.length - 1][1];
}

var MU_SINE64 = (function () {
	var t = [];
	for (var i = 0; i < 64; i++)
		t.push(Math.sin(i * Math.PI / 32));
	return t;
})();

/* Play a loaded module.  Returns { wav, seconds, title, label } */
function mu_tracker_render(m, max_seconds, progress)
{
	var chans = [], i, k;
	for (i = 0; i < m.channels; i++)
		chans.push({ sample: null, inst: null, pos: 0, on: false, note: 48, period: 0, target: 0, vol: 0, pan: m.pans[i],
			mem: {}, last: 0, vibpos: 0, vibspeed: 0, vibdepth: 0, trempos: 0, tremspeed: 0, tremdepth: 0,
			keyoff: false, fade: 1, vt: 0, pt: 0, outvol: 0, loop_row: 0, loop_count: 0, delayed: null });
	var sink = mu_sink(11000 * Math.sqrt(4 / Math.max(4, m.channels))), mix = [];
	var max = max_seconds * MU_RATE;
	var speed = m.speed, tempo = m.tempo, gvol = m.gvol;
	var order = 0, row = 0, seen = {}, ticks = 0, frac = 0;
	var st3 = m.kind == "S3M";

	/* a period is what pitch slides change; freq() turns it into samples per second of the sample */
	var period_of = function (note, s) {
		if (m.linear)
			return 7680 - (note + s.rel) * 64 - s.ft / 2;
		return 14317456 / (s.c4 * Math.pow(2, (note + s.rel + s.ft / 128 - 48) / 12));
	};
	var freq = function (period) {
		return m.linear ? 8363 * Math.pow(2, (4608 - period) / 768) : 14317456 / period;
	};
	var clamp = function (v) { return v < 0 ? 0 : v > 64 ? 64 : v; };
	/* an effect's parameter, or the one it had last time when it is 0 */
	var memory = function (c, key, p) {
		if (p)
			c.mem[key] = p;
		return c.mem[key] || 0;
	};

	var trigger = function (c, cell) {
		var tone = cell.fx == 3 || cell.fx == 5 || (cell.vol >= 0xf0 && m.kind == "XM");
		if (cell.ins) {
			var ins = m.instruments[cell.ins - 1];
			c.inst = ins || null;
			c.newins = true;
		}
		if (cell.note >= 0 && c.inst) {
			var n = c.inst.map ? c.inst.map[cell.note] : 0;
			var s = c.inst.samples[n];
			if (tone && c.on && c.sample)
				c.target = period_of(cell.note, c.sample);
			else if (s) {
				c.sample = s;
				c.note = cell.note;
				c.period = c.target = period_of(cell.note, s);
				c.pos = 0;
				c.on = true;
				c.vibpos = c.trempos = 0;
			}
			else
				c.on = false;
		}
		if (cell.ins && c.sample) {
			c.vol = c.sample.volume;
			if (c.sample.pan >= 0)
				c.pan = c.sample.pan;
			c.keyoff = false;
			c.fade = 1;
			c.vt = c.pt = 0;
		}
		if (cell.note == -2)
			key_off(c);
		if (cell.fx == 9 && cell.note >= 0 && c.sample) {
			c.pos = memory(c, "offset", cell.param) * 256;
			if (c.pos >= c.sample.end)
				c.on = false;
		}
		var v = cell.vol;
		if (v >= 0x10 && v <= 0x50)
			c.vol = v - 0x10;
		else if (v >= 0x80 && v < 0x90)
			c.vol = clamp(c.vol - (v & 15));
		else if (v >= 0x90 && v < 0xa0)
			c.vol = clamp(c.vol + (v & 15));
		else if (v >= 0xa0 && v < 0xb0)
			c.vibspeed = v & 15 || c.vibspeed;
		else if (v >= 0xb0 && v < 0xc0)
			c.vibdepth = v & 15 || c.vibdepth;
		else if (v >= 0xc0 && v < 0xd0)
			c.pan = (v & 15) * 17;
		else if (v >= 0xf0)
			c.mem.tone = (v & 15) * 16 || c.mem.tone;
	};
	var key_off = function (c) {
		c.keyoff = true;
		if (!c.inst || !c.inst.venv)
			c.vol = 0;
	};
	var vol_slide = function (c, p) {
		c.vol = clamp(c.vol + (p >> 4 ? p >> 4 : -(p & 15)));
	};
	var tone_slide = function (c) {
		var sp = (c.mem.tone || 0) * 4;
		if (c.period < c.target)
			c.period = Math.min(c.target, c.period + sp);
		else
			c.period = Math.max(c.target, c.period - sp);
	};
	var retrigger = function (c, every, change) {
		if (!every || ticks % every || !c.sample)
			return;
		c.pos = 0;
		c.on = true;
		if (change) {
			var add = [0, -1, -2, -4, -8, -16, 0, 0, 0, 1, 2, 4, 8, 16, 0, 0][change];
			var mul = change == 6 ? 2 / 3 : change == 7 ? 0.5 : change == 14 ? 1.5 : change == 15 ? 2 : 1;
			c.vol = clamp(c.vol * mul + add);
		}
	};
	/* S3M's volume slide: DxF and DFx are fine ones, done once */
	var st3_slide = function (c, p) {
		var x = p >> 4, y = p & 15;
		if (y == 15 && x) {
			if (ticks == 0)
				c.vol = clamp(c.vol + x);
		}
		else if (x == 15 && y) {
			if (ticks == 0)
				c.vol = clamp(c.vol - y);
		}
		else if (ticks)
			vol_slide(c, y ? y : p);
	};
	var st3_porta = function (c, p, dir) {
		if (p >= 0xe0) {		/* Fx: fine, Ex: extra fine */
			if (ticks == 0)
				c.period += dir * (p & 15) * (p >= 0xf0 ? 4 : 1);
		}
		else if (ticks)
			c.period += dir * p * 4;
	};

	var jump = -1, brk = -1, loop_to = -1, delay = 0;
	/* what an effect does on a tick of its row (the first tick is 0) */
	var effect = function (c, cell) {
		var p = cell.param, x = p >> 4, y = p & 15, first = ticks == 0;
		switch (cell.fx) {
			case 1:
				p = memory(c, "up", p);
				if (!first)
					c.period -= p * 4;
				break;
			case 2:
				p = memory(c, "down", p);
				if (!first)
					c.period += p * 4;
				break;
			case 3:
				memory(c, "tone", p);
				if (!first)
					tone_slide(c);
				break;
			case 4:
				if (x) c.vibspeed = x;
				if (y) c.vibdepth = y;
				break;
			case 5:
				p = memory(c, "slide", p);
				if (!first) {
					tone_slide(c);
					vol_slide(c, p);
				}
				break;
			case 6:
				p = memory(c, "slide", p);
				if (!first)
					vol_slide(c, p);
				break;
			case 7:
				if (x) c.tremspeed = x;
				if (y) c.tremdepth = y;
				break;
			case 8:
				c.pan = p;
				break;
			case 10:
				p = memory(c, "slide", p);
				if (!first)
					vol_slide(c, p);
				break;
			case 11:
				jump = p;
				break;
			case 12:
				if (first)
					c.vol = Math.min(64, p);
				break;
			case 13:
				brk = x * 10 + y;
				break;
			case 14:
				if (x == 1 && first) c.period -= memory(c, "fup", y) * 4;
				else if (x == 2 && first) c.period += memory(c, "fdown", y) * 4;
				else if (x == 6 && first) pattern_loop(c, y);
				else if (x == 8 && first) c.pan = y * 17;
				else if (x == 9 && !first) retrigger(c, y, 0);
				else if (x == 10 && first) c.vol = clamp(c.vol + memory(c, "fvup", y));
				else if (x == 11 && first) c.vol = clamp(c.vol - memory(c, "fvdown", y));
				else if (x == 12 && ticks == y) c.vol = 0;
				else if (x == 14 && first) delay = y;
				break;
			case 15:
				if (first && p) {
					if (p < 32)
						speed = p;
					else
						tempo = p;
				}
				break;
			case 16:
				if (first)
					gvol = Math.min(64, p);
				break;
			case 17:
				p = memory(c, "gslide", p);
				if (!first)
					gvol = clamp(gvol + (p >> 4 ? p >> 4 : -(p & 15)));
				break;
			case 20:
				if (ticks == p)
					key_off(c);
				break;
			case 27:
				p = memory(c, "retrig", p);
				if (!first)
					retrigger(c, p & 15, p >> 4);
				break;
			case 33:
				if (first && x == 1) c.period -= y;
				else if (first && x == 2) c.period += y;
				break;
			/* the S3M ones that work their own way; all share one memory */
			case "VS":
				st3_slide(c, c.last);
				break;
			case "PD":
				st3_porta(c, c.last, 1);
				break;
			case "PU":
				st3_porta(c, c.last, -1);
				break;
			case "KV":
				st3_slide(c, c.last);
				break;
			case "KP":
				if (!first)
					tone_slide(c);
				st3_slide(c, c.last);
				break;
			case "R":
				if (!first)
					retrigger(c, c.last & 15, c.last >> 4);
				break;
			case "U":
				if (x) c.vibspeed = x;
				if (y) c.vibdepth = y / 4;
				break;
			case "S":
				x = c.last >> 4;
				y = c.last & 15;
				if (x == 8 && first) c.pan = y * 17;
				else if (x == 11 && first) pattern_loop(c, y);
				else if (x == 12 && ticks == y) c.vol = 0;
				else if (x == 14 && first) delay = y;
				break;
		}
		var v = cell.vol;
		if (!first && v >= 0x60 && v < 0x70)
			c.vol = clamp(c.vol - (v & 15));
		else if (!first && v >= 0x70 && v < 0x80)
			c.vol = clamp(c.vol + (v & 15));
		else if (!first && v >= 0xf0)
			tone_slide(c);
	};
	var pattern_loop = function (c, y) {
		if (!y)
			c.loop_row = row;
		else if (!c.loop_count) {
			c.loop_count = y;
			loop_to = c.loop_row;
		}
		else if (--c.loop_count)
			loop_to = c.loop_row;
	};
	var vibrating = function (cell) {
		return cell.fx == 4 || cell.fx == 6 || cell.fx === "KV" || cell.fx === "U" || (cell.vol >= 0xb0 && cell.vol < 0xc0);
	};

	var rows_done = 0;
	while (order < m.orders.length && sink.count < max) {
		var pat = m.patterns[m.orders[order]];
		if (!pat || row >= pat.length) {
			order++;
			row = 0;
			continue;
		}
		/* back at a place already played: the song has come round again */
		var at = order * 1000 + row;
		if (seen[at])
			break;
		seen[at] = true;
		var cells = pat[row];
		jump = brk = loop_to = -1;
		delay = 0;
		for (i = 0; i < m.channels; i++) {
			var cell = cells[i] || MU_EMPTY;
			if (st3 && cell.param)
				chans[i].last = cell.param;
		}
		for (var rep = 0, t = 0; rep <= delay; rep++) {
			for (t = 0; t < speed && sink.count < max; t++) {
				ticks = t;
				var len = 0, c, ci;
				for (ci = 0; ci < m.channels; ci++) {
					c = chans[ci];
					cell = cells[ci] || MU_EMPTY;
					var late = (cell.fx == 14 && (cell.param >> 4) == 13) ? cell.param & 15 : (cell.fx === "S" && (c.last >> 4) == 13) ? c.last & 15 : 0;
					if (rep == 0 && t == late)
						trigger(c, cell);
					effect(c, cell);
				}
				frac += MU_RATE * 2.5 / tempo;
				len = frac | 0;
				frac -= len;
				for (k = 0; k < len; k++)
					mix[k] = 0;
				for (ci = 0; ci < m.channels; ci++) {
					c = chans[ci];
					cell = cells[ci] || MU_EMPTY;
					var s = c.sample;
					if (!s || !c.on) {
						c.outvol = 0;
						continue;
					}
					/* the volume and pitch of this tick */
					var vol = c.vol, period = c.period;
					if (c.period < 1)
						period = c.period = 1;
					if (cell.fx == 7) {
						vol = clamp(vol + MU_SINE64[c.trempos & 63] * c.tremdepth * 4);
						c.trempos += c.tremspeed;
					}
					var ins = c.inst;
					if (ins && ins.venv) {
						vol = vol * mu_envelope(ins.venv, c.vt) / 64;
						if (!(c.vt == ins.venv.sus && !c.keyoff))
							c.vt++;
						if (ins.venv.le >= 0 && c.vt >= ins.venv.le && !(c.keyoff && ins.venv.le == ins.venv.sus))
							c.vt = ins.venv.ls;
					}
					if (c.keyoff && ins && ins.venv) {
						c.fade = Math.max(0, c.fade - ins.fade / 32768);
						vol *= c.fade;
					}
					if (vibrating(cell)) {
						period += MU_SINE64[c.vibpos & 63] * c.vibdepth * 8;
						c.vibpos += c.vibspeed;
					}
					if (cell.fx === 0 && cell.param && !st3) {
						var semi = [0, cell.param >> 4, cell.param & 15][t % 3];
						period = m.linear ? period - semi * 64 : period / Math.pow(2, semi / 12);
					}
					var step = freq(Math.max(1, period)) / MU_RATE;
					if (!(step > 0 && step < 1e6))		/* a damaged file must not hang the mixer */
						continue;
					var to = vol / 64 * gvol / 64;
					var from = c.outvol, ramp = Math.min(len, 64), g = from, dg = (to - from) / ramp;
					c.outvol = to;
					if (!(to > 0) && !(from > 0)) {		/* silent: just move along the sample */
						c.pos += step * len;
						if (c.pos >= s.end) {
							if (s.loop < 0)
								c.on = false;
							else
								c.pos = s.loop + (c.pos - s.loop) % (s.end - s.loop);
						}
						continue;
					}
					var data = s.data, pos = c.pos;
					for (k = 0; k < len;) {
						var stop = Math.min(len, k + Math.ceil((s.end - pos) / step));
						if (k < ramp && stop > ramp)
							stop = ramp;
						var n = pos | 0;
						if (k < ramp) {
							for (; k < stop; k++) {
								n = pos | 0;
								mix[k] += (data[n] + (data[n + 1] - data[n]) * (pos - n)) * g;
								pos += step;
								g += dg;
							}
							g = k >= ramp ? to : g;
						}
						else {
							for (; k < stop; k++) {
								n = pos | 0;
								mix[k] += (data[n] + (data[n + 1] - data[n]) * (pos - n)) * to;
								pos += step;
							}
						}
						if (pos >= s.end) {
							if (s.loop < 0) {
								c.on = false;
								c.outvol = 0;
								break;
							}
							pos = s.loop + (pos - s.loop) % (s.end - s.loop);
						}
					}
					c.pos = pos;
				}
				sink.add(mix, len);
			}
		}
		if (progress && ++rows_done % 32 == 0)
			progress(Math.min(0.99, (order + row / pat.length) / m.orders.length));
		if (loop_to >= 0) {
			for (var lr = loop_to; lr <= row; lr++)
				delete seen[order * 1000 + lr];
			row = loop_to;
		}
		else if (jump >= 0 || brk >= 0) {
			order = jump >= 0 ? jump : order + 1;
			row = brk >= 0 ? brk : 0;
		}
		else if (++row >= pat.length) {
			order++;
			row = 0;
		}
	}
	if (!sink.count)
		throw "There is nothing to play in this file";
	return { wav: sink.wav(), seconds: sink.count / MU_RATE, title: m.title, label: m.kind + " (" + m.channels + " channels)" };
}

/* Make the sound of a MIDI file or a module: { wav, seconds, title, label } */
function mu_synth_render(d, max_seconds, progress)
{
	var kind = mu_synth_kind(d);
	if (kind == "midi")
		return mu_midi_render(d, max_seconds, progress);
	if (kind == "mod")
		return mu_tracker_render(mu_load_mod(d), max_seconds, progress);
	if (kind == "s3m")
		return mu_tracker_render(mu_load_s3m(d), max_seconds, progress);
	if (kind == "xm")
		return mu_tracker_render(mu_load_xm(d), max_seconds, progress);
	throw "This is not a MIDI file or a module that can be played";
}

/* The track for a MIDI file or a module.  The sound is made once and kept in .cache/music/. */
function mu_synth_track(path, d, progress)
{
	/* univiewer_music.js runs without univiewerlibrary.js, which is where BASE_DIR comes from */
	var dir = (typeof BASE_DIR !== "undefined" ? BASE_DIR : backslash(js.exec_dir)) + ".cache/music/";
	var out = dir + md5_calc(path + "|" + file_date(path) + "|" + file_size(path) + "|synth" + MU_SYNTH_VERSION, true);
	var wav = "", meta = null, f = new File(out + ".wav"), j = new File(out + ".ini");
	if (f.open("rb")) {
		wav = f.read();
		f.close();
		if (j.open("r")) {
			meta = j.iniGetObject();
			j.close();
		}
	}
	if (!wav || !meta || !(Number(meta.seconds) > 0) || wav.length != Number(meta.size)) {
		/* ADPCM is a little over 11 KB a second; keep within what can be loaded */
		var r = mu_synth_render(d, Math.min(MU_MAX_SECONDS, Math.floor(MUSIC_MAX_BYTES / 11200)), progress);
		wav = r.wav;
		meta = { seconds: r.seconds, size: wav.length, label: r.label, title: String(r.title || "").replace(/[\x00-\x1f]/g, " ") };
		mkpath(dir);
		if (f.open("wb")) {
			f.write(wav);
			f.close();
			if (j.open("w")) {
				j.iniSetObject(null, meta);
				j.close();
			}
		}
	}
	var tags = {};
	var title = meta.title === undefined ? "" : String(meta.title).replace(/^\s+|\s+$/g, "");
	if (title.length)		/* these are old files: what isn't ASCII is most likely CP437, shown as ? */
		tags.title = title.replace(/[\x80-￿]/g, "?");
	var info = { kind: "wav", tags: tags, fmt: [1, 0x12], sr: MU_RATE, channels: 1, duration: Number(meta.seconds),
		bitrate: MU_RATE * 4, label: String(meta.label) };
	return { data: wav, info: info, cached: out + ".wav" };
}

/* ---------- VOC and 8SVX: SyncTERM plays them as they are ---------- */

function voc_probe(d)
{
	if (d.substr(0, 19) != "Creative Voice File" || d.length < 26)
		throw "Not a VOC file";
	var p = mu_le16(d, 20), sr = 0, rate8 = 0, fmt = [8, 5], seconds = 0, channels = 1;
	while (p + 4 <= d.length) {
		var type = d.charCodeAt(p), size = d.charCodeAt(p + 1) | (d.charCodeAt(p + 2) << 8) | (d.charCodeAt(p + 3) << 16);
		var b = p + 4;
		if (!type)
			break;
		if (type == 1) {		/* 8-bit data */
			sr = rate8 || Math.round(1000000 / (256 - d.charCodeAt(b)));
			if (d.charCodeAt(b + 1) != 0)
				throw "This VOC file is compressed in a way that can't be played";
			rate8 = 0;
			seconds += (size - 2) / sr / channels;
		}
		else if (type == 2 && sr)
			seconds += size / sr / channels;
		else if (type == 3)
			seconds += (mu_le16(d, b) + 1) / (1000000 / (256 - d.charCodeAt(b + 2)));
		else if (type == 8) {		/* the rate and channels of the data block that follows */
			channels = d.charCodeAt(b + 3) + 1;
			rate8 = Math.round(256000000 / (65536 - mu_le16(d, b)) / channels);
		}
		else if (type == 9) {
			sr = mu_le32(d, b);
			channels = d.charCodeAt(b + 5) || 1;
			var bits = d.charCodeAt(b + 4), codec = mu_le16(d, b + 6);
			fmt = [8, codec == 4 ? 2 : codec == 6 ? 0x11 : codec == 7 ? 0x10 : 5];
			seconds += (size - 12) / (sr * channels * bits / 8);
		}
		p = b + size;
	}
	if (!(seconds > 0))
		throw "Unusable VOC file";
	return { kind: "voc", tags: {}, label: "VOC", sr: sr, channels: channels, fmt: fmt, duration: seconds, bitrate: sr * channels * 8 };
}

function svx_probe(d)
{
	var form = d.substr(8, 4);
	if (d.substr(0, 4) != "FORM" || (form != "8SVX" && form != "16SV"))
		throw "Not an 8SVX file";
	var p = 12, sr = 0, bytes = 0, channels = 1, title = "";
	while (p + 8 <= d.length) {
		var id = d.substr(p, 4), sz = mu_be32(d, p + 4);
		if (id == "VHDR") {
			sr = (d.charCodeAt(p + 20) << 8) | d.charCodeAt(p + 21);
			if (d.charCodeAt(p + 23) != 0)
				throw "This 8SVX file is compressed in a way that can't be played";
		}
		else if (id == "CHAN" && mu_be32(d, p + 8) == 6)
			channels = 2;
		else if (id == "NAME")
			title = mu_name(d.substr(p + 8, sz));
		else if (id == "BODY")
			bytes = Math.min(sz, d.length - p - 8);
		p += 8 + sz + (sz & 1);
	}
	if (!sr || !bytes)
		throw "Unusable 8SVX file";
	var wide = form == "16SV" ? 2 : 1;
	var info = { kind: "svx", tags: {}, label: form, sr: sr, channels: channels, fmt: [6, wide == 2 ? 2 : 1],
		duration: bytes / (sr * channels * wide), bitrate: sr * channels * wide * 8 };
	if (title)
		info.tags.title = title.replace(/[\x00-\x1f\x80-\xff]/g, "?");
	return info;
}

/* ---------- common ---------- */

function mu_ext(name)
{
	var i = name.lastIndexOf(".");
	return i < 0 ? "" : name.substr(i + 1).toLowerCase();
}

/*
 * Optional: make a smaller copy of a song with ffmpeg (an Opus file at kbps), for slow connections.  This is the one
 * place an outside program is used, and only when the sysop sets music_kbps.  The copy is kept in .cache/music/ and
 * made once.  Returns the copy's file name, or "" when the song should be sent as it is (already small enough,
 * no ffmpeg, a file name the shell could misread, or ffmpeg failed).
 */
function music_recode(path, kbps, bitrate, ffmpeg)
{
	if (!(kbps > 0) || bitrate <= kbps * 1100)
		return "";
	if (!/^[A-Za-z0-9 _.,()\[\]+@=~\/:\\-]+$/.test(path))
		return "";
	var dir = BASE_DIR + ".cache/music/";		/* BASE_DIR: see univiewerlibrary.js */
	var out = dir + md5_calc(path + "|" + file_date(path) + "|" + file_size(path) + "|" + kbps, true) + ".ogg";
	if (file_exists(out) && file_size(out) > 0)
		return out;
	mkpath(dir);
	var tmp = out + "." + (typeof bbs !== "undefined" ? bbs.node_num : 0) + "." + system.timer.toString().replace(/\D/g, "") + ".tmp";
	var ff = file_exists(system.exec_dir + "ffmpeg") ? system.exec_dir + "ffmpeg" : "ffmpeg";
	if (ffmpeg) {		/* the sysop named it (ffmpeg= in the settings) */
		if (!file_exists(ffmpeg) || !/^[A-Za-z0-9 _.,()\[\]+@=~\/:\\-]+$/.test(ffmpeg)) {
			log(LOG_ERR, "univiewer_music: ffmpeg setting is not a usable file: " + ffmpeg);
			return "";
		}
		ff = ffmpeg;
	}
	system.exec('"' + ff + '" -nostdin -hide_banner -loglevel error -y -i "' + path + '" -vn -map_metadata -1 -c:a libopus -b:a ' + kbps
		+ 'k -f ogg "' + tmp + '"');
	if (!file_exists(tmp) || file_size(tmp) < 1024) {
		file_remove(tmp);
		return "";
	}
	if (!file_rename(tmp, out))
		file_remove(tmp);
	return file_exists(out) ? out : "";
}

/* Read and analyze a music file.  Returns the track: { path, name, data, id, info } (or throws a message).
 * With kbps set, a song bigger than that is replaced by a smaller copy (see music_recode). */
function music_load_track(path, name, kbps, ffmpeg, progress, native)
{
	var f = new File(path);
	if (!f.exists || !f.open("rb"))
		throw "Unable to open the file";
	var size = f.length;
	if (size > MUSIC_MAX_BYTES) {
		f.close();
		throw "The file is too big (limit " + Math.floor(MUSIC_MAX_BYTES / 1048576) + " MB)";
	}
	var d = f.read(size);
	f.close();
	var ext = mu_ext(name), info, source = path;
	var skind = mu_synth_kind(d);
	if (skind) {
		/* native: what the terminal can play itself, or a function that finds out (asked only when needed) */
		var kindname = skind == "midi" ? "midi" : "module";
		var can = typeof native == "function" ? native(kindname) : native && native[kindname];
		if (can)
			info = mu_native_info(d, skind);
		if (!info) {
			var d0 = d;
			var made = mu_synth_track(path, d, progress);
			d = made.data;
			info = made.info;
			source = made.cached;
			if (skind == "midi") {
				try {
					var words = mu_lyrics(mu_midi_parse(d0));
					if (words) {
						info.lyrics = words.lines;
						if (words.title)
							info.tags.title = words.title;
						if (words.artist)
							info.tags.artist = words.artist;
					}
				}
				catch (e) {}
			}
		}
	}
	else if (MU_SYNTH_TYPES.indexOf(ext) >= 0)
		throw "This is not a MIDI file or a module that can be played";
	else if (d.substr(0, 19) == "Creative Voice File")
		info = voc_probe(d);
	else if (d.substr(0, 4) == "FORM" && /^(8SVX|16SV)$/.test(d.substr(8, 4)))
		info = svx_probe(d);
	else if (d.substr(0, 4) == "fLaC" || (ext == "flac" && d.substr(0, 3) == "ID3"))
		info = flac_probe(d);
	else if (d.substr(0, 4) == "FORM")
		info = aiff_probe(d);
	else if (d.substr(0, 4) == ".snd")
		info = au_probe(d);
	else if (d.substr(0, 4) == "RIFF")
		info = wav_probe(d);
	else if (d.substr(0, 4) == "OggS")
		info = ogg_probe(d);
	else if (ext == "wav")
		info = wav_probe(d);
	else
		info = mp3_probe(d);
	if (kbps > 0 && info.bitrate) {
		var small = music_recode(source, kbps, info.bitrate, ffmpeg);
		var f2 = small ? new File(small) : null;
		if (f2 && f2.open("rb")) {
			var d2 = f2.read(f2.length);
			f2.close();
			try {
				var i2 = ogg_probe(d2);
				i2.tags = info.tags;
				i2.label = "Opus (from " + info.label + ")";
				d = d2;
				info = i2;
			}
			catch (e) {}
		}
	}
	return { path: path, name: name, ext: ext, data: d, info: info, id: md5_calc(path + ":" + d.length, true).substr(0, 12) };
}

function music_time(sec)
{
	sec = Math.max(0, Math.floor(sec));
	var m = Math.floor(sec / 60), s = sec % 60;
	return m + ":" + (s < 10 ? "0" : "") + s;
}

/* ---------- the player and its screen ---------- */

var MU_BAR_FULL = "\xdb", MU_BAR_EMPTY = "\xb0";

function music_fit(s, n)
{
	s = String(s).replace(/[\x00-\x1f\x7f]/g, " ");
	if (s.length > n)
		s = n > 3 ? s.substr(0, n - 3) + "..." : s.substr(0, n);
	return s;
}

function music_pad(s, n)
{
	while (s.length < n)
		s += " ";
	return s;
}

/* ---------- Album art ---------- */

/*
 * The cover of a song's album, shown as a Sixel picture.  In order: the picture inside the song's file (an ID3 APIC
 * frame, a FLAC or Ogg picture), the Cover Art Archive if the tags hold MusicBrainz's ids, and a search at Deezer and
 * then at iTunes (each answers in a fraction of a second, and neither needs a key).  Pictures that came from the
 * Internet are kept in .cache/albumart/, as they were sent (a small JPEG), under a name made from the artist and
 * album, so each album is asked about once; one that nobody has a cover for is remembered too (an empty .none
 * file).  The cache is limited by age and size (ALBUMART_DAYS, ALBUMART_MB) apart from the rest of .cache/.
 */
var ALBUMART = false;				/* albumart in settings.ini (a library's own albumart overrides it) */
var ALBUMART_MB = 20;				/* the most the pictures may take up on disk */
var ALBUMART_DAYS = 90;				/* the longest they are kept (a "no cover" answer is kept at most a week) */
var ALBUMART_ASPECT = 0;			/* height / width of a screen pixel; 0 = worked out from the screen's size */
var ALBUMART_CONTACT = "";			/* who MusicBrainz may write to about this program (default: this BBS's address) */
var MU_ART_ERROR = "";				/* why the last request failed ("" if it didn't) */
var MU_ART_SESSION = {};			/* albums that failed to load for lack of a network: not tried again in this session */
var MU_ART_HOSTS = /^(api\.deezer\.com|([a-z0-9-]+\.)*dzcdn\.net|itunes\.apple\.com|([a-z0-9-]+\.)*mzstatic\.com|coverartarchive\.org|([a-z0-9-]+\.)*archive\.org)$/;

function mu_art_dir()
{
	return (typeof BASE_DIR !== "undefined" ? BASE_DIR : backslash(js.exec_dir)) + ".cache/albumart/";
}

function mu_art_mkdir()
{
	var dir = mu_art_dir();
	if (!file_isdir(dir)) {
		mkdir(dir.replace(/albumart\/$/, ""));
		mkdir(dir);
	}
}

/* Delete pictures that have been kept too long, and then the ones used least recently until they fit */
function mu_art_clean()
{
	var dir = mu_art_dir(), paths = directory(dir + "*"), now = time(), files = [], total = 0, i;
	for (i = 0; i < paths.length; i++) {
		var p = paths[i], d = file_date(p), sz = file_size(p), none = /\.none$/.test(p);
		var life = (none ? Math.min(ALBUMART_DAYS, 7) : ALBUMART_DAYS) * 86400;
		if (ALBUMART_DAYS > 0 && now - d > life && now - d > 600)
			file_remove(p);
		else {
			files.push({ path: p, date: d, size: sz });
			total += sz;
		}
	}
	if (ALBUMART_MB > 0 && total > ALBUMART_MB * 1048576) {
		files.sort(function (a, b) { return a.date - b.date; });
		for (i = 0; i < files.length && total > ALBUMART_MB * 1048576; i++) {
			if (now - files[i].date <= 600)
				break;
			if (file_remove(files[i].path))
				total -= files[i].size;
		}
	}
}

/* The User-Agent: the program's name and version and a way to reach whoever runs it (the Cover Art Archive and
 * MusicBrainz ask for that) */
function mu_art_headers()
{
	var contact = ALBUMART_CONTACT || (typeof system !== "undefined" ? system.inet_addr || system.host_name : "");
	return ["User-Agent: UniversalViewer/2.7 ( " + String(contact).replace(/[^\x20-\x7e]/g, "") + " )"];
}

/* Only these sites are asked.  (archive.org itself is asked by plain http: Synchronet's TLS doesn't accept its
 * certificate; it sends us on to a server that it does accept.  Only a public picture is fetched that way.) */
function mu_art_allowed(u)
{
	var m = /^(https?):\/\/([^\/?#:]+)/i.exec(u);
	if (!m)
		return false;
	var host = m[2].toLowerCase();
	return MU_ART_HOSTS.test(host) && (m[1].toLowerCase() == "https" || host == "archive.org" || /\.archive\.org$/.test(host));
}

/* One request.  A request that fails is not asked again (the caller remembers it); the reason is in MU_ART_ERROR. */
function mu_art_get(url, json)
{
	var r = http_request({ url: url, timeout: 6, maxbytes: json ? 262144 : 786432, types: json ? /json|javascript/i : /^image\/(jpeg|png)/i,
		headers: mu_art_headers(), allowed: mu_art_allowed,
		rewrite: function (u) { return u.replace(/^https:\/\/archive\.org\//i, "http://archive.org/"); } });
	MU_ART_ERROR = r.error || "";
	return r.error ? null : r;
}

/* Words of a name for comparing: lower case, no accents or marks, nothing in brackets, no "disc 1" and the like */
function mu_art_words(s)
{
	s = String(s).toLowerCase().replace(/[\(\[][^\)\]]*[\)\]]/g, " ").replace(/\b(disc|disk|cd)\s*\d+\b/g, " ")
		.replace(/[^a-z0-9\s]+/g, " ").replace(/\b(the|a|an|and|live|remastered|remaster|deluxe|edition|version)\b/g, " ");
	var w = s.split(/\s+/), out = [];
	for (var i = 0; i < w.length; i++) {
		if (w[i].length)
			out.push(w[i]);
	}
	return out;
}

/* Do two names say the same thing?  All the words of the shorter are in the longer. */
function mu_art_same(a, b)
{
	var x = mu_art_words(a), y = mu_art_words(b), i;
	if (!x.length || !y.length)
		return false;
	var small = x.length <= y.length ? x : y, big = x.length <= y.length ? y : x;
	for (i = 0; i < small.length; i++) {
		if (big.indexOf(small[i]) < 0)
			return false;
	}
	return true;
}

/* Deezer's and iTunes' searches (no key; each answers in a fraction of a second).  Each gives the address of a
 * cover picture, or "".  A candidate has to be by the same artist and, if the song has an album, of that name. */
function mu_art_deezer(artist, album, title)
{
	var r = mu_art_get("https://api.deezer.com/search/" + (album ? "album" : "track") + "?limit=10&q=" + http_encode(artist + " " + (album || title)), true);
	if (!r)
		return "";
	try {
		var list = JSON.parse(r.body).data;
		for (var i = 0; list && i < list.length; i++) {
			var c = list[i], who = c.artist && c.artist.name;
			if (!mu_art_same(artist, who) || (album ? !mu_art_same(album, c.title) : !mu_art_same(title, c.title)))
				continue;
			var url = album ? c.cover_medium : c.album && c.album.cover_medium;
			if (url)
				return url;
		}
	}
	catch (e) {}
	return "";
}

function mu_art_itunes(artist, album, title)
{
	var r = mu_art_get("https://itunes.apple.com/search?limit=10&entity=" + (album ? "album" : "song") + "&term=" + http_encode(artist + " " + (album || title)), true);
	if (!r)
		return "";
	try {
		var list = JSON.parse(r.body).results;
		for (var i = 0; list && i < list.length; i++) {
			var c = list[i];
			if (!mu_art_same(artist, c.artistName) || (album ? !mu_art_same(album, c.collectionName) : !mu_art_same(title, c.trackName)))
				continue;
			if (c.artworkUrl100)
				return String(c.artworkUrl100).replace(/\/\d+x\d+(bb)?\.(jpg|png)$/, "/300x300bb.$2");
		}
	}
	catch (e) {}
	return "";
}

/* The picture (JPEG or PNG bytes) for a song.  It is the cover in the file itself if there is one; otherwise it is
 * found by MusicBrainz's ids in the tags (the Cover Art Archive), or else by a search at Deezer and then iTunes, and
 * kept in the cache.  "" = there is none. */
function mu_art_find(artist, album, title, mbid, mbgid, embedded)
{
	if (embedded && embedded.length)
		return embedded;
	var uuid = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/;
	mbid = uuid.test(String(mbid || "").toLowerCase()) ? String(mbid).toLowerCase() : "";
	mbgid = uuid.test(String(mbgid || "").toLowerCase()) ? String(mbgid).toLowerCase() : "";
	var key = mbid || mbgid ? md5_calc("mb\t" + mbid + "\t" + mbgid, true)
		: md5_calc(String(artist).toLowerCase() + "\t" + String(album).toLowerCase() + "\t" + (album ? "" : String(title).toLowerCase()), true);
	if (MU_ART_SESSION[key])
		return "";
	var dir = mu_art_dir(), base = dir + key, f, s;
	var now = time(), life = ALBUMART_DAYS * 86400;
	if (file_exists(base + ".img") && (!life || now - file_date(base + ".img") < life)) {
		f = new File(base + ".img");
		if (f.open("rb")) {
			s = f.read();
			f.close();
			file_touch(base + ".img");
			return s;
		}
	}
	if (file_exists(base + ".none") && now - file_date(base + ".none") < Math.min(ALBUMART_DAYS || 7, 7) * 86400)
		return "";
	if (typeof http_request != "function")
		load("http_lib.js");
	var img = "", failed = false, t0 = system.timer;
	var steps = [];			/* ways to get the address of a picture, best first */
	if (mbid || mbgid) {
		steps.push(function () {
			var u = [];
			if (mbid)
				u.push("https://coverartarchive.org/release/" + mbid + "/front-250");
			if (mbgid)
				u.push("https://coverartarchive.org/release-group/" + mbgid + "/front-250");
			return u;
		});
	}
	if (artist && (album || title)) {
		steps.push(function () { return [mu_art_deezer(artist, album, title)]; });
		steps.push(function () { return [mu_art_itunes(artist, album, title)]; });
	}
	for (var si = 0; si < steps.length && !img.length; si++) {
		if (system.timer - t0 > 10) {			/* the user is waiting: that is long enough */
			failed = true;
			break;
		}
		MU_ART_ERROR = "";
		var urls = steps[si]();
		if (MU_ART_ERROR && !/answered 404/.test(MU_ART_ERROR))		/* the search itself failed */
			failed = true;
		for (var i = 0; i < urls.length && !img.length; i++) {
			if (!urls[i].length)
				continue;
			var c = mu_art_get(urls[i], false);
			if (c)
				img = c.body;
			else if (!/answered 404/.test(MU_ART_ERROR))		/* a 404 is just "no cover"; anything else may pass */
				failed = true;
		}
	}
	if (img.length) {
		mu_art_mkdir();
		f = new File(base + ".img");
		if (f.open("wb")) {
			f.write(img);
			f.close();
		}
		mu_art_clean();
	}
	else if (!failed) {			/* nobody has a cover: don't ask again for a while */
		mu_art_mkdir();
		f = new File(base + ".none");
		if (f.open("wb"))
			f.close();
	}
	else
		MU_ART_SESSION[key] = true;
	return img;
}

/* The picture as Sixel data, fitted into w x h pixels (h a multiple of 6) with its proportions kept; { sixel, w, h } or
 * null if it can't be decoded.  aspect is the height of a screen pixel divided by its width. */
function mu_art_sixel(bytes, maxw, maxh, aspect)
{
	aspect = aspect > 0 ? aspect : 1;		/* how much taller than wide a screen pixel is */
	var im;
	try {
		im = image_from_string(bytes, "cover.jpg");
		if (im.jpeg) {			/* a big picture is decoded at 1/2, 1/4 or 1/8 size: no more detail than the screen shows */
			var N = 8;
			while (N > 1 && im.w * (N / 2) / 8 >= Math.max(maxw, maxh) && im.h * (N / 2) / 8 >= Math.max(maxw, maxh) * 0.5)
				N /= 2;
			im = jpeg_image(im.jpeg, N);
		}
	}
	catch (e) {
		return null;
	}
	if (!im || !im.data || im.w < 2 || im.h < 2)
		return null;
	/* a pixel that is taller than wide (a 640x400 screen shown 4:3) needs fewer rows of them to look square */
	var sc = Math.min(maxw / im.w, maxh * aspect / im.h, 1);
	var w = Math.max(6, Math.floor(im.w * sc)), h = Math.max(6, Math.floor(im.h * sc / aspect));
	h = Math.max(6, Math.round(h / 6) * 6);
	if (h > maxh && h > 6)
		h -= 6;		/* Sixel comes in bands of 6 rows; the width follows so the shape stays right */
	w = Math.max(6, Math.min(Math.floor(maxw), Math.round(h * aspect * im.w / im.h)));
	var fb = new Int32Array(w * h), n = im.n || 3, x, y, sx, sy, cnt, r, g, b;
	for (y = 0; y < h; y++) {
		var y0 = Math.floor(y * im.h / h), y1 = Math.max(y0 + 1, Math.floor((y + 1) * im.h / h));
		for (x = 0; x < w; x++) {
			var x0 = Math.floor(x * im.w / w), x1 = Math.max(x0 + 1, Math.floor((x + 1) * im.w / w));
			r = g = b = cnt = 0;
			for (sy = y0; sy < y1; sy++) {
				for (sx = x0; sx < x1; sx++) {
					var o = (sy * im.w + sx) * n, a = im.alpha ? im.alpha[sy * im.w + sx] / 255 : 1;
					if (n >= 3) {
						r += im.data[o] * a;
						g += im.data[o + 1] * a;
						b += im.data[o + 2] * a;
					}
					else
						r += im.data[o] * a;		/* gray */
					cnt++;
				}
			}
			if (n >= 3)
				fb[y * w + x] = (Math.round(r / cnt) << 16) | (Math.round(g / cnt) << 8) | Math.round(b / cnt);
			else {
				var v = Math.round(r / cnt);
				fb[y * w + x] = (v << 16) | (v << 8) | v;
			}
		}
	}
	return { sixel: sixel_encode(fb, w, h), w: w, h: h };
}

/*
 * Play playlist[index], then the files after it.  playlist is an array of { name, path }.  albumart (true or false)
 * says whether to show the album's cover; it is ALBUMART if not given.  Returns when the user quits (or the last
 * file ends).
 */
function music_player(playlist, index, kbps, ffmpeg, albumart)
{
	mu_trace("player: start");
	console.clear();
	status_line(" Starting the player ...");
	var cterm = load({}, "cterm_lib.js");
	mu_trace("player: cterm_lib loaded");
	var can = cterm.supports_audio_files();
	mu_trace("player: audio files supported = " + can);
	if (!can) {
		console.print("\x01n\r\n\x01h\x01rSorry, your terminal can't play sound files from the BBS.\x01n\r\n");
		console.print("(SyncTERM with audio support is required.)\r\n");
		console.pause();
		return;
	}
	mouse_start();
	var clicks_were_on = MOUSE_STARTED && (console.status & CON_MOUSE_CLK_PASSTHRU) != 0;
	/* Synchronet's own pause is off here.  It counts the characters of a picture (and a bar that reaches the last
	 * column) as lines of text and asks for a key, as if another page was coming. */
	var saved_status = bbs.sys_status;
	bbs.sys_status &= ~SS_PAUSEON;
	bbs.sys_status |= SS_PAUSEOFF;
	mouse_clicks(true);
	var CH = cterm.audio_music_chan;

	var cur = index, tr = null, err = "";
	var playing = false, base = 0, t0 = 0, volume = 70, muted = false, slot = 0;	/* the one patch slot every song is loaded into */
	var want_art = albumart === undefined || albumart === null ? ALBUMART : !!albumart;
	var art_img = null;					/* the cover on the screen: { sixel, w, h, x, y, cols } */
	var art_done_for = null;			/* the track that the cover was looked for */
	var art_geo = null;
	var autoplay = false;				/* go on to the next song by itself; off until the user turns it on */
	var note = "", note_until = 0, note_dirty = false;
	var used_native = false;			/* a song was given to the terminal to play */
	var buttons = [], regions = {};
	var cols = console.screen_columns, rows = console.screen_rows;
	var W = Math.min(cols, 80);

	var NCH = 0;			/* the channel SyncTERM plays MIDI files and modules on */
	var caps_known = {};

	function level() { return muted ? 0 : volume; }

	function apc(body) { console.write("\x1b_SyncTERM:" + body + "\x1b\\"); }

	/* Can the terminal play this kind of file by itself ("midi" or "module")?  Synchronet works out for MIDI whether it
	 * can (console.midi, the MIDI ARS keyword), so the terminal isn't asked; only an older Synchronet, and modules,
	 * are asked, once each, the first time one comes up. */
	function native_caps(kind)
	{
		if (!MUSIC_NATIVE)
			return false;
		if (caps_known[kind] === undefined) {
			if (kind == "midi" && typeof console.midi == "boolean") {
				caps_known.midi = console.midi;
				mu_trace("Synchronet says the terminal can play MIDI = " + caps_known.midi);
			}
			else {
				mu_trace("asking the terminal about " + kind);
				caps_known[kind] = mu_feature(cterm, kind, kind == "midi" ? 102 : 103);
				mu_trace("terminal can play " + kind + " = " + caps_known[kind]);
			}
		}
		return caps_known[kind];
	}

	/* Is the terminal still playing?  true, false, or null when it didn't answer.  Anything typed while waiting
	 * for the answer is put back. */
	function native_state()
	{
		var keep = "", seq = "", esc = false, got = null, c;
		var oldpt = console.ctrlkey_passthru;
		console.ctrlkey_passthru = -1;
		console.write("\x1b[=7;" + NCH + "n");
		var until = system.timer + 0.6;
		while (got === null && system.timer < until && bbs.online) {
			c = console.inkey(K_NONE, 100);
			if (c === "" || c === undefined || c === null)
				continue;
			if (!esc) {
				if (c == "\x1b") {
					esc = true;
					seq = c;
				}
				else
					keep += c;
				continue;
			}
			seq += c;
			if (seq.length == 2 && c != "[") {
				keep += seq;
				esc = false;
			}
			else if (seq.length > 2 && /[A-Za-z~]/.test(c)) {
				var m = seq.match(/^\x1b\[=7;(\d+);(\d)n$/);
				if (m && Number(m[1]) == NCH)
					got = m[2] == "1";
				else
					keep += seq;
				esc = false;
			}
			else if (seq.length > 24) {
				keep += seq;
				esc = false;
			}
		}
		if (esc)
			keep += seq;
		console.ctrlkey_passthru = oldpt;
		if (keep.length)
			console.ungetstr(keep);
		mu_trace("channel state = " + got + " (" + (system.timer - until + 0.6).toFixed(2) + " s to answer)");
		return got;
	}

	function set_live_volume()
	{
		if (tr && tr.info.native)
			native_volume();
		else
			cterm.audio_volume(CH, level());
	}

	function native_volume() { apc("A;Volume;C=" + NCH + ";V=" + level()); }

	function position()
	{
		if (!tr)
			return 0;
		var p = Math.max(0, playing ? base + (system.timer - t0) : base);
		return tr.info.native ? p : Math.min(tr.info.duration, p);
	}

	function put(x, y, s)
	{
		console.gotoxy(x, y);
		console.print(s);
	}

	function say(text, secs)
	{
		note = text;
		note_until = system.timer + (secs || 3);
		note_dirty = true;
	}

	function stop(fade)
	{
		try { cterm.audio_flush(CH, fade || 0); } catch (e) {}
		if (used_native)
			apc("A;Flush;C=" + NCH + (fade ? ";O=" + fade : ""));
		playing = false;
	}

	var send_rate = 0;		/* bytes per second the last big song was sent at; 0 = not measured yet */
	var sent = {};			/* the songs sent so far (for information only: each play sends the song again) */

	/* Play the current track from the beginning.  The song is sent every time: the terminal's own cache can't
	 * be relied on (it may have been cleared), and nothing tells us when that happened. */
	function start()
	{
		stop();
		if (!tr)
			return;
		var size = tr.data.length;
		var txt = size >= 1048576 ? (size / 1048576).toFixed(1) + " MB" : Math.max(1, Math.round(size / 1024)) + " KB";
		/* the speed is not known until a song has been sent; after that the last one is used for the estimate */
		var name = "sxm" + tr.id;
		var first = true;		/* the song is sent every time, whether the terminal still has it or not */
		if (first)
			status_line(" Sending the song: " + txt + (send_rate ? ", about " + music_time(Math.max(1, Math.round(size / send_rate))) + " ..." : " ..."));
		var sent_at = system.timer;
		if (tr.info.native) {
			name = "uvn" + tr.id + "." + tr.ext.replace(/[^a-z0-9]/g, "");
			used_native = true;
			mu_trace("sending " + tr.data.length + " bytes to the terminal's cache");
			cterm.audio_store(name, tr.data);
			mu_trace("sent; asking it to play");
			native_volume();
			apc("A;" + (tr.info.nkind == "midi" ? "QueueMIDI;" : "QueueModule;") + name);
			/* a file the terminal won't take is dropped without a word: wait for it to say it is playing */
			var busy = false, give_up = system.timer + 4;
			while (!busy && system.timer < give_up && bbs.online) {
				busy = native_state() === true;
				if (!busy)
					mswait(150);
			}
			mu_trace(busy ? "playing" : "the terminal did not start it");
			if (!busy)
				return false;
			sent[name] = true;
			base = 0;
			t0 = system.timer;
			playing = true;
			return true;
		}
		cterm.audio_store(name, tr.data);
		cterm.audio_load(slot, name);
		cterm.audio_queue(CH, slot, { vol: level() });
		/* the terminal answers only once it has taken all that in, so the clock starts then */
		cterm.query_fb("\x1b[=7;" + CH + "n", "n");
		var took = system.timer - sent_at;
		if (first && size >= 100000 && took > 0.2)
			send_rate = size / took;
		sent[name] = true;
		base = 0;
		t0 = system.timer;
		playing = true;
		return true;
	}

	function open_track(i)
	{
		stop();
		tr = null;
		art_img = null;
		err = "";
		cur = i;
		draw_all();
		status_line(kbps > 0 ? " Loading (making a smaller copy the first time) ..." : " Loading ...");
		try {
			var e = playlist[cur];
			var shown = -1;
			var progress = function (done) {
				var pct = Math.floor(done * 100);
				if (pct >= shown + 5) {
					shown = pct;
					status_line(" Making the sound ... " + pct + "%  (Q cancels)");
				}
				var key = console.inkey(0, 0);
				if (key == "q" || key == "Q" || !bbs.online)	/* not Esc: a mouse click begins with one */
					throw "Cancelled";
			};
			mu_trace("loading " + e.name);
			tr = music_load_track(e.path, e.name, kbps, ffmpeg, progress, native_caps);
			mu_trace("loaded: " + tr.info.label);
			if (tr.info.native) {
				base = 0;
				draw_all();
				if (start() !== false)
					return draw_all();
				/* the terminal wouldn't play it (a MIDI type 2 file, say): make the sound here instead */
				stop();
				tr = music_load_track(e.path, e.name, kbps, ffmpeg, progress, null);
			}
			var fm = tr.info.fmt ? tr.info.fmt : tr.info.kind == "mp3" ? [cterm.audio_major_mpeg, cterm.audio_sub_mp3]
				: tr.info.kind == "wav" ? [cterm.audio_major_wav, cterm.audio_sub_pcm_16]
				: [cterm.audio_major_ogg, tr.info.codec == "opus" ? cterm.audio_sub_opus : cterm.audio_sub_vorbis];
			if (fm[1] !== null && cterm.supports_audio_format(fm[0], fm[1]) === false)
				throw "Your terminal can't play " + tr.info.label + " files";
			base = 0;
			draw_all();
			start();
		}
		catch (ex) {
			tr = null;
			playing = false;
			err = String(ex).replace(/\x01/g, "");
		}
		draw_all();
	}

	function jump(i)
	{
		/* a text file called something.mod is passed over */
		var step = i >= cur ? 1 : -1;
		while (i >= 0 && i < playlist.length && i != cur && !music_playable(playlist[i].path, playlist[i].name))
			i += step;
		if (i < 0 || i >= playlist.length)
			return false;
		open_track(i);
		return true;
	}

	/* Stop, or play the song again from the beginning (SyncTERM can't pause) */
	function play_toggle()
	{
		if (!tr)
			return;
		if (playing) {
			stop();
			base = 0;
		}
		else
			start();
	}

	function set_volume(v)
	{
		volume = Math.max(0, Math.min(100, v));
		muted = false;
		if (playing)
			set_live_volume();
	}

	function mute_toggle()
	{
		muted = !muted;
		if (playing)
			set_live_volume();
	}

	/* ----- drawing ----- */

	function bar(x, y, w, frac)
	{
		frac = Math.max(0, Math.min(1, frac));
		var n = Math.round(frac * w), s = "\x01n\x01c";
		for (var i = 0; i < n; i++)
			s += MU_BAR_FULL;
		s += "\x01n\x01b";
		for (var j = n; j < w; j++)
			s += MU_BAR_EMPTY;
		put(x, y, s + "\x01n");
	}

	function draw_title()
	{
		var left = " Music Player", right = playlist.length > 1 ? "track " + (cur + 1) + " of " + playlist.length + " " : "";
		var mid = W - left.length - right.length;
		put(1, 1, "\x01n\x01h\x01w\x014" + left + music_pad("", Math.max(0, mid)) + right + "\x01n");
	}

	function draw_info()
	{
		var i = tr ? tr.info : null, tg = i ? i.tags : {};
		var title = tg.title || (playlist[cur] ? playlist[cur].name : ""), n = W - 4;
		put(3, 3, "\x01n\x01h\x01w" + music_pad(music_fit(title, n), n) + "\x01n");
		put(3, 4, "\x01n\x01c" + music_pad(music_fit(tg.artist || tg.artist2 || "", n), n) + "\x01n");
		put(3, 5, "\x01n\x01c" + music_pad(music_fit((tg.album || "") + (tg.year ? (tg.album ? "  " : "") + "(" + tg.year + ")" : ""), n), n) + "\x01n");
		var line = "";
		if (err)
			line = "\x01h\x01r" + music_fit(err, n);
		else if (i && i.native)
			line = "\x01n\x01w" + music_fit(i.label + (i.duration > 0 ? "   " + music_time(i.duration) : ""), n);
		else if (i)
			line = "\x01n\x01w" + music_fit(i.label + "   " + Math.round(i.bitrate / 1000) + " kbps   " + (i.sr / 1000).toFixed(1).replace(/\.0$/, "") + " kHz   " +
				(i.channels == 1 ? "Mono" : i.channels == 2 ? "Stereo" : i.channels + " channels") + "   " + music_time(i.duration), n);
		put(3, 6, music_pad("", n) + "\x01n");
		put(3, 6, line + "\x01n");
	}

	var BAR_X = 3, BAR_Y = 8, VOL_Y = 10, BTN_Y = 12;
	var lyric_sig = "";

	/* Karaoke words: the line being sung with the part already sung bright, the line before it and what follows.
	 * Drawn again only when something changes. */
	function draw_lyrics(force)
	{
		var ly = tr && tr.info.lyrics;
		if (!ly || !ly.length)
			return;
		var pos = playing ? position() : -1, cl = -1, sung = 0, k, j;
		if (pos >= 0) {
			for (k = 0; k < ly.length && ly[k].t <= pos; k++)
				cl = k;
			for (j = 0; cl >= 0 && j < ly[cl].parts.length && ly[cl].parts[j].t <= pos; j++)
				sung = j + 1;
		}
		var sig = cl + ":" + sung;
		if (!force && sig == lyric_sig)
			return;
		lyric_sig = sig;
		var top = BTN_Y + 2, n = rows - 2 - top + 1, width = art_img ? art_img.x - 1 - BAR_X : W - 4, first = Math.max(0, cl - 1);
		put(BAR_X, top - 1, "\x01n\x01w" + music_pad("", width));
		for (k = 0; k < n; k++) {
			var line = ly[first + k], s = "", used = 0;
			if (line) {
				var li = first + k;
				for (j = 0; j < line.parts.length && used < width; j++) {
					var txt = line.parts[j].text.substr(0, width - used);
					s += (li < cl ? "\x01n\x01b" : li > cl ? "\x01n\x01c" : j < sung ? "\x01h\x01y" : "\x01h\x01w") + txt;
					used += txt.length;
				}
			}
			put(BAR_X, top + k, s + "\x01n" + music_pad("", Math.max(0, width - used)));
		}
	}

	function draw_progress()
	{
		var dur = tr ? tr.info.duration : 0;
		var pos = dur > 0 ? Math.min(dur, position()) : position();
		var tw = 13;
		var w = W - BAR_X - tw - 2;
		bar(BAR_X, BAR_Y, w, dur ? pos / dur : 0);
		var ts = music_time(pos) + " / " + (dur > 0 || !tr || !tr.info.native ? music_time(dur) : "--:--");
		put(BAR_X + w + 1, BAR_Y, "\x01n\x01h\x01w" + music_pad(ts, tw) + "\x01n");
	}

	function draw_volume()
	{
		var w = 20, x = BAR_X + 8;
		put(BAR_X, VOL_Y, "\x01n\x01wVolume");
		regions.vol = { x1: x, x2: x + w - 1, y: VOL_Y };
		bar(x, VOL_Y, w, muted ? 0 : volume / 100);
		put(x + w + 1, VOL_Y, "\x01n\x01h\x01w" + music_pad(muted ? "muted" : volume + "%", 6) + "\x01n");
		var ax = x + w + 10, label = autoplay ? "Autoplay: On " : "Autoplay: Off";
		regions.auto = { x1: ax, x2: ax + label.length + 3, y: VOL_Y };
		put(ax, VOL_Y, "\x01n\x01h\x01y[ " + (autoplay ? "\x01g" : "\x01w") + label + " \x01y]\x01n");
	}

	function draw_buttons()
	{
		var defs = [
			["prev", "|<"], ["play", playing ? "Stop" : "Play"], ["next", ">|"], ["quit", "Quit"]
		];
		buttons = [];
		var x = BAR_X, s = "";
		for (var i = 0; i < defs.length; i++) {
			var label = "[ " + defs[i][1] + " ]";
			buttons.push({ x1: x, x2: x + label.length - 1, y: BTN_Y, id: defs[i][0] });
			put(x, BTN_Y, "\x01n\x01h\x01y[ \x01w" + defs[i][1] + " \x01y]\x01n");
			x += label.length + 1;
		}
	}

	/* The bottom line is the menu, made like the other screens' menus.  A short message, if there is one, goes on
	 * the line above it so that the menu can always be clicked. */
	function draw_help()
	{
		var msg = note && system.timer < note_until ? note : "";
		put(2, rows - 1, "\x01n\x01h\x01y" + music_pad(music_fit(msg, W - 2), W - 2) + "\x01n");
		/* the state of Autoplay is on the volume line */
		var items = [playing ? "(S)top" : "(S)tart", "(N/P) Track", "(Up/Dn) Volume", "(M)ute", "(A)utoplay"];
		items.push("(Esc) Quit");
		status_menu(" ", items, []);
	}

	/* ----- album art ----- */

	/* Is this a song that may have a cover?  Not MIDI files, modules and the like. */
	function art_wanted(t)
	{
		if (!want_art || !t || !t.info || t.info.native || MU_SYNTH_TYPES.concat(["voc", "8svx", "svx"]).indexOf(t.ext) >= 0)
			return false;
		var tg = t.info.tags || {};
		return !!(tg.picture || tg.mbid || tg.mbgid || ((tg.artist || tg.artist2) && (tg.album || tg.title)));
	}

	/* The room for the cover: the bottom right of the screen */
	function art_box()
	{
		if (!art_geo) {
			if (!cterm.supports_sixel()) {
				art_geo = { none: true };
			}
			else {
				var g = cterm.cterm_screen_geometry();
				/* The picture is shown on a screen that is 4:3 whatever its pixels (640x400 text mode is shown 4:3, so
				 * its pixels are 1.2 times as tall as wide); albumart_aspect overrides what that gives */
				var asp = ALBUMART_ASPECT > 0 ? ALBUMART_ASPECT : 0.75 * g.pxW / g.pxH;
				art_geo = { cw: g.cellW, ch: g.cellH, asp: Math.abs(asp - 1) < 0.03 ? 1 : Math.max(0.5, Math.min(2, asp)) };
			}
		}
		if (art_geo.none)
			return null;
		/* 25% bigger than the room under the buttons: it goes on up the right of the screen, below the volume line */
		var below = (rows - 2 - (BTN_Y + 2) + 1) * art_geo.ch;
		var top = VOL_Y + 1, nrows = rows - 2 - top + 1;
		if (nrows < 4 || below < 4 * art_geo.ch)
			return null;
		var side = Math.min(nrows * art_geo.ch, Math.round(below * 1.25));
		return { x: 0, y: top, maxw: side, maxh: side - (side % 6) };
	}

	/* Look for the cover of the song that is playing and show it */
	function art_load()
	{
		art_done_for = tr;
		if (!art_wanted(tr)) {
			mu_trace("album art: not for this song");
			return;
		}
		var box = art_box();
		if (!box) {
			mu_trace("album art: the terminal can't show pictures, or there is no room");
			return;
		}
		var tg = tr.info.tags;
		say("Looking for the album cover ...", 12);
		draw_help();
		var bytes = "";
		try {
			bytes = mu_art_find(tg.artist || tg.artist2 || "", tg.album || "", tg.title || "", tg.mbid, tg.mbgid, tg.picture);
		}
		catch (e) {
			log(LOG_WARNING, "univiewer: album art: " + e);
		}
		note = "";
		mu_trace("album art: " + (bytes.length ? bytes.length + " bytes" : "none found") + ", pixel aspect " + art_geo.asp.toFixed(2));
		var pic = bytes.length ? mu_art_sixel(bytes, box.maxw, box.maxh, art_geo.asp) : null;
		if (pic) {
			var cols = Math.ceil(pic.w / art_geo.cw);
			if (W - cols - 1 > 30)		/* the words need room too */
				art_img = { sixel: pic.sixel, w: pic.w, h: pic.h, cols: cols, x: W - cols, y: box.y };
		}
		draw_all();
	}

	function draw_art()
	{
		if (!art_img)
			return;
		console.gotoxy(art_img.x, art_img.y);
		var data = art_img.sixel, pos = 0;
		while (pos < data.length && bbs.online) {
			var space = console.output_buffer_space;
			if (space < 512) {
				mswait(2);
				continue;
			}
			var n = Math.min(space - 64, 8192, data.length - pos);
			console.write(data.substr(pos, n));
			pos += n;
		}
		console.line_counter = 0;
	}

	function draw_all()
	{
		console.clear();
		draw_title();
		draw_info();
		draw_progress();
		draw_volume();
		draw_buttons();
		draw_help();
		draw_lyrics(true);
		draw_art();
	}

	/* ----- input ----- */

	function click(m)
	{
		if (m.button !== 0)
			return null;
		for (var i = 0; i < buttons.length; i++) {
			var b = buttons[i];
			if (m.y == b.y && m.x >= b.x1 && m.x <= b.x2)
				return b.id;
		}
		var r = regions.auto;
		if (r && m.y == r.y && m.x >= r.x1 && m.x <= r.x2)
			return "auto";
		r = regions.vol;
		if (r && m.y == r.y && m.x >= r.x1 - 1 && m.x <= r.x2 + 1) {
			set_volume(Math.round((Math.max(r.x1, Math.min(r.x2, m.x)) - r.x1) / Math.max(1, r.x2 - r.x1) * 20) * 5);
			return "volume";
		}
		return null;
	}

	/* Do what a key (or a button's id) asks.  Returns true to quit. */
	function act(k)
	{
		var m;
		switch (k) {
			case "quit": case "q": case "Q": case "\x03": case "\x1b":
				return true;
			case " ": case "play": case "s": case "S":
				play_toggle();
				break;
			case KEY_UP: case "+": case "=": case "vup":
				set_volume(volume + 5);
				break;
			case KEY_DOWN: case "-": case "_": case "vdown":
				set_volume(volume - 5);
				break;
			case "m": case "M":
				mute_toggle();
				break;
			case "a": case "A": case "auto":
				autoplay = !autoplay;
				say("Autoplay " + (autoplay ? "on: the next song starts by itself" : "off: the player stops after each song"));
				break;
			case ">": case KEY_PAGEDN: case "]": case "next": case "n": case "N":
				if (!jump(cur + 1))
					say("That is the last song");
				break;
			case "<": case KEY_PAGEUP: case "[": case "prev": case "p": case "P":
				if (tr && position() > 3)
					open_track(cur);				/* like a CD player: first go back to the start */
				else if (!jump(cur - 1))
					say("That is the first song");
				break;
			default:
				break;
		}
		return false;
	}

	/* ----- the main loop ----- */

	try {
		open_track(cur);
		var lastdraw = 0, polled = 0;
		while (bbs.online) {
			var k = console.inkey(K_NONE, 200);
			if (bbs.sys_status & SS_ABORT) {		/* right mouse button */
				bbs.sys_status &= ~SS_ABORT;
				break;
			}
			if (k == "\x1b") {
				var mk = read_mouse();
				if (mk === false)
					break;							/* the Esc key itself */
				var bk = mk ? bar_key(mk) : null;		/* a click on the bottom menu */
				k = bk !== null ? bk : mk ? click(mk) : null;
				if (!k)
					continue;
				if (k == "volume")
					k = "";
			}
			if (k && act(k))
				break;
			if (want_art && tr && art_done_for !== tr)
				art_load();
			/* the song has finished: on to the next */
			var over = false;
			if (tr && playing) {
				if (tr.info.native) {
					/* ask the terminal once a second; a MIDI file's own length is the back-up if it doesn't answer */
					if (system.timer - polled >= 1) {
						polled = system.timer;
						over = native_state() === false;
					}
					if (tr.info.duration > 0 && position() >= tr.info.duration + 5)
						over = true;
				}
				else
					over = position() >= tr.info.duration - 0.05;
			}
			if (over) {
				if (autoplay && cur + 1 < playlist.length)
					jump(cur + 1);
				else {
					stop();
					base = 0;
					say(autoplay ? "End of the playlist" : "Song finished (A turns autoplay on)", 6);
				}
				continue;
			}
			if (tr && tr.info.lyrics && playing)
				draw_lyrics(false);
			var now = system.timer;
			if (k || now - lastdraw >= 0.5) {
				lastdraw = now;
				draw_progress();
				draw_volume();
				draw_buttons();
				if (k || note_dirty || (note && now > note_until)) {
					draw_help();
					note_dirty = false;
					if (now > note_until)
						note = "";
				}
			}
		}
	}
	finally {
		try { cterm.audio_flush(CH, 300); } catch (e) {}
		if (used_native)
			apc("A;Flush;C=" + NCH + ";O=300");
		mouse_clicks(clicks_were_on);
		bbs.sys_status = (bbs.sys_status & ~(SS_PAUSEON | SS_PAUSEOFF)) | (saved_status & (SS_PAUSEON | SS_PAUSEOFF));
		console.line_counter = 0;
		console.clear();
	}
}

/* The audio files beside entry (and entry's place among them), for a playlist */
function music_playlist_for(path)
{
	mu_trace("--- playlist: start");
	var dir = path.replace(/[^\/\\]*$/, ""), name = path.substr(dir.length);
	var list = [], files = directory(dir + "*"), idx = 0;
	files.sort(function (a, b) { var x = a.toLowerCase(), y = b.toLowerCase(); return x < y ? -1 : x > y ? 1 : 0; });
	for (var i = 0; i < files.length; i++) {
		var fn = files[i].substr(dir.length);
		/* By name only: opening every file to look inside took half a minute in a folder of 1300 MIDI files on a
		 * network disk.  The song chosen was checked by the caller, and the player looks inside the others when it
		 * gets to them. */
		if (/[\/\\]$/.test(files[i]) || MUSIC_TYPES.indexOf(mu_ext(fn)) < 0)
			continue;
		if (fn == name)
			idx = list.length;
		list.push({ name: fn, path: files[i] });
	}
	if (!list.length)
		list.push({ name: name, path: path });
	mu_trace("playlist: " + files.length + " files looked at, " + list.length + " songs");
	return { list: list, index: idx };
}

this;
