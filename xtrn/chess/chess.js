/*
	JAVASCRIPT CHESS 2.0
	For Synchronet v3.15+
	Matt Johnson(2009)

	Multi-node play (game updates and chat) goes through the JSON service
	named by host and port in server.local.ini (seeded by install-xtrn.ini),
	which must have a [chess] module in its ctrl/json-service.ini.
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

/* leave the chat even if the script is ended by exit() or a hang-up, which
   skip a finally block */
js.on_exit("if(typeof chat == 'object') chat.exit()");

var client;
try {
	client = new JSONClient(serverAddr, serverPort);
	/* throws "Unknown module" if json-service.ini lacks [chess] */
	client.read("chess", "tables", 1);
} catch(e) {
	log(LOG_ERR, "Chess: " + serverAddr + ":" + serverPort + ": " + e);
	console.print("\r\n\1r\1hChess requires the JSON service at "
		+ serverAddr + " port " + serverPort
		+ ", with a [chess] module in its ctrl/json-service.ini.\r\n");
	console.pause();
	exit();
}
load(root + "game.js");	/* uses the global client */
