/* $Id: dice2.js,v 1.13 2014/01/05 10:44:45 rswindell Exp $ */

if (console.screen_columns < 80 || console.screen_rows < 24) {
	alert(format("Dice Warz ][ requires an 80x24 terminal (yours is %ux%u)",
		console.screen_columns, console.screen_rows));
	console.pause();
	exit();
}

load("json-client.js");
var root = js.exec_dir;

var server_file = new File(file_cfgname(root, "server.ini"));
server_file.open('r',true);
//var autoUpdate=server_file.iniGetValue(null,"autoUpdate");
var serverAddr=server_file.iniGetValue(null,"host","localhost");
var serverPort=server_file.iniGetValue(null,"port",10088);
server_file.close();

var client=new JSONClient(serverAddr,serverPort);
var oldpass = console.ctrlkey_passthru;
/* restore the mouse even if the script is ended by exit() or a hang-up */
if(typeof console.clear_hotspots == "function")
	js.on_exit("console.clear_hotspots(); console.mouse_mode=" + console.mouse_mode);

/*
if(autoUpdate) {
	console.putmsg("\r\n\1nChecking for updates...");
}
*/

load(root + "game.js");