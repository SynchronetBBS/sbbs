/*
 * Intentionally simple FREQ processor.
 * Configure in binkd with the line:
 * exec "/sbbs/exec/jsexec freqit *S" *.req *.REQ
 */

load("fidocfg.js");
load("freqit_common.js");

FREQIT.add_file = function(filename, resp, cfg)
{
	if (filename === undefined)
		return;
	if (FREQIT.files >= cfg.maxfiles)
		return;
	if (FREQIT.added[filename] !== undefined)
		return;
	resp.writeln('+'+filename);
	FREQIT.files++;
	FREQIT.added[filename]='';
};

function parse_srif(fname)
{
	var f=new File(fname);
	var srif={};
	var l;
	var m;

	if (!f.open("r")) {
		log(LOG_ERROR, "Unable to find SRIF file '"+f.name+"'");
		return undefined;
	}
	while((l = f.readln(65535))) {
		if ((m=l.match(/^\s*([^ ]+)\s+(.*)$/)) !== null)
			srif[m[1].toLowerCase()] = m[2];
	}
	f.close();
	return srif;
}

function handle_srif(srif)
{
	var req=new File(srif.requestlist);
	var resp=new File(srif.responselist);
	var cfg = new FREQITCfg();

	if (!req.open("r"))
		return;
	if (!resp.open("a")) {
		req.close();
		return;
	}
	resp.position = resp.length;
	FREQIT.reset();
	FTNRequest.each(req, function(request) {
		FREQIT.handle_request(request, resp, srif.remotestatus.toLowerCase() === "protected", cfg);
	});
	req.close();
	resp.close();
}

argv.forEach(function(fname) {
	var srif = parse_srif(fname);

	if (srif !== undefined)
		handle_srif(srif);
});
