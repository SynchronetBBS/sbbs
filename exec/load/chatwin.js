/*
	Chat window and JSON service link, for Sea-Battle and JS Chess

	Provides the windowed chat API those games were written against (the
	long-gone chateng.js: chat.chatroom, chat.input_line, joinChan/partChan,
	and the Chat(key,engine) keystroke handler), backed by a JSONClient
	connection to the JSON service.  Chat messages use the service's
	built-in "chat" scope, in the same format JSONChat uses; game packets
	(in the game's own scope, given to ChatEngine) are queued in
	engine.packets for the game to process.
*/

var CHATWIN_LOCAL_COLOR =	"\1n\1g";
var CHATWIN_REMOTE_COLOR =	"\1n\1c";
var CHATWIN_NOTICE_COLOR =	"\1n\1w";
var CHATWIN_ALERT_COLOR =	"\1r\1h";
var CHATWIN_HISTORY =		10;

function Chat(key, engine)
{
	engine.processKey(key);
	return key != '\x1b';
}

function ChatEngine(client, scope)
{
	this.client = client;
	this.scope = scope;
	this.chatroom = new ChatWinRoom();
	this.input_line = new ChatWinInputLine();
	this.channels = {};
	this.packets = [];
	this.table = undefined;		/* game location the user is subscribed to */

	this.init = function(c, r, x, y)
	{
		this.chatroom.init(x, y, c, r);
	}
	this.channelName = function(chan)
	{
		return chan.replace(/\W+/g, '_').toLowerCase();
	}
	this.joinChan = function(chan)
	{
		var name = this.channelName(chan);
		if(this.channels[name])
			return;
		this.channels[name] = true;
		this.client.subscribe("chat", "channels." + name + ".messages");
		var history;
		try {
			history = this.client.slice("chat", "channels." + name + ".history",
				-CHATWIN_HISTORY, undefined, 1);
		} catch(e) {
			/* "Record is not an array": a channel nobody has used yet */
		}
		if(!history || !history.length)	/* give push() an array to append to */
			this.client.write("chat", "channels." + name + ".history", [], 2);
		for(var m in history) {
			if(history[m])
				this.display(history[m]);
		}
		this.say(name, undefined, user.alias + " is here.");
	}
	this.partChan = function(chan)
	{
		var name = this.channelName(chan);
		if(!this.channels[name])
			return;
		this.say(name, undefined, user.alias + " has left.");
		this.client.unsubscribe("chat", "channels." + name + ".messages");
		delete this.channels[name];
	}
	/* forget a channel's history, e.g. when its game is deleted */
	this.clearHistory = function(chan)
	{
		this.client.write("chat", "channels." + this.channelName(chan) + ".history", [], 2);
	}
	/* send a message (or a nick-less notice) to a channel, JSONChat-style */
	this.say = function(name, nick, str)
	{
		var message = { nick: nick, str: str, time: Date.now() };
		this.client.write("chat", "channels." + name + ".messages", message, 2);
		this.client.push("chat", "channels." + name + ".history", message, 2);
		return message;
	}
	this.submit = function()
	{
		var str = this.input_line.buffer.replace(/[\x00-\x1f]/g, '');
		this.input_line.buffer = "";
		this.input_line.clear();
		if(!str.length)
			return;
		var nick = { name: user.alias, host: system.name, ip: user.ip_address };
		var message;
		for(var name in this.channels)
			message = this.say(name, nick, str);
		if(message)
			this.display(message);
	}
	this.display = function(message)
	{
		if(!message || message.str === undefined)
			return;
		if(!message.nick || !message.nick.name)
			this.chatroom.notice(message.str);
		else
			this.chatroom.post(message.str,
				message.nick.name == user.alias ? CHATWIN_LOCAL_COLOR : CHATWIN_REMOTE_COLOR,
				message.nick.name);
	}
	/* subscribe to (or, with no location, leave) a game location */
	this.subscribeTable = function(location)
	{
		if(this.table)
			this.client.unsubscribe(this.scope, this.table);
		this.table = location;
		this.packets = [];
		if(location)
			this.client.subscribe(this.scope, location);
	}
	this.send = function(data)
	{
		if(this.table)
			this.client.write(this.scope, this.table, data, 2);
	}
	/* is the player with this alias at the current table? */
	this.findUser = function(alias)
	{
		if(!this.table)
			return false;
		var list = this.client.who(this.scope, this.table);
		for(var i in list) {
			if(list[i] && list[i].nick == alias)
				return true;
		}
		return false;
	}
	this.notify = function(msg)
	{
		this.chatroom.alert(msg);
	}
	this.cycle = function()
	{
		this.client.cycle();
		while(this.client.updates.length) {
			var packet = this.client.updates.shift();
			if(packet.oper != "WRITE" || !packet.scope)
				continue;
			/* the service reports the scope in upper case */
			var scope = packet.scope.toLowerCase();
			if(scope == "chat")
				this.display(packet.data);
			else if(scope == this.scope && packet.data)
				this.packets.push(packet.data);
		}
	}
	this.redraw = function()
	{
		this.chatroom.draw();
		this.input_line.draw();
	}
	this.processKey = function(key)
	{
		switch(key) {
		case KEY_UP:
		case KEY_DOWN:
		case KEY_HOME:
		case KEY_END:
			this.chatroom.scroll(key);
			break;
		case '\b':
			this.input_line.backspace();
			break;
		case '\r':
		case '\n':
			this.submit();
			break;
		case '\x1b':
		case KEY_LEFT:
		case KEY_RIGHT:
			break;
		default:
			if(key.length == 1 && key >= ' ' && key != '\x7f')
				this.input_line.bufferKey(key);
			break;
		}
	}
	this.exit = function()
	{
		for(var name in this.channels)
			this.partChan(name);
		this.subscribeTable(undefined);
		this.client.disconnect();
	}
}

