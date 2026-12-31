// playtone.js

/* Tone Generation Utility (using PC speaker, not sound card) */

// usage: playtone.js [-d] [-r] <filename> | <note[oct]|freq|cmd> <dur|val> [...]
//
//  -d  debug output (display each line of the file)
//  -r  play remotely: as ANSI music on the user's terminal, if CTerm-based (e.g.
//      SyncTERM), rather than on the BBS computer's speaker. Notes play at the
//      nearest semitone, and any key stops them. Other terminals are sent only
//      the text (V commands).
//
// See tone/example.ton for the file format; the commands are the same on the
// command line, e.g.: playtone.js -r t 200 c 1 d 1 e 2

require("sbbsdefs.js", "K_NONE");

var REVISION = "$Revision: 1.4 $".split(' ')[1];

var NO_VISUAL		=(1<<3)

var mode=0; 	/* Optional modes */
var t=1;		/* Timing */
var s=0;		/* Stacato */
var octave=4;	/* Default octave */
var stop=false;

var pitch=523.50/32.0;	 /* low 'C' */

/* Remote playback (ANSI music) */
var REMOTE_BATCH	=1000;	/* Most to send at once, in milliseconds: what still plays after an abort */
var REMOTE_LEAD		=100;	/* Send this long before the previous notes end, so there's no gap */
var remote=false;
var remote_able=false;	/* The terminal can play ANSI music */
var remote_notes="";	/* Notes not sent yet ... */
var remote_len=0;		/* ... and their duration */
var remote_end=0;		/* When the notes already sent will end */
var remote_carry=0;		/* Duration owed, from rounding */
var remote_lengths={};
var remote_stopped=false;	/* The user hit a key */

function aborted()
{
	return js.terminated || (remote && (remote_stopped || console.aborted));
}

/* The tempo and note length nearest to a duration, as CTerm calculates it */
function remote_length(ms)
{
	if(remote_lengths[ms])
		return remote_lengths[ms];
	var best;
	for(var dot=0; dot<2; dot++) {
		for(var len=1; len<=64; len*=2) {
			for(var tempo=32; tempo<=255; tempo++) {
				var actual=Math.floor(Math.floor((dot ? 360000 : 240000)/tempo)/len);
				if(!best || Math.abs(actual-ms) < Math.abs(best.ms-ms))
					best={ ms: actual, prefix: "T"+tempo+"L"+len, suffix: dot ? "." : "" };
			}
		}
	}
	return remote_lengths[ms]=best;
}

function remote_wait(until)
{
	var ms;
	while(!aborted() && (ms=until-Date.now()) > 0)
		if(console.inkey(K_NONE, Math.min(ms, 100)))
			remote_stopped=true;
}

function remote_flush()
{
	if(!remote_notes)
		return;
	remote_wait(remote_end-REMOTE_LEAD);
	if(!aborted()) {
		console.play_notes(remote_notes);
		remote_end=Math.max(remote_end, Date.now())+remote_len;
	}
	remote_notes="";
	remote_len=0;
}

/* Play a tone, or a rest if freq is 0 */
function remote_tone(freq, ms)
{
	var note="P";

	if(!remote_able)
		return;
	if(freq) {
		/* By number: N0 is the C at 65.4Hz, N71 the highest note */
		var num=Math.round(12*Math.log(freq/65.406)/Math.LN2);
		while(num<0)
			num+=12;
		while(num>71)
			num-=12;
		note="N"+num;
	}
	ms+=remote_carry;
	while(ms>=14 && !aborted()) {	/* the shortest note */
		var length=remote_length(Math.min(Math.round(ms), 11250));	/* the longest */
		remote_notes+=length.prefix+note+length.suffix;
		remote_len+=length.ms;
		ms-=length.ms;
		if(remote_len>=REMOTE_BATCH)
			remote_flush();
	}
	remote_carry=ms;
}

