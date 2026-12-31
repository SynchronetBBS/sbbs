// playmidi.js

// Synchronet Module to play a MIDI file

// usage: playmidi.js [-d] [-r] [-c <channel>] [-t <file.ton>] <file.mid>
//
//  -c  play only the melody of this MIDI channel (0-15)
//  -d  debug output (list the channels, text and notes)
//  -r  play remotely, on the user's terminal. If it can play MIDI files (SyncTERM
//      v2.0 and later), all of the music is heard, unless -c is used. Any other
//      CTerm-based terminal plays the melody as ANSI music. Any key stops it.
//      Other terminals are sent only the text.
//  -t  also write the melody to a tone file, for playtone.js
//
// The melody is the highest notes of one channel, one at a time: by default, the
// first channel with notes, other than the drums (9). Without -r, it's played on
// the BBS computer's speaker.

require("toneplayer.js", "TonePlayer");

var midi=load({}, "midi_lib.js");

var REPEAT_GAP				=20		/* Silence between repeats of a note, in milliseconds */
var SHORTEST_DRUM			=100	/* in milliseconds: SyncTERM v2.0 may not play shorter ones */
var LOWEST_NOTE				=28		/* 41Hz: PC speakers (and Windows) can't go much lower */

/* Display text from the file (Latin-1 or UTF-8) in the user's character set,
   without its control characters, other than line endings */
function display(text)
{
	text=midi.to_utf8(text).replace(/\r\n?/g, "\n").replace(/[\x00-\x09\x0b-\x1f\x7f]/g, "").replace(/\n/g, "\r\n");
	if(js.global.console ? !console.term_supports(USER_UTF8) : system.platform=="Win32")	/* not in CP437 */
		text=text.replace(/\xc2\xa9/g, "(C)").replace(/\xc2\xae/g, "(R)").replace(/\xe2\x84\xa2/g, "(TM)");
	if(js.global.console)
		console.print(text, P_NOATCODES | P_NOPAUSE | P_UTF8);
	else
		write(system.platform=="Win32" ? utf8_decode(text) : text);
}

/* Display the details of any MIDI file: many contain no text */
function show_info(info)
{
	var secs=Math.round(info.seconds);
	var text=format("Length: %u:%02u, Tempo: %u BPM%s, Tracks: %u\r\n"
		,Math.floor(secs/60), secs%60, info.bpm, info.tempos>1 ? " (varies)" : "", info.tracks)
		+ "Instruments: " + info.instruments.join(", ");
	write(word_wrap(text, (js.global.console ? console.screen_columns : 80)-1).replace(/\s+$/, "") + "\r\n");
}

/* Play the whole file on a terminal that can, with the lyrics in time.
   Returns false if it can't. */
function play_native(data, events, lyrics)
{
	var cterm=load({}, "cterm_lib.js");
	if(!cterm.supports_midi())
		return false;
	data=midi.lengthen_drums(data, events, SHORTEST_DRUM);
	var playing=cterm.play_midi("playmidi_" + md5_calc(data, /* hex: */true) + ".mid", data);
	if(!playing)
		return false;

	writeln("Playing, hit a key to stop");
	var start=Date.now();
	var end=0;
	events.forEach(function(event) {
		if(event.note!==undefined)
			end=event.msec;
	});
	var lyric=0;
	while(!js.terminated && !console.aborted) {
		var now=Date.now()-start;
		while(lyric<lyrics.length && lyrics[lyric].msec<=now)
			display(lyrics[lyric++].text);
		if(now>=end)
			break;
		if(console.inkey(K_NONE, Math.min(100, end-now
			, lyric<lyrics.length ? Math.ceil(lyrics[lyric].msec-now) : 100)))
			break;
	}
	if(Date.now()-start<end)
		playing.stop();
	if(lyrics.length)
		writeln();
	return true;
}

