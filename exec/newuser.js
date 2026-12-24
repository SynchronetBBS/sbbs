// New user logon (post registration) module

load("sbbsdefs.js");

var QWK_ID_PATTERN = /^[A-Z][\w|-]{1,7}$/;

var options;
options=load("modopts.js","newuser", {});

qnet=false;

if(bbs.sys_status&SS_RLOGIN)
	options.ask_qnet=false;

if(options.qwk_settings)
	user.qwk_settings = eval(options.qwk_settings);

if(options.send_newuser_welcome)	// backwards compatibility hack
	options.send_welcome = true;

console.clear();

if(bbs.online && !user.address.length && user.number>1 && options.survey !== false) {
	print("\1y\1hWhere did you hear about this BBS?");
	user.address=console.getstr(30,K_LINE);
}

if(bbs.online && options.ask_qnet) {
	if(options.qnet_name==undefined)
		options.qnet_name="DOVE-Net";
	if(!console.noyes(format("\1?Is this account to be used for QWK Networking (%s)\1b", options.qnet_name))) {
		alert("\r\nThis account will ONLY be useful for QWK Networking activities!");
		if(!console.noyes("\r\n\1bARE YOU \1wPOSITIVE\1n\1h\1b (If you're unsure, press '\1wN\1b')"))
			qnet=true;
	}
}

if(!qnet && (options.avatar || options.avatar_file || options.avatar_identicon)) {
	var avatar_lib = load({}, 'avatar_lib.js');
	if (options.avatar_identicon)
		avatar_lib.set_identicon(user);
	else if(options.avatar_file)
		avatar_lib.import_file(user.number, options.avatar_file, options.avatar_offset);
	else
		avatar_lib.update_localuser(user.number, options.avatar);
}

// Show the new user their avatar and offer to run the Avatar Chooser, if installed
function avatar_prompt()
{
	var chooser = xtrn_area.prog["avatchoo"];
	if(!chooser || !chooser.can_access || !chooser.can_run)
		return;
	if(chooser.event == EVENT_NEWUSER)	// Runs after this module anyway
		return;
	var avatar_lib = load({}, 'avatar_lib.js');
	if(avatar_lib.options.enabled === false)
		return;
	var change;
	console.crlf();
	if(avatar_lib.is_enabled(avatar_lib.read(user.number))) {
		console.print("\1n\1y\1hThis is your avatar, which represents you to other users:\1n\r\n", P_WORDWRAP);
		avatar_lib.show(user.number);
		console.attributes = LIGHTGRAY;	// Clear the background attribute
		console.crlf();
		change = !console.noyes("Change your avatar");
	} else {
		console.print("\1n\1y\1hYou do not have an avatar to represent you to other users.\1n\r\n", P_WORDWRAP);
		change = console.yesno("Select an avatar");
	}
	if(change && bbs.online)
		bbs.exec_xtrn(chooser.code);
}

function chk_qwk_id(str)
{
	if(str.search(QWK_ID_PATTERN) != 0)
		return false;

	var userfound=system.matchuser(str,true);
	if(userfound && userfound!=user.number)
		return(false);

	if(system.trashcan("name", str))
		return(false);

	if(str.toLowerCase() == user.security.password.toLowerCase())
		return(false);

	return(true);
}

if(bbs.online && qnet) {
	alias = user.alias.toUpperCase();
	while(!chk_qwk_id(alias) && bbs.online) {
		console.crlf();
		printf("\1U o \1wYour logon name must match your BBS's QWK ID.\r\n");
		printf("\1u o\1w Your logon name is currently \"\1y%s\1w\"\r\n\r\n"
			,user.alias.toUpperCase());
		printf("This is an invalid QWK ID. Your QWK ID MUST be ");
		printf("between 2 and 8 characters in\r\n");
		printf("length, must begin with a letter and contain only valid ");
		printf("DOS filename characters.\r\n");
		printf("Your QWK ID cannot be the same as your password.\r\n\r\n");
		printf("\1y\1hYour correct QWK ID (as configured in your ");
		printf("BBS software) is: ");
		alias=console.getstr(8,K_UPPER|K_LINE|K_NOEXASC);
	}
	if(!bbs.online)
		exit();
	user.alias=alias;
	user.security.restrictions|=UREST_QWK_NODE;
	user.security.exemptions|=UEXEMPT_LOGONS;
	user.security.exemptions|=UEXEMPT_TIME_ONLINE;
	user.security.exemptions|=UEXEMPT_DOWNLOAD_COST;
}

if(bbs.online && options.ask_sysop
	&& !console.noyes("\1?\1bAre you a sysop of a \1wSynchronet\1b BBS (unsure, hit '\1wN\1b')")) {
	user.security.flags1|=UFLAG_S;
	if(qnet) {
		user.qwk_settings|=(QWK_RETCTLA|QWK_NOINDEX|QWK_NOCTRL|QWK_VIA|QWK_TZ|QWK_MSGID);
		user.qwk_settings&=~QWK_FILES;
	}
	else if(console.yesno("\r\nDo you wish to access the Synchronet BBS List database"))
		bbs.exec_xtrn("SBBSLIST");
}

if(bbs.online && !qnet && options.avatar_prompt)
	avatar_prompt();

/********************************/
/* Send New User Welcome E-mail */
/********************************/
welcome_msg = system.text_dir + "welcome.msg"; 
if(options.send_welcome && file_exists(welcome_msg) && !qnet && user.number>1) {
	if(send_newuser_welcome_msg(welcome_msg))
		log(LOG_INFO,"Sent new user welcome e-mail");
}


// Any of these may have been left blank or not asked for
var newuser_details = [];
if(user.name)
	newuser_details.push(user.name);
if(user.netmail)
	newuser_details.push("<" + user.netmail + ">");
var age_gender = [];
if(user.age)
	age_gender.push(user.age);
if(user.gender.replace(/\s/g, ""))
	age_gender.push(user.gender);
if(age_gender.length)
	newuser_details.push("(" + age_gender.join(" ") + ")");
if(user.location)
	newuser_details.push("from " + user.location);
newuser_details.push(format("using %ux%u %s/%s via %s"
	,console.screen_columns, console.screen_rows, console.charset, console.type
	,user.connection));
newuser_details = newuser_details.join(" ");

if(options.notify_sysop)
	system.notify(options.notify_sysop
		,format("New user created: \x01c%s #%u", user.alias, user.number)
		,newuser_details
		,user.netmail || undefined);

bbs.log_str(newuser_details);

function send_newuser_welcome_msg(fname)
{
	file = new File(fname);
	if(!file.open("rt")) {
		log(LOG_ERR,"!ERROR " + errno_str + " opening " + fname);
		return(false);
	}
	msgtxt = lfexpand(file.read(file.length));
	file.close();
	delete file;

	msgbase = new MsgBase("mail");
	if(msgbase.open()==false) {
		log(LOG_ERR,"!ERROR " + msgbase.error);
		return(false);
	}

	hdr = { 
		to: user.alias, 
		to_ext: String(user.number), 
		from: system.operator, 
		from_ext: "1",
		attr: MSG_KILLREAD,
		subject: "Welcome to " + system.name + "!" 
	};

	msgtxt = msgtxt.replace(/@(\w+)@/g, function (code) { return bbs.atcode(code.slice(1, -1)); });
	var result = msgbase.save_msg(hdr, msgtxt);
	if(!result)
		log(LOG_ERR, "!ERROR " + msgbase.error + " saving mail message");

	msgbase.close();
	return result;
}
