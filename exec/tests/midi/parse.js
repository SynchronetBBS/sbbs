// Test midi_lib.js: running status, tempo changes, merged tracks, and the melody

var midi = load({}, js.exec_dir + "../../load/midi_lib.js");

function str(bytes)
{
	return bytes.map(function(b) { return String.fromCharCode(b); }).join("");
}

function u32(n)
{
	return [n >>> 24, (n >> 16) & 0xff, (n >> 8) & 0xff, n & 0xff];
}

function track(bytes)
{
	bytes = bytes.concat([0, 0xff, 0x2f, 0]);
	return "MTrk" + str(u32(bytes.length).concat(bytes));
}

function check(name, actual, expected)
{
	if (JSON.stringify(actual) != JSON.stringify(expected))
		throw new Error(name + ": " + JSON.stringify(actual) + " instead of " + JSON.stringify(expected));
}

var data = "MThd" + str(u32(6).concat([0, 1, 0, 3, 0, 100]))	// 100 ticks/quarter-note
	+ track([
		0, 0xff, 0x51, 3, 0x0f, 0x42, 0x40,			// 1000 ms/quarter-note
		100, 0xf0, 3, 0x7e, 0x7f, 0xf7,				// System Exclusive
		100, 0xff, 0x51, 3, 0x07, 0xa1, 0x20		// 500 ms/quarter-note, at 2000 ms
	])
	+ track([0, 0x99, 36, 64, 50, 36, 0])			// drums
	+ track([
		0, 0xc2, 5,									// program change
		100, 0x92, 48, 64, 0, 67, 64,				// chord
		100, 67, 0, 0, 48, 0, 0, 67, 64,			// repeated note
		100, 67, 0, 0, 67, 64,
		100, 64, 64, 10, 67, 0, 90, 64, 0,			// overlapping, lower note
		0, 0xff, 5, 2, 0x6c, 0x61,					// lyric
		0, 0x92, 69, 64, 100, 0x82, 69, 64
	]);

function melody(data, channel)
{
	return midi.melody(midi.parse(data), channel).map(function(n) {
		return [n.note, Math.round(n.start), Math.round(n.end)];
	});
}

var expected = [[67, 1000, 2000], [67, 2000, 2500], [67, 2500, 3050], [64, 3050, 3500], [69, 3500, 4000]];
check("melody", melody(data, 2), expected);
check("drums", melody(data, 9), [[36, 0, 500]]);
check("no notes", melody(data, 0), []);
check("lyric", midi.parse(data).filter(function(e) { return e.text !== undefined; }).map(function(e) {
	return [e.text, e.type, Math.round(e.msec)];
}), [["la", midi.EVENT_TYPE_LYRIC, 3500]]);
var info = midi.info(data);
check("info", [info.seconds, info.bpm, info.tempos, info.tracks], [4, 60, 2, 3]);
check("instruments", info.channels, [
	{ channel: 2, notes: 6, instrument: "Electric Piano 2" },
	{ channel: 9, notes: 1, instrument: "Drums" }
]);
check("instrument names", info.instruments, ["Electric Piano 2", "Drums"]);
check("Latin-1", midi.to_utf8("\xa9 Caf\xe9"), "\xc2\xa9 Caf\xc3\xa9");
check("UTF-8", midi.to_utf8("Caf\xc3\xa9"), "Caf\xc3\xa9");
check("readable", [midi.readable("\xa9 Caf\xe9"), midi.readable("\x83\x74\x83\x42"), midi.readable(" ")], [true, false, false]);
check("RIFF", melody("RIFF" + str(u32(0)) + "RMIDdata" + str(u32(0)) + data, 2), expected);
check("not MIDI", midi.parse("not a MIDI file"), null);
check("empty", midi.parse(""), null);
for (var i = 0; i < data.length; i++)	// truncated files don't throw or hang
	midi.parse(data.substr(0, i));

// Short drum notes: a repeat, a note of no length, and one that's long enough
var drums = "MThd" + str(u32(6).concat([0, 0, 0, 1, 0, 100]))	// 5 ms/tick
	+ track([0, 0x99, 36, 64, 1, 36, 0, 9, 36, 64, 1, 36, 0, 0, 38, 64, 0, 38, 0, 0, 42, 64, 50, 42, 0]);

function drum_notes(data)
{
	var on = {};
	var notes = [];
	midi.parse(data).forEach(function(event) {
		if (event.on)
			on[event.note] = event.tick;
		else if (on[event.note] !== undefined) {
			notes.push([event.note, on[event.note], event.tick]);
			delete on[event.note];
		}
	});
	return notes;
}

var longer = midi.lengthen_drums(drums, midi.parse(drums), 100);
check("drums", drum_notes(longer), [[36, 0, 9], [36, 10, 30], [38, 11, 31], [42, 11, 61]]);
check("drums header", [midi.parse(longer).format, midi.parse(longer).tracks], [1, 2]);
check("drums unchanged", midi.lengthen_drums(longer, midi.parse(longer), 40) == longer, true);
// A second hit before the first ends: neither end may cut the third hit short
var overlap = "MThd" + str(u32(6).concat([0, 0, 0, 1, 0, 100]))
	+ track([0, 0x99, 36, 64, 2, 36, 64, 1, 36, 0, 1, 36, 0, 26, 36, 64, 1, 36, 0]);
check("overlapping drums", midi.parse(midi.lengthen_drums(overlap, midi.parse(overlap), 100)).filter(function(event) {
	return event.note == 36;
}).map(function(event) {
	return [event.tick, event.on];
}), [[0, true], [2, true], [22, false], [22, false], [30, true], [50, false]]);

var rmi = "RIFF" + str([drums.length + 12, 0, 0, 0]) + "RMIDdata" + str([drums.length, 0, 0, 0]) + drums;
check("drums in RIFF", midi.lengthen_drums(rmi, midi.parse(rmi), 100) == longer, true);
