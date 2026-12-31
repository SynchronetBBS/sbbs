// midi_lib.js

// Library to read Standard MIDI files (.mid, .kar, .rmi)
//
// Example:
//	var midi = load({}, "midi_lib.js");
//	var data = file.read();		/* opened "rb" */
//	var events = midi.parse(data);
//	var notes = midi.melody(events, /* channel: */0);
//	var info = midi.info(data);		/* length, tempo, instruments, etc. */
//
// To play a MIDI file on the user's terminal, see play_midi() in cterm_lib.js

/* Meta-Event types */
var EVENT_TYPE_TEXT			=0x01
var EVENT_TYPE_COPYRIGHT	=0x02
var EVENT_TYPE_TRACK_NAME	=0x03
var EVENT_TYPE_LYRIC		=0x05
var EVENT_TYPE_END_OF_TRACK	=0x2f
var EVENT_TYPE_TEMPO		=0x51

/* MIDI Channel Voice Messages (upper nibble) */
var EVENT_TYPE_NOTE_OFF		=0x80
var EVENT_TYPE_NOTE_ON		=0x90
var EVENT_TYPE_PROGRAM		=0xc0
var EVENT_TYPE_PRESSURE		=0xd0

var DRUM_CHANNEL			=9

/* General MIDI instruments (programs) */
var instruments=[
	"Acoustic Grand Piano", "Bright Acoustic Piano", "Electric Grand Piano", "Honky-tonk Piano", "Electric Piano 1", "Electric Piano 2", "Harpsichord", "Clavinet",
	"Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Xylophone", "Tubular Bells", "Dulcimer",
	"Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ", "Reed Organ", "Accordion", "Harmonica", "Tango Accordion",
	"Nylon Guitar", "Steel Guitar", "Jazz Guitar", "Clean Guitar", "Muted Guitar", "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics",
	"Acoustic Bass", "Fingered Bass", "Picked Bass", "Fretless Bass", "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2",
	"Violin", "Viola", "Cello", "Contrabass", "Tremolo Strings", "Pizzicato Strings", "Orchestral Harp", "Timpani",
	"String Ensemble 1", "String Ensemble 2", "Synth Strings 1", "Synth Strings 2", "Choir Aahs", "Voice Oohs", "Synth Voice", "Orchestra Hit",
	"Trumpet", "Trombone", "Tuba", "Muted Trumpet", "French Horn", "Brass Section", "Synth Brass 1", "Synth Brass 2",
	"Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe", "English Horn", "Bassoon", "Clarinet",
	"Piccolo", "Flute", "Recorder", "Pan Flute", "Blown Bottle", "Shakuhachi", "Whistle", "Ocarina",
	"Square Lead", "Sawtooth Lead", "Calliope Lead", "Chiff Lead", "Charang Lead", "Voice Lead", "Fifths Lead", "Bass and Lead",
	"New Age Pad", "Warm Pad", "Polysynth Pad", "Choir Pad", "Bowed Pad", "Metallic Pad", "Halo Pad", "Sweep Pad",
	"Rain Effect", "Soundtrack Effect", "Crystal Effect", "Atmosphere Effect", "Brightness Effect", "Goblins Effect", "Echoes Effect", "Sci-fi Effect",
	"Sitar", "Banjo", "Shamisen", "Koto", "Kalimba", "Bagpipe", "Fiddle", "Shanai",
	"Tinkle Bell", "Agogo", "Steel Drums", "Woodblock", "Taiko Drum", "Melodic Tom", "Synth Drum", "Reverse Cymbal",
	"Guitar Fret Noise", "Breath Noise", "Seashore", "Bird Tweet", "Telephone Ring", "Helicopter", "Applause", "Gunshot"
];

/* Read each track in turn, calling the handler's functions (all are optional):
	note(tick, channel, note, on, pos)
	program(tick, channel, program)
	tempo(tick, usec_per_qnote)
	text(tick, track, text, type)
   Returns { format, tracks, msec_per_tick() }, or null if the data isn't a MIDI file. */
