/*
	JAVASCRIPT SEA BATTLE (Battleship)
	For Synchronet v3.15+
	Matt Johnson(2009)

	Multi-node play (game updates and chat) goes through the JSON service
	named by host and port in server.local.ini (seeded by install-xtrn.ini),
	which must have a [seabattle] module in its ctrl/json-service.ini.
	The games themselves are files in this directory, so every host using
	this directory must use the same service.
*/
load("json-client.js");

var root = js.exec_dir;

/* the local JSON service's port, from ctrl/services.ini */
function json_service_port()
{
	var port = 10088;
	var f = new File(system.ctrl_dir + "services.ini");
	if(f.open("r")) {
		var sections = [ "JSON", "JSON_DB", "JSON-DB" ];
		for(var i in sections) {
			var p = f.iniGetValue(sections[i], "Port");
			if(p) {
				port = p;
				break;
			}
		}
		f.close();
	}
	return port;
}

var server_file = new File(file_cfgname(root, "server.ini"));
var serverAddr = "localhost";
var serverPort;
if(server_file.open("r", true)) {
	serverAddr = server_file.iniGetValue(null, "host", serverAddr);
	serverPort = server_file.iniGetValue(null, "port");
	server_file.close();
}
if(!serverPort)
	serverPort = json_service_port();

/* clean up even if the script is ended by exit() or a hang-up, which skip
   a finally block */
js.on_exit("if(typeof chat == 'object') chat.exit()");
if(typeof console.clear_hotspots == "function")	/* v3.18 and later */
	js.on_exit("console.clear_hotspots(); console.mouse_mode = " + console.mouse_mode);

var client;
try {
	client = new JSONClient(serverAddr, serverPort);
	/* throws "Unknown module" if json-service.ini lacks [seabattle] */
	client.read("seabattle", "tables", 1);
} catch(e) {
	log(LOG_ERR, "Sea-Battle: " + serverAddr + ":" + serverPort + ": " + e);
	console.print("\r\n\1r\1hSea-Battle requires the JSON service at "
		+ serverAddr + " port " + serverPort
		+ ", with a [seabattle] module in its ctrl/json-service.ini.\r\n");
	console.pause();
	exit();
}
load(root + "game.js");	/* uses the global client */
