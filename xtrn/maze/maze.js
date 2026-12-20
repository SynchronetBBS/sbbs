//$Id: maze.js,v 1.10 2020/06/04 16:57:53 mcmlxxix Exp $
/*
	SYNCHRONET MAZE RACE 
	A Javascript remake 
	of the Atari game "Maze Craze"

	For Synchronet v3.15+
	Matt Johnson(2008)
*/
if (console.screen_columns < 80 || console.screen_rows < 24) {
	alert(format("Maze Race requires an 80x24 terminal (yours is %ux%u)",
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

/*
if(autoUpdate) {
}
*/

load(root + "game.js");