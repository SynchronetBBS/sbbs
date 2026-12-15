// Spy on a terminal server node using MQTT

// usage: mqtt_spy <node_num> [char_set]

require("key_defs.js", "CTRL_C");
require("nodedefs.js", "NodeStatus");
require("cga_defs.js", "ANSI_NORMAL");

"use strict";

function get_ansi_seq()
{
	var seq = '';
	var key;

	while(key = ascii(console.getbyte(100))) {
		seq += key;
		if(key < '@' || key > '~')
			continue;
		switch(key) {
			case 'A':	// Up
			case 'B':	// Down
			case 'C':	// Right
			case 'D':	// Left
			case 'F':	// Preceding line
			case 'H':	// Home
			case 'K':	// End
			case 'V':	// PageUp
			case 'U':	// PageDn
			case '@':	// Insert
			case '~':	// Various VT-220
				// Pass-through these sequences to spied-upon node (eat all others)
				return KEY_ESC + '[' + seq;
		}
		return null;
	}
	return null;
}

// The spied-upon node's output includes queries for its own terminal (e.g.
// the logon's terminal detection). Our terminal would answer them too, and
// the answers, read by nothing here when run by jsexec, fill the tty's input
// queue until Ctrl-C is ignored, then spill into the shell (#1461). So drop
// every sequence that asks the terminal for a reply.
var query_filter = {
	state: 'text',	// text, esc, csi, str (APC/DCS/OSC/PM/SOS), str_esc
	seq: '',		// the escape sequence collected so far
	str_type: '',	// '_' APC, 'P' DCS, ']' OSC, '^' PM, 'X' SOS
	str_mode: '',	// collect (undecided), pass or drop
	max_collect: 1024,

	csi_is_query: function(seq) {
		var body = seq.substring(2, seq.length - 1);	// parameters and intermediates
		var fin = seq.charAt(seq.length - 1);
		var prefix = body.charAt(0);
		switch(fin) {
			case 'c':	// device attributes (DA, DA2, DA3, CTerm)
			case 'n':	// device status reports (cursor position, ...)
			case 'x':	// DECREQTPARM
				return true;
			case 'q':	// XTVERSION
				return prefix == '>';
			case 'p':	// DECRQM
				return body.charAt(body.length - 1) == '$';
			case 'S':	// XTSMGRAPHICS
			case 'u':	// kitty keyboard protocol flags
				return prefix == '?';
			case 't': {	// XTWINOPS: 11-21 are reports
				var op = parseInt(body, 10);
				return op >= 11 && op <= 21;
			}
			case '_':	// RIPscrip detection (ESC[!_)
				return body == '!';
		}
		return false;
	},

	// Whether a string sequence (APC/DCS/OSC) asks for a reply; undefined
	// when more of it is needed to tell
	str_is_query: function(seq, complete) {
		var body = seq.substring(2);
		switch(this.str_type) {
			case '_':	// APC: SyncTERM queries and commands, nothing to display
				return true;
			case 'P':	// DCS: DECRQSS, XTGETTCAP; anything else (e.g. sixel) passes
				if(body.length < 2)
					return complete ? false : undefined;
				return body.substring(0, 2) == '$q' || body.substring(0, 2) == '+q';
			case ']':	// OSC: color and clipboard queries end with '?'
				if(!complete)
					return undefined;
				body = body.replace(/(\x07|\x1b\\)$/, '');
				return body.charAt(body.length - 1) == '?';
		}
		return false;
	},

	// Adds ch (ended: the string's last) to a string sequence, returning what
	// to display
	str_char: function(ch, ended) {
		var out = '';
		if(this.str_mode == 'pass')
			out = ch;
		else {
			this.seq += ch;
			if(this.str_mode == 'collect') {
				var query = this.str_is_query(this.seq, ended);
				if(query === undefined && this.seq.length > this.max_collect)
					query = false;
				if(query === true)
					this.str_mode = 'drop';
				else if(query === false) {
					this.str_mode = 'pass';
					out = this.seq;
				}
			}
		}
		if(ended) {
			this.state = 'text';
			this.seq = '';
		}
		return out;
	},

	// Returns the part of str to display
	filter: function(str) {
		var out = '';
		for(var i = 0; i < str.length; i++) {
			var ch = str.charAt(i);
			switch(this.state) {
				case 'text':
					if(ch == '\x1b') {
						this.seq = ch;
						this.state = 'esc';
					}
					else if(ch != '\x05')	// ENQ: answerback request
						out += ch;
					break;
				case 'esc':
					if(ch == '\x1b') {
						out += this.seq;
						break;
					}
					this.seq += ch;
					if(ch == '[')
						this.state = 'csi';
					else if('_P]^X'.indexOf(ch) >= 0) {
						this.state = 'str';
						this.str_type = ch;
						this.str_mode = 'collect';
					}
					else {
						if(ch != 'Z')	// DECID
							out += this.seq;
						this.state = 'text';
					}
					break;
				case 'csi':
					if(ch == '\x1b') {	// malformed: a new sequence begins
						out += this.seq;
						this.seq = ch;
						this.state = 'esc';
						break;
					}
					this.seq += ch;
					if(ch >= '@' && ch <= '~') {
						if(!this.csi_is_query(this.seq))
							out += this.seq;
						this.state = 'text';
					}
					else if(ch < ' ' || this.seq.length > this.max_collect) {	// malformed
						out += this.seq;
						this.state = 'text';
					}
					break;
				case 'str':
					if(ch == '\x1b')
						this.state = 'str_esc';
					else
						out += this.str_char(ch, ch == '\x07' && this.str_type == ']');
					break;
				case 'str_esc':
					if(ch == '\\')
						out += this.str_char('\x1b\\', /* ended: */ true);
					else {	// the ESC cancelled the string and begins a new sequence
						out += this.str_char('', /* ended: */ true);
						this.seq = '\x1b';
						this.state = 'esc';
						i--;
					}
					break;
			}
		}
		return out;
	}
};