function ChatWinRoom()
{
	this.x = 1;
	this.y = 1;
	this.columns = 40;
	this.rows = 10;
	this.lines = [];
	this.offset = 0;	/* lines scrolled back from the bottom */

	this.init = function(x, y, c, r)
	{
		this.x = x;
		this.y = y;
		this.columns = c;
		this.rows = r;
		this.lines = [];
		this.offset = 0;
	}
	this.post = function(text, color, origin)
	{
		var msg = origin ? (origin + "\1h: " + color + text) : text;
		var wrapped = word_wrap(msg, this.columns - 1, msg.length, false).split(/\r?\n/);
		for(var i = 0; i < wrapped.length; i++) {
			if(i == wrapped.length - 1 && !wrapped[i].length)
				break;
			this.lines.push(color + wrapped[i]);
		}
		while(this.lines.length > 500)
			this.lines.shift();
		this.offset = 0;
		this.draw();
	}
	this.notice = function(msg)
	{
		this.post(msg, CHATWIN_NOTICE_COLOR);
	}
	this.alert = function(msg)
	{
		this.post(msg, CHATWIN_ALERT_COLOR);
	}
	this.clear = function()
	{
		clearBlock(this.x, this.y, this.columns, this.rows);
	}
	this.scroll = function(key)
	{
		var max = Math.max(0, this.lines.length - this.rows);
		var offset = this.offset;
		switch(key) {
		case KEY_UP:	offset++;		break;
		case KEY_DOWN:	offset--;		break;
		case KEY_HOME:	offset = max;	break;
		case KEY_END:	offset = 0;		break;
		}
		offset = Math.max(0, Math.min(max, offset));
		if(offset != this.offset) {
			this.offset = offset;
			this.draw();
		}
	}
	this.draw = function()
	{
		var end = this.lines.length - this.offset;
		var start = Math.max(0, end - this.rows);
		for(var row = 0; row < this.rows; row++) {
			console.gotoxy(this.x, this.y + row);
			console.attributes = LIGHTGRAY;
			var line = this.lines[start + row];
			if(line !== undefined)
				console.putmsg(line, P_SAVEATR | P_NOATCODES);
			console.attributes = LIGHTGRAY;
			var len = line === undefined ? 0 : console.strlen(line);
			if(len < this.columns)
				console.write(format("%*s", this.columns - len, ""));
		}
	}
	this.redraw = this.draw;
}

function ChatWinInputLine()
{
	this.x = 1;
	this.y = 1;
	this.width = 40;
	this.color = "\1n";
	this.buffer = "";

	this.init = function(x, y, w, bg, fg)
	{
		this.x = x;
		this.y = y;
		this.width = w;
		if(fg)
			this.color = fg;
	}
	this.clear = function()
	{
		console.gotoxy(this.x, this.y);
		console.attributes = LIGHTGRAY;
		console.write(format("%*s", this.width, ""));
		console.gotoxy(this.x, this.y);
	}
	this.backspace = function()
	{
		if(!this.buffer.length)
			return false;
		this.buffer = this.buffer.substr(0, this.buffer.length - 1);
		this.draw();
		return true;
	}
	this.bufferKey = function(key)
	{
		this.buffer += key;
		this.draw();
	}
	this.draw = function()
	{
		var text = this.buffer;
		if(text.length >= this.width)
			text = text.substr(text.length - (this.width - 1));
		console.gotoxy(this.x, this.y);
		console.putmsg(this.color, P_SAVEATR);
		console.write(text + format("%*s", this.width - text.length, ""));
		console.gotoxy(this.x + text.length, this.y);
	}
}