function read(data, handler)
{
	var pos=0;
	var header={};
	var ticks_per_qnote=480;
	var msec_per_tick=0;	/* set only if the file's timing is in frames/second */

	function number(bytes)
	{
		var val=0;
		while(bytes--)
			val=val*256 + (pos<data.length ? data.charCodeAt(pos++) : 0);
		return val;
	}

	function variable()
	{
		var val=0;
		var b;
		do {
			b=number(1);
			val=val*128 + (b&0x7f);
		} while(b&0x80);
		return val;
	}

	function string(length)
	{
		var str=data.substr(pos, length);
		pos+=str.length;
		return str;
	}

	if(data.substr(0, 4)=="RIFF" && data.substr(8, 4)=="RMID")	/* .rmi file */
		pos=20;
	if(string(4)!="MThd")
		return null;
	var length=number(4);
	var end=pos+length;
	header.format=number(2);
	header.tracks=number(2);
	var division=number(2);
	if(division&0x8000)
		msec_per_tick=1000/((256-(division>>8))*((division&0xff) || 1));
	else if(division)
		ticks_per_qnote=division;
	pos=end;

	for(var track=0; pos+8<=data.length && !js.terminated; ) {
		var type=string(4);
		length=number(4);
		end=Math.min(pos+length, data.length);
		if(type=="MTrk") {
			var tick=0;
			var running=0;
			while(pos<end && !js.terminated) {
				tick+=variable();
				var status=running;
				if(data.charCodeAt(pos)&0x80)
					status=number(1);
				else if(!running)
					break;	/* invalid */
				if(status==0xff) {	/* Meta-Event */
					var meta=number(1);
					length=variable();
					var next=pos+length;
					if(meta==EVENT_TYPE_END_OF_TRACK)
						break;
					if(meta==EVENT_TYPE_TEMPO) {
						if(handler.tempo)
							handler.tempo(tick, number(3));
					}
					else if(meta>=EVENT_TYPE_TEXT && meta<0x10 && handler.text)
						handler.text(tick, track, string(length), meta);
					pos=next;
				}
				else if(status>=0xf0) {	/* System Exclusive */
					running=0;
					length=variable();
					pos+=length;
				}
				else {
					running=status;
					var command=status&0xf0;
					var note_pos=pos;
					var data1=number(1);
					var data2=0;
					if(command!=EVENT_TYPE_PROGRAM && command!=EVENT_TYPE_PRESSURE)
						data2=number(1);
					if(command==EVENT_TYPE_NOTE_ON || command==EVENT_TYPE_NOTE_OFF) {
						if(handler.note)
							handler.note(tick, status&0x0f, data1
								,command==EVENT_TYPE_NOTE_ON && data2>0, note_pos);
					}
					else if(command==EVENT_TYPE_PROGRAM && handler.program)
						handler.program(tick, status&0x0f, data1&0x7f);
				}
			}
			track++;
		}
		pos=end;
	}

	header.msec_per_tick=function(tempo) {
		return msec_per_tick || tempo/1000/ticks_per_qnote;
	};
	return header;
}

/* Return the note, tempo, and text events of all tracks, in the order they occur,
   or null if the data (a string) isn't a MIDI file. Each event has a time (msec) and:
   { channel, note, on, pos }, { channel, program }, { tempo } or { text, type, track }.
   pos is the offset of the note number in the data.
   The array also has the properties: format, tracks, and msec_per_tick() (of a tempo). */
function parse(data)
{
	var events=[];
	var header=read(data, {
		note: function(tick, channel, note, on, pos) {
			events.push({ tick: tick, channel: channel, note: note, on: on, pos: pos });
		},
		program: function(tick, channel, program) {
			events.push({ tick: tick, channel: channel, program: program });
		},
		tempo: function(tick, tempo) {
			events.push({ tick: tick, tempo: tempo });
		},
		text: function(tick, track, text, type) {
			events.push({ tick: tick, track: track, text: text, type: type });
		}
	});
	if(!header)
		return null;
	events.format=header.format;
	events.tracks=header.tracks;
	events.msec_per_tick=header.msec_per_tick;

	/* Merge the tracks. At the same tick: notes end before others begin */
	var i;
	for(i=0; i<events.length; i++)
		events[i].index=i;
	events.sort(function(a, b) {
		return (a.tick-b.tick) || ((a.on ? 1:0)-(b.on ? 1:0)) || (a.index-b.index);
	});

	/* Convert ticks to milliseconds */
	var tempo=500000;	/* usec/quarter-note (120 bpm) */
	var msec=0;
	var last=0;
	for(i=0; i<events.length; i++) {
		msec+=(events[i].tick-last)*events.msec_per_tick(tempo);
		last=events[i].tick;
		events[i].msec=msec;
		if(events[i].tempo)
			tempo=events[i].tempo;
	}
	return events;
}

