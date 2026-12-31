// toneplayer.js

// Library to play a tune, one tone at a time, on the BBS computer's speaker or
// remotely: as ANSI music on the user's terminal, if CTerm-based (e.g. SyncTERM)
//
// Example:
//	require("toneplayer.js", "TonePlayer");
//	var player = new TonePlayer(/* remote: */true);
//	player.tone(440, 500);	/* Hz, milliseconds */
//	player.sync();			/* before displaying text in time with the next tone */
//	player.tone(0, 250);	/* rest */
//	player.finish();		/* when done, always */

require("sbbsdefs.js", "K_NONE");

/* Remote playback requires a user's terminal (the console object) */
function TonePlayer(remote)
{
	this.remote=Boolean(remote);
	this.able=this.remote && Boolean(console.play_notes)	/* The terminal can play ANSI music */
		&& console.play_notes("MBML");
	this.stopped=false;	/* The user hit a key */
	this.notes="";		/* Notes not sent yet ... */
	this.len=0;			/* ... and their duration */
	this.end=0;			/* When the notes already sent will end */
	this.carry=0;		/* Duration owed, from rounding */
	this.lengths={};
}

TonePlayer.prototype.BATCH	=1000;	/* Most to send at once, in milliseconds: what still plays after an abort */
TonePlayer.prototype.LEAD	=100;	/* Send this long before the previous notes end, so there's no gap */

TonePlayer.prototype.aborted = function()
{
	return js.terminated || (this.remote && (this.stopped || console.aborted));
}

/* The tempo and note length nearest to a duration, as CTerm calculates it */
TonePlayer.prototype.note_length = function(ms)
{
	if(this.lengths[ms])
		return this.lengths[ms];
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
	return this.lengths[ms]=best;
}

TonePlayer.prototype.wait = function(until)
{
	var ms;
	while(!this.aborted() && (ms=until-Date.now()) > 0)
		if(console.inkey(K_NONE, Math.min(ms, 100)))
			this.stopped=true;
}

TonePlayer.prototype.flush = function()
{
	if(!this.notes)
		return;
	this.wait(this.end-this.LEAD);
	if(!this.aborted()) {
		console.play_notes(this.notes);
		this.end=Math.max(this.end, Date.now())+this.len;
	}
	this.notes="";
	this.len=0;
}

/* Play a tone, or a rest if freq is 0 */
TonePlayer.prototype.tone = function(freq, ms)
{
	if(!this.remote) {
		if(freq)
			beep(freq, ms);
		else
			sleep(ms);
		return;
	}
	if(!this.able)
		return;

	var note="P";
	if(freq) {
		/* By number: N0 is the C at 65.4Hz, N71 the highest note */
		var num=Math.round(12*Math.log(freq/65.406)/Math.LN2);
		while(num<0)
			num+=12;
		while(num>71)
			num-=12;
		note="N"+num;
	}
	ms+=this.carry;
	while(ms>=14 && !this.aborted()) {	/* the shortest note */
		var length=this.note_length(Math.min(Math.round(ms), 11250));	/* the longest */
		this.notes+=length.prefix+note+length.suffix;
		this.len+=length.ms;
		ms-=length.ms;
		if(this.len>=this.BATCH)
			this.flush();
	}
	this.carry=ms;
}

/* Wait until the next tone is due */
TonePlayer.prototype.sync = function()
{
	if(!this.remote)
		return;
	this.flush();
	this.wait(this.end-this.LEAD);
}

/* Wait for the last tone to end */
TonePlayer.prototype.finish = function()
{
	if(!this.able)
		return;
	this.flush();
	this.wait(this.end);
	console.play_notes("MFMNT120L4");	/* CTerm's defaults, for the next tune */
}

this;
