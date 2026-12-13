/*
 * IMAP Server... whee!
 * Refer to RFC 3501
 *
 * Copyright 2009, Stephen Hurd.
 * Don't steal my code bitches.
 *
 */

require('sbbsdefs.js', 'SCAN_CFG_NEW');
require('smbdefs.js', 'MSG_READ');
load("822header.js");
load("mime.js");
require("text.js", 'Anonymous');

var sepchar="|";
var debug_exceptions = false;
var debug=false;
var debugRX=false;

// Global variables
var UnAuthenticated=0;
var Authenticated=1;
var Selected=2;
var state=UnAuthenticated;
var base;
var index={offsets:[],idx:{}};
var line;
var readonly=true;
var curr_status={exists:0,recent:0,unseen:0,uidnext:0,uidvalidity:0};
var saved_config={mail:{'__config_epoch__':0, scan_ptr:0, subscribed:true, Seen:{}}};
var loaded_config={};
var scan_ptr;
var cfgfile;
var applied_epoch = -1;
var cfg_locked = false;
var locked_code = undefined;

/**********************/
/* Encoding functions */
/**********************/
/* 
 * These encode at least as is passed (token/string/binary)
 */
function encode_binary(str)
{
	return '{'+str.length+'}\r\n'+str;
}

function encode_string(str)
{
	if(str=='')
		return('""');

	if(str.search(/[\r\n\x80-\xff]/)==-1) {
		str=str.replace(/([\\\"])/g, "\\$1");
		return '"'+str+'"';
	}

	return encode_binary(str);
}

function encode_token(str)
{
	if(str=='')
		return(encode_string(str));

	if(str.search(/[\(\)\{ \x00-\x1F\*\%\"\\\]]/)==-1)
		return str;

	return(encode_string(str));
}

/*****************************/
/* Message header extensions */
/*****************************/

MsgBase.HeaderPrototype.get_from=function (force)
{
	if(force===true)
		delete this.from_header;

	if(this.from_header==undefined) {
		if(!this.from_net_type || this.from_net_addr.length==0)    /* local message */
			this.from_header = this.from + " <" + this.from.replace(/ /g,".").toLowerCase() + "@" + system.inetaddr + ">";
		else if(!this.from_net_addr.length)
			this.from_header = this.from;
		else if(this.from_net_addr.indexOf('@')!=-1)
			this.from_header = this.from+" <"+this.from_net_addr+">";
		else
			this.from_header = this.from+" <"+this.from.replace(/ /g,".").toLowerCase()+"@"+this.from_net_addr+">";
	}
	return(this.from_header);
};

MsgBase.HeaderPrototype.parse_headers=function(force)
{
	if(force===true)
		delete this.parsed_headers;

	if(this.parsed_headers==undefined)
		this.parsed_headers=parse_headers(this.get_rfc822_header(force));
	return(this.parsed_headers);
};

MsgBase.HeaderPrototype.get_envelope=function (force)
{
	function parse_header(header, is_addresses) {
		var m2;

		if(header==undefined || header.length==0)
			return("NIL");

		header=header.pop().replace(new RegExp("^"+abnf.field_name+abnf.WSP+"*:","i"),"");
		header=header.replace(/\r\n$/,'');
		header=strip_CFWS(header);

		/* TODO: Use mime.js ABNF to parse this correctly */
		if(is_addresses) {
			if((m2=header.match(/^\s*(.*)\s+<([^@]*)@(.*)>\s*$/))!=null) {
				m2[1]=m2[1].replace(/^"(.*)"$/, "$1");
				return '(('+[encode_string(m2[1]), "NIL", encode_string(m2[2]), encode_string(m2[3])].join(" ")+'))';
			}
			else if((m2=header.match(/^\s*(.*)\s+<([^@]*)>\s*$/))!=null) {
				m2[1]=m2[1].replace(/^"(.*)"$/, "$1");
				return '(('+[encode_string(m2[1]), "NIL", encode_string(m2[2]), "NIL"].join(" ")+'))';
			}
			else if((m2=header.match(/^\s*<([^@]*)@(.*)>\s*$/))!=null) {
				return '(('+["NIL", "NIL", encode_string(m2[1]), encode_string(m2[2])].join(" ")+'))';
			}
			else if((m2=header.match(/^\s*([^@]*)@(.*)\s*$/))!=null) {
				return '(('+["NIL", "NIL", encode_string(m2[1]), encode_string(m2[2])].join(" ")+'))';
			}
			else
				return '(('+[encode_string(header), "NIL", "NIL", "NIL"].join(" ")+'))';
		}
		else
			return(encode_string(header));
	}

	var hdrs;

	if(this.envelope==undefined) {
		hdrs=this.parse_headers();
		this.envelope=[];
		this.envelope.push(parse_header(hdrs.date, false));
		this.envelope.push(parse_header(hdrs.subject, false));
		this.envelope.push(parse_header(hdrs.from, true));
		this.envelope.push(parse_header(hdrs.sender, true));
		this.envelope.push(parse_header(hdrs['reply-to'], true));
		this.envelope.push(parse_header(hdrs.to, true));
		this.envelope.push(parse_header(hdrs.cc, true));
		this.envelope.push(parse_header(hdrs.bcc, true));
		this.envelope.push(parse_header(hdrs['in-reply-to'], false));
		this.envelope.push(parse_header(hdrs['message-id'], false));
	}
	return(this.envelope);
};


// Only the sysop and the sub-board's operators see who sent an anonymous
// message.  Never save a header after passing it to this.
function hide_anonymous_sender(hdr)
{
	if(hdr == undefined || !(hdr.attr&MSG_ANONYMOUS) || user.is_sysop)
		return;
	if(base.cfg !== undefined && msg_area.sub[base.cfg.code].is_operator)
		return;
	hdr.from = system.text(Anonymous);
	hdr.from_ext = null;
	hdr.from_net_type = NET_NONE;
	hdr.from_net_addr = null;
	hdr.from_org = null;
	hdr.replyto = undefined;
	hdr.replyto_list = undefined;
}

/***********************/
/* Debugging Functions */
/***********************/

function dump_obj(obj, name)
{
	var i;

	for(i in obj) {
		if(typeof(obj[i])=='object')
			dump_obj(obj[i], name+'['+i+']');
		else
			log(name+'['+i+']="'+obj[i]+'"');
	}
}

// Received command line as it may appear in a log: LOGIN arguments (the
// password) are masked unless the sysop has enabled logging passwords
function loggable(line)
{
	if (system.settings & SYS_ECHO_PW)
		return line;
	return line.replace(/^(\S+\s+LOGIN\s+).*/i, "$1********");
}

function debug_log(line, rx)
{
	if(debug)
		log(LOG_DEBUG, line);
	else if(rx && debugRX)
		log(LOG_DEBUG, line);
}


/**************/
/* Socket I/O */
/**************/

function full_send(sock, str)
{
	var sent = 0;
	var sret;

	do {
		if (sock.poll(60, true) != 1)
			break;
		sret = sock.send(str.substr(sent));
		if (sret == undefined || sret == 0)
			break;
		sent += sret;
	} while(sent < str.length);
}

function tagged(tag, msg, desc)
{
	full_send(client.socket, tag+" "+msg+" "+desc+"\r\n");
	debug_log("Send: "+tag+" "+msg+" "+desc, false);
}

function untagged(msg)
{
	full_send(client.socket, "* "+msg+"\r\n");
	debug_log("Send: * "+msg.length+": "+msg, false);
}

function next_epoch(last_epoch)
{
	if (last_epoch === undefined)
		last_epoch = 0;
	if (last_epoch >= Number.MAX_SAFE_INTEGER)
		return 0;
	return last_epoch + 1;
}

function init_seen(code)
{
	if(saved_config[code] == undefined)
		saved_config[code] = {subscribed:false, Seen:{}};
	if(saved_config[code].Seen == undefined)
		saved_config[code].Seen = {};
}

function get_seen_flag(code, idx)
{
	if (saved_config[code] == undefined)
		return 0;
	if (saved_config[code].Seen == undefined)
		return 0;
	if (saved_config[code].Seen[idx.number] == undefined)
		return 0;
	return saved_config[code].Seen[idx.number];
}

/*
 * This only sets the "internal" Seen.  Caller is responsible for
 * updating the message base.
 */
function set_seen_flag_g(code, idx, val)
{
	if (!readonly) {
		init_seen(code);
		saved_config[code].Seen[idx.number] = val;
		if (val)
			idx.attr |= MSG_READ;
		else
			idx.attr &= ~MSG_READ;
	}
}

/*************************************************************/
/* Fetch response generation... this is the tricky bit.  :-) */
/*************************************************************/
function send_fetch_response(msgnum, fmat, uid)
{
	var idx;
	var resp='';
	var sent_uid=false;
	var i,j;
	var hdr;
	var rfc822={};
	var objtype;
	var m;
	var re;
	var tmp;
	var sent_flags=false;
	var seen_changed=false;
	var envelope;
	var mime;
	var part;
	var extension;
	var tmp2;

	/*
	 * Most of these functions just diddle variables in this function
	 */
	function get_header() {
		if(hdr == undefined) {
			hdr=base.get_msg_header(true, idx.offset, /* expand_fields: */false);
			hide_anonymous_sender(hdr);
		}
		/* If that didn't work, make up a minimal useless header */
		if (hdr == undefined) {
			hdr = Object.create(MsgBase.HeaderPrototype);
			hdr.netattr = 0;
			hdr.when_imprted_time = 0;
			hdr.when_imported_zone_offset = 0;
			hdr.from="deleted@example.com";
			hdr.to="deleted@example.com";
			hdr.id="<DELETED>";
			hdr.subject="<DELETED>";
			hdr.date="<undefined>";
		}
	}

	function get_rfc822_header() {
		if (!rfc822.hasOwnProperty('header')) {
			get_header();
			rfc822.header=hdr.get_rfc822_header();
		}
	}

	function get_rfc822_text() {
		if(rfc822.text==undefined) {
			if (hdr != undefined)
				rfc822.text=base.get_msg_body(hdr, true, true, true);
			else
				rfc822.text=base.get_msg_body(true, idx.offset, true, true, true);
		}
		// At least some iPhones in 2024 would not display
		// zero-length messages.  Convert them to a single
		// space instead.
		if(rfc822.text === "" || rfc822.text==undefined)
			rfc822.text=' ';
	}

	function get_rfc822() {
		get_rfc822_header();
		get_rfc822_text();
	}

	function get_mime() {
		if(mime==undefined) {
			get_rfc822();
			mime=parse_message(rfc822.header+rfc822.text);
		}
	}

	function get_rfc822_size() {
		get_rfc822();
		rfc822.size=rfc822.header.length+rfc822.text.length;
	}

	/*
	 * Sets the seen flag on a message
	 */
	function set_seen_flag() {
		if(readonly)
			return;
		if (get_seen_flag(index.code, idx) == 0) {
			seen_changed = true;
			set_seen_flag_g(index.code, idx, 1);
		}
		if(base.subnum==-1) {
			get_header();
			if(!(hdr.attr & MSG_READ)) {
				// Not hdr: its anonymous sender may be hidden
				var stored=base.get_msg_header(true, idx.offset, /* expand_fields: */false);
				if(stored != null) {
					stored.attr |= MSG_READ;
					base.put_msg_header(true, idx.offset, stored);
				}
				index=read_index(base);
				hdr=base.get_msg_header(true, idx.offset, /* expand_fields: */false);
				hide_anonymous_sender(hdr);
				if(hdr.attr & MSG_READ)
					seen_changed=true;
			}
		}
	}

	// Moves flags to the end...
	function sort_format(a,b)
	{
		if(typeof(a)=='object')
			a=0;
		else {
			if(a.substr(0,5).toUpperCase()=='FLAGS')
				a=100;
			else
				a=0;
		}
		if(typeof(b)=='object')
			b=0;
		else {
			if(b.substr(0,5).toUpperCase()=='FLAGS')
				b=100;
			else
				b=0;
		}

		return a-b;
	}

	function get_mime_part(fmat) {
		var m=fmat.match(/^BODY((?:\.PEEK)?)\[([^[\]]*)(?:\]\<([0-9]+)\.([0-9]+)\>)?/i);
		var specifiers;
		var i;
		var tmp;
		var part_name='';

		function encode_binary_part(start, len, str)
		{
			if(start==undefined || start=='')
				start=0;
			else
				start=parseInt(start,10);
			if(len==undefined || len=='')
				len=str.length;
			else
				len=parseInt(len,10);
			return(encode_binary(str.substr(start,len)));
		}

		part=mime;
		if(m==null)
			return(undefined);
		if(m[1].toUpperCase()!='.PEEK')
			set_seen_flag();
		part_name='BODY['+m[2]+']';
		specifiers=m[2].split('.');
		for(i=0; i<specifiers.length; i++) {
			tmp=parseInt(specifiers[i], 10);
			if(tmp > 0) {
				if(part.mime != undefined && part.mime.parts != undefined && part.mime.parts[tmp-1]!=undefined) {
					part=part.mime.parts[tmp-1];
				}
			}
			else
				break;
		}
		if(m[3]!=undefined && m[3]!='')
			part_name += '<'+m[3]+'>';
		switch(specifiers[i]) {
			case 'HEADER':
				if(specifiers[i+1]!=undefined) {
					objtype='BODY['+specifiers.join('.');
					return undefined;
				}
				else
					return(part_name+" "+encode_binary_part(m[3],m[4],part.headers['::'].join('')+"\r\n")+' ');
			case 'MIME':
				return(part_name+" "+encode_binary_part(m[3],m[4],part.headers[':mime:'].join('')+"\r\n")+' ');
			case '':
				if(specifiers.length==1)
					return(part_name+" "+encode_binary_part(m[3],m[4],part.headers['::'].join('')+'\r\n'+part.text)+' ');
				// Fall-through
			case undefined:
			case 'TEXT':
				return(part_name+' '+encode_binary_part(m[3],m[4],part.text)+' ');
		}
	}

	function add_part(mime) {
		var i;
		var ret='(';

		if (mime.mime.parsed == undefined) {
			log(LOG_WARNING, "MIME part was not actually parsed!");
			return '';
		}
		if(mime.mime.parts != undefined) {
			for(i in mime.mime.parts)
				ret += add_part(mime.mime.parts[i]);
		}
		else
			ret += encode_string(mime.mime.parsed['content-type'].vals[0])+" ";

		ret += encode_string(mime.mime.parsed['content-type'].vals[1])+" ";
		if(mime.mime.parsed['content-type'].attrs==undefined)
			ret += 'NIL ';
		else {
			ret += '(';
			for(i in mime.mime.parsed['content-type'].attrs) {
				ret += encode_string(i)+" ";
				ret += encode_string(mime.mime.parsed['content-type'].attrs[i])+" ";
			}
			ret=ret.replace(/ $/, ") ");
		}
		if(mime.mime.parsed['content-id']==undefined)
			ret += 'NIL ';
		else
			ret += encode_string(mime.mime.parsed['content-id'].vals[0])+' ';
		if(mime.mime.parsed['content-description']==undefined)
			ret += 'NIL ';
		else
			ret += encode_string(mime.mime.parsed['content-description'].vals[0])+' ';

		if(mime.mime.parsed['content-type'].vals[0]!='multipart') {
			if(mime.mime.parsed['content-transfer-encoding']==undefined)
				ret += 'NIL ';
			else
				ret += encode_string(mime.mime.parsed['content-transfer-encoding'].vals[0])+' ';

			ret += encode_token(mime.text.length.toString())+' ';
		}

		if(mime.mime.parsed['content-type'].vals[0]=='text' || mime.mime.parsed['content-type'].vals[0]=='message') {
			i=mime.text.split(/\x0d\x0a/);
			ret=ret+encode_token(i.length.toString())+' ';
		}
		
		if(extension) {
			// TODO Add extension data...
		}
		
		ret=ret.replace(/ $/, ') ');
		return ret;
	}

	idx=index.idx[msgnum];
	resp=idx.imap_offset;
	resp += " FETCH (";
	fmat=fmat.sort(sort_format);

	for(i in fmat) {
		/*
		 * This bit is for when a paremeter includes a list.
		 * This list will be an object, so we need special handling
		 */
		if(typeof(fmat[i])=='object') {
			// We already handled this I hope...
			if(objtype == undefined)
				continue;

			if(objtype.search(/^BODY\[[0-9.]*HEADER\.FIELDS$/i)==0) {
				tmp='';
				for(j in fmat[i]) {
					if(part.headers[fmat[i][j].toLowerCase()]!=undefined)
						tmp += part.headers[fmat[i][j].toLowerCase()];
				}

				resp += objtype+" ("+fmat[i].join(" ")+")] "+encode_binary(tmp+"\r\n")+" ";
			}
			if(objtype.search(/^BODY\[[0-9.]*HEADER\.FIELDS\.NOT$/i)==0) {
				tmp=JSON.parse(JSON.stringify(part.headers));
				delete tmp['::'];
				delete tmp[':mime:'];
				for(j in fmat[i]) {
					if(tmp[fmat[i][j].toLowerCase()]!=undefined)
						delete tmp[fmat[i][j].toLowerCase()];
				}
				tmp2='';
				for(j in tmp)
					tmp2 += tmp[j];

				resp += objtype+" ("+fmat[i].join(" ")+")] "+encode_binary(tmp2+"\r\n")+" ";
			}
			continue;
		}
		/*
		 * Handle the MIME stuff
		 */
		if(fmat[i].toUpperCase().substr(0,4)=='BODY') {
			get_mime();

			if((tmp=get_mime_part(fmat[i].toUpperCase()))==undefined) {
				extension=true;
				switch(fmat[i].toUpperCase()) {
					case 'BODY':
						extension=false;
					case 'BODYSTRUCTURE':
						resp += 'BODYSTRUCTURE '+add_part(mime);
						break;
				}
			}
			else
				resp += tmp;
		}
		else {
			switch(fmat[i].toUpperCase()) {
				case 'FLAGS':
					get_header();
					resp += "FLAGS ("+calc_msgflags(idx.attr, hdr.netattr, base.subnum, msgnum, readonly)+") ";
					sent_flags=true;
					break;
				case 'UID':
					resp += "UID "+idx.number+" ";
					sent_uid=true;
					break;
				case 'INTERNALDATE':
					get_header();
					resp += 'INTERNALDATE '+strftime('"%d-%b-%Y %H:%M:%S ', hdr.when_imported_time)+format('%+05d" ', hdr.when_imported_zone_offset);
					break;
				case 'RFC822.SIZE':
					get_rfc822_size();
					resp += "RFC822.SIZE "+rfc822.size+" ";
					break;
				case 'RFC822.TEXT':
					set_seen_flag();
					get_rfc822_text();
					resp += fmat[i].replace(/\.PEEK/i,"").toUpperCase()+" "+encode_binary(rfc822.text)+" ";
					break;
				case 'RFC822.HEADER':
					set_seen_flag();
					get_rfc822_header();
					resp += fmat[i].replace(/\.PEEK/i,"").toUpperCase()+" "+encode_binary(rfc822.header)+" ";
					break;
				case 'RFC822':
					set_seen_flag();
					get_rfc822();
					resp += fmat[i].replace(/\.PEEK/i,"").toUpperCase()+" "+encode_binary(rfc822.header+rfc822.text)+" ";
					break;
				case 'ENVELOPE':
					set_seen_flag();
					get_header();
					resp += 'ENVELOPE ('+hdr.get_envelope().join(" ")+') ';
					break;
			}
		}
	}
	if(seen_changed && !sent_flags) {
		get_header();
		resp += "FLAGS ("+calc_msgflags(idx.attr, hdr.netattr, base.subnum, msgnum, readonly)+") ";
	}
	if(uid && !sent_uid)
		resp += "UID "+idx.number+" ";
	resp=resp.replace(/ $/,'');
	resp += ")";
	untagged(resp);
	return seen_changed;
}

/*
 * Parses a data items FETCH parameter for send_fetch_response()
 */
function parse_data_items(obj)
{
	if(typeof(obj)=='string') {
		switch(obj.toUpperCase()) {
			case 'ALL':
				obj=["FLAGS","INTERNALDATE","RFC822.SIZE","ENVELOPE"];
				break;
			case 'FAST':
				obj=["FLAGS","INTERNALDATE","RFC822.SIZE"];
				break;
			case 'FULL':
				obj=["FLAGS","INTERNALDATE","RFC822.SIZE","ENVELOPE","BODY"];
				break;
			default:
				obj=[obj];
		}
	}
	return(obj);
}

/*
 * Returns an array of Message Numbers which correspond to the specified sets
 */
function parse_seq_set(set, uid) {
	var response=[];
	var chunks=set.split(/,/);
	var chunk;
	var range;
	var i;
	var max;
	var idx;
	var msgnum;

	if(uid)
		max=base.last_msg;
	else
		max=index.offsets.length;
	for(chunk in chunks) {
		range=chunks[chunk].split(/:/);
		if(range.length == 1)
			range.push(range[0]);
		if(range[0]=='*')
			range[0]=max;
		if(range[1]=='*')
			range[1]=max;
		range[0]=parseInt(range[0],10);
		range[1]=parseInt(range[1],10);
		if(range[0] > range[1]) {
			i=range[0];
			range[0]=range[1];
			range[1]=i;
		}
		if(uid) {
			// UIDs are sparse and a client may send any range (e.g. 1:4294967295)
			for(i=0; i<index.offsets.length; i++) {
				msgnum=index.offsets[i];
				if(msgnum >= range[0] && msgnum <= range[1])
					response.push(msgnum);
			}
			continue;
		}
		if(range[0] < 1)
			range[0]=1;
		if(range[1] > index.offsets.length)
			range[1]=index.offsets.length;
		for(i=range[0]; i<=range[1]; i++) {
			msgnum=index.offsets[i-1];
			if(msgnum==undefined || index.idx[msgnum]==undefined)
				continue;
			response.push(msgnum);
		}
	}
	response=response.sort(function(a,b) { return a-b; });
	for(i=0; i<response.length; i++) {
		if(response[i]==response[i+1]) {
			response.splice(i+1,1);
			i--;
		}
	}
	return(response);
}

function handle_command(command, args, defs)
{
	if(defs[command] != undefined) {
		if(defs[command].arguments != undefined) {
			if(args.length-1 == defs[command].arguments) {
				defs[command].handler(args);
				return(true);
			}
		}
		else if(defs[command].arguments_valid(args.length-1)) {
			defs[command].handler(args);
			return(true);
		}
	}
	return false;
}

function parse_command(line)
{
	try {
		function execute_line(args) {
			if(args.length >= 2) {
				command=args[1].toUpperCase();
				args.splice(1,1);
				if(handle_command(command, args, any_state_command_handlers))
					return;
				switch(state) {
					case UnAuthenticated:
						if(handle_command(command, args, unauthenticated_command_handlers))
							return;
						break;
					case Authenticated:
						if(handle_command(command, args, authenticated_command_handlers))
							return;
						break;
					case Selected:
						if(handle_command(command, args, selected_command_handlers))
							return;
						if(handle_command(command, args, authenticated_command_handlers))
							return;
						break;
				}
			}
			// Ignore empty lines (Seamonkey sends these...)
			if (args.length > 0)
				tagged(args[0], "BAD", "Bad dog, no cookie.");
		}

		function parse_line() {
			var at_start=true;
			var	in_quote=false;
			var paren_depth=0;
			var string_len;
			var args=[];
			var pos;

			function parse_atom() {
				var ret='';

				while(line.length) {
					switch(line.charAt(0)) {
						case ')':
							return(ret);
						case ' ':
							line=line.substr(1);
							return(ret);
						default:
							ret += line.charAt(0);
							line=line.substr(1);
							break;
					}
				}
				return(ret);
			}

			function parse_string()
			{
				var ret='';

				if (line.search(/^{([0-9]+)}$/) !== 0)
					throw new Error('invalid string literal ('+line+'), aborting');
				line=line.replace(/^{([0-9]+)}$/, "$1");
				full_send(client.socket, "+ Give me more of that good stuff\r\n");
				var len = parseInt(line);
				if(len) {
					ret=client.socket.recv(len);
					if (ret === null)
						throw new Error('recv() of ' + len + ' bytes returned null');
					if (ret.length !== len)
						throw new Error('recv() of ' + len + ' bytes returned a string with ' + ret.length + ' instead.');
					line=client.socket.recvline(10240, 1800);
				}
				else {
					line = undefined;
				}
				return(ret);
			}

			function parse_quotedstring() {
				var ret='';
		
				line=line.substr(1);	// Remove leading "
				while(line.length) {
					switch(line.charAt(0)) {
						case '"':
							line=line.substr(1);
							return(ret);
						default:
							ret += line.charAt(0);
							line=line.substr(1);
							break;
					}
				}
				return(ret);
			}

			while(line) {
				switch(line.charAt(0)) {
					case '"':
						args.push(parse_quotedstring());
						break;
					case ')':
						line=line.substr(1);
						return(args);
					case '(':
						line=line.substr(1);
						args.push(parse_line());
						break;
					case '{':
						args.push(parse_string());
						break;
					case ' ':
						line=line.substr(1);
						break;
					default:
						args.push(parse_atom());
						break;
				}
			}
			return(args);
		}

		send_updates();
		return(execute_line(parse_line()));
	} catch(error) {
		log(LOG_WARNING, "Exception during command parsing: " + error);
		if (debug_exceptions)
			throw error;
	}
}

// Command handling functions
var any_state_command_handlers = {
	CAPABILITY:{
		arguments:0,
		handler:function (args) {
			var tag=args[0];
			if (client.socket.ssl_session)
				untagged("CAPABILITY IMAP4rev1 AUTH=CRAM-MD5 AUTH=PLAIN CHILDREN IDLE UNSELECT");
			else
				untagged("CAPABILITY IMAP4rev1 AUTH=CRAM-MD5 LOGINDISABLED CHILDREN IDLE UNSELECT");
			tagged(tag, "OK", "Capability completed, no STARTTLS support... deal with it.");
		},
	},
	NOOP:{
		arguments:0,
		handler:function(args) {
			var tag=args[0];

			tagged(tag, "OK", "No operation performed... anything else you'd like me to not do?");
		},
	},
	LOGOUT:{
		arguments:0,
		handler:function(args) {
			var tag=args[0];

			untagged("BYE I'll go now");
			tagged(tag, "OK", "Thanks for stopping by.");
			exit(0);
		}
	},
	IDLE:{	// RFC2177
		arguments:0,
		handler:function(args) {
			var tag=args[0];
			var elapsed=0;

			full_send(client.socket, "+ Ooo, Idling... my favorite.\r\n");
			js.gc(true);
			while(1) {
				line=client.socket.recvline(10240, 5);
				if(line==null) {
					elapsed += 5;
					if (js.termianted) {
						untagged("BYE server terminated.");
						exit(0);
					}
					if(elapsed > 1800) {
						untagged("BYE And I though *I* liked to idle!");
						exit(0);
					}
					update_status();
				}
				else {
					debug_log("DONE IDLE: '"+line+"'", true);
					tagged(tag, "OK", "That was fun.");
					return;
				}
			}
		}
	}
};

var unauthenticated_command_handlers = {
	STARTTLS:{
		arguments:0,
		handler:function(args) {
			var tag=args[0];

			tagged(tag, "BAD", "I told you to deal with the lack of STARTTLS damnit!");
		},
	},
	AUTHENTICATE:{
		arguments:1,
		handler:function(args) {
			var tag=args[0];
			var mechanism=args[1];
			var line;
			var args;
			var challenge;
			var un;
			var u;

			function hmac(k, text) {
				var ik='', ok='', i;
				var m;

				if (k.length > 64)
					k = base64_decode(md5_calc(k));
				while (k.length < 64)
					k = k + '\x00';
				for (i=0; i<64; i++) {
					ik += ascii(ascii(k[i]) ^ 0x36);
					ok += ascii(ascii(k[i]) ^ 0x5C);
				}
				return md5_calc(ok + base64_decode(md5_calc(ik+text)), true);
			}

			if(mechanism.toUpperCase()=="PLAIN") {
				if (!client.socket.ssl_session) {
					tagged(tag, "NO", "No AUTH for you.");
					return;
				}
				full_send(client.socket, "+\r\n");
				line=client.socket.recvline(10240, 1800);
				line=base64_decode(line);
				if(!line) {
					tagged("NO", "Wrong format");
					return;
				}
				args=line.split(/\x00/);
				if(args === null || (!login(args[1],args[2]))) {
					tagged(tag, "NO", "No AUTH for you.");
					return;
				}
				if (!open_cfg(system.matchuser(args[1], false), tag))
					return;
				tagged(tag, "OK", "Howdy.");
				state=Authenticated;
			}
			else if(mechanism.toUpperCase() == "CRAM-MD5") {
				challenge = '<'+random(2147483647)+"."+time()+"@"+system.host_name+'>';
				full_send(client.socket, "+ "+base64_encode(challenge)+"\r\n");
				line=client.socket.recvline(10240, 1800);
				line=base64_decode(line);
				if(!line) {
					tagged("NO", "Wrong format");
					return;
				}
				args=line.split(/ /);
				un = system.matchuser(args[0], false);
				if (un == 0) {
					tagged(tag, "NO", "No AUTH for you.");
					return;
				}
				u = new User(un);
				if (u.number < 1) {
					tagged(tag, "NO", "No AUTH for you.");
					return;
				}
				// First, try as-stored...
				if (args[1] === hmac(u.security.password, challenge)) {
					if (!login(u.alias, u.security.password)) {
						tagged(tag, "NO", "No AUTH for you.");
						return;
					}
					if (!open_cfg(u, tag))
						return;
					tagged(tag, "OK", "Howdy.");
					state=Authenticated;
					return;
				}
				// Lower-case
				if (args[1] === hmac(u.security.password.toLowerCase(), challenge)) {
					if (!login(u.alias, u.security.password)) {
						tagged(tag, "NO", "No AUTH for you.");
						return;
					}
					if (!open_cfg(u, tag))
						return;
					tagged(tag, "OK", "Howdy.");
					state=Authenticated;
					return;
				}
				// Upper-case
				if (args[1] === hmac(u.security.password.toUpperCase(), challenge)) {
					if (!login(u.alias, u.security.password)) {
						tagged(tag, "NO", "No AUTH for you.");
						return;
					}
					if (!open_cfg(u, tag))
						return;
					tagged(tag, "OK", "Howdy.");
					state=Authenticated;
					return;
				}
				tagged(tag, "NO", "No AUTH for you.");
				return;
			}
			else
				tagged(tag, "NO", "No "+mechanism+" authenticate supported yet... give me a reason to do it and I'll think about it.");
		},
	},
	LOGIN:{
		arguments:2,
		handler:function(args) {
			var tag=args[0];
			var usr=args[1];
			var pass=args[2];
			var u;

			if (!client.socket.ssl_session) {
				tagged(tag, "NO", "Basic RFC stuff here! A client implementation MUST NOT send a LOGIN command if the LOGINDISABLED capability is advertised.");
				return;
			}
			if(!login(usr, pass)) {
				tagged(tag, "NO", "No login for you.");
				return;
			}
			u = system.matchuser(usr, false);
			if (!open_cfg(u, tag))
				return;
			tagged(tag, "OK", "Sure, come on in.");
			state=Authenticated;
		},
	}
};

function sendflags(perm)
{
	var flags="";
	var pflags="";

	flags=calc_msgflags(0xffff, 0xffff, base.subnum, base.last_msg, readonly);
	pflags=calc_msgflags(0xffff, 0xffff, base.subnum, base.last_msg, readonly);
	if(perm)
		untagged("OK [PERMANENTFLAGS ("+pflags+")]");
	else
		untagged("FLAGS ("+flags+")");
}

function parse_flags(inflags)
{
	var i;
	var flags={attr:0, netattr:0};

	for(i in inflags) {
		switch(inflags[i].toUpperCase()) {
			case '\\SEEN':
				flags.attr |= MSG_READ;
				break;
			case '\\ANSWERED':
			case 'REPLIED':
				flags.attr |= MSG_REPLIED;
				break;
			case '\\FLAGGED':
			case 'VALIDATED':
				flags.attr |= MSG_VALIDATED;
				break;
			case '\\DELETED':
			case 'DELETE':
				flags.attr |= MSG_DELETE;
				break;
			case 'ANONYMOUS':
				flags.attr |= MSG_ANONYMOUS;
				break;
			case 'KILLREAD':
				flags.attr |= MSG_KILLREAD;
				break;
			case 'MODERATED':
				flags.attr |= MSG_MODERATED;
				break;
			case 'NOREPLY':
				flags.attr |= MSG_NOREPLY;
				break;

			case 'LOCAL':
				flags.netattr |= NETMSG_LOCAL;
				break;
			case 'INTRANSIT':
				flags.netattr |= NETMSG_INTRANSIT;
				break;
			case 'SENT':
				flags.netattr |= NETMSG_SENT;
				break;
			case 'KILLSENT':
				flags.netattr |= NETMSG_KILLSENT;
				break;
			case 'ARCHIVESENT':
				flags.netattr |= NETMSG_ARCHIVESENT;
				break;
			case 'HOLD':
				flags.netattr |= NETMSG_HOLD;
				break;
			case 'CRASH':
				flags.netattr |= NETMSG_CRASH;
				break;
			case 'IMMEDIATE':
				flags.netattr |= NETMSG_IMMEDIATE;
				break;
			case 'DIRECT':
				flags.netattr |= NETMSG_DIRECT;
				break;
		}
	}
	return(flags);
}

function check_msgflags(attr, netattr, ismail, touser, fromuser, isoperator)
{
	var flags={attr:attr, netattr:netattr};
	const op_perms=(MSG_DELETE|MSG_VALIDATED);
	// In mail, MSG_VALIDATED is the user's own \Flagged (star) mark
	const to_perms=ismail ? (MSG_READ|MSG_DELETE|MSG_VALIDATED) : MSG_READ;
	const from_perms=0;
	var perms=0;

	if(user.compare_ars("SYSOP")) {
		perms = attr;
		perms &= ~MSG_READ;	// SYSOP has godly powers.
	}
	else {
		// Only the sysop can diddle the network flags
		flags.netattr=0;
	}

	if(isoperator)
		perms |= op_perms;
	if(touser)
		perms |= to_perms;
	if(fromuser)
		perms |= from_perms;

	flags.attr &= perms;
	return(flags);
}

function calc_msgflags_arr(attr, netattr, num, msg, readonly)
{
	var flags = [];

	if (attr & MSG_PRIVATE)
		flags.push("PRIVATE");
	if (attr & MSG_READ)
		flags.push("\\Seen");
	if (attr & MSG_PERMANENT)
		flags.push("PERMANENT");
	if (attr & MSG_LOCKED)
		flags.push("LOCKED");
	if (attr & MSG_DELETE)
		flags.push("\\Deleted");
	if (attr & MSG_ANONYMOUS)
		flags.push("ANONYMOUS");
	if (attr & MSG_KILLREAD)
		flags.push("KILLREAD");
	if (attr & MSG_MODERATED)
		flags.push("MODERATED");
	if (attr & MSG_VALIDATED)
		flags.push("\\Flagged");
	if (attr & MSG_REPLIED) {
		if (num==-1)
			flags.push("\\Answered");
		else
			flags.push("REPLIED");
	}
	if (attr & MSG_NOREPLY)
		flags.push("NOREPLY");

	if (netattr & NETMSG_INTRANSIT)
		flags.push("INTRANSIT");
	if (netattr & NETMSG_SENT)
		flags.push("SENT");
	if (netattr & NETMSG_KILLSENT)
		flags.push("KILLSENT");
	if (netattr & NETMSG_ARCHIVESENT)
		flags.push("ARCHIVESENT");
	if (netattr & NETMSG_HOLD)
		flags.push("HOLD");
	if (netattr & NETMSG_CRASH)
		flags.push("CRASH");
	if (netattr & NETMSG_IMMEDIATE)
		flags.push("IMMEDIATE");
	if (netattr & NETMSG_DIRECT)
		flags.push("DIRECT");

	if (attr==0xffff || (scan_ptr < msg)) {
		flags.push('\\Recent');
	}

	return flags;
}

function calc_msgflags(attr, netattr, num, msg, readonly)
{
	return calc_msgflags_arr(attr, netattr, num, msg, readonly).join(' ');
}

function sublist(group, match, subscribed)
{
	var grp;
	var sub;
	var ret=[];
	var groups={};
	var wmatch,wgroup;
	var fmatch;
	var re;
	var has_sep=false;
	var base;
	var code;

	if(match=='')
		return([""]);

	re=new RegExp("\\"+sepchar+"$");
	if(group.search(re)!=-1)
		has_sep=true;
	re=new RegExp("^\\"+sepchar);
	if(match.search(re)!=-1)
		has_sep=true;
	wmatch=group;
	if(wmatch.length > 0 && !has_sep)
		wmatch += sepchar;
	wmatch += match;
	wmatch=wmatch.replace(/([\\\^\$\+\?\.\(\)\|\{\}])/g,"\\$1");
	wmatch=wmatch.replace(/\*/g, ".\*");
	wmatch=wmatch.replace(/\%/g, "[^"+sepchar+"]\*");
	wmatch="^"+wmatch+"$";
	re=new RegExp(wmatch);

	if(re.test("INBOX"))
		ret.push("INBOX");

	for(grp in msg_area.grp_list) {
		if(re.test(msg_area.grp_list[grp].description)) {
			ret.push((msg_area.grp_list[grp].description+sepchar).replace(/&/g,'&-').replace(/\//g,'-'));
		}

		for(sub in msg_area.grp_list[grp].sub_list) {
			code = msg_area.grp_list[grp].sub_list[sub].code
			lock_cfg(code);
			try {
				read_cfg();
			}
			catch (error) {
				unlock_cfg(code);
				throw(error);
			}
			unlock_cfg(code);
			if(re.test(msg_area.grp_list[grp].description+sepchar+msg_area.grp_list[grp].sub_list[sub].description)) {
				if((!subscribed) || (saved_config.hasOwnProperty(code) && saved_config[code].hasOwnProperty('subscribed') && saved_config[code].subscribed)) {
					base=new MsgBase(code);
					if(base == undefined || sub=="NONE!!!" || (!base.open()))
						continue;
					base.close();
					ret.push((msg_area.grp_list[grp].description+sepchar+msg_area.grp_list[grp].sub_list[sub].description).replace(/&/g,'&-').replace(/\//g,'-'));
				}
			}
		}
	}
	return(ret);
}

function getsub(longname) {
	var components;
	var grp;
	var sub;

	if(longname=='INBOX')
		return("mail");
	longname = longname.replace(/&-/g,'&');
	components=longname.split(sepchar);
	for(grp in msg_area.grp_list) {
		if(msg_area.grp_list[grp].description.replace(/\//g,'-')==components[0]) {
			for(sub in msg_area.grp_list[grp].sub_list) {
				if(components[1]==msg_area.grp_list[grp].sub_list[sub].description.replace(/\//g,'-')) {
					return(msg_area.grp_list[grp].sub_list[sub].code);
				}
			}
		}
	}
	return("NONE!!!");
}

function count_unseen(index)
{
	var i;
	var count=0;
	var idx;

	for(i in index.offsets) {
		idx=index.idx[index.offsets[i]];
		if((idx.attr & MSG_READ)==0)
			count++;
	}
	return(count);
}

function count_recent(index, scan_ptr)
{
	var i;
	var count=0;
	var idx;

	for(i in index.offsets) {
		idx=index.idx[index.offsets[i]];
		if(idx.number > scan_ptr)
				count++;
	}
	return(count);
}

function update_status()
{
	var i;
	var idx;

	if(base==undefined || !base.is_open) {
		curr_status.exists=-1;
		curr_status.recent=-1;
		curr_status.unseen=-1;
		curr_status.uidnext=-1;
		curr_status.uidvalidity=-1;
		return;
	}
	if(base.subnum != index.subnum || base.last_msg != index.last)
		index=read_index(base);
	curr_status.exists=index.offsets.length;
	curr_status.recent=count_recent(index, scan_ptr);
	curr_status.unseen=count_unseen(index);
	if(index.offsets.length == 0)
		curr_status.uidnext=1;
	else
		curr_status.uidnext=index.idx[index.offsets[index.offsets.length-1]].number+1;
	curr_status.uidvalidity=0;
}

function send_updates()
{
	var old_status;

	if(state==Selected) {
		old_status=JSON.parse(JSON.stringify(curr_status));
		update_status();
		if(old_status.exists != curr_status.exists)
			untagged(curr_status.exists+" EXISTS");
		if(old_status.recent != curr_status.recent)
			untagged(curr_status.recent+" RECENT");
		if(old_status.unseen != curr_status.unseen)
			untagged("OK [UNSEEN "+(curr_status.unseen)+"]");
		if(old_status.uidnext != curr_status.uidnext)
			untagged("OK [UIDNEXT "+(curr_status.uidnext)+"]");
		if(old_status.uidvalidity != curr_status.uidvalidity)
			untagged("OK [UIDVALIDITY "+curr_status.uidvalidity+"]");
	}
}

function get_base_code(base)
{
	var base_code;

	if (base.cfg !== undefined)
		base_code = base.cfg.code;
	else
		base_code = 'mail';

	return base_code;
}

function read_index(base)
{
	var i;
	var idx;
	var index;

	index={offsets:[],idx:{}};
	index.first=base.first_msg;
	index.last=base.last_msg;
	index.subnum=base.subnum;
	index.total=base.total_msgs;

	index.code = get_base_code(base);
	var records = base.get_index();
	for(i=0; records && i<records.length; i++) {
		idx=records[i];
		if(idx==null || (idx.attr&MSG_VOTE)) {
			continue;
		}
		if(base.subnum==-1) {
			if(idx.to != user.number) {
				continue;
			}
		}
		else {
			// Fake \Seen
			idx.attr &= ~MSG_READ;
			if(get_seen_flag(index.code, idx) == 1) {
				idx.attr |= MSG_READ;
			}
		}
		index.idx[idx.number]=idx;
		index.offsets.push(idx.number);
		idx.imap_offset=index.offsets.length;
	}
	return(index);
}

function apply_seen(index)
{
	var i;

	if (index.code == 'mail')
		return;
	if (index === undefined)
		return;
	if (applied_epoch == saved_config.__config_epoch__)
		return;
	for(i in index.idx) {
		// Fake \Seen
		if(get_seen_flag(index.code, index.idx[i]) == 1)
			index.idx[i].attr |= MSG_READ;
		else
			index.idx[i].attr &= ~MSG_READ;
	}
	applied_epoch = saved_config.__config_epoch__;
}

function open_cfg(usr, tag)
{
	var path = format(system.data_dir+"user/%04d", usr.number);
	if (!file_isdir(path)) {
		if (!mkdir(path))
			return false;
	}

	cfgfile=new File(format(system.data_dir+"user/%04d.imap", usr.number));
	if (cfgfile.exists) {
		if (!cfgfile.open('r+', true, 0)) {
			tagged(tag, "NO", "Can't open imap state file");
			return false;
		}
		old_lock_cfg();
		try {
			// Check if it's the old INI format...
			if (cfgfile.length > 0) {
				var ch = cfgfile.read(1);
				if (ch != '{') {
					// INI file, convert...
					read_old_cfg();
				}
				else {
					read_old_cfg2();
				}
			}
		}
		catch (error) {
			old_unlock_cfg();
			throw error;
		}
		cfgfile.truncate();
		old_unlock_cfg();
		cfgfile.close();
		file_remove(cfgfile.name);
		cfgfile = undefined;
		save_cfg();
	}
	else
		cfgfile = undefined;
	return true;
}

function lock_cfg(sub)
{
	if (locked_code !== undefined)
		throw new Error('Locking ' + JSON.stringify(sub) + ' while ' + JSON.stringify(locked_code) + ' is locked');
	if (cfgfile != undefined)
		throw new Error('Locking ' + JSON.stringify(sub) + ' while ' + cfgfile.name + ' is open.');
	var path = format(system.data_dir+"user/%04d", user.number);
	if (!file_isdir(path)) {
		if (!mkdir(path)) {
			throw new Error("Unable to create "+path);
			return false;
		}
	}

	cfgfile=new File(format("%s/%s.imap", path, sub));
	if (!cfgfile.open(cfgfile.exists ? 'r+':'w+', true, 0))
		throw new Error('Unable to open config file');

	var start = time();
	while(!cfgfile.lock(0, 1)) {
		if (!client.socket.is_connected)
			exit(0);
		if (js.termianted)
			exit(0);
		if ((time() - start) > 600) {
			log(LOG_ERR, "Timed out waiting 600 seconds for IMAP lock.");
			exit(0);
		}
		mswait(10);
	}
	locked_code = sub;
}

function old_lock_cfg()
{
	var start = time();
	while(!cfgfile.lock(0, 1)) {
		if (!client.socket.is_connected)
			exit(0);
		if (js.termianted)
			exit(0);
		if ((time() - start) > 600) {
			log(LOG_ERR, "Timed out waiting 600 seconds for IMAP lock.");
			exit(0);
		}
		mswait(10);
	}
	cfg_locked = true;
}

function unlock_cfg(sub)
{
	if (sub != locked_code)
		throw new Error('Unlocking ' + JSON.stringify(sub) + ' but ' + JSON.stringify(locked_code) + ' is locked');
	cfgfile.flush();
	cfgfile.unlock(0, 1);
	cfgfile.close();
	cfgfile = undefined;
	locked_code = undefined;
}

function old_unlock_cfg()
{
	cfgfile.unlock(0, 1);
	cfg_locked = false;
}

function exit_func()
{
	try {
		close_sub();
	}
	catch(error) {}
	if (locked_code !== undefined) {
		try {
			log(LOG_WARNING, "At exit, "+locked_code+" is still locked.");
			unlock_cfg(locked_code);
		}
		catch(error) {}
	}
	try {
		save_cfg();
	}
	catch (error) {}
}

function binify(seen)
{
	var i;
	var ret = {};
	var s;
	var basemsg = -1;
	var bstr = '';
	var byte;
	var bo;
	var bit;

	// We don't need to save zeros, delete 'em.
	for (i in seen) {
		if (seen[i] == 0)
			delete seen[i];
		
	}
	// Get an array of bits to set...
	s=Object.keys(seen);
	// Convert them to numbers...
	for (i in s)
		s[i] = parseInt(s[i], 10);
	// Sort them...
	s = s.sort(function(a,b) { return a-b });
	// Now go through them building up strings...
	for (i=0; i<s.length; i++) {
		// Starting a new string?
		if (bstr == '') {
			// Don't start a string for the last bit.
			if (i+1 == s.length)
				continue;
			// If the next bit isn't within 4 bytes, don't bother starting a string
			if (s[i+1] > s[i]+32)
				continue;
			basemsg = s[i];
			bstr = ascii(1);
			delete seen[s[i]];
		}
		else {
			bo = Math.floor((s[i]-basemsg)/8);
			while (bstr.length < bo)
				bstr += ascii(0);
			byte = ascii(bstr[bo]);
			bit = (s[i]-basemsg)-(bo*8);
			byte |= 1<<bit;
			delete seen[s[i]];
			bstr = bstr.substr(0, bo)+ascii(byte);
			// Last bit?
			if (i+1 == s.length || s[i+1] > s[i]+32) {
				ret[basemsg]=base64_encode(bstr);
				bstr = '';
			}
		}
	}
	if (Object.keys(ret).length == 0)
		return undefined;
	return ret;
}

function save_cfg(sub)
{
	var cfg;
	var b;
	var s;
	var scpy;
	var new_cfg = {};
	var fk;

	function save_one_cfg(osub)
	{
		var new_cfg = {};
		var newfile;

		if (osub != locked_code)
			throw new Error('Unlocking ' + JSON.stringify(osub) + ' but ' + JSON.stringify(locked_code) + ' is locked');

		if (saved_config[locked_code]==undefined) {
			if (locked_code == 'mail')
				saved_config[locked_code]={subscribed:true, __config_epoch__: 0, scan_ptr:0};
			else
				saved_config[locked_code]={subscribed:false, __config_epoch__: 0, scan_ptr:0};
		}

		if(user.number > 0) {
			// Sanity check to make sure both seen and bseen aren't defined for the same message
			new_cfg.__config_epoch__ = next_epoch(saved_config[osub].__config_epoch__);
			scpy = undefined;
			if (saved_config[osub].Seen !== undefined) {
				scpy = JSON.parse(JSON.stringify(saved_config[osub].Seen));
			}
			if (saved_config[osub].scan_ptr != undefined)
				new_cfg.scan_ptr = saved_config[osub].scan_ptr;
			if(scpy !== undefined) {
				var bin = binify(scpy);
				if (bin !== undefined)
					new_cfg.bseen = bin;
				if (Object.keys(scpy).length > 0)
					new_cfg.seen = scpy;
			}
			if (saved_config[osub].subscribed === undefined || saved_config[osub].subscribed === false)
				new_cfg.subscribed = false;
			else
				new_cfg.subscribed = true;
			cfgfile.rewind();
			cfgfile.truncate();
			newfile = JSON.stringify(new_cfg);
			cfgfile.write(newfile);
			loaded_config[osub] = newfile;
		}
	}

	if (sub != undefined) {
		save_one_cfg(sub);
	}
	else {
		for (nsub in saved_config) {
			if (nsub != '__config_epoch__') {
				lock_cfg(nsub);
				try {
					save_one_cfg(nsub);
				}
				catch (error) {
					unlock_cfg(nsub);
					throw errorl
				}
				unlock_cfg(nsub);
			}
		}
	}
}

function close_sub()
{
	var code;

	if(base != undefined && base.is_open) {
		code = get_base_code(base);
		lock_cfg(get_base_code(base));
		try {
			read_cfg();
			if (saved_config[code].scan_ptr < scan_ptr) {
				saved_config[code].scan_ptr=scan_ptr;
				save_cfg(get_base_code(base));
			}
		}
		catch (error) {
			unlock_cfg(get_base_code(base));
			throw error;
		}
		unlock_cfg(get_base_code(base));
		base.close();
	}
}

function open_sub(sub)
{
	var i;
	var idx;
	var changed = false;

	close_sub();
	base=new MsgBase(sub);
	if(base == undefined || sub=="NONE!!!" || (!base.open())) {
		update_status();
		return false;
	}
	if(base.cfg != undefined) {
		scan_ptr = msg_area.sub[sub].scan_ptr;
	}
	lock_cfg(sub);
	try {
		read_cfg();

		if (saved_config[sub].scan_ptr > scan_ptr) {
			scan_ptr = saved_config[sub].scan_ptr;
			changed = true;
		}
		if (changed && !readonly) {
			saved_config[sub].scan_ptr = base.last_msg;
			save_cfg(sub);
		}
	}
	catch (error) {
		unlock_cfg(sub);
		throw error;
	}
	unlock_cfg(sub);
	update_status();
	sendflags(false);
	untagged(curr_status.exists+" EXISTS");
	untagged(curr_status.recent+" RECENT");
	untagged("OK [UNSEEN "+(curr_status.unseen)+"]");
	sendflags(true);
	untagged("OK [UIDNEXT "+(curr_status.uidnext)+"]");
	untagged("OK [UIDVALIDITY "+curr_status.uidvalidity+"]");
	return true;
}

function display_list(cmd, groups)
{
	var group;
	var base;
	var scanptr;
	var code;

	for(group in groups) {
		if(groups[group].substr(-1)==sepchar)
			untagged(cmd+' (\\Noselect \\HasChildren) '+encode_string(sepchar)+' '+encode_string(groups[group].substr(0,groups[group].length-1)));
		else {
			if(groups[group] == '') {
				untagged(cmd+' (\\Noselect \\HasChildren) '+encode_string(sepchar)+' '+encode_string(groups[group]));
			}
			else {
				base=new MsgBase(getsub(groups[group]));
				if(base.cfg != undefined) {
					code = get_base_code(base);
					lock_cfg(code);
					try {
						read_cfg();
					}
					catch (error) {
						unlock_cfg(code);
						throw(error);
					}
					unlock_cfg(code);
					scanptr = msg_area.sub[base.cfg.code].scan_ptr;
					if (saved_config[base.cfg.code].scan_ptr > scanptr)
						scanptr = saved_config[base.cfg.code].scan_ptr;
					if(base.last_msg > scanptr)
						untagged(cmd+' (\\Noinferiors \\Marked \\HasNoChildren) '+encode_string(sepchar)+' '+encode_string(groups[group]));
					else
						untagged(cmd+' (\\Noinferiors \\UnMarked \\HasNoChildren) '+encode_string(sepchar)+' '+encode_string(groups[group]));
				}
				else
					untagged(cmd+' (\\Noinferiors \\HasNoChildren) '+encode_string(sepchar)+' '+encode_string(groups[group]));
			}
		}
	}
}

var authenticated_command_handlers = {
	SELECT:{
		arguments:1,
		handler:function(args){
			var tag=args[0];
			var sub=getsub(args[1]);

			readonly=false;
			if(!open_sub(sub)) {
				tagged(tag, "NO", "Can't find "+args[1]+" ("+sub+")");
				state=Authenticated;
				readonly=true;
				return;
			}
			tagged(tag, "OK", "[READ-WRITE] Mailbox "+sub+" has been selected");
			state=Selected;
		},
	},
	EXAMINE:{	// Same as select only without the writability
		arguments:1,
		handler:function(args){
			var tag=args[0];
			var sub=getsub(args[1]);

			readonly=true;
			if(!open_sub(sub)) {
				tagged(tag, "NO", "Can't find "+args[1]+" ("+sub+")");
				state=Authenticated;
				return;
			}
			tagged(tag, "OK", "[READ-ONLY] Mailbox "+sub+" has been examined");
			state=Selected;
		},
	},
	CREATE:{
		arguments:1,
		handler:function(args) {
			var tag=args[0];
			var sub=args[1];

			tagged(tag, "NO", "No creating groups buddy.");
		},
	},
	DELETE:{
		arguments:1,
		handler:function(args) {
			var tag=args[0];
			var sub=args[1];

			tagged(tag,"NO", "No can do.");
		},
	},
	RENAME:{
		arguments:2,
		handler:function(args) {
			var tag=args[0];
			var oldsub=args[1];
			var newsub=args[2];

			tagged(tag,"NO", "No renaming for you!");
		},
	},
	SUBSCRIBE:{
		arguments:1,
		handler:function(args) {
			var tag=args[0];
			var sub=getsub(args[1]);

			if(msg_area.sub[sub]!=undefined && msg_area.sub[sub].can_read) {
				lock_cfg(sub);
				try {
					read_cfg();
					if (!saved_config[sub].subscribed) {
						saved_config[sub].subscribed = true;
						save_cfg(sub);
					}
				}
				catch (error) {
					unlock_cfg(sub);
					throw error;
				}
				unlock_cfg(sub);
				tagged(tag, "OK", "Subscribed...");
			}
			else
				tagged(tag, "NO", "Can't subscribe to that sub (what is it?)");
		},
	},
	UNSUBSCRIBE:{
		arguments:1,
		handler:function(args) {
			var tag=args[0];
			var sub=getsub(args[1]);

			if(msg_area.sub[sub]!=undefined && msg_area.sub[sub].can_read) {
				lock_cfg(sub);
				try {
					read_cfg();
					if (saved_config[sub].subscribed) {
						saved_config[sub].subscribed = false;
						save_cfg(sub);
					}
				}
				catch (error) {
					unlock_cfg(sub);
					throw error;
				}
				unlock_cfg(sub);
				tagged(tag, "OK", "Unsubscribed...");
			}
			else
				tagged(tag, "NO", "Can't unsubscribe that sub (what is it?)");
		},
	},
	LIST:{
		arguments:2,
		handler:function(args) {
			var tag=args[0];
			var group=args[1];
			var sub=args[2];
			var groups=sublist(group, sub, false);

			display_list("LIST", groups);
			tagged(tag, "OK", "There you go.");
		},
	},
	LSUB:{
		arguments:2,
		handler:function(args) {
			var tag=args[0];
			var group=args[1];
			var sub=args[2];
			var groups=sublist(group, sub, true);
			var group;

			display_list("LSUB", groups);
			tagged(tag, "OK", "There you go.");
		},
	},
	STATUS:{
		arguments:2,
		handler:function(args) {
			var tag=args[0];
			var sub=getsub(args[1]);
			var items=args[2];
			var i;
			var response=[];
			var base;
			var mademap=false;
			var index;
			var base_code;
			var sp;

			if(typeof(items)!="object")
				items=[items];
			base=new MsgBase(sub);
			if(base == undefined || sub=="NONE!!!" || (!base.open())) {
				tagged(tag, "NO", "Can't find your mailbox");
				return;
			}
			base_code = get_base_code(base);

			lock_cfg(base_code);
			try {
				read_cfg();
			}
			catch (error) {
				unlock_cfg(base_code);
				throw error;
			}
			unlock_cfg(base_code);
			index = read_index(base);
			base.close();
			for(i in items) {
				switch(items[i].toUpperCase()) {
					case 'MESSAGES':
						response.push("MESSAGES");
						response.push(index.offsets.length);
						break;
					case 'RECENT':
						response.push("RECENT");
						response.push(count_recent(index, saved_config[base_code].scan_ptr));
						break;
					case 'UIDNEXT':
						response.push("UIDNEXT");
						if(index.offsets.length==0)
							response.push(1);
						else
							response.push(index.idx[index.offsets[index.offsets.length-1]].number+1);
						break;
					case 'UIDVALIDITY':
						response.push("UIDVALIDITY");
						response.push(0);
						break;
					case 'UNSEEN':
						response.push("UNSEEN");
						response.push(count_unseen(index));
						break;
				}
			}
			untagged("STATUS "+encode_string(args[1])+" ("+response.join(" ")+")");
			tagged(tag, "OK", "And that's the way it is.");
		},
	},
	APPEND:{
		arguments_valid:function(count) {
			if(count >= 2 && count <= 4)
				return(true);
			return(false);
		},
		handler:function(args) {
			var tag=args[0];

			tagged(tag, "NO", "No appending yet... sorry.");
		},
	},
	NAMESPACE:{
		arguments: 0,
		handler:function(args) {
			var tag=args[0];

			if (user.security.restrictions & UREST_EDIT_DEFAULTS)
				untagged('NAMESPACE NIL NIL (("" ' + encode_string(sepchar) + '))');
			else
				untagged('NAMESPACE (("" ' + encode_string(sepchar) + ')) NIL NIL');
			tagged(tag, "OK", "\"Namespaces\"");
		},
	},
};

function do_store(seq, uid, item, data)
{
	var silent=false;
	var i,j;
	var flags;
	var chflags;
	var hdr;
	var idx;
	var want;
	var changed=false;
	var uci = item.toUpperCase();

	lock_cfg(index.code);
	try {
		read_cfg();
		flags=parse_flags(data);
		for(i in seq) {
			idx=index.idx[seq[i]];
			hdr=base.get_msg_header(true, idx.offset, false);
			// Work from the current header, not the index read at SELECT
			if (base.subnum==-1)
				idx.attr = hdr.attr;
			else {
				// Hack in our seen flag (mail uses the real MSG_READ)
				idx.attr = hdr.attr & ~MSG_READ;
				if (get_seen_flag(index.code, idx))
					idx.attr |= MSG_READ;
			}
			switch(uci) {
				case 'FLAGS.SILENT':
					silent=true;
				case 'FLAGS':
					chflags={attr:idx.attr^flags.attr, netattr:hdr.netattr^flags.netattr};
					break;
				case '+FLAGS.SILENT':
					silent=true;
				case '+FLAGS':
					chflags={attr:idx.attr^(idx.attr|flags.attr), netattr:hdr.netattr^(hdr.netattr|flags.netattr)};
					break;
				case '-FLAGS.SILENT':
					silent=true;
				case '-FLAGS':
					chflags={attr:idx.attr^(idx.attr&~flags.attr), netattr:hdr.netattr^(hdr.netattr&~flags.netattr)};
					break
				default:
					chflags={attr:0, netattr:0};
			}
			want = idx.attr ^ chflags.attr;
			if ((want & MSG_READ) == MSG_READ) {
				set_seen_flag_g(index.code, idx, 1);
			}
			else {
				set_seen_flag_g(index.code, idx, 0);
			}

			chflags=check_msgflags(chflags.attr, chflags.netattr, base.subnum==-1
				,!hdr.to_net_type && parseInt(hdr.to_ext, 10)==user.number
				,!hdr.from_net_type && parseInt(hdr.from_ext, 10)==user.number
				,base.cfg !== undefined && msg_area.sub[base.cfg.code].is_operator);
			if((chflags.attr || chflags.netattr) && !readonly) {
				// Set the permitted bits to the wanted state; on a sub the
				// header's MSG_READ needn't match the faked \Seen
				hdr.attr = (hdr.attr & ~chflags.attr) | (want & chflags.attr);
				hdr.netattr ^= chflags.netattr;
				base.put_msg_header(true, idx.offset, hdr);
				changed=true;
			}
			// So the FETCH response below reports the stored flags
			if (base.subnum==-1)
				idx.attr = hdr.attr;
			else
				idx.attr = (idx.attr & MSG_READ) | (hdr.attr & ~MSG_READ);
			if(!silent)
				send_fetch_response(seq[i], ["FLAGS"], uid);
			if (!client.socket.is_connected)
				break;
		}
		save_cfg(index.code);
	}
	catch (error) {
		unlock_cfg(index.code);
		throw error;
	}
	unlock_cfg(index.code);
	js.gc();
	if(changed)
		index=read_index(base);
}

function datestr(date)
{
	return(strftime('%d-%b-%Y', date));
}

function parse_date(date)
{
	var ret=0;
	var match;
	var m,d,y;
	var dt;

	match=date.match(/^([0-9]{1,2})-([A-Za-z]{3})-([0-9]{4})$/);
	if(match==null)
		return(0);
	d=parseInt(match[1],10);
	m={Jan:0,Feb:1,Mar:2,Apr:3,May:4,Jun:5,Jul:6,Aug:7,Sep:8,Oct:9,Nov:10,Dec:11}[match[2]];
	y=parseInt(match[3],10);
	if(m==undefined)
		return(0);
	if(d<1 || d>31)
		return(0);
	if(y<1970 || y>2099)
		return(0);
	dt=new Date(y,m,d);
	return(dt.valueOf()/1000);
}

function parse_rfc822_date(date)
{
	var dt=new Date(date);

	return Math.floor(dt.valueOf()/1000);
}

function search_get_headers(msg)
{
	if (msg.headers != undefined)
		return true;
	msg.headers = base.get_msg_header(true, msg.idx.offset, /* expand_fields: */false);
	hide_anonymous_sender(msg.headers);
	if (msg.headers == undefined) {
		if (msg.errors === undefined)
			msg.errors = [];
		msg.errors.push('Unable to read headers for index '+msg.idx.number+' got '+JSON.stringify(msg.headers));
		return false;
	}
	return true;
}

function search_get_parsed_headers(msg)
{
	if (!search_get_headers(msg))
		return false;
	msg.headers.parse_headers();
	if (msg.headers.parsed_headers != undefined)
		return true;
	return false;
}

function search_get_body(msg)
{
	if (msg.body != undefined)
		return;
	if (msg.headers != undefined)
		msg.body = base.get_msg_body(msg.headers, true, true, true).toUpperCase();
	else
		msg.body = base.get_msg_body(true, msg.idx.offset, true, true, true).toUpperCase();
	if (msg.body == undefined) {
		if (msg.errors === undefined)
			msg.errors = [];
		msg.errors.push('Unable to read body for index '+msg.idx.number+' got '+JSON.stringify(msg.headers));
		return false;
	}
	return true;
}

var search_operators = {
	'MSGOFF': {
		// Sequence set...
		children: 0,
		args: ['sequence-set'],
		implied: true,
		handler:function(msg, arg) {
			if (arg[0].indexOf(msg.idx.number) != -1)
				return true;
			return false;
		}
	},
	'AND': {	// Always implied
		children: 2,
		args: [],
		implied: true,
		handler:function(msg, child) {
			var gotundef = false;
			var i;

			for (i in child) {
				if (child[i] == undefined)
					gotundef = true;
				else if (child[i] == false)
					return false;
			}
			if (gotundef)
				return undefined;
			return true;
		}
	},
	'ALL': {
		children: 0,
		args: [],
		handler:function(msg) {
			return true;
		}
	},
	'ANSWERED': {
		children: 0,
		args: [],
		handler:function(msg) {
			if (search_get_headers(msg)) {
				if (base.subnum==-1 && (msg.idx.attr & MSG_REPLIED))
					return true;
			}
			return false;
		}
	},
	'BCC': {
		children: 0,
		args: ['string'],
		handler:function(msg, arg) {
			return search_operators.HEADER.handler(msg, ['BCC', arg[0]]);
		}
	},
	'BEFORE': {
		children: 0,
		args: ['date-start'],
		handler:function(msg, arg) {
			if (search_get_headers(msg)) {
				if (msg.headers.when_imported_time < arg[0])
					return true;
			}
			return false;
		},
	},
	'BODY': {
		children: 0,
		args: ['string'],
		handler:function(msg, arg) {
			if (search_get_body(msg)) {
				if (msg.body.indexOf(arg[0]) != -1)
					return true;
			}
			return false;
		}
	},
	'CC': {
		children: 0,
		args: ['string'],
		handler:function(msg, arg) {
			return search_operators.HEADER.handler(msg, ['CC', arg[0]]);
		}
	},
	'DELETED': {
		children: 0,
		args: [],
		handler:function(msg) {
			if(msg.idx.attr & MSG_DELETE)
				return true;
			return false;
		}
	},
	'DRAFT': {
		children: 0,
		args: [],
		handler:function(msg) {
			return false;
		}
	},
	'FLAGGED': {
		children: 0,
		args: [],
		handler:function(msg) {
			if(msg.idx.attr & MSG_VALIDATED)
				return true;
			return false;
		}
	},
	'FROM': {
		children: 0,
		args: ['string'],
		handler:function(msg, arg) {
			if (search_get_headers(msg)) {
				if (msg.headers.get_from().toUpperCase().indexOf(arg[0]) != -1)
					return true;
			}
			return false;
		}
	},
	'HEADER': {
		children: 0,
		args: ['string', 'string'],
		handler:function(msg, arg) {
			var i;
			var match = new RegExp('^' + arg[0] + abnf.WSP + '*:.*' + arg[1], 'i');
			var lch = arg[0].toLowerCase();

			if (search_get_parsed_headers(msg)) {
				if (msg.headers.parsed_headers[lch] == undefined)
					return false;
				for (i in msg.headers.parsed_headers[lch]) {
					if (msg.headers.parsed_headers[lch][i].search(match) == 0)
						return true
				}
			}
			return false;
		}
	},
	'KEYWORD': {
		children: 0,
		args: ['string'],
		handler:function(msg, arg) {
			var flags = parse_flags([arg[0]]);

			if (flags.netattr) {
				if (search_get_headers(msg)) {
					if ((msg.headers.netattr & flags.netattr) == flags.netattr)
						return true;
				}
				return false;
			}
			if (flags.attr) {
				if ((msg.idx.attr & flags.attr) == flags.attr)
					return true;
			}
			if (arg[0].toUpperCase() == '\\Recent') {
				if (msg.idx.number > scan_ptr)
					return true;
			}
			return false;
		}
	},
	'LARGER': {
		children: 0,
		args: ['n'],
		handler:function(msg, arg) {
			if (search_get_headers(msg)) {
				if (search_get_body(msg)) {
					if (msg.body.length + msg.headers.get_rfc822_header().length > parseInt(arg[0], 10))
						return true;
				}
			}
			return false;
		}
	},
	'NEW': {
		children: 0,
		args: [],
		handler:function(msg) {
			return search_operators.KEYWORD.handler(msg, ['\\Recent']) && search_operators.KEYWORD.handler(msg, ['\\Unseen']);
		}
	},
	'NOT': {
		children: 1,
		args: [],
		handler:function(msg, child) {
			return !child[0];
		}
	},
	'OLD': {
		children: 0,
		args: [],
		handler:function(msg) {
			return !search_operators.KEYWORD.handler(msg, ['\\Recent']);
		}
	},
	'ON': {
		children: 0,
		args: ['date'],
		handler:function(msg, arg) {
			if (search_get_headers(msg)) {
				if (datestr(arg[0]) == datestr(msg.headers.when_imported_time))
					return true;
			}
			return false;
		}
	},
	// TODO: Make this jsut be an (c1 || c2)
	'OR': {
		children: 2,
		args: [],
		handler:function(msg, child) {
			var gotundef = false;
			var i;

			for (i in child) {
				if (child[i] == undefined)
					gotundef = true;
				else if (child[i] == true)
					return true;
			}
			if (gotundef)
				return undefined;
			return false;
		}
	},
	'RECENT': {
		children: 0,
		args: [],
		handler:function(msg) {
			return search_operators.KEYWORD.handler(msg, ['\\Recent']);
		}
	},
	'SEEN': {
		children: 0,
		args: [],
		handler:function(msg) {
			return search_operators.KEYWORD.handler(msg, ['\\Seen']);
		}
	},
	'SENTBEFORE': {
		children: 0,
		args: ['date-start'],
		handler:function(msg, arg) {
			if (search_get_parsed_headers(msg)) {
				if (parse_rfc822_date(msg.headers.date) < arg[0])
					return true;
			}
			return false;
		}
	},
	'SENTON': {
		children: 0,
		args: ['date'],
		handler:function(msg, arg) {
			if (search_get_parsed_headers(msg)) {
				if (datestr(arg[0]) == datestr(parse_rfc822_date(msg.headers.date)))
					return true;
			}
			return false;
		}
	},
	'SENTSINCE': {
		children: 0,
		args: ['date-end'],
		handler:function(msg, arg) {
			if (search_get_parsed_headers(msg)) {
				if (parse_rfc822_date(msg.headers.date) > arg[0])
					return true;
			}
			return false;
		}
	},
	'SINCE': {
		children: 0,
		args: ['date-end'],
		handler:function(msg, arg) {
			if (search_get_headers(msg)) {
				if (msg.headers.when_imported_time > arg[0])
					return true;
			}
			return false;
		}
	},
	'SMALLER': {
		children: 0,
		args: ['n'],
		handler:function(msg, arg) {
			if (search_get_headers(msg)) {
				if (search_get_body(msg)) {
					if (msg.body.length + msg.headers.get_rfc822_header().length < parseInt(arg[0], 10))
						return true;
				}
			}
			return false;
		}
	},
	'SUBJECT': {
		children: 0,
		args: ['string'],
		handler:function(msg, arg) {
			return search_operators.HEADER.handler(msg, ['SUBJECT', arg[0]]);
		}
	},
	'TEXT': {
		children: 0,
		args: ['string'],
		handler:function(msg, arg) {
			if (search_get_headers(msg)) {
				if (search_get_body(msg)) {
					if ((msg.headers.get_rfc822_header() + msg.body).indexOf(arg[0]) != -1)
						return true;

				}
			}
			return false;
		}
	},
	'TO': {
		children: 0,
		args: ['string'],
		handler:function(msg, arg) {
			return search_operators.HEADER.handler(msg, ['TO', arg[0]]);
		}
	},
	'UID': {
		children: 0,
		args: ['sequence-set-uid'],
		handler:function(msg, arg) {
			if (arg[0].indexOf(msg.idx.number) != -1)
				return true;
			return false;
		}
	},
	'UNANSWERED': {
		children: 0,
		args: [],
		handler:function(msg) {
			return !search_operators.KEYWORD.handler(msg, ['\\Answered']);
		}
	},
	'UNDELETED': {
		children: 0,
		args: [],
		handler:function(msg) {
			return !search_operators.KEYWORD.handler(msg, ['\\Deleted']);
		}
	},
	'UNDRAFT': {
		children: 0,
		args: [],
		handler:function(msg) {
			return !search_operators.KEYWORD.handler(msg, ['\\Draft']);
		}
	},
	'UNFLAGGED': {
		children: 0,
		args: [],
		handler:function(msg) {
			return !search_operators.KEYWORD.handler(msg, ['\\Flagged']);
		}
	},
	'UNKEYWORD': {
		children: 0,
		args: ['string'],
		handler:function(msg, arg) {
			return !search_operators.KEYWORD.handler(msg, arg[0]);
		}
	},
	'UNSEEN': {
		children: 0,
		args: [],
		handler:function(msg) {
			return !search_operators.KEYWORD.handler(msg, ['\\Seen']);
		}
	},
};

function parse_arg(str, type)
{
	var m;
	var months = ["jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"];
	var dre = new RegExp('^([0-9]{1,2})-('+(months.join('|'))+')-([0-9]{4,4})$', 'i');
	var d;

	switch(type) {
		case 'string':
			return JSON.stringify(str.toUpperCase());
		case 'date':
			m = str.match(dre);
			d = new Date(parseInt(m[3], 10), months.indexOf(m[2].toLowerCase()), parseInt(m[1], 10), 12);
			return Math.floor(d.valueOf() / 1000).toString();
		case 'date-start':
			m = str.match(dre);
			d = new Date(parseInt(m[3], 10), months.indexOf(m[2].toLowerCase()), parseInt(m[1], 10), 0);
			return Math.floor(d.valueOf() / 1000).toString();
		case 'date-end':
			m = str.match(dre);
			d = new Date(parseInt(m[3], 10), months.indexOf(m[2].toLowerCase()), parseInt(m[1], 10) + 1, 0);
			d--;
			return Math.floor(d.valueOf() / 1000).toString();
		case 'n':
			d = parseInt(str, 10);
			return d.toString();
		case 'sequence-set-uid':
			return JSON.stringify(parse_seq_set(str, true));
		case 'sequence-set':
			return JSON.stringify(parse_seq_set(str, false));
	}
}

// Consumes one search key, with its arguments and child keys, from args
function new_search_key(args)
{
	var i;
	var arg;
	var uc;
	var op;
	var one;
	var c;
	var comma;
	var offsets;

	arg = args.shift();
	if (typeof(arg) == 'object')
		return '(' + new_search_expr(arg) + ')';
	if (typeof(arg) != 'string')
		throw new Error("Unhandled type: '"+typeof(arg)+"'");
	uc = arg.toUpperCase();
	if (search_operators.hasOwnProperty(uc) && ((!search_operators[uc].hasOwnProperty('implied')) || (!search_operators[uc].implied))) {
		op = search_operators[uc];
		one = 'search_operators.'+uc+'.handler(msg';
		if (op.children > 0)
			one += ', [';
		comma = false;
		for (c = op.children; c > 0; c--) {
			if (comma)
				one += ', ';
			else
				comma = true;
			if (args.length == 0)
				throw new Error("Missing search key after '"+uc+"'");
			one += new_search_key(args);
		}
		if (op.children > 0)
			one += ']';
		if (op.args.length > 0)
			one += ', [';
		comma = false;
		for (i in op.args) {
			if (comma)
				one += ', ';
			else
				comma = true;
			if (args.length == 0)
				throw new Error("Missing argument to '"+uc+"'");
			one += parse_arg(args.shift(), op.args[i]);
		}
		if (op.args.length > 0)
			one += ']';
		one += ')';
		return one;
	}
	if (arg.search(/^(?:(?:[0-9]+|\*)(?::(?:[0-9]+|\*))?,)*(?:(?:[0-9]+|\*)(?::(?:[0-9]+|\*))?)$/) == 0) {
		offsets=parse_seq_set(arg, false);
		return 'search_operators.MSGOFF.handler(msg, [' + JSON.stringify(offsets) + '])';
	}
	throw new Error("Unhandled parameter: '"+uc+"'");
}

function new_search_expr(args)
{
	var ret = [];

	while (args.length)
		ret.push(new_search_key(args));
	if (ret.length == 0)
		throw new Error("Empty search criteria");

	return ret.join(' && ');
}

function new_search(args, uid)
{
	var argscpy = JSON.parse(JSON.stringify(args));
	var arg;
	var seval;
	var s;
	var i;
	var idx;
	var result = [];

	try {
		seval = new_search_expr(argscpy);
	} catch(error) {
		log(LOG_NOTICE, "Invalid search criteria: " + error);
		return false;
	}
	try {
		s = eval('(function(msg) { return('+seval+'); })');
		for (i in index.offsets) {
			msg = {idx:index.idx[index.offsets[i]]};
			if (s(msg)) {
				result.push(uid ? msg.idx.number : msg.idx.imap_offset);
			}
		}
	} catch(error) {
		log(LOG_WARNING, "Exception during search: " + error);
		if (debug_exceptions)
			throw error;
	}
	untagged("SEARCH "+result.join(" "));
	return true;
}

function do_search(args, uid)
{
	var search_set={idx:[],hdr:[],body:[],all:[]};
	var i,j;
	var failed;
	var idx,hdr,body;
	var result=[];
	var offsets=index.offsets;

	try {
		function get_func(args)
		{
			var next1,next2;
			var tmp;
		
			switch(args.shift().toUpperCase()) {
				case 'ALL': //
					type="idx";
					search=(function(idx) { return true; });
					break;
				case 'ANSWERED': //
					type="idx";
					search=(function(idx) { if(base.subnum==-1 && (idx.attr & MSG_REPLIED)) return true; return false; });
					break;
				case 'BODY': //
					type="body";
					search=(eval("(function(body) { return(body.indexOf("+JSON.stringify(args.shift().toUpperCase())+")!=-1) })"));
					break;
				case 'DELETED': //
					type="idx";
					search=(function(idx) { if(idx.attr & MSG_DELETE) return true; return false; });
					break;
				case 'DRAFT': //
					type="idx";
					search=(function(idx) { return false; });
					break;
				case 'FLAGGED': //
					type="idx";
					search=(function(idx) { if(idx.attr & MSG_VALIDATED) return true; return false; });
					break;
				case 'FROM': //
					type="hdr";
					search=(eval("(function(hdr) { return(hdr.get_from().toUpperCase().indexOf("+JSON.stringify(args.shift().toUpperCase())+")!=-1) })"));
					break;
				case 'KEYWORD': //
					type="hdr";
					search=(eval("(function(hdr) { var flags="+JSON.stringify(parse_flags([args.shift()]))+"; if((hdr.attr & flags.attr)==flags.attr && (hdr.netattr & flags.netattr)==flags.netattr) return true; return false;})"));
					break;
				case 'NEW': //
					type="idx";
					search=(eval("(function(idx) { if((idx.number > orig_ptrs[base.subnum]) && (idx.attr & MSG_READ)==0) return true; return false; })"));
					break;
				case 'OLD': //
					type="idx";
					search=(eval("(function(idx) { if(idx.number <= orig_ptrs[base.subnum]) return true; return false; })"));
					break;
				case 'RECENT': //
					type="idx";
					search=(eval("(function(idx) { if(idx.number > orig_ptrs[base.subnum]) return true; return false; })"));
					break;
				case 'SEEN': //
					type="idx";
					search=(function(idx) { if(idx.attr & MSG_READ) return true; return false });
					break;
				case 'SUBJECT': //
					type="hdr";
					search=(eval("(function(hdr) { return(hdr.subject.toUpperCase().indexOf("+JSON.stringify(args.shift().toUpperCase())+")!=-1) })"));
					break;
				case 'TO': //
					type="hdr";
					search=(eval("(function(hdr) { return(hdr.to.toUpperCase().indexOf("+JSON.stringify(args.shift().toUpperCase())+")!=-1) })"));
					break;
				case 'UID': //
					type="idx";
					search=(eval("(function(idx) { var good_uids="+JSON.stringify(parse_seq_set(args.shift(), true))+"; var i; for(i in good_uids) { if(good_uids[i]==idx.number) return true; } return false; })"));
					break;
				case 'UNANSWERED': //
					type="idx";
					search=(function(idx) { if(base.subnum==-1 && (idx.attr & MSG_REPLIED)) return false; return true; });
					break;
				case 'UNDELETED': //
					type="idx";
					search=(function(idx) { if(idx.attr & MSG_DELETE) return false; return true; });
					break;
				case 'UNDRAFT': //
					type="idx";
					search=(function(idx) { return true; });
					break;
				case 'UNFLAGGED': //
					type="idx";
					search=(function(idx) { if(idx.attr & MSG_VALIDATED) return false; return true; });
					break;
				case 'UNKEYWORD': //
					type="hdr";
					search=(eval("(function(hdr) { var flags="+JSON.stringify(parse_flags([args.shift()]))+"; if((hdr.attr & flags.attr)==flags.attr && (hdr.netattr & flags.netattr)==flags.netattr) return false; return true;})"));
					break;
				case 'BEFORE': //
					type="hdr";
					search=(eval("(function(hdr) { var before="+JSON.stringify(parse_date(args.shift()))+"; if(hdr.when_imported_time < before) return true; return false; })"));
					break;
				case 'ON': //
					type="hdr";
					search=(eval("(function(hdr) { var on="+JSON.stringify(datestr(parse_date(args.shift())))+"; if(datestr(hdr.when_imported_time) == on) return true; return false; })"));
					break;
				case 'SINCE': //
					type="hdr";
					search=(eval("(function(hdr) { var since="+JSON.stringify(parse_date(args[0]))+"; var since_str="+JSON.stringify(datestr(parse_date(args.shift())))+"; if(hdr.when_imported_time > since && datestr(hdr.when_imported_time) != since_str) return true; return false; })"));
					break;
				case 'SENTBEFORE': //
					type="hdr";
					search=(eval("(function(hdr) { var before="+JSON.stringify(parse_date(args.shift()))+"; if(parse_rfc822_date(hdr.date) < before) return true; return false; })"));
					break;
				case 'SENTON': //
					type="hdr";
					search=(eval("(function(hdr) { var on="+JSON.stringify(datestr(parse_date(args.shift())))+"; if(datestr(parse_rfc822_date(hdr.date)) == on) return true; return false; })"));
					break;
				case 'SENTSINCE': //
					type="hdr";
					search=(eval("(function(hdr) { var since="+JSON.stringify(parse_date(args[0]))+"; var since_str="+JSON.stringify(datestr(parse_date(args.shift())))+"; if(parse_rfc822_date(hdr.date) > since && datestr(parse_rfc822_date(hdr.date)) != since_str) return true; return false; })"));
					break;
				case 'HEADER': //
					type="hdr";
					search=(eval("(function(hdr) { var hname="+JSON.stringify(args.shift().toLowerCase())+"; var match=new RegExp('^('+abnf.field_name+')'+abnf.WSP+'*:.*'+"+JSON.stringify(args.shift())+", 'i'); var hdrs=hdr.parse_headers(); var i; for(i in hdrs[hname]) if(hdrs[hname][i].search(match)==0) return true; return false;})"));
					break;
				case 'LARGER': //
					type="all";
					search=(eval("(function(idx,hdr,body) { var min="+parseInt(args.shift(),10)+"; if(body.length + hdr.get_rfc822_header().length > min) return true; return false;})"));
					break;
				case 'SMALLER': //
					type="all";
					search=(eval("(function(idx,hdr,body) { var max="+parseInt(args.shift(),10)+"; if(body.length + hdr.get_rfc822_header().length < max) return true; return false;})"));
					break;
				case 'CC': //
					type="hdr";
					search=(eval("(function(hdr) { var match=new RegExp('^('+abnf.field_name+')'+abnf.WSP+'*:.*'+"+JSON.stringify(args.shift())+",'i'); var hdrs=hdr.parse_headers(); var i; if(hdrs.cc == undefined) return false; for(i in hdrs.cc) if(hdrs.cc[i].search(match)==0) return true; return false;})"));
					break;
				case 'BCC': //
					type="hdr";
					search=(eval("(function(hdr) { var match=new RegExp('^('+abnf.field_name+')'+abnf.WSP+'*:.*'+"+JSON.stringify(args.shift())+",'i'); var hdrs=hdr.parse_headers(); var i; if(hdrs.bcc == undefined) return false; for(i in hdrs.bcc) if(hdrs.bcc[i].search(match)==0) return true; return false;})"));
					break;
				case 'TEXT': //
					type="all";
					search=(eval("(function(idx,hdr,body) { var str="+JSON.stringify(args.shift())+"; if(hdr.get_rfc822_header().indexOf(str)!=-1) return true; if(body.indexOf(str)!=-1) return true; return false})"));
					break;
				case 'NOT': //
					next1=get_func(args);
					type=next1[0];
					search=(function(fn) { return function(x) { return !fn(x); }; })(next1[1]);
					break;
				case 'OR': //
					next1=get_func(args);
					next2=get_func(args);
					if(next1[0]==next2[0]) {
						type=next1[0];
						search=(function(fn1, fn2) { return function(x) { return fn1(x) || fn2(x); }; })(next1[1], next2[1]);
					}
					else {
						// Needs to be all (sigh)
						type='all';
						search=(function(fn1, t1, fn2, t2) {
							return function(idx, hdr, body) {
								var a, b;
								switch(t1) {
									case 'idx': a = fn1(idx); break;
									case 'hdr': a = fn1(hdr); break;
									case 'body': a = fn1(body); break;
									case 'all': a = fn1(idx, hdr, body); break;
								}
								switch(t2) {
									case 'idx': b = fn2(idx); break;
									case 'hdr': b = fn2(hdr); break;
									case 'body': b = fn2(body); break;
									case 'all': b = fn2(idx, hdr, body); break;
								}
								return a || b;
							};
						})(next1[1], next1[0], next2[1], next2[0]);
					}
					break;
				default:
					type="idx";
					search=(function(idx) { return false; });
			}
			return([type,search]);
		}

		if(typeof(args[0]) == 'string'
			&& args[0].search(/^(?:(?:[0-9]+|\*)(?::(?:[0-9]+|\*))?,)*(?:(?:[0-9]+|\*)(?::(?:[0-9]+|\*))?)$/)==0) {
			offsets=parse_seq_set(args.shift(), false);
		}

		while(args.length) {
			i=get_func(args);
			search_set[i[0]].push(i[1]);
		}

		for(i in offsets) {
			failed=false;
			idx=index.idx[offsets[i]];
			if(search_set.idx.length > 0) {
				for(j in search_set.idx) {
					if(search_set.idx[j](idx)==false)
						failed=true;
				}
				if(failed)
					continue;
			}
			if(search_set.hdr.length > 0 || search_set.all.length > 0) {
				hdr=base.get_msg_header(true, idx.offset, /* expand_fields: */false);
				hide_anonymous_sender(hdr);
				if(hdr==null) {
					log(LOG_DEBUG, "Unable to get header for idx.number");
					continue;
				}
				for(j in search_set.hdr) {
					if(search_set.hdr[j](hdr)==false)
						failed=true;
				}
				if(failed)
					continue;
			}
			if(search_set.body.length > 0 || search_set.all.length > 0) {
				body=base.get_msg_body(true, idx.offset,true,true,true).toUpperCase();
				if(body==null) {
					log(LOG_DEBUG, "Unable to get body for idx.number");
					continue;
				}
				for(j in search_set.body) {
					if(search_set.body[j](body)==false)
						failed=true;
				}
				if(failed)
					continue;
			}
			if(search_set.all.length > 0) {
				for(j in search_set.all) {
					if(search_set.all[j](idx,hdr,body)==false)
						failed=true;
				}
				if(failed)
					continue;
			}
			if(!failed)
				result.push(uid?idx.number:idx.imap_offset);
			if (!client.socket.is_connected)
				break;
		}

		untagged("SEARCH "+result.join(" "));
	} catch(error) {
		log(LOG_WARNING, "Exception during search: " + error);
		if (debug_exceptions)
			throw error;
	}
}

var selected_command_handlers = {
	CHECK:{
		arguments:0,
		handler:function(args) {
			var tag=args[0];

			tagged(tag, "OK", "Check.");
		},
	},
	CLOSE:{
		arguments:0,
		handler:function(args) {
			var tag=args[0];

			close_sub();
			update_status();
			tagged(tag, "OK", "Closed.");
			state=Authenticated;
		},
	},
	UNSELECT:{	// RFC3691... like CLOSE with no implied EXPUNGE
		arguments:0,
		handler:function(args) {
			var tag=args[0];

			close_sub();
			update_status();
			tagged(tag, "OK", "Closed.");
			state=Authenticated;
		},
	},
	EXPUNGE:{
		arguments:0,
		handler:function(args) {
			var tag=args[0];

			tagged(tag, "OK", "How about I pretend to expunge and you pretend that's OK?");
			//tagged(tag, "NO", "Can't expunge... wait for maintenance");
		},
	},
	SEARCH:{
		arguments_valid:function(count) {
			return(count >= 1);
		},
		handler:function(args) {
			var tag=args[0];

			// TODO: Support (or ignore) CHARSET in search commands
			if(String(args[1]).toUpperCase()=='CHARSET') {
				if (String(args[2]).toUpperCase() != 'US-ASCII') {
					tagged(tag, "NO", "[BADCHARSET (US-ASCII)] I don't support CHARSET in SEARCH.");
					return;
				}
				args.splice(1, 2);
			}
			if (!new_search(args.slice(1), false)) {
				tagged(tag, "BAD", "Invalid search criteria.");
				return;
			}
			//do_search(args.slice(1), false);
			tagged(tag, "OK", "And that was your results.");
		}
	},
	FETCH:{
		arguments:2,
		handler:function(args) {
			var tag=args[0];
			var seq=parse_seq_set(args[1],false);
			var data_items=parse_data_items(args[2]);
			var i;
			var need_save = false;

			lock_cfg(get_base_code(base));
			try {
				read_cfg();
				for(i in seq) {
					if (send_fetch_response(seq[i], data_items, false))
						need_save = true;
					if (!client.socket.is_connected)
						break;
				}
				if (need_save)
					save_cfg(get_base_code(base));
			}
			catch (error) {
				unlock_cfg(get_base_code(base));
				throw error;
			}
			unlock_cfg(get_base_code(base));
			js.gc();
			tagged(tag, "OK", "There they are!");
		},
	},
	STORE:{
		arguments:3,
		handler:function(args) {
			var tag=args[0];
			var seq=parse_seq_set(args[1], false);
			var item=args[2];
			var data=args[3];

			do_store(seq, false, item, data);
			tagged(tag, "OK", "Stored 'em up");
		},
	},
	COPY:{
		arguments:2,
		handler:function(args) {
			var tag=args[0];

			tagged(tag, "NO", "Hah! Not likely!");
		},
	},
	UID:{
		arguments_valid:function(count) {
			return(count >= 2);
		},
		handler:function(args) {
			var tag=args[0];
			var cmd=args[1];
			var seq;
			var data_items;
			var data;
			var i;
			var need_save = false;

			switch(cmd.toUpperCase()) {
				case 'FETCH':
					if(args.length != 4) {
						tagged(args[0], "BAD", "Bad dog, no UID cookie.");
						return;
					}
					seq=parse_seq_set(args[2],true);
					data_items=parse_data_items(args[3]);
					lock_cfg(get_base_code(base));
					try {
						read_cfg();
						for(i in seq) {
							if (send_fetch_response(seq[i], data_items, true))
								need_save = true;
							if (!client.socket.is_connected)
								break;
						}
						if (need_save)
							save_cfg(get_base_code(base));
					}
					catch (error) {
						unlock_cfg(get_base_code(base));
						throw error;
					}
					unlock_cfg(get_base_code(base));
					js.gc();
					tagged(tag, "OK", "There they are (with UIDs)!");
					break;
				case 'STORE':
					if(args.length != 5) {
						tagged(args[0], "BAD", "Bad dog, no UID STORE cookie.");
						return;
					}
					seq=parse_seq_set(args[2],true);
					data_items=args[3];
					data=args[4];
					do_store(seq, true, data_items, data);
					tagged(tag, "OK", "Stored 'em up (with UIDs)!");
					break;
				case 'SEARCH':
					// TODO: Support (or ignore) CHARSET in SEARCH
					if(String(args[2]).toUpperCase()=='CHARSET') {
						if (String(args[3]).toUpperCase() != 'US-ASCII') {
							tagged(tag, "NO", "[BADCHARSET (US-ASCII)] I don't support CHARSET in SEARCH.");
							return;
						}
						args.splice(2, 2);
					}
					if (!new_search(args.slice(2), true)) {
						tagged(tag, "BAD", "Invalid search criteria.");
						return;
					}
					//do_search(args.slice(2), true);
					tagged(tag, "OK", "And that was your results.");
					break;
				default:
					tagged(tag, "NO", "Help, I'm useless.");
					break;
			}
		},
	},
};

function read_old_cfg()
{
	var secs;
	var sec;
	var seen;
	var this_sec;
	var got_bseen=[];
	var bseen;
	var i;
	var j;
	var basemsg;

	var byte;
	var bit;
	var asc;

	cfgfile.rewind();
	secs=cfgfile.iniGetSections();
	for(sec in secs) {
		if(secs[sec].search(/\.seen$/)!=-1) {
			this_sec = secs[sec].replace(/(?:\.seen)+$/,'');
			if(saved_config[this_sec]==undefined)
				saved_config[this_sec]={subscribed:false};
			saved_config[this_sec].Seen=cfgfile.iniGetObject(secs[sec]);
			if(saved_config[this_sec].Seen==null)
				saved_config[this_sec].Seen={};
		}
		else if(secs[sec].search(/\.bseen$/)!=-1) {
			got_bseen.push(secs[sec]);
			this_sec = secs[sec].replace(/(?:\.bseen)+$/,'');
			if(saved_config[this_sec]==undefined)
				saved_config[this_sec]={subscribed:false};
			if(saved_config[this_sec].Seen==undefined)
				saved_config[this_sec].Seen={};
		}
		else {
			if(saved_config[secs[sec]] != undefined && saved_config[secs[sec]].Seen != undefined)
				seen = saved_config[secs[sec]].Seen;
			else
				seen = {};
			saved_config[secs[sec]]=cfgfile.iniGetObject(secs[sec]);
			if(saved_config[secs[sec]]==null)
				saved_config[secs[sec]]={};
			saved_config[secs[sec]].Seen=seen;
		}
	}
	for (i in got_bseen) {
		this_sec = got_bseen[i].replace(/(?:\.bseen)+$/,'');
		bseen = cfgfile.iniGetObject(got_bseen[i]);
		if (bseen == null)
			continue;
		for (j in bseen) {
			basemsg = parseInt(j, 10);
			bstr = base64_decode(bseen[j]);
			for (byte = 0; byte < bstr.length; byte++) {
				asc = ascii(bstr[byte]);
				if (asc == 0)
					continue;
				for (bit=0; bit<8; bit++) {
					if (asc & (1<<bit))
						saved_config[this_sec].Seen[basemsg+(byte*8+bit)]=1;
				}
			}
		}
	}
}

function read_old_cfg2(sub, lck)
{
	var basemsg;
	var bstr;
	var newsub;
	var newfile;
	var i;
	var byte;
	var asc;
	var bit;
	var contents;

	if (lck)
		old_lock_cfg();
	try {
		if(saved_config[sub]==undefined)
			saved_config[sub]={subscribed:false};

		cfgfile.rewind();
		contents = cfgfile.read();
		try {
			newfile = JSON.parse(contents);
		}
		catch (error) {
			newfile = {'__config_epoch__':0, mail:{scan_ptr:0, subscribed:true}};
		}
		if (newfile.__config_epoch__ !== saved_config.__config_epoch__) {
			for (newsub in newfile) {
				if (newsub == '__config_epoch__') {
					saved_config.__config_epoch__ = newfile[newsub];
				}
				else {
					saved_config[newsub] = {};
					if (newfile[newsub].hasOwnProperty('scan_ptr'))
						saved_config[newsub].scan_ptr = newfile[newsub].scan_ptr;
					if (newfile[newsub].hasOwnProperty('seen'))
						saved_config[newsub].Seen = newfile[newsub].seen;
					else
						saved_config[newsub].Seen = {};
					if (newfile[newsub].hasOwnProperty('subscribed'))
						saved_config[newsub].subscribed = newfile[newsub].subscribed;
					else
						saved_config[newsub].subscribed = false;
					if (newfile[newsub].hasOwnProperty('bseen')) {
						for (i in newfile[newsub].bseen) {
							basemsg = parseInt(i, 10);
							bstr = base64_decode(newfile[newsub].bseen[i]);
							for (byte = 0; byte < bstr.length; byte++) {
								asc = ascii(bstr[byte]);
								if (asc == 0)
									continue;
								for (bit=0; bit<8; bit++) {
									if (asc & (1<<bit))
										saved_config[newsub].Seen[basemsg+(byte*8+bit)]=1;
								}
							}
						}
					}
				}
			}
		}
	}
	catch (error) {
		if (lck)
			old_unlock_cfg();
		throw error;
	}

	if (lck)
		old_unlock_cfg();

	if(saved_config[sub].Seen==undefined)
		saved_config[sub].Seen={};
	if (sub !== undefined && sub != 'mail' && ((saved_config[sub].scan_ptr == undefined) || (msg_area.sub[sub].scan_ptr > saved_config[sub]))) {
		saved_config[sub].scan_ptr = msg_area.sub[sub].scan_ptr;
	}

	apply_seen(index);
}

function read_cfg()
{
	var basemsg;
	var bstr;
	var newfile;
	var i;
	var byte;
	var asc;
	var bit;
	var contents;

	if (saved_config[locked_code]==undefined) {
		if (locked_code == 'mail')
			saved_config[locked_code]={subscribed:true, __config_epoch__: 0, scan_ptr:0};
		else
			saved_config[locked_code]={subscribed:false, __config_epoch__: 0, scan_ptr:0};
	}

	cfgfile.rewind();
	contents = cfgfile.read();
	try {
		newfile = JSON.parse(contents);
	}
	catch (error) {
		if (locked_code == 'mail')
			newfile = {subscribed:true, __config_epoch__: 0, scan_ptr:0};
		else
			newfile = {subscribed:false, __config_epoch__: 0, scan_ptr:0};
	}
	if (loaded_config[locked_code] !== newfile) {
		if (newfile.__config_epoch__ !== saved_config[locked_code].__config_epoch__) {
			saved_config.__config_epoch__ = newfile.__config_epoch__;
			saved_config[locked_code] = {};
			if (newfile.hasOwnProperty('scan_ptr'))
				saved_config[locked_code].scan_ptr = newfile.scan_ptr;
			if (newfile.hasOwnProperty('seen'))
				saved_config[locked_code].Seen = newfile.seen;
			else
				saved_config[locked_code].Seen = {};
			if (newfile.hasOwnProperty('subscribed'))
				saved_config[locked_code].subscribed = newfile.subscribed;
			else
				saved_config[locked_code].subscribed = false;
			if (newfile.hasOwnProperty('bseen')) {
				for (i in newfile.bseen) {
					basemsg = parseInt(i, 10);
					bstr = base64_decode(newfile.bseen[i]);
					for (byte = 0; byte < bstr.length; byte++) {
						asc = ascii(bstr[byte]);
						if (asc == 0)
							continue;
						for (bit=0; bit<8; bit++) {
							if (asc & (1<<bit))
								saved_config[locked_code].Seen[basemsg+(byte*8+bit)]=1;
						}
					}
				}
			}
		}
		loaded_config[locked_code] = newfile;
	}

	if(saved_config[locked_code].Seen==undefined)
		saved_config[locked_code].Seen={};
	if (locked_code != 'mail' && ((saved_config[locked_code].scan_ptr == undefined) || (msg_area.sub[locked_code].scan_ptr > saved_config[locked_code]))) {
		saved_config[locked_code].scan_ptr = msg_area.sub[locked_code].scan_ptr;
	}

	apply_seen(index);
}

js.on_exit("exit_func()");
full_send(client.socket, "* OK Give 'er\r\n");
var waited=0;
if (argv.indexOf('-d') >= 0)
	debug = true;
if (argv.indexOf('-r') >= 0)
	debugRX = true;
while(1) {
	line=client.socket.recvline(10240, 1);
	if(line != null && line != '') {
		waited = 0;
		debug_log("RECV: "+loggable(line), true);
		parse_command(line);
	}
	else {
		if (!client.socket.is_connected)
			exit(0);
		js.gc();
		waited++;
		if (waited >= 1800) {
			untagged("BYE No lolligaggers here!");
			exit(0);
		}
	}
	if (js.termianted) {
		untagged("BYE server terminated.");
		exit(0);
	}
}
