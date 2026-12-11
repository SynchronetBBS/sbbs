// sbbsimsg.js

// Synchronet inter-bbs instant message module

/* History of this module/feature:

   Original 2001: Queried systems using Finger (TCP port 79)
                  Sent message using SMTP-SOML (TCP port 25)
   Rev 1.11 2002: Queried system using both TCP and UDP-Finger (port 79)
                  Still sent messages using SMTP-SOML
   Rev 1.22 2007: Queried using SYSTAT/ActiveUser protocol (TCP & UDP port 11)
                  in addition to Finger (TCP and UDP port 79)
                  If send via SMTP failed, used MSP protocol (TCP port 18)
   Rev 1.25 2009: Removed Finger (both TCP and UDP support), SYSTAT-TCP
                  and SMTP support, so it now *only*:
				  Queries using SYSTAT/ActiveUser protocol over UDP port 11
				  Sends messages using MSP (TCP port 18)

   So, while originally the requirements for systems to participate were:
   - Synchronet SMTP Server listening on TCP port 25
   - fingerservice.js listing on TCP port 79

   Now, the requirements are:
   - activeuserservice.js (or fingerservice.js) listening on UDP port 11
   - mspservice.js listening on TCP port 18
*/

require("sbbsdefs.js", 'K_UPPER');
require("sockdefs.js", 'SOCK_DGRAM');
var options=load("modopts.js", "sbbsimsg");
if(!options)
	options = {};
if(!options.from_user_prop)
	options.from_user_prop = "alias";
var userprops = load({}, "userprops.js");
var lib = load({}, "sbbsimsg_lib.js");

var last_user=0;

lib.read_sys_list();

// Parse arguments
if(this.argc) {
	for(i=0; i<argc; i++) {
		if(argv[i].toLowerCase()=="-l") {
			console.clear(LIGHTGRAY);
			writeln("\x01hInter-BBS Active Users:");
			var timeout = 2500;
			var sent = lib.request_active_users();
			if(parseInt(argv[i+1]))
				timeout = parseInt(argv[i+1]);
			function poll_callback(loop)
			{
				printf("%c\x01[", "/-\\|"[loop%4]);
				if(console.inkey(0))
					return true;
				return false;
			}
			lib.poll_systems(sent, 0.25, timeout, poll_callback);
			list_users();
			exit();
		}
		if(argv[i].toLowerCase()=="-d") {
			print(lfexpand(JSON.stringify(lib.sys_list, null, 4)));
			exit();
		}
	}
}

function print_header(sys)
{
	if(console.screen_columns < 80) {
		var width = console.screen_columns - 1;
		var str = sys.name.substr(0, width);
		if(str.length + 1 < width)
			str = "\x01c" + str + " \x01h" + sys.host.substr(0, width - (str.length + 1));
		print("\x01n\x01c" + str);
		return;
	}
	printf("\x01n\x01c%-28.28s\x01h%-37.37s\x01UTime   Age Sex\r\n", sys.name, sys.host);
}

function list_user(user, sys)
{
	if(sys)
		print_header(sys);
	var action = user.action;
	if(user.do_not_disturb)
		action += " (P)";
	else if(user.msg_waiting)
		action += " (M)";
	if(console.screen_columns < 80) {
		var name_width = Math.min(user.name.length, Math.floor(console.screen_columns / 2) - 2);
		var action_width = console.screen_columns - (name_width + 3);
		print(format("\x01h\x01y %-*.*s \x01u%.*s"
			,name_width, name_width, user.name
			,action_width, action));
		return;
	}
	print(format("\x01h\x01y %-28.28s\x01u%-33.33s%9s %3s %3s"
		,user.name
		,action
		,system.secondstr(user.timeon)
		,user.age ? user.age : ''
		,user.sex ? user.sex : ''
		));
}

function list_users()
{
	for(var i in lib.sys_list) {
		var sys = lib.sys_list[i];
		if(!sys.users.length)
			continue;
		print_header(sys);
		for(var u in sys.users) {
			list_user(sys.users[u]);
		}
	}
}

function send_msg(dest, msg)
{
	var result = lib.send_msg(dest, msg, user[options.from_user_prop]);
	if(result == true)
		print("\x01nMessage sent to: \x01h" + dest + "\x01n successfully");
	else
		alert(result);
}

function getmsg()
{
	var lines=0;
	var msg="";
	const max_lines = 5;

	printf("\x01U%lu\x01u lines maximum (blank line sends, Ctrl-C to abort)\r\n",max_lines);
	while(bbs.online && lines<max_lines) {
		console.print("\x01n: \x01h");
		mode=0;
		if(lines+1<max_lines)
			mode|=K_WRAP;
		str=console.getstr(Math.min(76, console.screen_columns - 3), mode);
		if(str=="")
			break;
		msg+=str;
		msg+="\r\n";
		lines++;
	}

	if(!lines || !bbs.online || console.aborted) {
		console.aborted = false;
		return("");
	}

	return(msg);
}

function imsg_user_list()
{
	var imsg_user = [];
	for(var i in lib.sys_list) {
		var sys = lib.sys_list[i];
		for(var u in sys.users) {
			var user = sys.users[u];
			imsg_user.push( { name: user.name, host: sys.host, bbs: sys.name } );
		}
	}
	return imsg_user;
}

function get_default_dest(addr_list, last_send)
{
	var rx = userprops.get(lib.props_recv);

	if(rx && rx.localtime && (!last_send || new Date(rx.localtime) > new Date(last_send))) {
		var sys = lib.sys_list[rx.ip_address];
		if(sys)
			return rx.name + '@' + sys.host;
		return rx.name + '@' + rx.ip_address;
	}
	if(addr_list.length)
		return addr_list[0];
	var imsg_user = imsg_user_list();
	if(imsg_user.length)
		return format("%s@%s",imsg_user[last_user].name,imsg_user[last_user].host);
	return "";
}

