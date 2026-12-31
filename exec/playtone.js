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

require("toneplayer.js", "TonePlayer");

var REVISION = "2.0";

var NO_VISUAL		=(1<<3)

var mode=0; 	/* Optional modes */
var t=1;		/* Timing */
var s=0;		/* Stacato */
var octave=4;	/* Default octave */
var stop=false;

var pitch=523.50/32.0;	 /* low 'C' */

var remote=false;
var player;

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
				player.sync();	/* in time with the notes */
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
	player.tone(f,len);
	if(s) {
		if(t>10)
			player.tone(0,d*s);
		else
			player.tone(0,s);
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
if(remote && !js.global.console) {
	alert("Remote playback (-r) requires a user's terminal");
	exit();
}
player=new TonePlayer(remote);

if(args.length>1) {	/* notes and commands, in pairs */
	for(i=0; i<args.length && !player.aborted() && !stop; i+=2)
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

	for(i=0; i<lines.length && !player.aborted() && !stop; i++) {
		if(debug)
			writeln(lines[i]);
		if(!/^[A-Za-z0-9]/.test(lines[i]))	/* comment */
			continue;
		var token=truncsp(lines[i]).split(/\s+/);
		play(token.shift(), token.join(' '));
	}
}

player.finish();