function tone(freq, ms)
{
	if(remote)
		remote_tone(freq, ms);
	else if(freq)
		beep(freq, ms);
	else
		sleep(ms);
}

function is_digit(ch)
{
	return ch>='0' && ch<='9';
}

function play(freq, dur)
{
	var	notes=['c',' ','d',' ','e','f',' ','g',' ','a',' ','b'];
	var	sharp=['B','C',' ','D',' ','E','F',' ','G',' ','A',' '];
	var	i,n,o,d;
	var len;
	var	f;

//	writeln("play " + freq + ", " + dur);

	if(dur==undefined)
		dur="0";

	d=parseFloat(dur);
	if(isNaN(f=parseInt(freq)))
		switch(freq.charAt(0).toUpperCase()) {
			case 'O':               /* default octave */
				if(is_digit(dur.charAt(0)))
					octave=d;
				else
					octave+=d;
				return;
			case 'P':               /* pitch variation */
				if(is_digit(dur.charAt(0)))
					pitch=parseFloat(dur)/32.0;
				else
					pitch+=parseFloat(dur);
				return;
			case 'R':               /* rest */
				f=0;
				break;
			case 'S':               /* stacato */
				if(is_digit(dur.charAt(0)))
					s=d;
				else
					s+=d;
				return;
			case 'T':               /* time adjust */
				t=d;
				return;
			case 'V':
				if(mode&NO_VISUAL)
					return;
				if(remote) {	/* in time with the notes */
					remote_flush();
					remote_wait(remote_end-REMOTE_LEAD);
				}
				if(dur.charAt(dur.length-1)=='\\')
					write(truncstr(dur,'\\'));
				else
					writeln(dur);
				return;
			case 'Q':
			case 'X':               /* exit */
				stop=true;
				break;;
			default:
				for(n=0;notes[n];n++)
					if(freq.charAt(0)==notes[n] || freq.charAt(0)==sharp[n])
						break;
				if(parseInt(freq.charAt(1)))
					o=(freq.charAt(1)&0xf);
				else
					o=octave;
				f=pitch*Math.pow(2,o+n/12);
				break; 
	}

	if(t>10)
		len=(d*t)-(d*s);
	else
		len=d*t;
	if(isNaN(len))
		return;
	tone(f,len);
	if(s) {
		if(t>10)
			tone(0,d*s);
		else
			tone(0,s);
	}
}


printf("\r\nSynchronet Tone Generation Module %s\r\n\r\n", REVISION);

var debug=false;
var args=[];
var i;

for(i=0;i<argc;i++) {
	switch(argv[i]) {
		case "-d":
			debug=true;
			break;
		case "-r":
			remote=true;
			break;
		default:
			args.push(String(argv[i]));
			break;
	}
}
if(args.length<1) {
	alert("No filename specified");
	exit();
}
if(remote) {
	if(!js.global.console) {
		alert("Remote playback (-r) requires a user's terminal");
		exit();
	}
	remote_able=Boolean(console.play_notes) && console.play_notes("MBML");
}

if(args.length>1) {	/* notes and commands, in pairs */
	for(i=0; i<args.length && !aborted() && !stop; i+=2)
		play(args[i], args[i+1]);
} else {
	var filename=args[0];
	if(!file_exists(filename))
		filename = system.exec_dir + filename;
	var file = new File(filename);
	if(!file.open("r")) {
		alert("Error " + file.error + " opening " + file.name);
		exit();
	}
	var lines=file.readAll();
	file.close();

	for(i=0; i<lines.length && !aborted() && !stop; i++) {
		if(debug)
			writeln(lines[i]);
		if(!/^[A-Za-z0-9]/.test(lines[i]))	/* comment */
			continue;
		var token=truncsp(lines[i]).split(/\s+/);
		play(token.shift(), token.join(' '));
	}
}

if(remote_able) {
	remote_flush();
	remote_wait(remote_end);
	console.play_notes("MFMNT120L4");	/* CTerm's defaults, for the next tune */
}