var my_charset = js.global.console ? console.charset : argv[1] || 'CP437';
var node_charset;
function output(str)
{
	if(my_charset != node_charset) {
		if(node_charset == 'UTF-8')
			str = utf8_decode(str);
		else if(my_charset == 'UTF-8')
			str = utf8_encode(str);
	}
	if(js.global.console)
		write_raw(str);
	else
		write(str);
}

// The spied-upon node's output may have left the terminal in any attribute
function reset_attributes()
{
	if(js.global.console)
		write_raw(console.ansi(ANSI_NORMAL));
	else
		write("\x1b[0m");
}

js.time_limit = 0;

printf("*** Synchronet MQTT Spy ");

if(argc < 1) {
	alert("Node number not specified");
	exit(0);
}

var node_num = parseInt(argv[0], 10);
if(node_num < 1 || node_num > system.nodes || isNaN(node_num)
	|| (js.global.bbs != undefined && node_num == bbs.node_num)) {
	alert("Invalid Node Number: " + node_num);
	exit(0);
}
var in_topic = format("sbbs/%s/node/%u/input", system.qwk_id, node_num);
var out_topic = format("sbbs/%s/node/%u/output", system.qwk_id, node_num);
var status_topic = format("sbbs/%s/node/%u/status", system.qwk_id, node_num);
var terminal_topic = format("sbbs/%s/node/%u/terminal", system.qwk_id, node_num);
var mqtt = new MQTT();
if(!mqtt.connect()) {
	alert("Connect error: " + mqtt.error_str);
	exit(1);
}
if(!mqtt.subscribe(status_topic)) {
	alert(format("Subscribe to '%s' error: %s", status_topic, mqtt.error_str));
	exit(1);
}
var node_status = parseInt(mqtt.read(1000));
if(!mqtt.subscribe(out_topic)) {
	alert(format("Subscribe to '%s' error: %s", out_topic, mqtt.error_str));
	exit(1);
}
if(!mqtt.subscribe(terminal_topic)) {
	alert(format("Subscribe to '%s' error: %s", terminal_topic, mqtt.error_str));
	exit(1);
}
if(js.global.console && console.screen_columns < 80)
	printf("on node %u ***\r\nCtrl-C to Abort\r\n", node_num);
else
	printf("on node %u: Ctrl-C to Abort ***\r\n", node_num);

try {
	while(!js.terminated) {
		var msg = mqtt.read(/* timeout: */10, /* verbose: */true);
		if(msg) {
			if(msg.topic == out_topic)
				output(query_filter.filter(msg.data));
			else if(msg.topic == status_topic) {
				var new_status = parseInt(msg.data, 10);
				if(new_status != node_status) {
					node_status = new_status;
					var node_aux = msg.data.split('\t')[5];
					reset_attributes();
					print("\r\nNew node status: "
						+ format(NodeStatus[node_status], node_aux));
				}
			}
			else if(msg.topic == terminal_topic) {
				node_charset = msg.data.split('\t')[4];
			}
		}
		if(js.global.console) {
			if(console.aborted || !bbs.online)
				break;
			console.line_counter = 0;
			while(bbs.online && !console.aborted) {
				var key = ascii(console.getbyte(10));
				if(!key)
					break;
				if(key == CTRL_C)
					console.aborted = true;
				if(key == KEY_ESC) {
					key = ascii(console.getbyte(500));
					if(!key)
						key = KEY_ESC;
					else if(key != '[')
						key = KEY_ESC + key;
					else
						key = get_ansi_seq();
				}
				if(key)
					mqtt.publish(in_topic, key);
			}
		}
	}
} catch(e) {
	print(e);
}
reset_attributes();
print();
print("Done spying");