/* Return the data with its drum notes made at least this long (or until the same drum's
   next note). A drum's sound normally ignores the end of its note, so some files have
   notes of just a few milliseconds, but SyncTERM v2.0 mostly doesn't play those.
   The original ends are changed to end note 0 instead (unused) and the new ends are
   added as another track. */
function lengthen_drums(data, events, min_msec)
{
	function be(val, bytes)
	{
		var str="";
		while(bytes--)
			str+=String.fromCharCode((val>>>(bytes*8))&0xff);
		return str;
	}

	function variable(val)
	{
		var str=String.fromCharCode(val&0x7f);
		while(val>>>=7)
			str=String.fromCharCode(0x80|(val&0x7f)) + str;
		return str;
	}

	if(events.format>1)	/* the tracks aren't played together */
		return data;

	var tempo=500000;
	var wanted={};	/* by note: when its latest start should end, */
	var open={};	/* its ends since then */
	var ends=[];
	events.forEach(function(event) {
		if(event.tempo)
			tempo=event.tempo;
		if(event.channel!==DRUM_CHANNEL || event.note===undefined)
			return;
		var note=event.note;
		if(!event.on) {
			var end={ note: note, tick: event.tick, pos: event.pos, wanted: wanted[note], limit: Infinity };
			ends.push(end);
			(open[note] || (open[note]=[])).push(end);
			return;
		}
		wanted[note]=event.tick + Math.ceil(min_msec/events.msec_per_tick(tempo));
		open[note]=(open[note] || []).filter(function(end) {
			/* A note of no length: its end was sorted before it */
			if(end.tick==event.tick && end.pos>event.pos) {
				end.wanted=wanted[note];
				return true;
			}
			end.limit=event.tick-1;
			return false;
		});
	});
	ends=ends.filter(function(end) {
		end.new_tick=Math.min(end.wanted, end.limit);
		return end.new_tick>end.tick;	/* false if it had no start */
	});
	if(!ends.length)
		return data;

	ends.sort(function(a, b) { return a.pos-b.pos; });
	var out=[];
	var pos=0;
	ends.forEach(function(end) {
		out.push(data.substring(pos, end.pos), "\0");
		pos=end.pos+1;
	});
	out.push(data.substr(pos));
	data=out.join("");

	ends.sort(function(a, b) { return a.new_tick-b.new_tick; });
	var last=0;
	var track=ends.map(function(end) {
		var delta=end.new_tick-last;
		last=end.new_tick;
		return variable(delta) + String.fromCharCode(EVENT_TYPE_NOTE_OFF|DRUM_CHANNEL, end.note, 64);
	}).join("") + "\x00\xff\x2f\x00";

	if(data.substr(0, 4)=="RIFF")	/* .rmi file */
		data=data.substr(20, data.charCodeAt(16) + data.charCodeAt(17)*0x100
			+ data.charCodeAt(18)*0x10000 + data.charCodeAt(19)*0x1000000);
	/* The new track is first, in case the last one is truncated */
	var header=8 + data.charCodeAt(7);
	return data.substr(0, 8) + be(1, 2) + be(events.tracks+1, 2) + data.substring(12, header)
		+ "MTrk" + be(track.length, 4) + track + data.substr(header);
}

/* Return the highest notes of a channel, one at a time: { note, start, end } */
function melody(events, channel)
{
	var notes=[];
	var held=[];	/* notes that are on, oldest first */
	var current=null;

	function start(note, msec)
	{
		current={ note: note, start: msec, end: msec };
		notes.push(current);
	}

	function stop(msec)
	{
		current.end=msec;
		current=null;
	}

	for(var i=0; i<events.length; i++) {
		var event=events[i];
		if(event.channel!==channel || event.note===undefined)
			continue;
		var h;
		for(h=0; h<held.length && held[h].note!=event.note; h++)
			;
		if(event.on) {
			if(h<held.length)
				held.splice(h, 1);
			held.push({ note: event.note, start: event.msec });
			if(!current || event.note>=current.note) {
				if(current)
					stop(event.msec);
				start(event.note, event.msec);
			}
			continue;
		}
		if(h==held.length)
			continue;
		held.splice(h, 1);
		if(!current || current.note!=event.note)
			continue;
		/* A lower note that began during this one is next (they overlapped).
		   One that began before or with it is accompaniment. */
		var began=current.start;
		var next=null;
		stop(event.msec);
		for(h=0; h<held.length; h++) {
			if(held[h].start>began && (!next || held[h].note>next.note))
				next=held[h];
		}
		if(next)
			start(next.note, event.msec);
	}
	if(current)
		stop(events[events.length-1].msec);
	return notes.filter(function(n) { return n.end>n.start; });
}