function main(args)
{
	var filename;
	var tonefilename;
	var debug=false;
	var remote=false;
	var channel;
	var only=false;	/* a channel was specified */
	var i;

	for(i=0;i<args.length;i++) {
		switch(args[i]) {
			case "-d":
				debug=true;
				break;
			case "-r":
				remote=true;
				break;
			case "-c": /* channel */
				channel=parseInt(args[++i], 10);
				if(!(channel>=0 && channel<=15)) {
					alert("invalid channel (must be 0-15)");
					return;
				}
				only=true;
				break;
			case "-t": /* .ton file output */
				tonefilename=args[++i];
				break;
			default:
				filename=args[i];
				break;
		}
	}

	if(!filename) {
		alert("filename not specified");
		return;
	}
	if(remote && !js.global.console) {
		alert("Remote playback (-r) requires a user's terminal");
		return;
	}

	if(!file_exists(filename))
		filename=system.exec_dir + filename;

	var file = new File(filename);
	if(!file.open("rb", /* shareable: */true)) {
		alert("error " + file.error + " opening " + filename);
		return;
	}
	var data=file.read();
	file.close();

	var events=midi.parse(data);
	if(!events) {
		alert("not a MIDI file: " + filename);
		return;
	}

	/* Choose the channel */
	var info=midi.info(events);
	var channels=[];
	var part;
	info.channels.forEach(function(ch) {
		channels.push(ch.channel);
		if(debug)
			writeln("Channel " + ch.channel + ": " + ch.notes + " notes, " + ch.instrument);
		if(only ? ch.channel==channel : (!part && ch.channel!=midi.DRUM_CHANNEL))
			part=ch;
	});
	if(!channels.length || (only && !part)) {
		alert("no notes to play" + (channels.length ? " (channels with notes: " + channels.join(", ") + ")" : ""));
		return;
	}

	var lyrics=[];
	var titled=false;
	events.forEach(function(event) {
		if(event.text===undefined || !(event.type==midi.EVENT_TYPE_LYRIC || midi.readable(event.text)))
			return;
		if(event.type==midi.EVENT_TYPE_LYRIC)
			lyrics.push(event);
		else if(debug || (event.track==0 && event.tick==0 && event.type<=midi.EVENT_TYPE_TRACK_NAME)) {
			display(event.text + "\n");
			titled=true;
		}
	});
	if(lyrics.some(function(event) { return !/^\s*$/.test(event.text) && !midi.readable(event.text); }))
		lyrics=[];
	if(!titled)
		display(file_getname(filename) + "\n");
	show_info(info);

	if(!tonefilename && remote && !only && play_native(data, events, lyrics))
		return;

	/* Convert to tones, without the silence before the first */
	var melody=part ? midi.melody(events, part.channel) : [];
	if(!melody.length) {
		alert("no melody to play");
		return;
	}
	var tones=[];
	var time=melody[0].start;
	for(i=0; i<melody.length; i++) {
		var note=melody[i];
		var next=melody[i+1];
		if(note.start>time)
			tones.push({ freq: 0, start: time, ms: note.start-time });
		var ms=note.end-note.start;
		var gap=0;
		if(next && next.note==note.note && next.start-note.end<REPEAT_GAP)
			gap=Math.min(REPEAT_GAP, ms/4);
		var num=note.note;
		while(num<LOWEST_NOTE)
			num+=12;
		tones.push({ freq: 440*Math.pow(2, (num-69)/12), start: note.start, ms: ms-gap, note: note.note });
		time=note.end-gap;
	}

	if(tonefilename) {
		var tonefile=new File(tonefilename);
		if(!tonefile.open("w")) {
			alert("error " +tonefile.error+ " creating " + tonefilename);
			return;
		}
		var written=0;
		var total=0;
		tones.forEach(function(tone) {
			total+=tone.ms;
			var len=Math.round(total-written);	/* so that rounding doesn't add up */
			written+=len;
			if(len)
				tonefile.writeln((tone.freq ? Math.round(tone.freq) : "r") + " " + len);
		});
		tonefile.close();
	}

	if(tonefilename && remote && !only && play_native(data, events, lyrics))
		return;

	var player=new TonePlayer(remote);
	if(remote && !player.able)
		writeln("Not playing: your terminal can't, or you have sound turned off");
	else
		writeln("Playing the melody of channel " + part.channel + " (" + part.instrument + ")"
			+ (remote ? ", hit a key to stop" : ""));
	var lyric=0;
	for(i=0; i<tones.length && !player.aborted(); i++) {
		if(lyric<lyrics.length && lyrics[lyric].msec<=tones[i].start+1) {
			player.sync();
			while(lyric<lyrics.length && lyrics[lyric].msec<=tones[i].start+1)
				display(lyrics[lyric++].text);
		}
		if(debug)
			writeln((tones[i].freq ? "Note " + tones[i].note : "Rest") + " for " + Math.round(tones[i].ms) + "ms");
		player.tone(tones[i].freq, tones[i].ms);
	}
	player.finish();
	if(lyrics.length)
		writeln();
}

main(argv);
