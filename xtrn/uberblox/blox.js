/*
	UBER BLOX!

    $Id: blox.js,v 1.14 2012/12/24 11:46:29 rswindell Exp $

	A javascript block puzzle game similar to GameHouse "Super Collapse" 
	by Matt Johnson (2009)

	for Synchronet v3.15+
*/

load("json-client.js");
var root = js.exec_dir;

var server_file = new File(file_cfgname(root, "server.ini"));
server_file.open('r',true);
//var autoUpdate=server_file.iniGetValue(null,"autoUpdate");
var serverAddr=server_file.iniGetValue(null,"host","localhost");
var serverPort=server_file.iniGetValue(null,"port",10088);
server_file.close();

var client=new JSONClient(serverAddr,serverPort);
/* restore the mouse even if the script is ended by exit() or a hang-up,
   which skip a finally block */
if(typeof console.clear_hotspots == "function")	/* v3.18 and later */
	js.on_exit("console.clear_hotspots(); console.mouse_mode=" + console.mouse_mode);

/*
if(autoUpdate) {
	console.putmsg("\r\n\1nChecking for updates...");
}
*/

load(root + "game.js");