/* Can the text (from a text event) be displayed? It could be in another encoding (e.g.
   Shift JIS), which MIDI files don't identify: bytes that are undefined, or rare, in
   Latin-1 text. */
function readable(text)
{
	return /\S/.test(text) && (str_is_utf8(text) || !/[\x80-\x84\x86-\x90\x98\x9a-\x9f]/.test(text));
}

/* Return the text (Latin-1 or UTF-8) as UTF-8 */
function to_utf8(text)
{
	if(str_is_utf8(text))
		return text;
	return text.replace(/[\x80-\x9f]/g, "").replace(/[\xa0-\xff]/g, function(ch) {
		return utf8_encode(ch.charCodeAt(0));
	});
}

/* Return the details of a MIDI file, or null if the data isn't one:
	seconds: to the end of the last note
	bpm: the tempo of the first note
	tempos: how many tempos there are
	tracks, format
	title: the first readable name in the first track (undefined if none)
	channels: those with notes, in order: { channel, notes, instrument }, the
		instrument being that of its first note
	instruments: the names of those, without duplicates
   Unlike parse(), this uses little memory, however large the file. */
function info(data)
{
	var MAX_CHANGES=20000;	/* of tempo, or of a channel's instrument */
	var tempos=[];
	var programs=[];
	var first=[];		/* by channel: the start of its first note */
	var counts=[];
	var start=Infinity;
	var last=0;
	var title;

	var header=read(data, {
		note: function(tick, channel, note, on) {
			if(tick>last)
				last=tick;
			if(!on)
				return;
			counts[channel]=(counts[channel] || 0)+1;
			if(!(tick>=first[channel]))
				first[channel]=tick;
			if(tick<start)
				start=tick;
		},
		program: function(tick, channel, program) {
			var list=programs[channel] || (programs[channel]=[]);
			if(list.length<MAX_CHANGES)
				list.push({ tick: tick, program: program });
		},
		tempo: function(tick, tempo) {
			if(tempo && tempos.length<MAX_CHANGES)
				tempos.push({ tick: tick, tempo: tempo, index: tempos.length });
		},
		text: function(tick, track, text, type) {
			if(title===undefined && track==0 && type==EVENT_TYPE_TRACK_NAME && readable(text))
				title=text;
		}
	});
	if(!header)
		return null;

	tempos.sort(function(a, b) { return (a.tick-b.tick) || (a.index-b.index); });
	var tempo=500000;
	var first_tempo=tempo;
	var different={};
	var msec=0;
	var tick=0;
	tempos.forEach(function(change) {
		different[change.tempo]=true;
		if(change.tick<=start)
			first_tempo=change.tempo;
		if(change.tick<last) {
			msec+=(change.tick-tick)*header.msec_per_tick(tempo);
			tick=change.tick;
			tempo=change.tempo;
		}
	});
	msec+=(last-tick)*header.msec_per_tick(tempo);

	var channels=[];
	for(var channel=0; channel<16; channel++) {
		if(!counts[channel])
			continue;
		var latest={ tick: 0, program: 0 };
		(programs[channel] || []).forEach(function(change) {
			if(change.tick<=first[channel] && change.tick>=latest.tick)
				latest=change;
		});
		channels.push({ channel: channel, notes: counts[channel]
			,instrument: channel==DRUM_CHANNEL ? "Drums" : instruments[latest.program] });
	}
	var names=channels.map(function(channel) { return channel.instrument; });
	return {
		seconds: msec/1000,
		bpm: Math.round(60000000/first_tempo),
		tempos: Math.max(1, Object.keys(different).length),
		format: header.format,
		tracks: header.tracks,
		title: title,
		channels: channels,
		instruments: names.filter(function(name, i) { return names.indexOf(name)==i; })
	};
}

this;
