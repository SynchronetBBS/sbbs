// qotdservice.js

// Synchronet Service for the Quote of The Day protocol (RFC 865)

var REVISION = "1.2";

var output_buf = "";

// Write a string to the client socket
function write(str)
{
	output_buf += str;
}

// Write all the output at once
function flush()
{
	client.socket.send(output_buf);
}

function done()
{
	flush();
	exit();
}

var automsg = load({}, "automsg_lib.js").automsg_lib;
var info = automsg.read();
if(!info)
	write("No AutoMessage set\r\n");
else
	write(automsg.heading(info) + strip_ctrl(info.text));
done();