var redisplay_prompt = false;

// Echo the chosen command after the prompt, on a new line if it won't fit
function echo_choice(str)
{
	if(console.current_column + str.length >= console.screen_columns)
		console.crlf();
	console.print("\x01h\x01c" + str);
}

function logon_callback(user, sys)
{
	redisplay_prompt = true;
	console.clearline();
	list_user(user, sys);
	console.line_counter=0;	// defeat pause
}

function logoff_callback(user, sys)
{
	redisplay_prompt = true;
	console.clearline();
	print(format("\x01n\x01h\x01y%s \x01ulogged-off \x01h\x01w%s\x01n", user.name, sys.name));
	console.line_counter=0;	// defeat pause
}

prompt:
while(bbs.online) {
	console.line_counter=0;	// defeat pause
	console.clearline();
	console.print("\x01n\xfe \x01h\x01bInterBBS \x01n\xfe ");
	console.cmd_keys = "LTM";
	// Below 80 columns, shorter wording so a wrapped prompt takes only two lines of a 40-column screen
	console.mnemonics("Anyone: ~Telegram, "
		+ (console.screen_columns < 80 ? "Online" : "Active-Users")
		+ ": ~Message/~List, or [~@Quit@]: ");
	var prompt_column = console.current_column;
	redisplay_prompt = false;
	console.aborted = false;
	var key;
	var last_request = 0;
	var request_interval = 60;	// seconds
	var valid_keys = "LTM\r" + console.quit_key;
	while(bbs.online && !console.aborted) {
		if(time() - last_request >= request_interval) {
			lib.request_active_users();
			last_request = time();
		}
		console.line_counter=0;	// defeat pause
		while(lib.sock.poll(0.1) && bbs.online) {
			var message = lib.receive_active_users();
			if(message) {
				var result = lib.parse_active_users(message, logon_callback, logoff_callback);
				if(result !== true)
					log(LOG_WARNING, format("%s: %s", result, JSON.stringify(message)));
			}
		}
		bbs.nodesync(true);
		if(redisplay_prompt || console.current_column != prompt_column || console.line_counter != 0) {
			continue prompt;
		}
		key=console.inkey(K_UPPER | K_LIGHTBAR, 500);
		if(key && valid_keys.indexOf(key) >= 0)
			break;
	}
	switch(key) {
		case 'L':
			echo_choice("List");
			console.crlf();
			console.crlf();
			list_users();
			break;
		case 'T':
			echo_choice("Telegram");
			console.crlf();
			console.crlf();
			var addr_list = userprops.get(lib.props_sent, "address", []);
			var last_send = userprops.get(lib.props_sent, "localtime");
			printf("\x01n\x01h\x01yDestination (user@hostname): \x01w");
			dest=console.getstr(get_default_dest(addr_list, last_send),64,K_EDIT|K_AUTODEL, addr_list);
			if(dest==null || dest=='' || console.aborted) {
				console.aborted = false;
				break;
			}
			if(!lib.dest_host(dest)) {
				alert("Invalid destination");
				break;
			}
			if((msg=getmsg())=='')
				break;
			send_msg(dest, msg);
			console.crlf();
			break;
		case 'M':
			echo_choice("Message");
			console.crlf();
			console.crlf();
			var imsg_user = imsg_user_list();
			if(!imsg_user.length) {
				alert("No active users!\r\n");
				break;
			}
			done=false;
			while(bbs.online && !done && !console.aborted && imsg_user[last_user]) {
				// The selector is 15 columns wide
				var avail = console.screen_columns - 1 - 15;
				var name_width = Math.min(25, Math.max(avail - 12, Math.floor(avail / 2)));
				printf("\x01[\x01n\x01h\x11\x01n-[\x01hQ\x01nuit/\x01hA\x01nll]-\x01h\x10 \x01y%-*.*s \x01c%.*s\x01>"
					,name_width, name_width, imsg_user[last_user].name
					,Math.max(0, avail - (name_width + 1)), imsg_user[last_user].bbs);
				switch(console.getkey(K_UPPER|K_NOECHO)) {
					case '+':
					case '>':
					case ']':
					case '\x06':	/* right arrow */
					case 'N':
					case '\n':		/* dn arrrow */
						last_user++;
						if(last_user>=imsg_user.length)
							last_user=0;
						break;

					case '-':
					case '<':
					case '[':
					case '\x1d':	/* left arrow */
					case 'P':
					case '\x1e':	/* up arrow */
						last_user--;
						if(last_user<0)
							last_user=imsg_user.length-1;
						break;
					case '\x1b':	/* ESC */
					case 'Q':
						printf("\r\x01>");
						done=true;
						break;
					case '\r':
						done=true;
						dest=format("%s@%s"
							,imsg_user[last_user].name,imsg_user[last_user].host);
						printf("\r\x01n\x01cSending message to \x01h%s\x01>\r\n",dest);
						if((msg=getmsg())=='')
							break;
						send_msg(dest, msg);
						console.crlf();
						break;
					case 'A':
						done=true;
						printf("\r\x01n\x01cSending message to \x01h%s (%u users)\x01>\r\n", "All", imsg_user.length);
						if((msg=getmsg())=='')
							break;
						for(var u in imsg_user) {
							dest=format("%s@%s"
								,imsg_user[u].name,imsg_user[u].host);
							printf("\r\x01n\x01cSending message: \x01h%s\x01>\r\n", dest);
							send_msg(dest, msg);
						}
						console.crlf();
						break;
				}
			}
			break;
		default:
			console.putmsg("\x01h\x01c@Quit@");
			break prompt;
	}
}
console.cmd_keys = "";
